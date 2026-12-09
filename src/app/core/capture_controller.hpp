// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "application_settings_types.hpp"
#include "frame_pipeline.hpp"
#include "snapshot_worker.hpp"

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
#include "video_export_settings.hpp"
#include "video_recorder_worker.hpp"
#endif

#include <QObject>

namespace fluvel
{

/**
 * @brief Handles image capture and video recording.
 *
 * The controller owns the recording worker and provides the API for
 * snapshot and recording operations.
 *
 * Its responsibilities include:
 * - storing the latest frame for snapshot capture,
 * - recording videos,
 * - forwarding video frames to the recorder,
 * - exposing recording state and statistics.
 *
 * It is intentionally independent from VideoController so that it can be
 * reused by different video sources (camera, media player, RTSP, etc.).
 */
class CaptureController : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a capture controller.
     *
     * @param parent Parent QObject.
     */
    explicit CaptureController(QObject* parent = nullptr);

    ~CaptureController() override = default;

    /**
     * @brief Submits a new video frame.
     *
     * The frame is stored for snapshot capture and forwarded to the recorder
     * when recording is active.
     *
     * @param frame Video frame.
     */
    void submitFrame(const fluvel::VideoFrame& frame);

    /**
     * @brief Sets the streaming state.
     *
     * @param streaming True if a stream is currently active.
     */
    void setStreaming(bool streaming);

    /**
     * @brief Returns whether a stream is active.
     */
    [[nodiscard]]
    bool isStreaming() const noexcept;

    /**
     * @brief Requests a snapshot of the current displayed frame.
     *
     * Emits snapshotRequested(). The associated window is responsible for
     * providing the current display frame to the controller.
     */
    void requestSnapshot();

    /**
     * @brief Saves a snapshot image.
     *
     * The image is saved according to the snapshot preferences given to
     * setSnapshotPreferences(). A copy of these preferences is taken when the
     * snapshot is queued.
     *
     * @param image Image to save.
     */
    void saveSnapshot(const QImage& image);

    /**
     * @brief Saves a snapshot image together with its segmentation mask.
     *
     * The mask is saved next to the image as a lossless 8-bit PNG named after
     * it, with a "_mask" suffix. A null mask is ignored.
     *
     * @param image Image to save.
     * @param mask Segmentation mask (8-bit grayscale, 255 inside, 0 outside).
     */
    void saveSnapshot(const QImage& image, const QImage& mask);

    /**
     * @brief Returns whether the snapshot preferences ask for the mask to be saved too.
     */
    [[nodiscard]]
    bool saveMaskWithSnapshot() const noexcept;

    /**
     * @brief Sets the preferences used for the next snapshots.
     *
     * The controller does not read the application settings itself: the owner
     * gives the preferences once at start-up and again whenever they change.
     *
     * @param preferences Snapshot preferences.
     */
    void setSnapshotPreferences(const SnapshotPreferences& preferences);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Sets the preferences used for the next recordings.
     *
     * A recording already in progress keeps the preferences it started with.
     *
     * @param preferences Video recording preferences.
     */
    void setVideoRecordingPreferences(const VideoRecordingPreferences& preferences);

    /**
     * @brief Sets the buffer settings used for the next recordings.
     *
     * @param settings Recording buffer settings.
     */
    void setRecordingBufferSettings(const RecordingBufferSettings& settings);

    /**
     * @brief Starts video recording.
     *
     * Uses the preferences given to setVideoRecordingPreferences() and
     * setRecordingBufferSettings().
     */
    void startRecording();

    /**
     * @brief Stops video recording.
     */
    void stopRecording();

    /**
     * @brief Returns whether a recording is active or being finalized.
     */
    [[nodiscard]]
    bool isRecording() const noexcept;

    /**
     * @brief Returns whether the recorder is currently accepting video frames.
     *
     * This returns @c true only while recording is active and new frames can
     * be submitted to the recorder. It returns @c false while the recorder is
     * stopped or finalizing the recording.
     */
    [[nodiscard]]
    bool isAcceptingFrames() const noexcept;

    /**
     * @brief Returns the recorder state.
     */
    [[nodiscard]]
    RecorderState recordingState() const noexcept;

    /**
     * @brief Enables or disables automatic recording.
     *
     * When enabled, a recording is started each time a new stream starts.
     * Stopping a recording manually does not restart it: the next recording
     * starts with the next stream.
     *
     * @param enabled True to enable automatic recording.
     */
    void setAutoRecord(bool enabled);

    /**
     * @brief Returns whether automatic recording is enabled.
     */
    [[nodiscard]]
    bool autoRecord() const noexcept;

    /**
     * @brief Chooses whether a new stream triggers the automatic recording.
     *
     * Enabled by default. A window whose recording is tied to another event
     * (for example the start of an image processing run) disables it and
     * calls requestAutoRecording() itself.
     *
     * @param enabled True to start the automatic recording with each stream.
     */
    void setAutoRecordOnStream(bool enabled);

    /**
     * @brief Starts a recording if automatic recording is enabled.
     *
     * If the previous recording is still being finalized, the new one starts
     * as soon as the recorder is stopped, unless cancelAutoRecording() is
     * called before.
     */
    void requestAutoRecording();

    /**
     * @brief Cancels an automatic recording waiting for the recorder.
     */
    void cancelAutoRecording();

#endif

signals:

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Emitted whenever the recorder state changes.
     */
    void recordingStateChanged(fluvel::RecorderState state);

    /**
     * @brief Emitted periodically with recorder statistics.
     */
    void recordingStatsChanged(const fluvel::RecorderStats& stats);

    /**
     * @brief Emitted when recording starts.
     */
    void recordingStarted(const QString& filename);

    /**
     * @brief Emitted when the recorded files start being converted to
     *        standard MP4.
     */
    void recordingConversionStarted();

    /**
     * @brief Emitted when recording has been finalized.
     */
    void recordingFinalized(const QString& filename);

    /**
     * @brief Emitted when a non-fatal recording warning occurs.
     */
    void recordingWarning(const QString& message);

    /**
     * @brief Emitted when recording fails.
     */
    void recordingError(const QString& message);

#endif

    /**
     * @brief Emitted when a snapshot is requested.
     *
     * The window displaying the current frame should respond by providing
     * the image to save through saveSnapshot().
     */
    void snapshotRequested();

    /**
     * @brief Emitted after a snapshot has been saved.
     */
    void snapshotSaved(const QString& filename);

    /**
     * @brief Emitted when snapshot creation fails.
     */
    void snapshotError(const QString& message);

    /**
     * @brief Emitted when the streaming state changes.
     */
    void streamingChanged(bool streaming);

private:
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    /**
     * @brief Forwards recorder state changes.
     *
     * @param state Current recorder state.
     */
    void onRecordingStateChanged(RecorderState state);

    VideoRecordingPreferences videoRecordingPreferences_{};
    RecordingBufferSettings recordingBufferSettings_{};

    VideoExportSettings recordingSettings_{};
    VideoRecorderWorker recorder_;

    bool autoRecord_{false};
    bool autoRecordOnStream_{true};

    // A new stream started while the previous recording was still being
    // finalized: the automatic recording starts once the recorder is stopped.
    bool autoStartPending_{false};

#endif

    bool streaming_{false};

    SnapshotPreferences snapshotPreferences_{};
    SnapshotWorker snapshotWorker_;
};

} // namespace fluvel