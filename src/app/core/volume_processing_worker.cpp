// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_processing_worker.hpp"

#include "active_contour.hpp"
#include "contour_data.hpp"
#include "region_gray_speed_model.hpp"
#include "speed_model.hpp"

#include <QMetaObject>
#include <QMutexLocker>

#include <chrono>
#include <type_traits>
#include <utility>

namespace fluvel
{

VolumeProcessingWorker::VolumeProcessingWorker()
    : QObject(nullptr)
{
    // Needed to queue these types across threads.
    qRegisterMetaType<fluvel::VolumeSegmentationResult>("fluvel::VolumeSegmentationResult");

    moveToThread(&thread_);
    thread_.start();
}

VolumeProcessingWorker::~VolumeProcessingWorker()
{
    // Abandon the run in progress, so that the thread can end quickly.
    cancel();

    // Pending events are discarded when the event loop exits.
    thread_.quit();
    thread_.wait();
}

quint64 VolumeProcessingWorker::run(std::shared_ptr<const AnyVolume> volume,
                                    const VolumeComputeConfig& config)
{
    const quint64 generation = ++latestGeneration_;

    {
        const QMutexLocker lock(&requestMutex_);
        pending_ = Request{std::move(volume), config, generation};
    }

    QMetaObject::invokeMethod(
        this,
        [this]
        {
            runImpl();
        },
        Qt::QueuedConnection);

    return generation;
}

void VolumeProcessingWorker::cancel()
{
    ++latestGeneration_;

    const QMutexLocker lock(&requestMutex_);
    pending_.reset();
}

bool VolumeProcessingWorker::isObsolete(quint64 generation) const noexcept
{
    return latestGeneration_.load(std::memory_order_relaxed) != generation;
}

void VolumeProcessingWorker::runImpl()
{
    std::optional<Request> request;

    {
        const QMutexLocker lock(&requestMutex_);
        request = std::move(pending_);
        pending_.reset();
    }

    // Already handled by a previous call (the requests are coalesced), or cancelled.
    if (!request || isObsolete(request->generation))
        return;

    const quint64 generation = request->generation;

    if (!request->volume || request->volume->isEmpty())
    {
        emit runFailed(generation, tr("The volume is empty."));
        return;
    }

    emit runStarted(generation);

    bool supported = false;

    request->volume->visit(
        [&](const auto& owner)
        {
            const auto view = owner.view();

            // Only the voxel types of the 3D speed model are accepted.
            if constexpr (std::is_constructible_v<fluvel_ip::AnyView<3>, decltype(view)>)
            {
                supported = true;
                segment(view, *request);
            }
        });

    if (!supported)
        emit runFailed(generation, tr("This voxel type is not supported by the segmentation."));
}

template <typename View>
void VolumeProcessingWorker::segment(const View& view, const Request& request)
{
    using Clock = std::chrono::steady_clock;

    const quint64 generation = request.generation;
    const VolumeComputeConfig& config = request.config;

    if (!fluvel_ip::isValidConnectivity<3>(config.connectivity))
    {
        emit runFailed(generation, tr("The connectivity is not valid for a volume."));
        return;
    }

    fluvel_ip::BasicContourData<3> initialContour(fluvel_ip::viewExtents(view),
                                                  config.connectivity);

    if (initialContour.empty())
    {
        emit runFailed(generation, tr("The volume is too small to be segmented."));
        return;
    }

    fluvel_ip::BasicActiveContour<3> contour(
        std::move(initialContour),
        std::make_unique<fluvel_ip::BasicRegionGraySpeedModel<3>>(config.regionParams),
        config.contourParams);

    const auto start = Clock::now();

    contour.update(fluvel_ip::AnyView<3>{view});

    // One step at a time, to be able to abandon the run when a newer request arrives.
    while (!contour.isStopped())
    {
        if (isObsolete(generation))
            return;

        contour.step();
    }

    VolumeSegmentationResult result;

    contour.fillDiagnostics(result.diagnostics);
    result.diagnostics.elapsedSec = std::chrono::duration<double>(Clock::now() - start).count();
    result.phi = std::make_shared<const fluvel_ip::BasicDiscreteLevelSet<3>>(contour.phi());

    if (isObsolete(generation))
        return;

    emit runFinished(generation, std::move(result));
}

} // namespace fluvel
