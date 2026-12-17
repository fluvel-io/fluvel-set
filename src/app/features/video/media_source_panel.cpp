// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "media_source_panel.hpp"
#include "animated_push_button.hpp"
#include "application_settings.hpp"
#include "audio_volume_controller.hpp"
#include "audio_volume_slider.hpp"
#include "clickable_label.hpp"
#include "file_utils.hpp"
#include "media_format_utils.hpp"
#include "font_scale.hpp"
#include "icon_loader.hpp"
#include "media_video_source.hpp"
#include "resume_prompt_widget.hpp"
#include "styled_tool_button.hpp"
#include "time_utils.hpp"
#include "timeline_slider.hpp"
#include "ui_theme.hpp"
#include "video_controller.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QCompleter>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QStringListModel>
#include <QUrl>
#include <QWidgetAction>

#include <algorithm>
#include <cassert>

namespace
{
constexpr auto kSourceHistoryKey = "sources/history";
constexpr auto kLastVideoDirectory = "video/last_directory";

constexpr auto kVolumeKey = "media/volume";
constexpr auto kMutedKey = "media/muted";

constexpr int kDefaultVolume{50};
constexpr bool kDefaultMuted{false};
constexpr int kSaveAudioSettingsDelayMs{3000};

constexpr int kControlSpacing{6};
constexpr int kSectionSpacing{12};
} // namespace

namespace fluvel
{

MediaSourcePanel::MediaSourcePanel(QObject* parent)
    : VideoSourcePanel(parent)
{
    saveAudioSettingsTimer_.setSingleShot(true);

    // --- File and URL ---
    openFileButton_ = new AnimatedPushButton(tr("Open..."));
    openFileButton_->setClickAnimation(ClickAnimation::None);
    openFileButton_->setIcon(
        il::loadIcon(QIcon::ThemeIcon::DocumentOpen, ":/icons/file/document-open-symbolic.svg"));
    openFileButton_->setToolTip(tr("Select a local video file."));

    QIcon networkIcon = il::loadIcon(":/icons/actions/globe-symbolic.svg");

    urlCombo_ = new QComboBox;

    urlCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    urlCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    urlCombo_->setMinimumContentsLength(30);

    urlCombo_->setEditable(true);
    // Return must not keep what is typed: an address enters the history once it plays.
    urlCombo_->setInsertPolicy(QComboBox::NoInsert);

    urlCombo_->lineEdit()->addAction(networkIcon, QLineEdit::LeadingPosition);

    urlCombo_->lineEdit()->setPlaceholderText(
        "https://video.mp4  https://stream.m3u8  rtsp://camera/live");

    urlCombo_->setToolTip(tr("Media URL examples:\n\n"
                             "HTTP video:\n"
                             "https://host/video.mp4\n\n"
                             "HLS stream:\n"
                             "https://host/stream.m3u8\n\n"
                             "RTSP stream:\n"
                             "rtsp://host/camera/live\n\n"
                             "Local network camera:\n"
                             "https://192.168.1.110:8080/video\n"
                             "rtsp://192.168.1.110:1935/live"));

    urlCombo_->lineEdit()->setClearButtonEnabled(true);

    urlCombo_->lineEdit()->setContextMenuPolicy(Qt::CustomContextMenu);

    clearHistoryIcon_ = il::loadIcon(QIcon::ThemeIcon::EditClear,
                                     ":/icons/actions/edit-clear-history-symbolic.svg");

    connect(urlCombo_->lineEdit(), &QWidget::customContextMenuRequested, this,
            &MediaSourcePanel::onSourceContextMenuRequested);

    sourceCompleterModel_ = new QStringListModel(this);

    sourceCompleter_ = new QCompleter(sourceCompleterModel_, urlCombo_);
    sourceCompleter_->setCaseSensitivity(Qt::CaseInsensitive);
    sourceCompleter_->setCompletionMode(QCompleter::PopupCompletion);

    urlCombo_->setCompleter(sourceCompleter_);

    auto* configLayout = new QHBoxLayout;
    configLayout->setContentsMargins(0, 0, 0, 0);
    configLayout->setSpacing(kSectionSpacing);

    configLayout->addWidget(openFileButton_);
    configLayout->addWidget(urlCombo_, 1);
    configWidget_ = new QWidget;
    configWidget_->setLayout(configLayout);

    // --- Play/Pause button ---
    resumeIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackStart,
                               ":/icons/media/media-playback-start-symbolic.svg");

    pauseIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackPause,
                              ":/icons/media/media-playback-pause-symbolic.svg");

    resumeIconLight_ =
        il::loadIcon(":/icons/media/media-playback-start-symbolic.svg", il::IconMode::Light);

    pauseIconLight_ =
        il::loadIcon(":/icons/media/media-playback-pause-symbolic.svg", il::IconMode::Light);

    controlsWidget_ = new QWidget;

    playPauseButton_ = new AnimatedPushButton;
    playPauseButton_->setTransitionEffect(TransitionEffect::Flip);
    playPauseButton_->setClickAnimation(ClickAnimation::None);
    playPauseButton_->setIcon(resumeIcon_);

    // --- Playback widgets ---
    playbackSlider_ = new TimelineSlider(controlsWidget_, ui::Appearance::Native);
    playbackSlider_->setMinimumWidth(250);

    const QString positionPlaceholder("0:00:00");
    const QString durationPlaceholder("-0:00:00");

    playbackPositionLabel_ = new QLabel(positionPlaceholder);
    playbackDurationLabel_ = new ClickableLabel(durationPlaceholder);

    QFontMetrics fm(controlsWidget_->font());

    // Reserve enough space to avoid layout shifts when the
    // displayed time format changes (e.g. when crossing one hour).
    const int positionTextWidth = fm.horizontalAdvance(positionPlaceholder);
    playbackPositionLabel_->setMinimumWidth(positionTextWidth);

    const int durationTextWidth = fm.horizontalAdvance(durationPlaceholder);
    playbackDurationLabel_->setMinimumWidth(durationTextWidth);

    playbackPositionLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    playbackDurationLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    playbackSeparatorLabel_ = new QLabel("/");

    // --- Volume widgets ---
    volumeMuteIcon_ =
        il::loadIcon(QIcon::ThemeIcon::AudioVolumeMuted, ":/icons/status/audio-volume-muted.svg");

    volumeLowIcon_ =
        il::loadIcon(QIcon::ThemeIcon::AudioVolumeLow, ":/icons/status/audio-volume-low.svg");

    volumeMediumIcon_ =
        il::loadIcon(QIcon::ThemeIcon::AudioVolumeMedium, ":/icons/status/audio-volume-medium.svg");

    volumeHighIcon_ =
        il::loadIcon(QIcon::ThemeIcon::AudioVolumeHigh, ":/icons/status/audio-volume-high.svg");

    volumeButton_ = new QPushButton(controlsWidget_);
    volumeButton_->setContextMenuPolicy(Qt::CustomContextMenu);

    volumeSlider_ = new AudioVolumeSlider(controlsWidget_, ui::Appearance::Native);
    volumeSlider_->setRange(0, 100);
    volumeSlider_->setFixedWidth(150);

    volumeLabel_ = new QLabel("100%");
    volumeLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    volumeLabel_->setFixedWidth(volumeLabel_->fontMetrics().horizontalAdvance("100%"));

    volumeMenu_ = new QMenu(controlsWidget_);

    auto* popupWidget = new QWidget;

    auto* popupLayout = new QHBoxLayout(popupWidget);
    popupLayout->addWidget(volumeSlider_);
    popupLayout->addWidget(volumeLabel_);
    popupLayout->setContentsMargins(8, 8, 8, 8);

    auto* action = new QWidgetAction(volumeMenu_);
    action->setDefaultWidget(popupWidget);

    volumeMenu_->addAction(action);

    auto* mediaLayout = new QHBoxLayout(controlsWidget_);
    mediaLayout->setContentsMargins(6, 4, 0, 0);
    mediaLayout->setSpacing(kControlSpacing);

    mediaLayout->addWidget(playPauseButton_);
    mediaLayout->addSpacing(kControlSpacing);
    mediaLayout->addWidget(volumeButton_);

    mediaLayout->addSpacing(2 * kControlSpacing);

    mediaLayout->addWidget(playbackPositionLabel_);
    mediaLayout->addWidget(playbackSeparatorLabel_);
    mediaLayout->addWidget(playbackDurationLabel_);
    mediaLayout->addWidget(playbackSlider_, 1);

    createFullscreenControls();
}

void MediaSourcePanel::createFullscreenControls()
{
    // The widgets are styled by the fullscreen bar, which takes their ownership.
    fullscreenPlayPause_ = new StyledToolButton(nullptr, ui::Appearance::Modern);
    fullscreenPlayPause_->setTransitionEffect(TransitionEffect::Flip);
    fullscreenPlayPause_->setClickAnimation(ClickAnimation::None);

    fullscreenVolume_ = new AudioVolumeController(nullptr, ui::Appearance::Modern);
    fullscreenVolume_->setParent(this);

    constexpr QSize kIconSize(ui::kButtonIconSize, ui::kButtonIconSize);
    constexpr QSize kButtonSize(ui::kButtonSize, ui::kButtonSize);

    for (auto* b : {fullscreenPlayPause_, fullscreenVolume_->button()})
    {
        b->setIconSize(kIconSize);
        b->setFixedSize(kButtonSize);
        b->setCursor(Qt::PointingHandCursor);
    }

    const QString positionPlaceholder("0:00:00");
    const QString durationPlaceholder("-0:00:00");

    fullscreenPosition_ = new QLabel(positionPlaceholder);
    fullscreenDuration_ = new ClickableLabel(durationPlaceholder);

    QFont font = fullscreenPosition_->font();
    font.setBold(true);
    font_scale::apply(font, 1.4);

    fullscreenPosition_->setFont(font);
    fullscreenDuration_->setFont(font);

    QFontMetrics fm(font);

    // Reserve enough space to avoid layout shifts when the
    // displayed time format changes (e.g. when crossing one hour).
    fullscreenPosition_->setMinimumWidth(fm.horizontalAdvance(positionPlaceholder));
    fullscreenDuration_->setMinimumWidth(fm.horizontalAdvance(durationPlaceholder));

    fullscreenPosition_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    fullscreenDuration_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    fullscreenSlider_ = new TimelineSlider(nullptr, ui::Appearance::Modern);
    fullscreenSlider_->setMinimumWidth(260);
    fullscreenSlider_->setMaximumWidth(520);
    fullscreenSlider_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* volumeLayout = new QHBoxLayout;
    volumeLayout->setContentsMargins(0, 0, 0, 0);
    volumeLayout->setSpacing(2);
    volumeLayout->addWidget(fullscreenVolume_->button());
    volumeLayout->addWidget(fullscreenVolume_->slider());

    auto* afterStartLayout = new QHBoxLayout;
    afterStartLayout->setContentsMargins(0, 0, 0, 0);
    afterStartLayout->setSpacing(ui::kControlSpacing);
    afterStartLayout->addWidget(fullscreenPlayPause_);
    afterStartLayout->addLayout(volumeLayout);

    fullscreenAfterStart_ = new QWidget;
    fullscreenAfterStart_->setLayout(afterStartLayout);

    auto* bottomLayout = new QHBoxLayout;
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(ui::kControlSpacing);
    bottomLayout->addWidget(fullscreenPosition_);
    bottomLayout->addWidget(fullscreenSlider_, 1);
    bottomLayout->addWidget(fullscreenDuration_);

    fullscreenBottom_ = new QWidget;
    fullscreenBottom_->setLayout(bottomLayout);
}

void MediaSourcePanel::bind(VideoController* controller, QWidget* dialogParent)
{
    assert(controller && dialogParent);

    controller_ = controller;
    media_ = controller->source<MediaVideoSource>();
    dialogParent_ = dialogParent;

    fullscreenPlayPause_->setIcon(resumeIconLight_);
    fullscreenVolume_->setControlsEnabled(false);

    loadSourceHistory();

    connect(urlCombo_->lineEdit(), &QLineEdit::textChanged, this,
            [this]()
            {
                emit configChanged();
            });

    connect(openFileButton_, &QPushButton::clicked, this, &MediaSourcePanel::openFile);

    connect(playbackDurationLabel_, &ClickableLabel::clicked, this,
            &MediaSourcePanel::toggleTimeDisplayMode);

    connect(fullscreenDuration_, &ClickableLabel::clicked, this,
            &MediaSourcePanel::toggleTimeDisplayMode);

    connect(playbackSlider_, &QSlider::sliderReleased, this,
            [this]
            {
                media_->seek(playbackSlider_->value());
            });

    connect(playbackSlider_, &QSlider::sliderMoved, this,
            [this]
            {
                playbackPositionLabel_->setText(
                    time_utils::formatDuration(playbackSlider_->value()));

                updateDurationLabel();

                media_->seek(playbackSlider_->value());
            });

    connect(volumeSlider_, &QSlider::valueChanged, this, &MediaSourcePanel::volumeRequested);

    connect(volumeButton_, &QPushButton::clicked, this,
            [this]()
            {
                const QPoint pos =
                    volumeButton_->mapToGlobal(QPoint(0, -volumeMenu_->sizeHint().height()));

                volumeMenu_->popup(pos);
            });

    connect(volumeButton_, &QWidget::customContextMenuRequested, this,
            [this]()
            {
                toggleMute();
            });

    connect(playPauseButton_, &QPushButton::clicked, this, &MediaSourcePanel::togglePause);

    connect(fullscreenPlayPause_, &QPushButton::clicked, this, &MediaSourcePanel::togglePause);

    connect(fullscreenSlider_, &QSlider::sliderReleased, this,
            [this]
            {
                media_->seek(fullscreenSlider_->value());
            });

    connect(fullscreenSlider_, &QSlider::sliderMoved, this,
            [this]
            {
                const auto value = fullscreenSlider_->value();

                fullscreenPosition_->setText(time_utils::formatDuration(value));

                media_->seek(value);
            });

    connect(fullscreenVolume_, &AudioVolumeController::volumeRequested, this,
            &MediaSourcePanel::volumeRequested);

    connect(fullscreenVolume_, &AudioVolumeController::toggleMuteRequested, this,
            &MediaSourcePanel::toggleMute);

    connect(&saveAudioSettingsTimer_, &QTimer::timeout, this, &MediaSourcePanel::saveAudioSettings);
}

void MediaSourcePanel::applyInitialAudioSettings()
{
    QSettings settings;
    int volume = settings.value(kVolumeKey, kDefaultVolume).toInt();
    volume = std::clamp(volume, 0, 100);

    const bool muted = settings.value(kMutedKey, kDefaultMuted).toBool();

    // Reuse the runtime UI update handlers to initialize the audio widgets.
    // Signal connections are established afterwards, so no feedback loop occurs.
    onVolumeChanged(static_cast<float>(volume) / 100.f);
    onMutedChanged(muted);

    volumeRequested(volume);
    media_->setMuted(muted);
}

void MediaSourcePanel::connectController()
{
    assert(media_);

    connect(media_, &MediaVideoSource::positionChanged, this,
            &MediaSourcePanel::onPlaybackPositionChanged);

    connect(media_, &MediaVideoSource::mediaInfoChanged, this,
            &MediaSourcePanel::onMediaInfoChanged);

    connect(media_, &MediaVideoSource::resumeAvailable, this, &MediaSourcePanel::onResumeAvailable);

    connect(media_, &MediaVideoSource::pausedChanged, this,
            &MediaSourcePanel::updatePlayPauseButton);

    connect(media_, &MediaVideoSource::volumeChanged, this, &MediaSourcePanel::onVolumeChanged);

    connect(media_, &MediaVideoSource::mutedChanged, this, &MediaSourcePanel::onMutedChanged);

    connect(media_, &MediaVideoSource::playbackStateChanged, this,
            &MediaSourcePanel::onPlaybackStateChanged);

    // What to do when an unfinished media is opened again.
    const auto& settings = ApplicationSettings::instance();

    media_->setResumeMode(settings.mediaResumeMode());

    connect(&settings, &ApplicationSettings::mediaResumeModeChanged, media_,
            &MediaVideoSource::setResumeMode);
}

SourceType MediaSourcePanel::type() const
{
    return SourceType::Media;
}

QString MediaSourcePanel::label() const
{
    return tr("File / URL");
}

QIcon MediaSourcePanel::icon() const
{
    return il::loadIcon("video-x-generic-symbolic", ":/icons/file/video-symbolic.svg");
}

QWidget* MediaSourcePanel::configWidget()
{
    return configWidget_;
}

QWidget* MediaSourcePanel::controlsWidget()
{
    return controlsWidget_;
}

VideoSourcePanel::FullscreenControls MediaSourcePanel::fullscreenControls()
{
    return {.afterStart = fullscreenAfterStart_, .bottom = fullscreenBottom_};
}

bool MediaSourcePanel::canStart() const
{
    const QString text = urlCombo_->currentText().trimmed();

    if (text.isEmpty())
        return false;

    const QUrl url = QUrl::fromUserInput(text);

    if (!url.isValid())
        return false;

    if (url.isLocalFile())
        return media_format_utils::isSupportedVideoFile(url.toLocalFile());

    return true;
}

SourceConfig MediaSourcePanel::config() const
{
    SourceConfig config;

    config.type = SourceType::Media;
    config.media.sourceUrl = QUrl::fromUserInput(urlCombo_->currentText().trimmed());

    return config;
}

QString MediaSourcePanel::title(const StreamingInfo& info) const
{
    if (!mediaInfo_.title.isEmpty())
        return mediaInfo_.title;

    const QUrl& url = info.source.media.sourceUrl;

    QString title = info.source.media.description;

    if (title.isEmpty())
    {
        if (url.isLocalFile())
        {
            title = url.fileName();
        }
        else
        {
            title = url.host();

            if (title.isEmpty())
                title = url.fileName();
        }
    }

    return title;
}

QString MediaSourcePanel::startedMessage(const StreamingInfo& info) const
{
    const QString source = info.source.media.sourceUrl.isLocalFile()
                               ? info.source.media.sourceUrl.toLocalFile()
                               : info.source.media.sourceUrl.toDisplayString();

    return tr("Opened video: %1").arg(source);
}

double MediaSourcePanel::frameRateHint() const
{
    return mediaInfo_.frameRate;
}

void MediaSourcePanel::onStreamingStarted(const StreamingInfo& info)
{
    if (info.source.media.sourceUrl.isLocalFile())
    {
        saveLastVideoDirectory(QFileInfo(info.source.media.sourceUrl.toLocalFile()).absolutePath());
    }

    addSourceToHistory(info.source.media.sourceUrl);
}

void MediaSourcePanel::onStreamingStopped()
{
    dismissResumePrompt();

    mediaInfo_ = {};
    updateDurationLabel();

    volumeButton_->setEnabled(false);
    fullscreenVolume_->setControlsEnabled(false);
}

QString MediaSourcePanel::errorTitle() const
{
    return tr("Media error");
}

void MediaSourcePanel::onSourceFailed(const SourceInfo& info)
{
    Q_UNUSED(info);

    // The next refresh of the controls must not enable the volume again.
    sourceFailed_ = true;

    volumeButton_->setEnabled(false);
    fullscreenVolume_->setControlsEnabled(false);
}

void MediaSourcePanel::save()
{
    saveAudioSettings();
}

void MediaSourcePanel::openFile()
{
    QString filename = QFileDialog::getOpenFileName(
        dialogParent_, tr("Open Video File"), lastVideoDirectory(), media_format_utils::buildVideoFilter());

    openMediaFile(filename);
}

void MediaSourcePanel::openMediaFile(const QString& filename)
{
    if (filename.isEmpty())
        return;

    if (const QString problem = file_utils::readableFileError(filename); !problem.isEmpty())
    {
        QMessageBox::warning(dialogParent_, tr("Open Video File"), problem);
        return;
    }

    if (!media_format_utils::isSupportedVideoFile(filename))
    {
        QMessageBox::warning(
            dialogParent_, tr("Open Video File"),
            tr("Unsupported video format: %1").arg(QFileInfo(filename).fileName()));
        return;
    }

    urlCombo_->setCurrentText(QUrl::fromLocalFile(filename).toString());

    emit startRequested();
}

void MediaSourcePanel::onSourceStarting()
{
    dismissResumePrompt();

    mediaInfo_ = {};
    sourceFailed_ = false;
}

void MediaSourcePanel::updateControls(bool mediaMode)
{
    const bool hasPlayPause = isMediaActive();
    const bool hasSeek = mediaMode && mediaInfo_.seekable;
    const bool hasAudio = mediaMode && mediaInfo_.hasAudio && !sourceFailed_;

    // Media playback controls are only available for media sources.
    playPauseButton_->setVisible(mediaMode);
    playbackPositionLabel_->setVisible(mediaMode);
    playbackSeparatorLabel_->setVisible(mediaMode);
    playbackDurationLabel_->setVisible(mediaMode);
    playbackSlider_->setVisible(mediaMode);
    volumeButton_->setVisible(mediaMode);

    // Seeking controls remain visible but are disabled when seeking
    // is not supported by the current media.
    playPauseButton_->setEnabled(hasPlayPause);
    playbackPositionLabel_->setEnabled(hasSeek);
    playbackSeparatorLabel_->setEnabled(hasSeek);
    playbackDurationLabel_->setEnabled(hasSeek);
    playbackSlider_->setEnabled(hasSeek);

    // Volume controls remain visible for media sources but are disabled
    // when the current media has no audio track.
    volumeButton_->setEnabled(hasAudio);

    // Same controls in the fullscreen bar.
    fullscreenPlayPause_->setVisible(mediaMode);
    fullscreenPosition_->setVisible(mediaMode);
    fullscreenDuration_->setVisible(mediaMode);
    fullscreenSlider_->setVisible(mediaMode);
    fullscreenVolume_->setControlsVisible(mediaMode);
    fullscreenAfterStart_->setVisible(mediaMode);
    fullscreenBottom_->setVisible(mediaMode);

    fullscreenPlayPause_->setEnabled(hasPlayPause);
    fullscreenPosition_->setEnabled(hasSeek);
    fullscreenDuration_->setEnabled(hasSeek);
    fullscreenSlider_->setEnabled(hasSeek);

    fullscreenVolume_->setControlsEnabled(hasAudio);
}

bool MediaSourcePanel::isMediaActive() const
{
    return controller_->activeSource().type == SourceType::Media;
}

bool MediaSourcePanel::shouldReportError(const SourceErrorInfo& errorInfo)
{
    if (errorInfo.state != StreamingState::Streaming)
        return true;

    constexpr int kDeduplicationDelayMs{5000};

    const bool sameSource = lastReportedError_.source == errorInfo.sourceInfo.description();

    const bool sameMessage = lastReportedError_.message == errorInfo.errorString;

    const bool recent = lastReportedError_.timer.isValid() &&
                        lastReportedError_.timer.elapsed() < kDeduplicationDelayMs;

    if (sameSource && sameMessage && recent)
        return false;

    lastReportedError_.source = errorInfo.sourceInfo.description();
    lastReportedError_.message = errorInfo.errorString;
    lastReportedError_.timer.restart();

    return true;
}

void MediaSourcePanel::togglePause()
{
    if (!isMediaActive())
        return;

    if (media_->isPaused())
    {
        media_->resume();
    }
    else
    {
        media_->pause();
    }
}

void MediaSourcePanel::toggleMute()
{
    if (!mediaInfo_.hasAudio)
        return;

    media_->setMuted(!media_->isMuted());
}

void MediaSourcePanel::stepPlayback(qint64 deltaMs)
{
    assert(controller_);

    if (!isMediaActive() || !mediaInfo_.seekable)
        return;

    const qint64 newPositionMs =
        std::clamp(media_->positionMs() + deltaMs, 0LL, media_->durationMs());

    media_->seek(newPositionMs);

    // Display the requested seek position immediately to provide
    // responsive user feedback. The actual playback position is
    // updated asynchronously by the media backend.
    emit notificationRequested(
        QStringLiteral("%1 / %2").arg(time_utils::formatDuration(newPositionMs),
                                      time_utils::formatDuration(media_->durationMs())));
}

void MediaSourcePanel::stepVolume(int deltaPercent)
{
    assert(controller_);

    if (!mediaInfo_.hasAudio)
        return;

    const int volumePercent = qRound(media_->volume() * 100.f);

    const int newVolumePercent = std::clamp(volumePercent + deltaPercent, 0, 100);

    if (newVolumePercent == volumePercent)
    {
        emit notificationRequested(tr("Volume %1%").arg(volumePercent));
        return;
    }

    media_->setVolume(static_cast<float>(newVolumePercent) / 100.f);
}

void MediaSourcePanel::updateSourceCompleter()
{
    QStringList entries;

    entries << "https://";
    entries << "rtsp://";
    entries << "file://";

    for (int i = 0; i < urlCombo_->count(); ++i)
        entries << urlCombo_->itemText(i);

    entries.removeDuplicates();

    sourceCompleterModel_->setStringList(entries);
}

void MediaSourcePanel::onSourceContextMenuRequested(const QPoint& pos)
{
    QLineEdit* edit = urlCombo_->lineEdit();

    QMenu* menu = edit->createStandardContextMenu();

    menu->addSeparator();

    QAction* clearHistoryAction = menu->addAction(clearHistoryIcon_, tr("Clear source history"));

    const bool hasHistory = urlCombo_->count() > 0;
    clearHistoryAction->setEnabled(hasHistory);

    QAction* selected = menu->exec(edit->mapToGlobal(pos));

    if (selected == clearHistoryAction)
    {
        urlCombo_->clear();
        saveSourceHistory();
        updateSourceCompleter();
    }

    delete menu;
}

void MediaSourcePanel::addSourceToHistory(const QUrl& url)
{
    QSignalBlocker blocker(urlCombo_);

    QString value = url.toString();

    if (value.isEmpty())
        return;

    int existing = urlCombo_->findText(value);

    if (existing >= 0)
        urlCombo_->removeItem(existing);

    urlCombo_->insertItem(0, value);

    urlCombo_->setCurrentIndex(0);

    constexpr int kMaxHistory{20};

    while (urlCombo_->count() > kMaxHistory)
        urlCombo_->removeItem(urlCombo_->count() - 1);

    saveSourceHistory();

    updateSourceCompleter();
}

void MediaSourcePanel::loadSourceHistory()
{
    QSettings settings;

    QStringList values = settings.value(kSourceHistoryKey).toStringList();

    urlCombo_->addItems(values);

    updateSourceCompleter();
}

void MediaSourcePanel::saveSourceHistory()
{
    QStringList values;

    for (int i = 0; i < urlCombo_->count(); ++i)
        values << urlCombo_->itemText(i);

    QSettings settings;
    settings.setValue(kSourceHistoryKey, values);
}

QString MediaSourcePanel::lastVideoDirectory() const
{
    QSettings settings;

    return settings.value(kLastVideoDirectory).toString();
}

void MediaSourcePanel::saveLastVideoDirectory(const QString& directory)
{
    if (directory.isEmpty())
        return;

    QSettings settings;

    settings.setValue(kLastVideoDirectory, directory);
}

void MediaSourcePanel::onMediaInfoChanged(const MediaInfo& info)
{
    assert(controller_);

    mediaInfo_ = info;

    const int durationInt = static_cast<int>(mediaInfo_.durationMs);

    playbackSlider_->setRange(0, durationInt);
    fullscreenSlider_->setRange(0, durationInt);

    updateDurationLabel();

    updatePlayPauseButton(isMediaActive() && media_->isPaused());

    emit infoChanged();
}

void MediaSourcePanel::onPlaybackStateChanged(QMediaPlayer::PlaybackState state)
{
    switch (state)
    {
        case QMediaPlayer::PlayingState:
            emit notificationRequested(tr("Play"));
            break;

        case QMediaPlayer::PausedState:
            emit notificationRequested(tr("Pause"));
            break;

        case QMediaPlayer::StoppedState:
            break;
    }
}

void MediaSourcePanel::setFullscreenResumePrompt(ResumePromptWidget* prompt)
{
    resumePrompt_ = prompt;

    connect(prompt, &ResumePromptWidget::accepted, this,
            [this]
            {
                pendingResume_.reset();
                media_->acceptResume();
            });

    connect(prompt, &ResumePromptWidget::declined, this,
            [this]
            {
                pendingResume_.reset();
                media_->declineResume();
            });
}

void MediaSourcePanel::setFullscreen(bool fullscreen)
{
    fullscreen_ = fullscreen;

    // The panel goes with the full screen: the question is asked again with the dialog.
    if (!fullscreen && pendingResume_)
    {
        const qint64 positionMs = *pendingResume_;

        dismissResumePrompt();
        showResumeMessageBox(positionMs);
    }
}

void MediaSourcePanel::dismissResumePrompt()
{
    if (!pendingResume_)
        return;

    pendingResume_.reset();
    resumePrompt_->dismiss();
}

void MediaSourcePanel::onResumeAvailable(qint64 positionMs)
{
    assert(controller_);

    if (fullscreen_ && resumePrompt_)
    {
        pendingResume_ = positionMs;

        resumePrompt_->ask(tr("Resume from %1?").arg(time_utils::formatDuration(positionMs)),
                           tr("Resume"), tr("Start over"));
        return;
    }

    showResumeMessageBox(positionMs);
}

void MediaSourcePanel::showResumeMessageBox(qint64 positionMs)
{
    auto* box = new QMessageBox(QMessageBox::Question, tr("Resume playback"),
                                tr("Resume from %1?").arg(time_utils::formatDuration(positionMs)),
                                QMessageBox::NoButton, dialogParent_);

    box->setAttribute(Qt::WA_DeleteOnClose);

    auto* resumeButton = box->addButton(tr("Resume"), QMessageBox::AcceptRole);
    box->addButton(tr("Start over"), QMessageBox::RejectRole);
    box->setDefaultButton(resumeButton);

    connect(box, &QDialog::finished, this,
            [this, box, resumeButton]
            {
                if (box->clickedButton() == resumeButton)
                    media_->acceptResume();
                else
                    media_->declineResume();
            });

    // Window-modal and non-blocking: the media keeps playing meanwhile.
    box->open();
}

void MediaSourcePanel::onPlaybackPositionChanged(qint64 pos)
{
    if (playbackSlider_->isSliderDown() || fullscreenSlider_->isSliderDown())
        return;

    const int posInt = static_cast<int>(pos);

    playbackSlider_->setValue(posInt);
    fullscreenSlider_->setValue(posInt);

    const auto position = time_utils::formatDuration(pos);

    playbackPositionLabel_->setText(position);
    fullscreenPosition_->setText(position);

    updateDurationLabel();
}

void MediaSourcePanel::updatePlayPauseButton(bool paused)
{
    playPauseButton_->setAnimatedIcon(paused ? resumeIcon_ : pauseIcon_);

    fullscreenPlayPause_->setAnimatedIcon(paused ? resumeIconLight_ : pauseIconLight_);
}

void MediaSourcePanel::toggleTimeDisplayMode()
{
    if (timeDisplayMode_ == TimeDisplayMode::TotalDuration)
        timeDisplayMode_ = TimeDisplayMode::RemainingTime;
    else
        timeDisplayMode_ = TimeDisplayMode::TotalDuration;

    updateDurationLabel();
}

void MediaSourcePanel::updateDurationLabel()
{
    QString text;

    if (timeDisplayMode_ == TimeDisplayMode::TotalDuration)
    {
        text = time_utils::formatDuration(mediaInfo_.durationMs);
    }
    else
    {
        const int pos = playbackSlider_->value();
        const qint64 remaining = std::max<qint64>(0, mediaInfo_.durationMs - pos);

        text = "-" + time_utils::formatDuration(remaining);
    }

    playbackDurationLabel_->setText(text);
    fullscreenDuration_->setText(text);
}

void MediaSourcePanel::volumeRequested(int value)
{
    value = std::clamp(value, 0, 100);

    media_->setVolume(static_cast<float>(value) / 100.f);
}

void MediaSourcePanel::onVolumeChanged(float volume)
{
    assert(volumeSlider_ && volumeLabel_);
    assert(volume >= 0.f && volume <= 1.f);

    const int percent = qRound(volume * 100.f);

    QSignalBlocker b1(volumeSlider_);
    QSignalBlocker b2(fullscreenVolume_);

    volumeSlider_->setValue(percent);
    fullscreenVolume_->setVolume(percent);

    volumeLabel_->setText(QString("%1%").arg(percent));

    updateVolumeIcon(percent, media_->isMuted());

    if (!media_->isMuted())
        emit notificationRequested(tr("Volume %1%").arg(percent));

    saveAudioSettingsTimer_.start(kSaveAudioSettingsDelayMs);
}

void MediaSourcePanel::onMutedChanged(bool muted)
{
    assert(controller_);

    fullscreenVolume_->setMuted(muted);

    const int volume = qRound(media_->volume() * 100.f);

    updateVolumeIcon(volume, muted);

    emit notificationRequested(muted ? tr("Muted") : tr("Unmuted"));

    saveAudioSettingsTimer_.start(kSaveAudioSettingsDelayMs);
}

void MediaSourcePanel::updateVolumeIcon(int volume, bool muted)
{
    volume = std::clamp(volume, 0, 100);

    if (muted || volume == 0)
    {
        volumeButton_->setIcon(volumeMuteIcon_);
    }
    else if (volume < 33)
    {
        volumeButton_->setIcon(volumeLowIcon_);
    }
    else if (volume < 66)
    {
        volumeButton_->setIcon(volumeMediumIcon_);
    }
    else
    {
        volumeButton_->setIcon(volumeHighIcon_);
    }

    volumeButton_->setToolTip(tr("Volume: %1%").arg(volume));
}

void MediaSourcePanel::saveAudioSettings()
{
    QSettings settings;

    settings.setValue(kVolumeKey, qRound(media_->volume() * 100.f));

    settings.setValue(kMutedKey, media_->isMuted());
}

} // namespace fluvel
