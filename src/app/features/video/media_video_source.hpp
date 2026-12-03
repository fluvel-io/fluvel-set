// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include "media_resume_store.hpp"
#include "video_types.hpp"

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QObject>
#include <QTimer>

class QVideoSink;

namespace fluvel
{

/**
 * @brief Manages a media video source.
 *
 * MediaVideoSource encapsulates the Qt Multimedia media player used to
 * open and play a media source.
 *
 * The class owns the media player, the audio output and the remembered
 * playback positions: it offers the playback controls (pause, seek, volume)
 * and the resume of an unfinished media. The video sink is supplied by the
 * caller and is not owned by this class.
 *
 * Media-specific errors and media status changes are reported through
 * signals. The caller remains responsible for deciding how these events
 * affect the application streaming state.
 *
 * Starting is asynchronous; playback and backend errors are reported
 * through the corresponding signals.
 */
class MediaVideoSource : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a media video source.
     *
     * @param parent Optional QObject parent.
     */
    explicit MediaVideoSource(QObject* parent = nullptr);

    /**
     * @brief Destroys the media video source.
     */
    ~MediaVideoSource() override;

    /**
     * @brief Starts the requested media source.
     *
     * Opens the specified source and starts playback.
     *
     * @param config Media source configuration.
     *
     * @return true if the source was accepted for playback.
     */
    bool start(const MediaSourceConfig& config);

    /**
     * @brief Stops the active media source.
     *
     * Remembers the playback position when it is worth it, then stops playback,
     * detaches the video sink and clears the current source.
     */
    void stop();

    /**
     * @brief Sets the video sink receiving frames from the media player.
     *
     * The sink is not owned by MediaVideoSource.
     *
     * @param sink Video sink to receive media frames, or nullptr to detach it.
     */
    void setVideoSink(QVideoSink* sink);

    /**
     * @brief Returns information about the active media source.
     */
    [[nodiscard]] MediaSourceInfo sourceInfo() const;

    /**
     * @brief Returns metadata about the current media.
     */
    [[nodiscard]] MediaInfo mediaInfo() const;

    /**
     * @brief Returns the current playback position.
     */
    [[nodiscard]] qint64 positionMs() const;

    /**
     * @brief Returns the current media duration.
     */
    [[nodiscard]] qint64 durationMs() const;

    /**
     * @brief Changes the playback position.
     *
     * The position is clamped to the media duration. Does nothing when no media is active.
     *
     * @param positionMs Requested position in milliseconds.
     */
    void seek(qint64 positionMs);

    /**
     * @brief Returns whether the media is currently paused.
     */
    [[nodiscard]] bool isPaused() const;

    /**
     * @brief Pauses playback.
     */
    void pause();

    /**
     * @brief Resumes playback.
     */
    void resume();

    /// Returns the playback volume, in the range [0.0, 1.0].
    [[nodiscard]] float volume() const;

    /// Sets the playback volume, in the range [0.0, 1.0]; unmutes the audio.
    void setVolume(float volume);

    /// Returns whether the audio is muted.
    [[nodiscard]] bool isMuted() const;

    /// Mutes or unmutes the audio.
    void setMuted(bool muted);

    /// Sets what to do when an unfinished media is opened again.
    void setResumeMode(MediaResumeMode mode);

    /// Accepts the resume offered by resumeAvailable(): seeks to the offered position.
    void acceptResume();

    /// Declines the resume offered by resumeAvailable().
    void declineResume();

    /**
     * @brief Tells the source that its first frame has arrived.
     *
     * Playback positions are only remembered from this moment, and a resume may be offered.
     */
    void onStreamingStarted();

    /**
     * @brief Returns whether a media source is currently active.
     */
    [[nodiscard]] bool isActive() const noexcept;

signals:
    /**
     * @brief Reports a playback position change.
     *
     * @param position Position in milliseconds.
     */
    void positionChanged(qint64 position);

    /**
     * @brief Reports a playback state change.
     *
     * @param state Current playback state.
     */
    void playbackStateChanged(QMediaPlayer::PlaybackState state);

    /// Reports that the media was paused or resumed.
    void pausedChanged(bool paused);

    /// Reports a volume change, whatever its origin (range [0.0, 1.0]).
    void volumeChanged(float volume);

    /// Reports that the audio was muted or unmuted.
    void mutedChanged(bool muted);

    /**
     * @brief Reports that an unfinished media was opened and a resume is offered.
     *
     * The caller answers with acceptResume() or declineResume(). No position is saved until it
     * does, so the offer is not overwritten.
     *
     * @param positionMs Position at which playback can resume.
     */
    void resumeAvailable(qint64 positionMs);

    /**
     * @brief Reports that frames will stop for a while (pause, seek).
     *
     * The stream must not be considered lost during this interruption.
     */
    void frameFlowInterrupted();

    /**
     * @brief Reports an error from the media player backend.
     */
    void error(QMediaPlayer::Error error, const QString& errorString);

    /**
     * @brief Reports a media status change.
     */
    void mediaStatusChanged(QMediaPlayer::MediaStatus status);

    /**
     * @brief Reports updated media metadata.
     */
    void mediaInfoChanged(const fluvel::MediaInfo& info);

private:
    void updateMediaInfo();

    /// Saves the playback position of the active media, if it is worth remembering.
    void saveResumePosition();

    /// Resumes or offers to resume the media that has just started streaming.
    void handleResume();

    static bool isUsefulMediaTitle(const QString& title);

    QAudioOutput audioOutput_;
    QMediaPlayer mediaPlayer_;
    QVideoSink* videoSink_{nullptr};

    MediaSourceInfo sourceInfo_{};
    MediaInfo mediaInfo_{};

    /// True from the first frame to the stop: only then are positions remembered.
    bool streaming_{false};

    /// Playback positions remembered between two sessions.
    MediaResumeStore resumeStore_;

    /// Saves the playback position periodically while a media plays.
    QTimer resumeSaveTimer_;

    /// What to do when an unfinished media is opened again.
    MediaResumeMode resumeMode_{MediaResumeMode::Ask};

    /// Position offered to the user, or -1 when no offer is waiting for an answer.
    qint64 pendingResumeMs_{-1};

    static constexpr int kResumeSavePeriodMs{15'000}; // 15 sec
};

} // namespace fluvel
