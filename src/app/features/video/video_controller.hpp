// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include "camera_video_source.hpp"
#include "frame_pipeline.hpp"
#include "frame_stats_collector.hpp"
#include "media_video_source.hpp"
#include "stream_watchdog.hpp"
#include "video_processing_thread.hpp"
#include "video_types.hpp"

#include <QByteArray>
#include <QCamera>
#include <QCameraFormat>
#include <QMediaPlayer>
#include <QObject>
#include <QTimer>
#include <QUrl>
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
     * @brief List available video input devices.
     */
    [[nodiscard]]
    QList<QCameraDevice> videoInputs() const;

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE

    /**
     * @brief Returns the media source: playback, audio and resume controls.
     *
     * The source belongs to the controller, which starts and stops it.
     */
    [[nodiscard]]
    MediaVideoSource* mediaSource();

#endif

    /**
     * @brief Update processing configuration for video session.
     */
    void onVideoSettingsChanged(const VideoSessionSettings& session);

    /**
     * @brief Update display configuration for video session.
     */
    void onVideoDisplaySettingsChanged(const DisplayConfig& display);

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

    /// Emitted when startup timeout is reached.
    void startupTimeout(const fluvel::SourceInfo& sourceInfo, double timeoutSec);

    /// Emitted when stream loss is detected.
    void streamingLost(const fluvel::StreamingInfo& streamingInfo, double frameAgeSec);

    /// Emitted with updated textual statistics.
    void textStatsUpdated(const QString& textStats);

    /// Emitted with processed frame and contour overlay.
    void displayFrameReady(const fluvel::DisplayFrame& frame);

    /// Emitted when the layers of the last frame are restyled (display configuration change).
    void layersUpdated(const QVector<fluvel::PointLayer>& layers);

    /// Emitted when downscale parameters change.
    void downscaleChanged(const fluvel::DownscaleParams& downscaleParams);

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE

    /// Emitted when available video inputs change.
    void videoInputsChanged(const QList<QCameraDevice>& devices);

    /// Emitted on camera error.
    void cameraError(const fluvel::CameraErrorInfo& errorInfo);

#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE

    /// Emitted on media player error.
    void mediaPlayerError(const fluvel::MediaPlayerErrorInfo& errorInfo);

#endif

#ifdef FLUVEL_USE_FFMPEG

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
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE

    /**
     * @brief Starts the requested camera.
     *
     * @param config Camera source configuration.
     */
    void start(const CameraConfig& config);

    /// Handle updates in available video inputs.
    void onVideoInputsChanged();

    /// Handle unplug of the currently active device.
    void handleActiveDeviceUnplug(const QList<QCameraDevice>& devices);

    /// Handle camera error callback.
    void onCameraError(QCamera::Error error, const QString& errorString);

    /// Camera video source.
    CameraVideoSource cameraSource_;

#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    /**
     * @brief Starts the requested media source.
     *
     * @param config Media source configuration.
     */
    void start(const MediaSourceConfig& config);

    /**
     * @brief Handles media source status changes.
     *
     * @param status New media status.
     */
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);

    /// Handles media source errors.
    void onMediaPlayerError(QMediaPlayer::Error error, const QString& errorString);

    /// Media video source.
    MediaVideoSource mediaSource_;

#endif

    /// Called when a new video frame is received from the active source.
    void onFrameReceived(const QVideoFrame& frame);

    /// Called when frame processing has completed.
    void onFrameProcessed(quint64 contourSize);

    /// Called when a processed frame is available.
    void onProcessedFrameReady(const ProcessedFrame& frame);

    /// Triggered when startup timeout is reached.
    void onStartupTimeout();

    /// Periodic watchdog to detect stream loss.
    void checkWatchdog();

    /// Update internal diagnostics.
    void updateDiagnostics();

#ifdef FLUVEL_USE_FFMPEG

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

    /// Whether to use an optimized camera format when available.
    bool useOptimizedFormat_{true};

    /// Video sink receiving frames.
    QVideoSink videoSink_;

    /// Processing thread running active contour.
    VideoProcessingThread processingThread_;

    /// Frame statistics and diagnostics view.
    FrameStatsCollector frameStats_{};

    /// Monitors the continuity of the active video stream.
    StreamWatchdog watchdog_;

    // --- Timing configuration ---

    static constexpr int kStartupTimeoutMs{7'000};                // 7 sec
    static constexpr int kWatchdogPeriodMs{200};                  // 0.2 sec
    static constexpr int kDiagnosticsPeriodMs{500};               // 0.5 sec

    /// Timer used to detect startup timeout.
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
 * - emitting cameraError() and mediaPlayerError().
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
 *         +---- backend error ------> Streaming
 *         |
 *         +---- stream loss --------> Stopped
 */

} // namespace fluvel
