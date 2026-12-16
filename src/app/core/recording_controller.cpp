// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "recording_controller.hpp"

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

#include "file_utils.hpp"
#include "video_exporter_utils.hpp"

namespace fluvel
{

RecordingController::RecordingController(QObject* parent)
    : QObject(parent)
{
    connect(&recorder_, &VideoRecorderWorker::stateChanged, this,
            &RecordingController::onRecordingStateChanged);

    connect(&recorder_, &VideoRecorderWorker::statsChanged, this,
            &RecordingController::recordingStatsChanged);

    connect(&recorder_, &VideoRecorderWorker::warningOccurred, this,
            &RecordingController::recordingWarning);

    connect(&recorder_, &VideoRecorderWorker::errorOccurred, this,
            &RecordingController::recordingError);

    connect(&recorder_, &VideoRecorderWorker::conversionStarted, this,
            &RecordingController::recordingConversionStarted);

    connect(&recorder_, &VideoRecorderWorker::recordingFinalized, this,
            [this]()
            {
                emit recordingFinalized(recordingSettings_.outputPath);
            });
}

void RecordingController::submitFrame(const fluvel::VideoFrame& frame)
{
    if (recorder_.isAcceptingFrames())
        recorder_.addFrame(frame);
}

void RecordingController::setStreaming(bool streaming)
{
    if (streaming_ == streaming)
        return;

    streaming_ = streaming;

    // The stream is gone (stopped by the user or lost): finalize the output
    // file now instead of waiting for frames that may never come, or may come
    // with a different size or format.
    if (!streaming_ && recorder_.isAcceptingFrames())
        recorder_.stop();

    if (!streaming_)
        cancelAutoRecording();

    emit streamingChanged(streaming_);

    // Automatic recording: one new recording per new stream.
    if (streaming_ && autoRecordOnStream_)
        requestAutoRecording();
}

bool RecordingController::isStreaming() const noexcept
{
    return streaming_;
}

void RecordingController::setVideoRecordingPreferences(const VideoRecordingPreferences& preferences)
{
    videoRecordingPreferences_ = preferences;
}

void RecordingController::setRecordingBufferSettings(const RecordingBufferSettings& settings)
{
    recordingBufferSettings_ = settings;
}

void RecordingController::startRecording()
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

void RecordingController::stopRecording()
{
    recorder_.stop();
}

bool RecordingController::isRecording() const noexcept
{
    return recorder_.isRecording();
}

bool RecordingController::isAcceptingFrames() const noexcept
{
    return recorder_.isAcceptingFrames();
}

RecorderState RecordingController::recordingState() const noexcept
{
    return recorder_.state();
}

void RecordingController::onRecordingStateChanged(RecorderState state)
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

void RecordingController::setAutoRecord(bool enabled)
{
    autoRecord_ = enabled;

    if (!autoRecord_)
        autoStartPending_ = false;
}

bool RecordingController::autoRecord() const noexcept
{
    return autoRecord_;
}

void RecordingController::setAutoRecordOnStream(bool enabled)
{
    autoRecordOnStream_ = enabled;
}

void RecordingController::requestAutoRecording()
{
    if (!autoRecord_)
        return;

    if (!recorder_.isRecording())
        startRecording();
    else
        autoStartPending_ = true;
}

void RecordingController::cancelAutoRecording()
{
    autoStartPending_ = false;
}

} // namespace fluvel

#endif // FLUVEL_ENABLE_VIDEO_EXPORT
