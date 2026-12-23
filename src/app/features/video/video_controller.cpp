// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_controller.hpp"
#include "contour_adapters.hpp"
#include "contour_layers.hpp"
#include "frame_clock.hpp"
#include "streaming_stats.hpp"

#include "camera_video_source.hpp"
#include "media_video_source.hpp"

#include <QVideoSink>
#include <QtNumeric>

#include <algorithm>
#include <utility>

namespace fluvel
{

namespace
{
/// Frame rates and latencies are shown without decimals: the text must fit on a phone.
constexpr int kRateAndLatencyDecimals{0};
/// Each value is padded to a fixed width, so that the length of a line, and with it the size of
/// the font fitted to the screen, does not change with the values.
constexpr int kFrameRateWidth{2};
constexpr int kLatencyWidth{3};
constexpr int kDropRateWidth{4};
/// A space as wide as a digit.
constexpr char16_t kFigureSpace{u'\u2007'};
} // namespace

VideoController::VideoController(const VideoSessionSettings& session, QObject* parent)
    : QObject(parent)
    , processingThread_(this)
{
    onVideoSettingsChanged(session);
    onVideoDisplaySettingsChanged(session.display);

    startupTimer_.setSingleShot(true);
    watchdogTimer_.setInterval(kWatchdogPeriodMs);
    diagnosticsTimer_.setInterval(kDiagnosticsPeriodMs);

    createSources();

    //
    // Timers
    //
    connect(&startupTimer_, &QTimer::timeout, this, &VideoController::onStartupTimeout);

    connect(&watchdogTimer_, &QTimer::timeout, this, &VideoController::checkWatchdog);

    connect(&diagnosticsTimer_, &QTimer::timeout, this, &VideoController::updateDiagnostics);

    //
    // Processing thread
    //
    connect(&processingThread_, &VideoProcessingThread::processedFrameReady, this,
            &VideoController::onProcessedFrameReady, Qt::QueuedConnection);

    connect(&processingThread_, &VideoProcessingThread::resultReady, this,
            &VideoController::onResultReady, Qt::QueuedConnection);

    connect(&processingThread_, &VideoProcessingThread::frameProcessed, this,
            &VideoController::onFrameProcessed);

    processingThread_.start();
}

VideoController::~VideoController()
{
    stop();
    processingThread_.stop();
    processingThread_.wait();
}

void VideoController::start(const SourceConfig& config)
{
    VideoSource* source = sourceFor(config.type);

    if (!source || state_ != StreamingState::Stopped || hasActiveSource())
        return;

    state_ = StreamingState::Starting;
    firstFrameReceived_ = false;
    oldFramesDelivered_ = false;
    ++streamId_;
    streamingInfo_ = {};
    emit streamingStarting();

    // Known before the source starts, so that an early error can describe it.
    startupInfo_ = {};
    startupInfo_.type = config.type;

#ifdef FLUVEL_SIMULATE_STREAM_LOSS
    testFrameCounter_ = 0;
#endif

    if (!source->start(config))
    {
        state_ = StreamingState::Stopped;

        const QString message = source->startFailureMessage();

        if (!message.isEmpty())
        {
            SourceErrorInfo errorInfo;
            errorInfo.errorString = message;
            errorInfo.sourceInfo = startupInfo_;
            errorInfo.state = StreamingState::Starting;

            emit sourceError(errorInfo);
        }

        emit streamingStopped();
        return;
    }

    startupInfo_ = source->info();

    // A camera hands its frames over to the sink through the queue of this thread. Closing it
    // blocks this thread, for long on a phone: the frames sent meanwhile come only now, and
    // take the number of the new stream. They are all in the queue before this call.
    QMetaObject::invokeMethod(
        this,
        [this, streamId = streamId_.load()]
        {
            if (streamId == streamId_)
                oldFramesDelivered_ = true;
        },
        Qt::QueuedConnection);

    startupTimer_.start(kStartupTimeoutMs);
}

void VideoController::stop()
{
    if (state_ == StreamingState::Stopped)
        return;

    watchdog_.reset();

    startupTimer_.stop();
    watchdogTimer_.stop();
    diagnosticsTimer_.stop();

    for (VideoSource* source : std::as_const(sources_))
        source->stop();

    state_ = StreamingState::Stopped;
    emit streamingStopped();
}

void VideoController::onFrameReceived(const QVideoFrame& frame, uint32_t streamId)
{
    // A frame still queued when its stream was stopped or replaced: it must not count
    // for the watchdog, nor be processed.
    if (streamId != streamId_ || !oldFramesDelivered_ || state_ == StreamingState::Stopped)
        return;

#ifdef FLUVEL_SIMULATE_STARTUP_TIMEOUT
    return;
#endif

    if (!frame.isValid())
        return;

#ifdef FLUVEL_SIMULATE_STREAM_LOSS
    if (++testFrameCounter_ > 90) // after ~3 seconds if 30 fps
        return;
#endif

    const int64_t now = FrameClock::nowNs();

    watchdog_.frameReceived(now);

    if (state_ == StreamingState::Starting && !firstFrameReceived_)
    {
        firstFrameReceived_ = true;

        streamingInfo_.source = startupInfo_;
        streamingInfo_.frameSize = frame.size();
        streamingInfo_.pixelFormat = frame.pixelFormat();
        streamingInfo_.sourceFrameRate = frame.streamFrameRate();
    }

    // The stream is established once the watchdog takes over: until then, a
    // source that goes silent after a few frames is still a failed startup.
    if (state_ == StreamingState::Starting && watchdog_.isArmed())
        establishStream();
    else if (state_ == StreamingState::Streaming && watchdog_.isArmed())
        startupTimer_.stop(); // Stable again after a resume or a seek.

    frameStats_.frameReceived();

    ReceivedFrame cf;
    cf.frame = frame;
    cf.receiveTimestampNs = now;
    cf.streamId = streamId;

    processingThread_.submitFrame(cf);
}

void VideoController::establishStream()
{
    state_ = StreamingState::Streaming;

    startupTimer_.stop();
    watchdogTimer_.start();

    frameStats_.reset();
    diagnosticsTimer_.start();

    emit streamingStarted(streamingInfo_);

    if (VideoSource* source = sourceFor(startupInfo_.type))
        source->onStreamingStarted();
}

void VideoController::onFrameProcessed(quint64 contourSize)
{
    frameStats_.frameProcessed(contourSize);
}

void VideoController::onFrameDisplayed(const FrameTimestamps& ts)
{
    frameStats_.frameDisplayed(ts);
}

void VideoController::onProcessedFrameReady(const ProcessedFrame& frame)
{
    // A frame still in the processing when its stream was stopped or replaced.
    if (frame.streamId != streamId_ || state_ == StreamingState::Stopped)
        return;

    DisplayFrame displayFrame;

    displayFrame.image = frame.image;

    if (displayFrame.image.isNull())
        return;

    displayFrame.layers = contour_layers::make(
        convertToQVector(frame.outerContour), convertToQVector(frame.innerContour), displayConfig_,
        contour_layers::scaleFor(displayConfig_, downscaleParams_));

    displayFrame.receiveTimestampNs = frame.receiveTimestampNs;
    displayFrame.processTimestampNs = frame.processTimestampNs;

    lastDisplayFrame_ = displayFrame;

    emit displayFrameReady(displayFrame);
}

void VideoController::requestSegmentation()
{
    processingThread_.requestResult();
}

void VideoController::onResultReady(const QImage& mask, const fluvel_ip::Contour& outerContour,
                                    const fluvel_ip::Contour& innerContour)
{
    // Same styling as the displayed contour, but from the contours of the
    // mask: the image and the mask of a snapshot come from the same state.
    const auto layers = contour_layers::make(
        convertToQVector(outerContour), convertToQVector(innerContour), displayConfig_,
        contour_layers::scaleFor(displayConfig_, downscaleParams_));

    emit segmentationReady(mask, layers);
}

void VideoController::onStartupTimeout()
{
    stop();

    emit startupTimeout(startupInfo_, static_cast<double>(kStartupTimeoutMs) / 1000.0);
}

void VideoController::checkWatchdog()
{
    if (!watchdog_.isArmed())
        return;

    const int64_t now = FrameClock::nowNs();

    if (!watchdog_.hasTimedOut(now))
        return;

    const int64_t frameAgeNs = watchdog_.frameAgeNs(now);

    stop();

    emit streamingLost(streamingInfo_, static_cast<double>(frameAgeNs) / 1e9);
}

void VideoController::updateDiagnostics()
{
    auto snap = frameStats_.snapshot();

    StreamingStats stats{snap.receivedFps,      snap.processedFps,        snap.displayedFps,
                         snap.dropRate,         snap.avgLatencyDisplayMs, snap.maxLatencyDisplayMs,
                         snap.avgLatencyProcMs, snap.avgContourSize};

    QString textStats =
        QString(tr("In | Proc | Disp: %1 | %2 | %3 fps\n"
                   "Lat: %4 ms (proc %5) | Drop: %6 %\n"
                   "Contour: %7 pts"))
            .arg(stats.receivedFps, kFrameRateWidth, 'f', kRateAndLatencyDecimals, kFigureSpace)
            .arg(stats.processedFps, kFrameRateWidth, 'f', kRateAndLatencyDecimals, kFigureSpace)
            .arg(stats.displayedFps, kFrameRateWidth, 'f', kRateAndLatencyDecimals, kFigureSpace)
            .arg(stats.avgLatencyDisplayMs, kLatencyWidth, 'f', kRateAndLatencyDecimals,
                 kFigureSpace)
            .arg(stats.avgLatencyProcMs, kLatencyWidth, 'f', kRateAndLatencyDecimals, kFigureSpace)
            .arg(100.f * stats.dropRate, kDropRateWidth, 'f', 1, kFigureSpace)
            .arg(stats.avgContourSize, 0, 'f', 0);

    emit textStatsUpdated(textStats);
}

void VideoController::onVideoSettingsChanged(const VideoSessionSettings& session)
{
    downscaleParams_ = session.compute.downscale;

    processingThread_.setAlgoConfig(session.compute);

    emit downscaleChanged(session.compute.downscale);

    // The layer scale depends on the downscale parameters.
    refreshLastLayers();
}

void VideoController::onVideoDisplaySettingsChanged(const DisplayConfig& display)
{
    displayConfig_ = display;

    processingThread_.setBackground(display.background);

    // Contour style or scale may have changed: refresh the displayed contour,
    // which also applies when no new frame arrives (paused or stopped stream).
    refreshLastLayers();
}

void VideoController::refreshLastLayers()
{
    if (lastDisplayFrame_.layers.isEmpty())
        return;

    lastDisplayFrame_.layers =
        contour_layers::restyle(lastDisplayFrame_.layers, displayConfig_,
                                contour_layers::scaleFor(displayConfig_, downscaleParams_));

    emit layersUpdated(lastDisplayFrame_.layers);
}

bool VideoController::isStreaming() const
{
    return state_ == StreamingState::Streaming;
}

StreamingState VideoController::streamingState() const
{
    return state_;
}

SourceInfo VideoController::activeSource() const
{
    if (state_ != StreamingState::Streaming)
        return {};

    return streamingInfo_.source;
}

VideoSource* VideoController::sourceFor(SourceType type) const
{
    for (VideoSource* source : sources_)
    {
        if (source->type() == type)
            return source;
    }

    return nullptr;
}

bool VideoController::hasActiveSource() const
{
    return std::any_of(sources_.begin(), sources_.end(),
                       [](const VideoSource* source)
                       {
                           return source->isActive();
                       });
}

void VideoController::createSources()
{
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    addSource(new CameraVideoSource(this));
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    addSource(new MediaVideoSource(this));
#endif
}

void VideoController::addSource(VideoSource* source)
{
    if (!source)
        return;

    source->setParent(this);
    sources_.append(source);

    // One sink per source. Shared, Qt detaches the capture session of the camera from
    // it when the media player takes it, and on Android the camera then stays black
    // once attached again.
    auto* sink = new QVideoSink(source);
    source->setVideoSink(sink);

    // Direct: the thread which emits a frame marks it with the number of the stream,
    // before it waits in the queue of the thread of the controller. A camera keeps its
    // sink from one stream to the next, and a frame queued before a restart would
    // otherwise be taken for a new one.
    connect(
        sink, &QVideoSink::videoFrameChanged, this,
        [this](const QVideoFrame& frame)
        {
            const uint32_t streamId = streamId_;

            // Called at once from the thread of the controller, queued from another one.
            QMetaObject::invokeMethod(this,
                                      [this, frame, streamId]
                                      {
                                          onFrameReceived(frame, streamId);
                                      });
        },
        Qt::DirectConnection);

    connect(source, &VideoSource::errorOccurred, this, &VideoController::onSourceError);

    // End of media, camera unplugged...
    connect(source, &VideoSource::ended, this, &VideoController::stop);

    // Paused or seeking media sends no frame for a while: this is not a lost stream.
    connect(source, &VideoSource::frameFlowInterrupted, this,
            [this]
            {
                // Paused or seeking before the stream was established: frames
                // did come, the source has started.
                if (state_ == StreamingState::Starting && firstFrameReceived_)
                    establishStream();

                watchdog_.reset();

                // No delay runs while no frame is expected.
                if (state_ == StreamingState::Streaming)
                    startupTimer_.stop();
            });

    // Frames expected again: the watchdog has to take over within the startup
    // timeout, or a stream which died meanwhile would freeze without a word.
    connect(source, &VideoSource::frameFlowResumed, this,
            [this]
            {
                if (state_ != StreamingState::Streaming)
                    return;

                watchdog_.reset();
                startupTimer_.start(kStartupTimeoutMs);
            });
}

void VideoController::onSourceError(const QString& errorString)
{
    const StreamingState state = state_;

    SourceErrorInfo errorInfo;
    errorInfo.errorString = errorString;
    errorInfo.sourceInfo = startupInfo_;
    errorInfo.state = state;

    emit sourceError(errorInfo);

    if (state == StreamingState::Starting)
    {
        // stop() tears the source down. Defer it to the next event loop iteration to
        // avoid doing it while the error callback of the backend is still executing.
        QTimer::singleShot(0, this, &VideoController::stop);
    }
}

} // namespace fluvel
