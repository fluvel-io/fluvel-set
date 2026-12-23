// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include "frame_pipeline.hpp"
#include "frame_stats_collector.hpp"
#include "stream_watchdog.hpp"
#include "video_processing_thread.hpp"
#include "video_source.hpp"
#include "video_types.hpp"

#include <atomic>

#include <QList>
#include <QObject>
#include <QTimer>
#include <QVideoSink>
#include <QtCore/qglobal.h>

// #define FLUVEL_SIMULATE_STARTUP_TIMEOUT
// #define FLUVEL_SIMULATE_STREAM_LOSS

namespace fluvel
{

/**
 * @brief High-level controller for video streaming and processing.
 *
 * VideoController manages the complete lifecycle of a video source,
 * from source initialization and frame reception to active contour
 * processing and UI updates.
 *
 * Supported sources include:
 * - camera devices
 * - network video streams
 * - local video files
 *
 * Responsibilities include:
 * - source initialization and startup
 * - frame reception through Qt Multimedia
 * - dispatching frames to the processing thread
 * - monitoring stream health (startup timeout, watchdog, stream loss)
 * - publishing processed frames, contours and diagnostics to the UI
 *
 * This class acts as the bridge between the Qt Multimedia subsystem
 * and the image-processing backend.
 *
 * @note This class is tied to the Qt event loop and is intended to run
 * in the main thread.
 */
class VideoController : public QObject
{
    Q_OBJECT

public:
    // --- Timing configuration ---

    /// Delay in which a stable stream must be obtained after a start, a resume or a seek.
    static constexpr int kStartupTimeoutMs{7'000};  // 7 sec
    /// Period of the check of the stream loss.
    static constexpr int kWatchdogPeriodMs{200};    // 0.2 sec
    /// Period of the update of the text statistics.
    static constexpr int kDiagnosticsPeriodMs{500}; // 0.5 sec

    /**
     * @brief Constructs a video controller with initial session settings.
     */
    explicit VideoController(const VideoSessionSettings& session, QObject* parent = nullptr);

    ~VideoController() override;

    /**
     * @brief Starts streaming from the specified source.
     */
    void start(const SourceConfig& sourceConfig);

    /**
     * @brief Stop the current stream.
     */
    void stop();

    /**
     * @brief Check whether streaming is active.
     */
    [[nodiscard]]
    bool isStreaming() const;

    /**
     * @brief Check the streaming state.
     */
    [[nodiscard]]
    StreamingState streamingState() const;

    /**
     * @brief Getter for active source info.
     */
    [[nodiscard]]
    SourceInfo activeSource() const;

    /**
     * @brief Returns the source of the given type, or nullptr if it is not built.
     *
     * The source belongs to the controller, which starts and stops it.
     */
    [[nodiscard]]
    VideoSource* sourceFor(SourceType type) const;

    /**
     * @brief Returns the source of the given class, or nullptr if it is not built.
     *
     * Gives access to what is specific to a source (camera devices, playback controls...).
     */
    template <typename T>
    [[nodiscard]]
    T* source() const
    {
        for (VideoSource* source : sources_)
        {
            if (auto* typed = qobject_cast<T*>(source))
                return typed;
        }

        return nullptr;
    }

    /**
     * @brief Adds a source and connects it to the controller.
     *
     * The controller takes the ownership of the source, gives it its video sink and reacts to its
     * signals. The sources of the build (camera, media) are added by the controller itself; this
     * is for another source, such as the one of a test.
     */
    void addSource(VideoSource* source);

    /**
     * @brief Update processing configuration for video session.
     */
    void onVideoSettingsChanged(const VideoSessionSettings& session);

    /**
     * @brief Update display configuration for video session.
     */
    void onVideoDisplaySettingsChanged(const DisplayConfig& display);

    /**
     * @brief Asks for the current segmentation.
     *
     * Asynchronous: the answer is sent by segmentationReady(). It is given
     * even when the video is paused.
     */
    void requestSegmentation();

    /**
     * @brief Notify controller that a frame has been displayed.
     *
     * Used for timing/latency measurements.
     */
    void onFrameDisplayed(const FrameTimestamps& ts);

signals:

    /**
     * @brief Emitted when source startup begins.
     *
     * The controller entered the starting phase and is waiting
     * for the first valid frame before entering streaming mode.
     */
    void streamingStarting();

    /**
     * @brief Emitted when streaming successfully starts.
     *
     * A valid frame was received and the controller entered
     * the streaming state.
     */
    void streamingStarted(const fluvel::StreamingInfo& info);

    /**
     * @brief Emitted when streaming stops.
     *
     * The controller released the active stream and entered
     * the stopped state.
     */
    void streamingStopped();

    /// Emitted when no stable stream is obtained within the startup timeout: at startup,
    /// or after a resume or a seek.
    void startupTimeout(const fluvel::SourceInfo& sourceInfo, double timeoutSec);

    /// Emitted when stream loss is detected.
    void streamingLost(const fluvel::StreamingInfo& streamingInfo, double frameAgeSec);

    /// Emitted with updated textual statistics.
    void textStatsUpdated(const QString& textStats);

    /// Emitted with processed frame and contour overlay.
    void displayFrameReady(const fluvel::DisplayFrame& frame);

    /**
     * @brief Answer to requestSegmentation().
     *
     * @param mask Segmentation mask (8-bit, 255 inside, 0 outside), at the size
     *        of the processed frame. Null if there is none.
     * @param layers Styled layers of the contours of the same state as the mask.
     */
    void segmentationReady(const QImage& mask, const QVector<fluvel::PointLayer>& layers);

    /// Emitted when the layers of the last frame are restyled (display configuration change).
    void layersUpdated(const QVector<fluvel::PointLayer>& layers);

    /// Emitted when downscale parameters change.
    void downscaleChanged(const fluvel::DownscaleParams& downscaleParams);

    /// Emitted when the active source reports an error, or cannot be started.
    void sourceError(const fluvel::SourceErrorInfo& errorInfo);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Emitted when the recorder state changes.
     *
     * @param state New recorder state.
     */
    void recordingStateChanged(fluvel::RecorderState state);

    /**
     * @brief Emitted when video recording starts.
     *
     * @param outputPath Output path of the recording.
     *
     * In single-file recording mode, this is the path of the output video file.
     * In circular recording mode, this is the recording directory (or base path)
     * containing the generated video segments.
     */
    void recordingStarted(const QString& outputPath);

    /**
     * @brief Emitted when a video recording has been successfully finalized.
     *
     * @param outputPath Output path of the recording.
     *
     * In single-file recording mode, this is the path of the output video file.
     * In circular recording mode, this is the recording directory (or base path)
     * containing the generated video segments.
     */
    void recordingFinalized(const QString& outputPath);

    /**
     * @brief Emitted when video recorder statistics are updated.
     *
     * @param stats Current video recorder statistics.
     */
    void recordingStatsChanged(const fluvel::RecorderStats& stats);

    /**
     * @brief Emitted when a non-fatal video recording warning occurs.
     *
     * @param message Warning message.
     */
    void recordingWarning(const QString& message);

    /**
     * @brief Emitted when a video recording error occurs.
     *
     * @param message Error message.
     */
    void recordingError(const QString& message);

#endif

    /**
     * @brief Emitted when a snapshot has been successfully saved.
     *
     * @param filename Path of the saved snapshot file.
     */
    void snapshotSaved(const QString& filename);

    /**
     * @brief Emitted when a snapshot cannot be saved.
     *
     * @param message Description of the snapshot error.
     */
    void snapshotError(const QString& message);

private:
    /// Creates the sources built in this configuration and connects them to the controller.
    void createSources();

    /// Reports an error of the active source, and stops it if it was still starting.
    void onSourceError(const QString& errorString);

    /// Leaves the starting state: the stream is now watched for losses.
    void establishStream();

    /// Whether a source is started.
    bool hasActiveSource() const;

    /// Sources built in this configuration (owned by the controller).
    QList<VideoSource*> sources_;

    /// Called when a new video frame is received from a source.
    void onFrameReceived(const QVideoFrame& frame, uint32_t streamId);

    /// Number of the current stream: the frames of a previous one are ignored. Atomic: read
    /// by the threads which emit the frames.
    std::atomic<uint32_t> streamId_{0};

    /// False while the queue may still hold frames of the previous stream, see start().
    bool oldFramesDelivered_{false};

    /// Called when frame processing has completed.
    void onFrameProcessed(quint64 contourSize);

    /// Called when a processed frame is available.
    void onProcessedFrameReady(const ProcessedFrame& frame);

    /// Called when the processing thread sends the segmentation.
    void onResultReady(const QImage& mask, const fluvel_ip::Contour& outerContour,
                       const fluvel_ip::Contour& innerContour);

    /// Triggered when startup timeout is reached.
    void onStartupTimeout();

    /// Periodic watchdog to detect stream loss.
    void checkWatchdog();

    /// Update internal diagnostics.
    void updateDiagnostics();

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Submits a video frame for recording.
     *
     * The frame is forwarded to the recorder only while a recording
     * session is active.
     *
     * @param frame Video frame to record.
     */
    void submitRecordingFrame(const VideoFrame& frame);

    /**
     * @brief Handles video recorder state changes.
     *
     * Propagates the recorder state and emits recording-related events
     * when appropriate.
     *
     * @param state Current video recorder state.
     */
    void onRecordingStateChanged(RecorderState state);

    /// Video export settings used for the current recording session.
    VideoExportSettings recordingSettings_{};

#endif

    /// Processing thread running active contour.
    VideoProcessingThread processingThread_;

    /// Frame statistics and diagnostics view.
    FrameStatsCollector frameStats_{};

    /// Monitors the continuity of the active video stream.
    StreamWatchdog watchdog_;

    /// True once the source being started has delivered a frame.
    bool firstFrameReceived_{false};

    /// Startup timeout: runs while a stable stream is awaited, at startup and after a
    /// resume or a seek.
    QTimer startupTimer_;

    /// Timer used for stream watchdog.
    QTimer watchdogTimer_;

    /// Timer used for periodic diagnostics updates.
    QTimer diagnosticsTimer_;

    /// Current streaming state.
    StreamingState state_{StreamingState::Stopped};

    /// Information about the source being opened or streamed.
    SourceInfo startupInfo_{};

    /// Runtime information about the active stream.
    StreamingInfo streamingInfo_{};

#ifdef FLUVEL_SIMULATE_STREAM_LOSS
    int testFrameCounter_{0};
#endif

    /// Current video display configuration.
    DisplayConfig displayConfig_{};

    /// Current image downscaling parameters used by the processing pipeline.
    DownscaleParams downscaleParams_{};

    /// Last processed frame available for snapshot capture.
    DisplayFrame lastDisplayFrame_{};

    /// Restyles and rescales the layers of the last frame, then emits them.
    void refreshLastLayers();
};

/**
 * @section error_handling Video error handling policy
 *
 * Error handling is split between VideoController and VideoWindow.
 *
 * VideoController is responsible for:
 * - detecting backend errors;
 * - deciding whether the source must be stopped;
 * - collecting error information;
 * - emitting sourceError().
 *
 * VideoWindow is responsible for:
 * - displaying error messages to the user.
 * - updating the UI state;
 *
 * Startup errors are considered fatal and automatically stop the source.
 *
 * Runtime backend errors are reported but do not automatically stop the
 * source. Stream loss detection is handled separately by the watchdog and is
 * considered the authoritative runtime failure mechanism.
 *
 *
 *
 * Streaming lifecycle:
 *
 *     Stopped
 *         |
 *         v
 *      Starting
 *         |
 *         +---- startup error ------> Stopped
 *         |
 *         +---- startup timeout ----> Stopped
 *         |
 *         v
 *      Streaming
 *         |
 *         +---- no stable stream after a resume or a seek ----> Stopped
 *         |
 *         +---- backend error ------> Streaming
 *         |
 *         +---- stream loss --------> Stopped
 */

} // namespace fluvel
