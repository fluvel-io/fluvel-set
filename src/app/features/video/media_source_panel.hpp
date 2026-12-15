// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "video_source_panel.hpp"

#include <QElapsedTimer>
#include <QIcon>
#include <QMediaPlayer>
#include <QString>
#include <QTimer>

#include <optional>

class QComboBox;
class QCompleter;
class QLabel;
class QMenu;
class QPoint;
class QUrl;
class QPushButton;
class QStringListModel;
class QWidget;

namespace fluvel
{

class AnimatedPushButton;
class AudioVolumeSlider;
class ClickableLabel;
class StyledToolButton;
class AudioVolumeController;
class TimelineSlider;
class MediaVideoSource;
class ResumePromptWidget;
class VideoController;

/**
 * @brief Media source of the video window: file or URL, playback and audio.
 *
 * Owns the file/URL selection with its history, the playback controls shown under the viewer
 * (play/pause, timeline, volume), and drives the matching controls of the fullscreen bar.
 */
class MediaSourcePanel : public VideoSourcePanel
{
    Q_OBJECT

public:
    explicit MediaSourcePanel(QObject* parent = nullptr);

    /**
     * @brief Connects the panel to the controller.
     *
     * Must be called once, before applyInitialAudioSettings() and connectController().
     *
     * @param dialogParent Parent of the dialogs opened by the panel.
     * @param controller Controller of the video session.
     */
    void bind(VideoController* controller, QWidget* dialogParent);

    /**
     * @brief Sets the panel that asks to resume a video in full screen.
     *
     * In a window, the question is a dialog; in full screen, it is this panel, shown over the
     * video, which fits with the rest of the player. It is not owned.
     */
    void setFullscreenResumePrompt(ResumePromptWidget* prompt);

    /// Tells the panel that the window enters or leaves the full screen.
    void setFullscreen(bool fullscreen);

    /// Applies the saved volume and mute state to the widgets and to the controller.
    void applyInitialAudioSettings();

    /// Connects the signals of the controller (playback, audio, media information).
    void connectController();

    [[nodiscard]] SourceType type() const override;
    [[nodiscard]] QString label() const override;
    [[nodiscard]] QIcon icon() const override;
    [[nodiscard]] QWidget* configWidget() override;
    [[nodiscard]] QWidget* controlsWidget() override;
    [[nodiscard]] FullscreenControls fullscreenControls() override;
    [[nodiscard]] bool canStart() const override;
    [[nodiscard]] SourceConfig config() const override;
    [[nodiscard]] QString title(const StreamingInfo& info) const override;
    [[nodiscard]] QString startedMessage(const StreamingInfo& info) const override;
    [[nodiscard]] double frameRateHint() const override;

    void onSourceStarting() override;
    void onStreamingStarted(const StreamingInfo& info) override;
    void onStreamingStopped() override;
    void onSourceFailed(const SourceInfo& info) override;
    void save() override;

    /// Opens a video file: checks it, puts it in the selector and asks to start it.
    void openMediaFile(const QString& filename);

    /// Shows, hides and enables the playback controls (under the viewer and in the fullscreen bar).
    void updateControls(bool mediaMode) override;

    /// False when the same media error was just reported (the backend repeats some of them).
    bool shouldReportError(const SourceErrorInfo& errorInfo) override;

    [[nodiscard]] QString errorTitle() const override;

    // Actions of the shortcuts.
    void togglePause();
    void toggleMute();
    void stepPlayback(qint64 deltaMs);
    void stepVolume(int deltaPercent);

private:
    /// Defines how the media duration label is displayed.
    enum class TimeDisplayMode
    {
        TotalDuration, ///< Show the total media duration.
        RemainingTime  ///< Show the remaining playback time.
    };

    /// Last media error shown, to avoid repeating it.
    struct LastReportedError
    {
        QString source;
        QString message;
        QElapsedTimer timer;
    };

    void createFullscreenControls();

    /// True while the media is streaming (not only while it loads).
    bool isMediaActive() const;

    void openFile();

    void updateSourceCompleter();
    void onSourceContextMenuRequested(const QPoint& pos);
    void addSourceToHistory(const QUrl& url);
    void loadSourceHistory();
    void saveSourceHistory();

    QString lastVideoDirectory() const;
    void saveLastVideoDirectory(const QString& directory);

    void onMediaInfoChanged(const MediaInfo& info);
    void onPlaybackStateChanged(QMediaPlayer::PlaybackState state);
    void onResumeAvailable(qint64 positionMs);
    void showResumeMessageBox(qint64 positionMs);
    void dismissResumePrompt();
    void onPlaybackPositionChanged(qint64 pos);
    void updatePlayPauseButton(bool paused);
    void toggleTimeDisplayMode();
    void updateDurationLabel();

    void volumeRequested(int value);
    void onVolumeChanged(float volume);
    void onMutedChanged(bool muted);
    void updateVolumeIcon(int volume, bool muted);
    void saveAudioSettings();

    VideoController* controller_{nullptr};
    MediaVideoSource* media_{nullptr};
    QWidget* dialogParent_{nullptr};

    // The question to resume a video: a dialog in a window, a panel over the video in full screen.
    ResumePromptWidget* resumePrompt_{nullptr};
    bool fullscreen_{false};
    std::optional<qint64> pendingResume_; ///< Offer shown by the panel, not answered yet.

    // Configuration widget: file and URL.
    QWidget* configWidget_{nullptr};
    AnimatedPushButton* openFileButton_{nullptr};
    QComboBox* urlCombo_{nullptr};
    QIcon clearHistoryIcon_;
    QStringListModel* sourceCompleterModel_{nullptr};
    QCompleter* sourceCompleter_{nullptr};

    // Controls under the viewer.
    QWidget* controlsWidget_{nullptr};

    AnimatedPushButton* playPauseButton_{nullptr};
    QIcon resumeIcon_;
    QIcon pauseIcon_;
    QIcon resumeIconLight_;
    QIcon pauseIconLight_;

    TimelineSlider* playbackSlider_{nullptr};
    QLabel* playbackPositionLabel_{nullptr};
    QLabel* playbackSeparatorLabel_{nullptr};
    ClickableLabel* playbackDurationLabel_{nullptr};

    QPushButton* volumeButton_{nullptr};
    AudioVolumeSlider* volumeSlider_{nullptr};
    QLabel* volumeLabel_{nullptr};
    QMenu* volumeMenu_{nullptr};

    QIcon volumeMuteIcon_;
    QIcon volumeLowIcon_;
    QIcon volumeMediumIcon_;
    QIcon volumeHighIcon_;

    // Same controls in the fullscreen bar.
    QWidget* fullscreenAfterStart_{nullptr};
    QWidget* fullscreenBottom_{nullptr};
    StyledToolButton* fullscreenPlayPause_{nullptr};
    AudioVolumeController* fullscreenVolume_{nullptr};
    TimelineSlider* fullscreenSlider_{nullptr};
    QLabel* fullscreenPosition_{nullptr};
    ClickableLabel* fullscreenDuration_{nullptr};

    QTimer saveAudioSettingsTimer_;

    MediaInfo mediaInfo_{};
    TimeDisplayMode timeDisplayMode_{TimeDisplayMode::TotalDuration};
    LastReportedError lastReportedError_{};

    /// The source failed since it was started: its audio controls stay disabled.
    bool sourceFailed_{false};
};

} // namespace fluvel
