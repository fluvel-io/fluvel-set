// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "capture_controller.hpp"

#include "file_utils.hpp"

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
#include "video_exporter_utils.hpp"
#endif

namespace fluvel
{

CaptureController::CaptureController(QObject* parent)
    : QObject(parent)
{
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    connect(&recorder_, &VideoRecorderWorker::stateChanged, this,
            &CaptureController::onRecordingStateChanged);

    connect(&recorder_, &VideoRecorderWorker::statsChanged, this,
            &CaptureController::recordingStatsChanged);

    connect(&recorder_, &VideoRecorderWorker::warningOccurred, this,
            &CaptureController::recordingWarning);

    connect(&recorder_, &VideoRecorderWorker::errorOccurred, this,
            &CaptureController::recordingError);

    connect(&recorder_, &VideoRecorderWorker::conversionStarted, this,
            &CaptureController::recordingConversionStarted);

    connect(&recorder_, &VideoRecorderWorker::recordingFinalized, this,
            [this]()
            {
                emit recordingFinalized(recordingSettings_.outputPath);
            });

#endif

    connect(&snapshotWorker_, &SnapshotWorker::snapshotSaved, this,
            &CaptureController::snapshotSaved);

    connect(&snapshotWorker_, &SnapshotWorker::snapshotError, this,
            &CaptureController::snapshotError);
}

void CaptureController::submitFrame(const fluvel::VideoFrame& frame)
{
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    if (recorder_.isAcceptingFrames())
        recorder_.addFrame(frame);

#else
    static_cast<void>(frame);

#endif
}

void CaptureController::setStreaming(bool streaming)
{
    if (streaming_ == streaming)
        return;

    streaming_ = streaming;

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    // The stream is gone (stopped by the user or lost): finalize the output
    // file now instead of waiting for frames that may never come, or may come
    // with a different size or format.
    if (!streaming_ && recorder_.isAcceptingFrames())
        recorder_.stop();

    if (!streaming_)
        cancelAutoRecording();

#endif

    emit streamingChanged(streaming_);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    // Automatic recording: one new recording per new stream.
    if (streaming_ && autoRecordOnStream_)
        requestAutoRecording();

#endif
}

bool CaptureController::isStreaming() const noexcept
{
    return streaming_;
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void CaptureController::setVideoRecordingPreferences(const VideoRecordingPreferences& preferences)
{
    videoRecordingPreferences_ = preferences;
}

void CaptureController::setRecordingBufferSettings(const RecordingBufferSettings& settings)
{
    recordingBufferSettings_ = settings;
}

void CaptureController::startRecording()
{
    const VideoRecordingPreferences& preferences = videoRecordingPreferences_;

    VideoExportSettings settings;

    settings.profile = ExportProfile::Custom;
    settings.codec = preferences.preferredCodec;
    settings.container = exporter_utils::preferredContainer(settings.codec);

    const QString extension = preferences.recordingMode == RecordingMode::SingleFile
                                  ? exporter_utils::expectedExtension(settings.container)
                                  : QString();

    settings.outputPath = file_utils::buildOutputFileName(
        preferences.directory, preferences.baseName, extension, preferences.appendTimestamp);

    settings.recordingMode = preferences.recordingMode;
    settings.retentionTimeMinutes = preferences.retentionTimeMinutes;
    settings.segmentCount = preferences.segmentCount;
    settings.convertToStandardMp4 = preferences.convertToStandardMp4;

    settings.bufferSettings = recordingBufferSettings_;

    recordingSettings_ = exporter_utils::resolveSettings(settings);

    recorder_.start(recordingSettings_);
}

void CaptureController::stopRecording()
{
    recorder_.stop();
}

bool CaptureController::isRecording() const noexcept
{
    return recorder_.isRecording();
}

bool CaptureController::isAcceptingFrames() const noexcept
{
    return recorder_.isAcceptingFrames();
}

RecorderState CaptureController::recordingState() const noexcept
{
    return recorder_.state();
}

void CaptureController::onRecordingStateChanged(RecorderState state)
{
    emit recordingStateChanged(state);

    if (state == RecorderState::Recording)
        emit recordingStarted(recordingSettings_.outputPath);

    if (state == RecorderState::Stopped && autoStartPending_)
    {
        autoStartPending_ = false;

        if (streaming_ && autoRecord_ && !recorder_.isRecording())
            startRecording();
    }
}

void CaptureController::setAutoRecord(bool enabled)
{
    autoRecord_ = enabled;

    if (!autoRecord_)
        autoStartPending_ = false;
}

bool CaptureController::autoRecord() const noexcept
{
    return autoRecord_;
}

void CaptureController::setAutoRecordOnStream(bool enabled)
{
    autoRecordOnStream_ = enabled;
}

void CaptureController::requestAutoRecording()
{
    if (!autoRecord_)
        return;

    if (!recorder_.isRecording())
        startRecording();
    else
        autoStartPending_ = true;
}

void CaptureController::cancelAutoRecording()
{
    autoStartPending_ = false;
}

#endif

void CaptureController::requestSnapshot()
{
    emit snapshotRequested();
}

void CaptureController::setSnapshotPreferences(const SnapshotPreferences& preferences)
{
    snapshotPreferences_ = preferences;
}

bool CaptureController::saveMaskWithSnapshot() const noexcept
{
    return snapshotPreferences_.saveMask;
}

void CaptureController::saveSnapshot(const QImage& image)
{
    saveSnapshot(image, QImage());
}

void CaptureController::saveSnapshot(const QImage& image, const QImage& mask)
{
    if (image.isNull())
    {
        emit snapshotError(tr("No frame available."));
        return;
    }

    // The preferences are copied here, in the GUI thread, so that the worker
    // thread never shares them with the code that edits them.
    if (!snapshotWorker_.enqueue(image, snapshotPreferences_, mask))
    {
        emit snapshotError(tr("Snapshot queue is full."));
    }
}

} // namespace fluvel