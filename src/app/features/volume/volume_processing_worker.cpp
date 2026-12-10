// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_processing_worker.hpp"

#include "contour_data.hpp"
#include "elapsed_timer.hpp"
#include "region_gray_speed_model.hpp"
#include "speed_model.hpp"
#include "volume_preprocess.hpp"
#include "volume_processing.hpp"

#include <QMetaObject>
#include <QMutexLocker>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <type_traits>
#include <utility>

namespace fluvel
{

VolumeProcessingWorker::VolumeProcessingWorker()
    : QObject(nullptr)
{
    // Needed to queue these types across threads.
    qRegisterMetaType<fluvel::VolumeContour>("fluvel::VolumeContour");
    qRegisterMetaType<fluvel::VolumeInside>("fluvel::VolumeInside");
    qRegisterMetaType<fluvel::ProcessedVolume>("fluvel::ProcessedVolume");
    qRegisterMetaType<fluvel_ip::ContourDiagnostics>("fluvel_ip::ContourDiagnostics");
    qRegisterMetaType<fluvel::WorkerState>("fluvel::WorkerState");

    // Child of this: moved to the worker thread with it.
    tickTimer_ = new QTimer(this);
    tickTimer_->setSingleShot(true);
    tickTimer_->setTimerType(Qt::PreciseTimer);
    connect(tickTimer_, &QTimer::timeout, this, &VolumeProcessingWorker::onTick);

    moveToThread(&thread_);
    thread_.start();
}

VolumeProcessingWorker::~VolumeProcessingWorker()
{
    // No new tick from now on, then stop the timer from its own thread. A preprocessing in
    // progress stops too: the window does not wait for its filters to close.
    shuttingDown_.store(true, std::memory_order_release);
    preprocessCancel_.store(true, std::memory_order_relaxed);

    if (thread_.isRunning())
    {
        QMetaObject::invokeMethod(
            this,
            [this]
            {
                tickTimer_->stop();
            },
            Qt::BlockingQueuedConnection);
    }

    // Pending events are discarded when the event loop exits.
    thread_.quit();
    thread_.wait();
}

template <typename F>
void VolumeProcessingWorker::post(F&& f)
{
    QMetaObject::invokeMethod(this, std::forward<F>(f), Qt::QueuedConnection);
}

void VolumeProcessingWorker::acknowledgeFrame() noexcept
{
    frameInFlight_.store(false, std::memory_order_release);
}

void VolumeProcessingWorker::setInsideWhileRunning(bool wanted) noexcept
{
    insideWhileRunning_.store(wanted, std::memory_order_relaxed);
}

void VolumeProcessingWorker::requestResult()
{
    post(
        [this]
        {
            requestResultImpl();
        });
}

void VolumeProcessingWorker::restart()
{
    post(
        [this]
        {
            restartImpl();
        });
}

void VolumeProcessingWorker::togglePause()
{
    post(
        [this]
        {
            togglePauseImpl();
        });
}

void VolumeProcessingWorker::step()
{
    post(
        [this]
        {
            stepImpl();
        });
}

void VolumeProcessingWorker::converge()
{
    post(
        [this]
        {
            convergeImpl();
        });
}

void VolumeProcessingWorker::cancel()
{
    // A request already posted is ignored as well, and a preprocessing in progress stops.
    {
        const QMutexLocker lock(&requestMutex_);
        pendingInit_.reset();
        preprocessCancel_.store(true, std::memory_order_relaxed);
    }

    post(
        [this]
        {
            cancelImpl();
        });
}

namespace
{

/// The surface that the segmentation starts from: the ellipsoid of the user, or the default one.
fluvel_ip::ContourDataND<3> makeInitialContour(const fluvel_ip::Offset<3>& extents,
                                               const std::array<int, 3>& sourceExtents,
                                               const VolumeStartParams& start,
                                               fluvel_ip::Connectivity connectivity)
{
    if (!start.custom)
        return fluvel_ip::ContourDataND<3>(extents, connectivity);

    fluvel_ip::Offset<3> center{};
    fluvel_ip::Offset<3> radii{};

    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        const int size = extents[axis];
        const int source = std::max(1, sourceExtents[axis]);

        // The center is in voxels of the source volume (the middle when it is negative); the
        // volume segmented may be a smaller one.
        const double sourceCenter =
            start.center[axis] < 0 ? 0.5 * (source - 1) : static_cast<double>(start.center[axis]);
        const double scaled = (sourceCenter + 0.5) * size / source - 0.5;

        center[axis] = std::clamp(static_cast<int>(std::lround(scaled)), 0, size - 1);

        // The size is the diameter, as a percentage of the size of the volume.
        radii[axis] = std::max(1, static_cast<int>(std::lround(0.005 * start.sizePercent *
                                                               static_cast<double>(size))));
    }

    return fluvel_ip::ContourDataND<3>(extents, center, radii, connectivity);
}

} // namespace

quint64 VolumeProcessingWorker::initialize(std::shared_ptr<const AnyVolume> volume,
                                           const VolumeComputeConfig& config)
{
    const quint64 generation = ++initCount_;

    {
        const QMutexLocker lock(&requestMutex_);
        pendingInit_ = InitRequest{std::move(volume), config, generation};

        // The preprocessing of an older request is no longer wanted.
        preprocessCancel_.store(true, std::memory_order_relaxed);
    }

    post(
        [this]
        {
            initializeImpl();
        });

    return generation;
}

void VolumeProcessingWorker::initializeImpl()
{
    std::optional<InitRequest> request;

    {
        const QMutexLocker lock(&requestMutex_);
        request.swap(pendingInit_);

        // Set again by the next request or by cancel(), under the same lock.
        preprocessCancel_.store(false, std::memory_order_relaxed);
    }

    // Already handled by a previous call: only the latest request is run.
    if (!request)
        return;

    setState(WorkerState::Initializing);

    activeContour_.reset();
    resetMeasurement();
    publishedInside_.reset();
    finalInside_.reset();

    config_ = request->config;
    generation_ = request->generation;

    // The noise is relative to the range of the source volume, not of the downscaled one.
    const auto noiseRange =
        request->volume ? volume_processing::noiseRange(*request->volume) : std::pair{0.0, 0.0};

    // The start of the user is given in voxels of the source volume.
    sourceExtents_ = request->volume
                         ? std::array<int, 3>{request->volume->width(), request->volume->height(),
                                              request->volume->depth()}
                         : std::array<int, 3>{0, 0, 0};

    const bool hasVolume = request->volume != nullptr;

    volume_ = preprocessVolume(std::move(request->volume), config_, noiseRange, &preprocessCancel_);

    // Stopped by a newer request or by cancel(): their own commands follow.
    if (hasVolume && !volume_)
        return;

    // The window shows it as soon as it is known, before the first level set.
    if (volume_)
        emit processedVolumeReady(volume_, generation_);

    initializeActiveContour();

    if (state_ != WorkerState::Ready)
        return;

    publish();

    initialShown_ = true;
}

void VolumeProcessingWorker::initializeActiveContour()
{
    if (!volume_ || volume_->isEmpty())
    {
        setState(WorkerState::Uninitialized);
        emit initializationFailed(generation_, tr("The volume is empty."));
        return;
    }

    setState(WorkerState::Initializing);

    activeContour_.reset();
    resetMeasurement();

    if (!fluvel_ip::isValidConnectivity<3>(config_.connectivity))
    {
        setState(WorkerState::Uninitialized);
        emit initializationFailed(generation_, tr("The connectivity is not valid for a volume."));
        return;
    }

    bool supported = false;

    volume_->visit(
        [&](const auto& owner)
        {
            const auto view = owner;

            // Only the voxel types of the 3D speed model are accepted.
            if constexpr (std::is_constructible_v<fluvel_ip::AnyView<3>, decltype(view)>)
            {
                supported = true;

                const auto extents = fluvel_ip::viewExtents(view);

                auto initialCD = makeInitialContour(extents, sourceExtents_, config_.start,
                                                    config_.connectivity);

                if (initialCD.empty())
                    return;

                activeContour_ = std::make_unique<fluvel_ip::ActiveContourND<3>>(
                    std::move(initialCD),
                    std::make_unique<fluvel_ip::RegionGraySpeedModelND<3>>(config_.regionParams),
                    config_.contourParams);

                activeContour_->update(fluvel_ip::AnyView<3>{view});
            }
        });

    if (!supported)
    {
        setState(WorkerState::Uninitialized);
        emit initializationFailed(generation_,
                                  tr("This voxel type is not supported by the segmentation."));
        return;
    }

    if (!activeContour_)
    {
        setState(WorkerState::Uninitialized);
        emit initializationFailed(generation_, tr("The volume is too small to be segmented."));
        return;
    }

    setState(WorkerState::Ready);
    initialShown_ = false;
}

void VolumeProcessingWorker::cancelImpl()
{
    // A request made after cancel() is not concerned: it is handled by its own command.
    {
        const QMutexLocker lock(&requestMutex_);
        if (pendingInit_)
            return;
    }

    activeContour_.reset();
    volume_.reset();
    resetMeasurement();
    publishedInside_.reset();
    finalInside_.reset();
    initialShown_ = false;

    frameInFlight_.store(false, std::memory_order_release);

    if (state_ != WorkerState::Uninitialized)
        setState(WorkerState::Uninitialized);
}

void VolumeProcessingWorker::restartImpl()
{
    if (state_ == WorkerState::Uninitialized || state_ == WorkerState::Initializing)
        return;

    setMode(RunMode::Interactive);

    // The result of the previous run is no longer the one shown.
    finalInside_.reset();

    initializeActiveContour();

    if (state_ != WorkerState::Ready)
        return;

    publish();

    initialShown_ = true;

    start();
}

void VolumeProcessingWorker::start()
{
    if (state_ == WorkerState::Uninitialized || state_ == WorkerState::Initializing)
        return;

    setState(WorkerState::Running);
    scheduleTick();
}

void VolumeProcessingWorker::togglePauseImpl()
{
    if (state_ == WorkerState::Uninitialized || state_ == WorkerState::Initializing)
        return;

    setMode(RunMode::Interactive);

    if (state_ == WorkerState::Running)
    {
        suspend();
    }
    else if (state_ == WorkerState::Suspended)
    {
        resume();
    }
    else if (state_ == WorkerState::Ready)
    {
        if (!initialShown_)
        {
            publish();

            initialShown_ = true;
        }
        else
        {
            resume();
        }
    }
}

void VolumeProcessingWorker::stepImpl()
{
    if (state_ == WorkerState::Uninitialized || state_ == WorkerState::Initializing)
        return;

    setMode(RunMode::Interactive);

    if (state_ == WorkerState::Running)
    {
        suspend();
    }
    else if (state_ == WorkerState::Suspended)
    {
        performStep();
    }
    else if (state_ == WorkerState::Ready)
    {
        if (!initialShown_)
        {
            publish();

            initialShown_ = true;
        }
        else
        {
            performStep();
            setState(WorkerState::Suspended);
        }
    }
}

void VolumeProcessingWorker::performStep()
{
    if (!stepOnceAlgo())
        finalizeAndPrepareNextRun();
    else
        publish();
}

void VolumeProcessingWorker::convergeImpl()
{
    if (state_ == WorkerState::Uninitialized || state_ == WorkerState::Initializing)
        return;

    if (state_ == WorkerState::Ready)
    {
        publish();

        initialShown_ = true;
    }

    setMode(RunMode::Converge);

    if (state_ != WorkerState::Running)
        start();
}

bool VolumeProcessingWorker::stepOnceAlgo()
{
    assert(activeContour_ != nullptr);

    if (activeContour_->isStopped())
    {
        initializeActiveContour();
    }
    else
    {
        if (activeContour_->isFirstIteration())
        {
            finalInside_.reset();
            isMeasuring_ = true;
            computeSec_ = 0.0;
        }

        fluvel_ip::ElapsedTimer iterationTimer;
        iterationTimer.start();

        activeContour_->step();

        computeSec_ += iterationTimer.elapsedSec();
    }

    return activeContour_ && !activeContour_->isStopped();
}

void VolumeProcessingWorker::requestResultImpl()
{
    // At the end of a run the contour has already started again from the initial one: the
    // result is the one of the end of the run, until the next run starts.
    if (finalInside_)
    {
        emit resultReady(finalInside_, generation_);
        return;
    }

    if (state_ == WorkerState::Uninitialized || state_ == WorkerState::Initializing ||
        !activeContour_)
    {
        emit resultReady(nullptr, generation_);
        return;
    }

    emit resultReady(makeInside(), generation_);
}

void VolumeProcessingWorker::finalizeAndPrepareNextRun()
{
    setState(WorkerState::Finished);

    // A stop: the inside of the end of the run is sent with its boundaries.
    publish();

    // The next line replaces the active contour by a new one: keep the result.
    finalInside_ = publishedInside_;

    initializeActiveContour();
}

void VolumeProcessingWorker::suspend()
{
    if (state_ == WorkerState::Running)
    {
        setState(WorkerState::Suspended);

        publish();
    }
}

void VolumeProcessingWorker::resume()
{
    if (state_ == WorkerState::Suspended || state_ == WorkerState::Ready)
        start();
}

void VolumeProcessingWorker::scheduleTick(std::chrono::milliseconds delay)
{
    if (tickScheduled_ || shuttingDown_.load(std::memory_order_acquire))
        return;

    tickScheduled_ = true;

    if (delay.count() > 0)
        tickTimer_->start(delay);
    else
        post(
            [this]
            {
                onTick();
            });
}

void VolumeProcessingWorker::onTick()
{
    tickScheduled_ = false;

    // A tick may still be pending after a pause or a new initialization.
    if (shuttingDown_.load(std::memory_order_acquire) || state_ != WorkerState::Running ||
        !activeContour_)
        return;

    if (mode_ == RunMode::Converge)
    {
        // Full speed: no pacing, no intermediate publication.
        fluvel_ip::ElapsedTimer budget;
        budget.start();

        while (budget.elapsedLessThan(kTimeSliceConvergeMs))
        {
            if (!stepOnceAlgo())
            {
                finalizeAndPrepareNextRun();
                return;
            }
        }

        // Yield to the event loop so that pending commands are handled.
        scheduleTick();
        return;
    }

    // Interactive: one frame every kFrameIntervalMs, at most kMaxIterationsPerFrame iterations
    // per frame, within kFrameComputeBudgetMs.
    const auto now = Clock::now();
    const auto sinceLast = now - lastPublish_;

    // Frames are paced from start to start: the computation time is part of the frame interval.
    if (now < nextFrameDue_)
    {
        scheduleTick(std::chrono::duration_cast<std::chrono::milliseconds>(nextFrameDue_ - now) +
                     std::chrono::milliseconds{1});
        return;
    }

    // Never compute ahead of the consumer.
    if (frameInFlight_.load(std::memory_order_acquire) && sinceLast < kAckTimeoutMs)
    {
        scheduleTick(kAckPollMs);
        return;
    }

    // If a frame took longer than the interval, do not try to catch up.
    nextFrameDue_ = std::max(nextFrameDue_ + kFrameIntervalMs, now);

    fluvel_ip::ElapsedTimer frameBudget;
    frameBudget.start();

    for (int i = 0; i < kMaxIterationsPerFrame; ++i)
    {
        if (!stepOnceAlgo())
        {
            finalizeAndPrepareNextRun();
            return;
        }

        if (!frameBudget.elapsedLessThan(kFrameComputeBudgetMs))
            break;
    }

    publish(true);
    scheduleTick();
}

void VolumeProcessingWorker::publish(bool streaming)
{
    if (!activeContour_)
        return;

    lastPublish_ = Clock::now();
    frameInFlight_.store(true, std::memory_order_release);

    fluvel_ip::ContourDiagnostics diag;

    diag.elapsedSec = isMeasuring_ ? computeSec_ : 0.0;
    activeContour_->fillDiagnostics(diag);

    emit diagnosticsUpdated(diag, streaming, generation_);

    // The receivers share these copies, which nobody modifies.
    emit contourUpdated(makeContour(streaming), generation_);

    // The inside of a still contour is always sent: the last one received is then exact. While
    // the contour runs, it is only sent to a view that draws it, a few times per second.
    const bool insideDue = !streaming || (insideWhileRunning_.load(std::memory_order_relaxed) &&
                                          lastPublish_ - lastInsidePublish_ >= kInsideIntervalMs);

    if (insideDue)
    {
        lastInsidePublish_ = lastPublish_;
        publishedInside_ = makeInside();

        emit insideUpdated(publishedInside_, generation_);
    }
}

VolumeContour VolumeProcessingWorker::makeContour(bool running) const
{
    auto contour = std::make_shared<VolumeContourData>();
    contour->running = running;

    const auto& extents = activeContour_->phi().extents();
    contour->extents = {extents[0], extents[1], extents[2]};

    const auto copy =
        [](const fluvel_ip::ContourPointsND<3>& boundary, std::vector<fluvel_ip::Offset<3>>& points)
    {
        points.reserve(boundary.size());

        for (const auto& point : boundary)
            points.push_back(point.position());
    };

    copy(activeContour_->outerBoundary(), contour->outer);
    copy(activeContour_->innerBoundary(), contour->inner);

    return contour;
}

VolumeInside VolumeProcessingWorker::makeInside() const
{
    auto inside = std::make_shared<VolumeInsideData>();

    const auto& phi = activeContour_->phi();
    const auto& extents = phi.extents();
    inside->extents = {extents[0], extents[1], extents[2]};

    const std::size_t count = static_cast<std::size_t>(extents[0]) *
                              static_cast<std::size_t>(extents[1]) *
                              static_cast<std::size_t>(extents[2]);

    inside->voxels.resize(count);

    // The surface (value 0 of the level set) lies between the inner boundary (-1) and the outer
    // one (+1): the inside is made of the negative values.
    const fluvel_ip::PhiValue* values = phi.data();

    for (std::size_t i = 0; i < count; ++i)
        inside->voxels[i] = static_cast<std::int8_t>(values[i]) < 0 ? 1 : 0;

    return inside;
}

void VolumeProcessingWorker::setMode(RunMode mode)
{
    mode_ = mode;
}

void VolumeProcessingWorker::setState(WorkerState state)
{
    state_ = state;
    emit stateChanged(state);
}

void VolumeProcessingWorker::resetMeasurement()
{
    isMeasuring_ = false;
    computeSec_ = 0.0;
}

} // namespace fluvel
