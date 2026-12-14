// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "media_video_source.hpp"

#include <QMediaMetaData>
#include <QVideoSink>

#include <algorithm>
#include <utility>

namespace fluvel
{

MediaVideoSource::MediaVideoSource(QObject* parent)
    : VideoSource(parent)
{
    mediaPlayer_.setAudioOutput(&audioOutput_);

    connect(&audioOutput_, &QAudioOutput::volumeChanged, this, &MediaVideoSource::volumeChanged);
    connect(&audioOutput_, &QAudioOutput::mutedChanged, this, &MediaVideoSource::mutedChanged);

    resumeSaveTimer_.setInterval(kResumeSavePeriodMs);
    connect(&resumeSaveTimer_, &QTimer::timeout, this, &MediaVideoSource::saveResumePosition);

    connect(&mediaPlayer_, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error, const QString& errorString)
            {
                emit errorOccurred(errorString);
            });

    connect(&mediaPlayer_, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status)
            {
                updateMediaInfo();

                if (status == QMediaPlayer::EndOfMedia)
                    emit ended();
            });

    connect(&mediaPlayer_, &QMediaPlayer::positionChanged, this,
            &MediaVideoSource::positionChanged);

    connect(&mediaPlayer_, &QMediaPlayer::metaDataChanged, this,
            &MediaVideoSource::updateMediaInfo);

    connect(&mediaPlayer_, &QMediaPlayer::playbackStateChanged, this,
            [this](QMediaPlayer::PlaybackState state)
            {
                emit playbackStateChanged(state);
                emit pausedChanged(state == QMediaPlayer::PausedState);

                if (state == QMediaPlayer::PausedState)
                    saveResumePosition();
            });
}

MediaVideoSource::~MediaVideoSource()
{
    stop();
}

SourceType MediaVideoSource::type() const
{
    return SourceType::Media;
}

bool MediaVideoSource::start(const SourceConfig& config)
{
    if (isActive())
        return false;

    sourceInfo_ = {};
    sourceInfo_.sourceUrl = config.media.sourceUrl;

    mediaInfo_ = {};

    mediaPlayer_.setVideoSink(videoSink_);
    mediaPlayer_.setSource(config.media.sourceUrl);
    mediaPlayer_.play();

    return true;
}

void MediaVideoSource::stop()
{
    if (!isActive())
        return;

    // Before the source is torn down: its position and URL are gone afterwards.
    saveResumePosition();

    resumeSaveTimer_.stop();
    pendingResumeMs_ = -1;
    streaming_ = false;

    mediaPlayer_.stop();
    mediaPlayer_.setSource({});
    mediaPlayer_.setVideoSink(nullptr);

    sourceInfo_ = {};
    mediaInfo_ = {};
}

void MediaVideoSource::setVideoSink(QVideoSink* sink)
{
    videoSink_ = sink;
    mediaPlayer_.setVideoSink(sink);
}

SourceInfo MediaVideoSource::info() const
{
    SourceInfo info;

    if (!isActive())
        return info;

    info.type = SourceType::Media;
    info.media = sourceInfo_;

    return info;
}

MediaInfo MediaVideoSource::mediaInfo() const
{
    return mediaInfo_;
}

qint64 MediaVideoSource::positionMs() const
{
    return mediaPlayer_.position();
}

qint64 MediaVideoSource::durationMs() const
{
    return mediaPlayer_.duration();
}

void MediaVideoSource::seek(qint64 positionMs)
{
    if (!isActive())
        return;

    positionMs = std::clamp(positionMs, 0LL, durationMs());

    emit frameFlowInterrupted();

    mediaPlayer_.setPosition(positionMs);

    // Paused: the frames are expected at the next resume.
    if (!isPaused())
        emit frameFlowResumed();
}

bool MediaVideoSource::isPaused() const
{
    return mediaPlayer_.playbackState() == QMediaPlayer::PausedState;
}

void MediaVideoSource::pause()
{
    if (!isActive())
        return;

    emit frameFlowInterrupted();

    mediaPlayer_.pause();
}

void MediaVideoSource::resume()
{
    if (!isActive())
        return;

    mediaPlayer_.play();

    emit frameFlowResumed();
}

float MediaVideoSource::volume() const
{
    return audioOutput_.volume();
}

void MediaVideoSource::setVolume(float volume)
{
    volume = std::clamp(volume, 0.0f, 1.0f);

    if (qFuzzyCompare(audioOutput_.volume(), volume))
        return;

    audioOutput_.setMuted(false);
    audioOutput_.setVolume(volume);
}

bool MediaVideoSource::isMuted() const
{
    return audioOutput_.isMuted();
}

void MediaVideoSource::setMuted(bool muted)
{
    if (audioOutput_.isMuted() == muted)
        return;

    audioOutput_.setMuted(muted);
}

void MediaVideoSource::setResumeMode(MediaResumeMode mode)
{
    resumeMode_ = mode;

    if (mode == MediaResumeMode::Never)
    {
        resumeSaveTimer_.stop();
        pendingResumeMs_ = -1;
    }
    else if (streaming_ && !resumeSaveTimer_.isActive())
    {
        resumeSaveTimer_.start();
    }
}

void MediaVideoSource::acceptResume()
{
    const qint64 position = std::exchange(pendingResumeMs_, -1);

    if (position >= 0)
        seek(position);
}

void MediaVideoSource::declineResume()
{
    pendingResumeMs_ = -1;
}

void MediaVideoSource::onStreamingStarted()
{
    streaming_ = true;

    handleResume();
}

void MediaVideoSource::saveResumePosition()
{
    // While an offer waits for an answer, the position is the start of the
    // media: saving it would erase what the user may still want to resume.
    if (resumeMode_ == MediaResumeMode::Never || pendingResumeMs_ >= 0 || !streaming_)
        return;

    if (!mediaInfo_.seekable || mediaInfo_.durationMs <= 0)
        return;

    resumeStore_.save(sourceInfo_.sourceUrl, positionMs(), mediaInfo_.durationMs);
}

void MediaVideoSource::handleResume()
{
    if (resumeMode_ == MediaResumeMode::Never)
        return;

    // Live streams and non-seekable media cannot be resumed.
    if (!mediaInfo_.seekable || mediaInfo_.durationMs <= 0)
        return;

    resumeSaveTimer_.start();

    const auto position = resumeStore_.positionFor(sourceInfo_.sourceUrl, mediaInfo_.durationMs);

    if (!position)
        return;

    if (resumeMode_ == MediaResumeMode::Always)
    {
        seek(*position);
        return;
    }

    pendingResumeMs_ = *position;
    emit resumeAvailable(*position);
}

bool MediaVideoSource::isActive() const noexcept
{
    return !sourceInfo_.sourceUrl.isEmpty();
}

void MediaVideoSource::updateMediaInfo()
{
    MediaInfo info{};

    info.seekable = mediaPlayer_.isSeekable();
    info.durationMs = mediaPlayer_.duration();
    info.hasAudio = mediaPlayer_.hasAudio();

    const QString title = mediaPlayer_.metaData().stringValue(QMediaMetaData::Title);

    if (isUsefulMediaTitle(title))
        info.title = title;

    const double fps = mediaPlayer_.metaData().value(QMediaMetaData::VideoFrameRate).toDouble();

    if (fps > 0.0)
        info.frameRate = fps;

    mediaInfo_ = info;

    emit mediaInfoChanged(mediaInfo_);
}

bool MediaVideoSource::isUsefulMediaTitle(const QString& title)
{
    const QString trimmed = title.trimmed();

    if (trimmed.isEmpty())
        return false;

    static const QStringList kIgnoredTitles{"video",    "track",   "track 1",
                                            "untitled", "unknown", "media"};

    return !kIgnoredTitles.contains(trimmed.toLower());
}

} // namespace fluvel
