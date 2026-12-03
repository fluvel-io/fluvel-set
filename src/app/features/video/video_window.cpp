// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_window.hpp"
#include "animated_push_button.hpp"
#include "application_settings.hpp"
#include "autofit_behavior.hpp"
#include "camera_format_utils.hpp"
#include "clickable_label.hpp"
#include "configuration_actions_widget.hpp"
#include "device_id_utils.hpp"
#include "display_settings_widget.hpp"
#include "drag_drop_behavior.hpp"
#include "file_utils.hpp"
#include "frame_rendering_utils.hpp"
#include "fullscreen_behavior.hpp"
#include "fullscreen_video_control_bar.hpp"
#include "icon_loader.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"
#include "pixel_info_behavior.hpp"
#include "preferences_dialog.hpp"
#include "qcolor_utils.hpp"
#include "qimage_utils.hpp"
#include "qt_utils.hpp"
#include "time_utils.hpp"
#include "timeline_slider.hpp"
#include "video_controller.hpp"
#include "video_format_utils.hpp"
#include "video_settings_dialog.hpp"
#include "video_types.hpp"
#include "audio_volume_controller.hpp"
#include "audio_volume_slider.hpp"

#include "capture_controller.hpp"
#include "capture_controls_widget.hpp"
#include "capture_status_presenter.hpp"

#include <QAbstractItemView>
#include <QCameraDevice>
#include <QComboBox>
#include <QCompleter>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStackedLayout>
#include <QStatusBar>
#include <QStringListModel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <utility>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QPermission>
#include <QtCore/qpermissions.h>
#endif

namespace
{
constexpr auto kLastSourceTypeKey = "sources/last_type";
constexpr auto kCameraDeviceKey = "camera/device";
constexpr auto kCameraFormatsKey = "camera/formats";
constexpr auto kSourceHistoryKey = "sources/history";
constexpr auto kLastVideoDirectory = "video/last_directory";

constexpr auto kVolumeKey = "media/volume";
constexpr auto kMutedKey = "media/muted";

constexpr int kDefaultVolume{50};
constexpr bool kDefaultMuted{false};
constexpr int kSaveAudioSettingsDelayMs{3000};

constexpr int kControlSpacing{6};
constexpr int kSectionSpacing{12};
constexpr int kGroupSpacing{20};

constexpr int kVerticalSpacing{4};
} // namespace

namespace fluvel
{

VideoWindow::VideoWindow(QWidget* parent)
    : QMainWindow(parent)
    , shortcutManager_(this)

{
    saveAudioSettingsTimer_.setSingleShot(true);

    setupWindow();
    restoreSettings();

    createUi();
    setupView();
    setupController();
    setupLayout();

    loadPreferredFormats();
    loadSourceHistory();

    applyInitialSettings();
    setupConnections();
}

void VideoWindow::setupWindow()
{
    setWindowIcon(il::appIcon());
    updateWindowTitle();
}

void VideoWindow::restoreSettings()
{
    QSettings settings;

    if (settings.contains("ui_geometry/camera_window"))
        restoreGeometry(settings.value("ui_geometry/camera_window").toByteArray());
    else
        resize(900, 600);
}

void VideoWindow::createUi()
{
    const auto& config = ApplicationSettings::instance().videoSettings();

    central_ = new QWidget(this);

    sourceTypeLabel_ = new QLabel(tr("Source: "));

    QIcon cameraIcon = il::loadIcon(":/icons/actions/camera-video-symbolic.svg");

    QIcon videoIcon = il::loadIcon("video-x-generic-symbolic", ":/icons/file/video-symbolic.svg");

    sourceTypeCombo_ = new QComboBox(this);
    sourceTypeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    sourceTypeCombo_->addItem(cameraIcon, tr("Camera"), QVariant::fromValue(SourceType::Camera));
    sourceTypeCombo_->addItem(videoIcon, tr("File / URL"), QVariant::fromValue(SourceType::Media));
    sourceTypeCombo_->setToolTip(tr("Select a camera, video file, or network stream."));

    auto* sourceTypeLayout = new QHBoxLayout;
    sourceTypeLayout->setContentsMargins(0, 0, 0, 0);
    sourceTypeLayout->addWidget(sourceTypeLabel_);
    sourceTypeLayout->addWidget(sourceTypeCombo_);
    sourceTypeWidget_ = new QWidget;
    sourceTypeWidget_->setLayout(sourceTypeLayout);

    deviceLabel_ = new QLabel(tr("Device: "));

    deviceSelector_ = new QComboBox(this);
    deviceSelector_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    deviceSelector_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    deviceSelector_->setMinimumContentsLength(15);

    auto* deviceLayout = new QHBoxLayout;
    deviceLayout->setContentsMargins(0, 0, 0, 0);
    deviceLayout->addWidget(deviceLabel_);
    deviceLayout->addWidget(deviceSelector_);
    deviceWidget_ = new QWidget;
    deviceWidget_->setLayout(deviceLayout);

    const QColor greenActive = QColor::fromRgb(0x4FC98A);
    const QColor orangeError = QColor::fromRgb(0xFF9F0A);

    deviceActiveIcon_ = il::createDisk(greenActive);
    deviceIdleIcon_ = il::createEmpty();
    deviceErrorIcon_ = il::createDisk(orangeError);

    formatLabel_ = new QLabel(tr("Format: "));

    formatSelector_ = new QComboBox(this);
    formatSelector_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    formatSelector_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    formatSelector_->setMinimumContentsLength(15);
    formatSelector_->setToolTip(tr("Camera resolution, frame rate and pixel format."));

    auto* formatLayout = new QHBoxLayout;
    formatLayout->setContentsMargins(0, 0, 0, 0);
    formatLayout->addWidget(formatLabel_);
    formatLayout->addWidget(formatSelector_);
    formatWidget_ = new QWidget;
    formatWidget_->setLayout(formatLayout);

    auto* cameraConfigLayout = new QHBoxLayout;
    cameraConfigLayout->setContentsMargins(0, 0, 0, 0);
    cameraConfigLayout->setSpacing(kSectionSpacing);
    cameraConfigLayout->addWidget(deviceWidget_);
    cameraConfigLayout->addWidget(formatWidget_);
    cameraConfigLayout->addStretch();
    cameraConfigWidget_ = new QWidget;
    cameraConfigWidget_->setLayout(cameraConfigLayout);

    formatActiveIcon_ = createActiveFormatIcon();
    formatAvailableIcon_ = il::createEmpty();

    openFileButton_ = new AnimatedPushButton(tr("Open..."));
    openFileButton_->setIcon(
        il::loadIcon(QIcon::ThemeIcon::DocumentOpen, ":/icons/file/document-open-symbolic.svg"));
    openFileButton_->setToolTip(tr("Select a local video file."));

    QIcon networkIcon = il::loadIcon(":/icons/actions/globe-symbolic.svg");

    urlCombo_ = new QComboBox(this);

    urlCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    urlCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    urlCombo_->setMinimumContentsLength(30);

    urlCombo_->setEditable(true);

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
            &VideoWindow::onSourceContextMenuRequested);

    sourceCompleterModel_ = new QStringListModel(this);

    sourceCompleter_ = new QCompleter(sourceCompleterModel_, urlCombo_);
    sourceCompleter_->setCaseSensitivity(Qt::CaseInsensitive);
    sourceCompleter_->setCompletionMode(QCompleter::PopupCompletion);

    urlCombo_->setCompleter(sourceCompleter_);

    auto* fileUrlConfigLayout = new QHBoxLayout;
    fileUrlConfigLayout->setContentsMargins(0, 0, 0, 0);
    fileUrlConfigLayout->setSpacing(kSectionSpacing);

    fileUrlConfigLayout->addWidget(openFileButton_);
    fileUrlConfigLayout->addWidget(urlCombo_, 1);
    fileUrlConfigWidget_ = new QWidget;
    fileUrlConfigWidget_->setLayout(fileUrlConfigLayout);

    sourceConfigStack_ = new QStackedLayout;
    sourceConfigStack_->setContentsMargins(0, 0, 0, 0);

    sourceConfigStack_->addWidget(cameraConfigWidget_);
    sourceConfigStack_->addWidget(fileUrlConfigWidget_);

    sourceConfigWidget_ = new QWidget;
    sourceConfigWidget_->setLayout(sourceConfigStack_);

    configurationActions_ = new ConfigurationActionsWidget(this);

    startIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackStart,
                              ":/icons/media/media-playback-start-symbolic.svg");

    stopIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackStop,
                             ":/icons/media/media-playback-stop-symbolic.svg");

    startIconLight_ =
        il::loadIcon(":/icons/media/media-playback-start-symbolic.svg", il::IconMode::Light);

    stopIconLight_ =
        il::loadIcon(":/icons/media/media-playback-stop-symbolic.svg", il::IconMode::Light);

    toggleStreamingButton_ = new AnimatedPushButton;
    toggleStreamingButton_->setTransitionEffect(TransitionEffect::Slide);
    toggleStreamingButton_->setClickAnimation(ClickAnimation::None);

    QIcon applyIcon = createActiveFormatIcon();

    applyButton_ = new QPushButton;
    applyButton_->setIcon(applyIcon);
    applyButton_->setEnabled(false);
    applyButton_->setFlat(true);
    applyButton_->setText(tr("Apply"));
    applyButton_->setToolTip(tr("Restart the active source using the selected configuration."));

    captureController_ = new CaptureController(this);

    // The capture controller does not read the application settings itself:
    // it receives the preferences now and whenever they change.
    {
        auto& settings = ApplicationSettings::instance();

        captureController_->setSnapshotPreferences(settings.snapshotPreferences());

        connect(&settings, &ApplicationSettings::snapshotPreferencesChanged, captureController_,
                &CaptureController::setSnapshotPreferences);

#ifdef FLUVEL_USE_FFMPEG
        captureController_->setVideoRecordingPreferences(settings.videoRecordingPreferences());
        captureController_->setRecordingBufferSettings(settings.recordingBufferSettings());

        connect(&settings, &ApplicationSettings::videoRecordingPreferencesChanged,
                captureController_, &CaptureController::setVideoRecordingPreferences);

        connect(&settings, &ApplicationSettings::recordingBufferSettingsChanged,
                captureController_, &CaptureController::setRecordingBufferSettings);
#endif
    }
    captureWidget_ = new CaptureControlsWidget(central_);
    captureWidget_->setCaptureController(captureController_);

#ifdef FLUVEL_USE_FFMPEG
    captureWidget_->setAutoRecordAvailable(true, "capture/auto_record_video");
#endif

    // --- Display bar ---
    displayBar_ = new DisplaySettingsWidget(config.display, central_);

    videoSettingsDialog_ = new VideoSettingsDialog(config.compute, this);

    // --- Play/Pause button ---

    resumeIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackStart,
                               ":/icons/media/media-playback-start-symbolic.svg");

    pauseIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackPause,
                              ":/icons/media/media-playback-pause-symbolic.svg");

    resumeIconLight_ =
        il::loadIcon(":/icons/media/media-playback-start-symbolic.svg", il::IconMode::Light);

    pauseIconLight_ =
        il::loadIcon(":/icons/media/media-playback-pause-symbolic.svg", il::IconMode::Light);

    playPauseButton_ = new AnimatedPushButton;
    playPauseButton_->setTransitionEffect(TransitionEffect::Flip);
    playPauseButton_->setClickAnimation(ClickAnimation::None);
    playPauseButton_->setIcon(resumeIcon_);

    // --- Playback widgets ---
    playbackSlider_ = new TimelineSlider(this, ui::Appearance::Native);
    playbackSlider_->setMinimumWidth(250);

    const QString positionPlaceholder("0:00:00");
    const QString durationPlaceholder("-0:00:00");

    playbackPositionLabel_ = new QLabel(positionPlaceholder);
    playbackDurationLabel_ = new ClickableLabel(durationPlaceholder);

    QFontMetrics fm(font());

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

    volumeButton_ = new QPushButton(this);
    volumeButton_->setContextMenuPolicy(Qt::CustomContextMenu);

    volumeSlider_ = new AudioVolumeSlider(this, ui::Appearance::Native);
    volumeSlider_->setRange(0, 100);
    volumeSlider_->setFixedWidth(150);

    volumeLabel_ = new QLabel("100%");
    volumeLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    volumeLabel_->setFixedWidth(volumeLabel_->fontMetrics().horizontalAdvance("100%"));

    volumeMenu_ = new QMenu(this);

    auto* popupWidget = new QWidget;

    auto* popupLayout = new QHBoxLayout(popupWidget);
    popupLayout->addWidget(volumeSlider_);
    popupLayout->addWidget(volumeLabel_);
    popupLayout->setContentsMargins(8, 8, 8, 8);

    auto* action = new QWidgetAction(volumeMenu_);
    action->setDefaultWidget(popupWidget);

    volumeMenu_->addAction(action);

    mediaControlsWidget_ = new QWidget(this);

    auto* mediaLayout = new QHBoxLayout(mediaControlsWidget_);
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

    setStatusBar(new QStatusBar(this));
    statusBar()->setStyleSheet("border: none;");
}

QIcon VideoWindow::createActiveFormatIcon()
{
    return il::loadIcon(":/icons/status/check-symbolic.svg");
}

void VideoWindow::setupView()
{
    const auto& app = ApplicationSettings::instance();

    imageViewer_ = new ImageViewerWidget(app.videoSettings().display.view, central_);

    // Upper bound of the view (frames per second). It only drops frames when the
    // producer is faster than this, so 30 fps sources are not affected.
    imageViewer_->setMaxDisplayFps(60.0);

    constexpr qreal kDebugOverlayMinWidth{160.0};
    imageViewer_->setOverlayMinWidth(kDebugOverlayMinWidth);
    imageViewer_->setOverlayAlignment(Qt::AlignLeft | Qt::AlignTop);

    auto interaction = std::make_unique<InteractionSet>();
    interaction->addBehavior(std::make_unique<AutoFitBehavior>());
    interaction->addBehavior(std::make_unique<FullscreenBehavior>());
    interaction->addBehavior(std::make_unique<PanBehavior>());
    interaction->addBehavior(std::make_unique<PixelInfoBehavior>());
    interaction->addBehavior(std::make_unique<DragDropBehavior>(
        DragDropContent::Videos, tr("Drop a video here\n\nor click Open...")));
    imageViewer_->setInteraction(interaction.release());

    const auto& config = ApplicationSettings::instance().videoSettings();
    fullscreenBar_ = new FullscreenVideoControlBar(config.display, imageViewer_);
    fullscreenBar_->hide();

    fullscreenBar_->startStopButton()->setIcon(startIconLight_);
    fullscreenBar_->playPauseButton()->setIcon(resumeIconLight_);
    fullscreenBar_->volumeController()->setControlsEnabled(false);

    fullscreenOpacity_ = new QGraphicsOpacityEffect(fullscreenBar_);
    fullscreenOpacity_->setOpacity(0.0);
    fullscreenBar_->setGraphicsEffect(fullscreenOpacity_);

    showAnimation_ = new QPropertyAnimation(fullscreenOpacity_, "opacity", this);

    showAnimation_->setDuration(100);
    showAnimation_->setStartValue(0.0);
    showAnimation_->setEndValue(1.0);

    hideAnimation_ = new QPropertyAnimation(fullscreenOpacity_, "opacity", this);

    hideAnimation_->setDuration(250);
    hideAnimation_->setStartValue(1.0);
    hideAnimation_->setEndValue(0.0);
}

void VideoWindow::setupController()
{
    const auto& config = ApplicationSettings::instance().videoSettings();
    videoController_ = new VideoController(config, this);
}

void VideoWindow::setupLayout()
{
    auto* vLayout = new QVBoxLayout(central_);
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->setSpacing(0);

    //
    // Top control bar
    //
    controlBar_ = new QWidget(central_);

    //
    // Source column
    //
    auto* sourceTypeColumn = new QVBoxLayout;
    sourceTypeColumn->setContentsMargins(0, 0, 0, 0);
    sourceTypeColumn->setSpacing(kVerticalSpacing);

    sourceTypeColumn->addWidget(sourceTypeWidget_);
    sourceTypeColumn->addWidget(toggleStreamingButton_);

    //
    // Apply column
    //
    auto* applyColumn = new QVBoxLayout;
    applyColumn->setContentsMargins(0, 0, 0, 0);
    applyColumn->setSpacing(kVerticalSpacing);

    applyColumn->addStretch();
    applyColumn->addWidget(applyButton_);

    //
    // Left column
    //
    auto* leftColumn = new QHBoxLayout;
    leftColumn->setContentsMargins(0, 0, 0, 0);
    leftColumn->setSpacing(kSectionSpacing);

    leftColumn->addLayout(sourceTypeColumn);
    leftColumn->addLayout(applyColumn);

    //
    // Config column
    //
    auto* configColumn = new QVBoxLayout;
    configColumn->setContentsMargins(0, 0, 0, 0);
    configColumn->setSpacing(kVerticalSpacing);

    configColumn->addWidget(sourceConfigWidget_);
    configColumn->addStretch();

    auto* actionLayout = new QHBoxLayout;
    actionLayout->setContentsMargins(0, 0, 0, 0);
    actionLayout->setSpacing(kControlSpacing);

    actionLayout->addWidget(captureWidget_);
    actionLayout->addStretch();

    configColumn->addLayout(actionLayout);

    //
    // Right column
    //
    auto* rightColumn = new QVBoxLayout;
    rightColumn->setContentsMargins(0, 0, 0, 0);
    rightColumn->setSpacing(kVerticalSpacing);

    rightColumn->addWidget(configurationActions_);
    rightColumn->addStretch();

    //
    // Main top bar layout
    //
    auto* topBarLayout = new QHBoxLayout(controlBar_);
    topBarLayout->setContentsMargins(8, 4, 8, 4);
    topBarLayout->setSpacing(kGroupSpacing);

    topBarLayout->addLayout(leftColumn);
    topBarLayout->addLayout(configColumn);
    topBarLayout->addLayout(rightColumn);

    //
    // Image area
    //
    auto* imageLayout = new QVBoxLayout;
    imageLayout->setContentsMargins(0, 0, 0, 0);
    imageLayout->setSpacing(0);

    imageLayout->addWidget(imageViewer_, 1);
    imageLayout->addWidget(mediaControlsWidget_);

    //
    // Content area
    //
    auto* contentLayout = new QHBoxLayout;
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    contentLayout->addLayout(imageLayout, 1);
    contentLayout->addWidget(displayBar_);

    //
    // Main layout
    //
    vLayout->addWidget(controlBar_);
    vLayout->addLayout(contentLayout, 1);

    setCentralWidget(central_);
}

void VideoWindow::setupConnections()
{
    // --- User actions ---

    connect(sourceTypeCombo_, &QComboBox::currentIndexChanged, this,
            [this](int index)
            {
                updateSourceConfigFromUi(index);

                saveLastSourceType();

                refreshSourceUi();

                refreshUi();
            });

    connect(deviceSelector_, &QComboBox::currentIndexChanged, this,
            &VideoWindow::onWindowDeviceChanged);

    connect(formatSelector_, &QComboBox::currentIndexChanged, this,
            [this]()
            {
                if (isUpdatingUi_)
                    return;

                const auto fmt = getSelectedFormat();

                if (!fmt.isNull() && !sourceConfig_.camera.deviceId.isEmpty())
                {
                    sourceConfig_.camera.deviceFormat = fmt;
                    preferredFormats_[sourceConfig_.camera.deviceId] = fmt;
                    savePreferredFormats();
                }

                updateApplyButton();
            });

    connect(urlCombo_->lineEdit(), &QLineEdit::textChanged, this,
            [this]()
            {
                updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());
                updateActionBar();
            });

    connect(openFileButton_, &QPushButton::clicked, this, &VideoWindow::openFile);

    connect(toggleStreamingButton_, &QPushButton::clicked, this, &VideoWindow::onToggleStreaming);

    connect(applyButton_, &QPushButton::clicked, this, &VideoWindow::onApplySelection);

    connect(configurationActions_, &ConfigurationActionsWidget::displayPanelToggled, displayBar_,
            &DisplaySettingsWidget::setPanelVisible);

    connect(configurationActions_, &ConfigurationActionsWidget::sessionSettingsRequested,
            videoSettingsDialog_, &VideoSettingsDialog::show);

    connect(configurationActions_, &ConfigurationActionsWidget::preferencesRequested, this,
            []()
            {
                PreferencesDialog::showDialog();
            });

    // Load a video dropped onto the viewer.
    connect(imageViewer_, &ImageViewerWidget::imageDropped, this, &VideoWindow::openMediaFile);

    // --- Hardware events (camera devices) ---

    connect(videoController_, &VideoController::videoInputsChanged, this,
            &VideoWindow::updateDeviceList);

    connect(videoController_, &VideoController::streamingStarting, this,
            &VideoWindow::onStreamingStarting);

    connect(videoController_, &VideoController::streamingStarted, this,
            &VideoWindow::onStreamingStarted);

    connect(videoController_, &VideoController::streamingStopped, this,
            &VideoWindow::onStreamingStopped);

    connect(videoController_, &VideoController::cameraError, this, &VideoWindow::onCameraError);
    connect(videoController_, &VideoController::mediaPlayerError, this,
            &VideoWindow::onMediaPlayerError);

    connect(videoController_, &VideoController::streamingLost, this,
            &VideoWindow::onStreamingLost);

    connect(videoController_, &VideoController::startupTimeout, this,
            &VideoWindow::onStartupTimeout);

    // --- Controller → View / Window updates ---

    connect(videoController_, &VideoController::textStatsUpdated, imageViewer_,
            &ImageViewerWidget::setText);

    connect(videoController_, &VideoController::displayFrameReady, this,
            &VideoWindow::onDisplayFrameReady);

    // ---  View → Controller for display stats ---

    connect(imageViewer_, &ImageViewerWidget::frameDisplayed, videoController_,
            &VideoController::onFrameDisplayed);

    // --- Application settings synchronization ---

    bindApplicationSettingsToController();
    bindApplicationSettingsToView();
    bindUiToApplicationSettings();

    const auto& app = ApplicationSettings::instance();

    // Update the display settings UI when the configuration changes.
    connect(&app, &ApplicationSettings::videoSettingsChanged, this,
            [this](const VideoSessionSettings& conf)
            {
                bool hasPreprocessing = conf.compute.downscale.downscaleEnabled ||
                                        conf.compute.spatialFilteringEnabled ||
                                        conf.compute.temporalFilteringEnabled;

                displayBar_->updateBackgroundAvailability(hasPreprocessing);
            });

    connect(videoController_, &VideoController::downscaleChanged, this,
            &VideoWindow::onDownscaleChanged);

    connect(videoController_, &VideoController::playbackPositionChanged, this,
            &VideoWindow::onPlaybackPositionChanged);

    connect(playbackDurationLabel_, &ClickableLabel::clicked, this,
            &VideoWindow::toggleTimeDisplayMode);

    connect(fullscreenBar_->durationLabel(), &ClickableLabel::clicked, this,
            &VideoWindow::toggleTimeDisplayMode);

    connect(playbackSlider_, &QSlider::sliderReleased, this,
            [this]
            {
                videoController_->seek(playbackSlider_->value());
            });

    connect(playbackSlider_, &QSlider::sliderMoved, this,
            [this]
            {
                playbackPositionLabel_->setText(
                    time_utils::formatDuration(playbackSlider_->value()));

                updateDurationLabel();

                videoController_->seek(playbackSlider_->value());
            });

    connect(videoController_, &VideoController::mediaInfoChanged, this,
            &VideoWindow::onMediaInfoChanged);

    connect(volumeSlider_, &QSlider::valueChanged, this, &VideoWindow::volumeRequested);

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

    connect(playPauseButton_, &QPushButton::clicked, this, &VideoWindow::togglePause);

    connect(videoController_, &VideoController::pausedChanged, this,
            &VideoWindow::updatePlayPauseButton);

    connect(imageViewer_, &ImageViewerWidget::toggleFullscreenRequested, this,
            &VideoWindow::toggleFullscreen);

    // fullscreen bar connections

    connect(imageViewer_, &ImageViewerWidget::activityDetected, this,
            &VideoWindow::onActivityDetected);

    connect(imageViewer_, &ImageViewerWidget::idle, this, &VideoWindow::onIdle);

    connect(hideAnimation_, &QPropertyAnimation::finished, this,
            [this]()
            {
                if (fullscreenOpacity_->opacity() < 0.01)
                {
                    fullscreenBar_->hide();
                }
            });

    connect(fullscreenBar_->startStopButton(), &QPushButton::clicked, this,
            &VideoWindow::onToggleStreaming);

    connect(fullscreenBar_->playPauseButton(), &QPushButton::clicked, this,
            &VideoWindow::togglePause);

    connect(fullscreenBar_->playbackSlider(), &QSlider::sliderReleased, this,
            [this]
            {
                videoController_->seek(fullscreenBar_->playbackSlider()->value());
            });

    connect(fullscreenBar_->playbackSlider(), &QSlider::sliderMoved, this,
            [this]
            {
                const auto value = fullscreenBar_->playbackSlider()->value();

                fullscreenBar_->positionLabel()->setText(time_utils::formatDuration(value));

                videoController_->seek(value);
            });

    connect(fullscreenBar_->cameraSelector(), &QComboBox::currentIndexChanged, this,
            &VideoWindow::onFullscreenDeviceChanged);

    connect(deviceSelector_, &QComboBox::currentIndexChanged, fullscreenBar_->cameraSelector(),
            &QComboBox::setCurrentIndex);

    connect(fullscreenBar_->mirrorButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setMirrorModeEnabled);

    connect(fullscreenBar_->smoothButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setSmoothDisplayEnabled);

    connect(fullscreenBar_->overlayButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setAlgorithmOverlayEnabled);

    connect(fullscreenBar_->volumeController(), &AudioVolumeController::volumeRequested, this,
            &VideoWindow::volumeRequested);

    connect(fullscreenBar_->volumeController(), &AudioVolumeController::toggleMuteRequested, this,
            &VideoWindow::toggleMute);

    connect(&shortcutManager_, &VideoShortcutManager::playPauseRequested, this,
            &VideoWindow::togglePause);

    connect(&shortcutManager_, &VideoShortcutManager::toggleMuteRequested, this,
            &VideoWindow::toggleMute);

    connect(&shortcutManager_, &VideoShortcutManager::toggleFullscreenRequested, this,
            &VideoWindow::toggleFullscreen);

    connect(&shortcutManager_, &VideoShortcutManager::escapeRequested, this,
            &VideoWindow::leaveFullscreen);

    connect(&shortcutManager_, &VideoShortcutManager::seekRequested, this,
            &VideoWindow::stepPlayback);

    connect(&shortcutManager_, &VideoShortcutManager::volumeRequested, this,
            &VideoWindow::stepVolume);

    connect(videoController_, &VideoController::volumeChanged, this, &VideoWindow::onVolumeChanged);

    connect(videoController_, &VideoController::mutedChanged, this, &VideoWindow::onMutedChanged);

    connect(&saveAudioSettingsTimer_, &QTimer::timeout, this, &VideoWindow::saveAudioSettings);

    connect(videoController_, &VideoController::playbackStateChanged, this,
            &VideoWindow::onPlaybackStateChanged);

    connect(videoController_, &VideoController::streamingStarted, captureController_,
            [this]
            {
                captureController_->setStreaming(true);
            });

    connect(videoController_, &VideoController::streamingStopped, captureController_,
            [this]
            {
                captureController_->setStreaming(false);
            });

    connect(videoController_, &VideoController::streamingLost, captureController_,
            [this]
            {
                captureController_->setStreaming(false);
            });

#ifdef FLUVEL_USE_FFMPEG

    connectFrameToCapture();

#endif

    // Reports recording and snapshot events (status bar, message boxes).
    new CaptureStatusPresenter(this, captureController_);

    connect(captureController_, &CaptureController::snapshotRequested, this,
            [this]
            {
                const DisplayFrame frame = imageViewer_->displayFrame();

                if (frame.image.isNull())
                {
                    captureController_->saveSnapshot({});
                    return;
                }

                QImage image = frame.image;

                frame_rendering_utils::drawLayers(image, frame.layers);

                captureController_->saveSnapshot(image);
            });
}

void VideoWindow::applyInitialSettings()
{
    assert(imageViewer_ && displayBar_);

    const auto& app = ApplicationSettings::instance();

    imageViewer_->applyViewConfig(app.videoSettings().display.view);

    bool preprocessing = app.videoSettings().compute.downscale.downscaleEnabled ||
                         app.videoSettings().compute.temporalFilteringEnabled;

    displayBar_->updateBackgroundAvailability(preprocessing);

    applyInitialAudioSettings();

    loadLastSourceType();

    refreshSourceUi();
    refreshUi();

    onDownscaleChanged(app.videoSettings().compute.downscale);
}

void VideoWindow::bindApplicationSettingsToController()
{
    assert(videoController_);

    const auto& app = ApplicationSettings::instance();

    connect(&app, &ApplicationSettings::videoSettingsChanged, videoController_,
            &VideoController::onVideoSettingsChanged);

    connect(&app, &ApplicationSettings::videoDisplaySettingsChanged, videoController_,
            &VideoController::onVideoDisplaySettingsChanged);

    videoController_->setMediaResumeMode(app.mediaResumeMode());

    connect(&app, &ApplicationSettings::mediaResumeModeChanged, videoController_,
            &VideoController::setMediaResumeMode);

    connect(videoController_, &VideoController::resumeAvailable, this,
            &VideoWindow::onResumeAvailable);

    // Restyled layers (contour colors or visibility changed).
    connect(videoController_, &VideoController::layersUpdated, imageViewer_,
            &ImageViewerWidget::setLayers);
}

void VideoWindow::bindApplicationSettingsToView()
{
    assert(imageViewer_);

    const auto& app = ApplicationSettings::instance();

    connect(&app, &ApplicationSettings::videoDisplaySettingsChanged, this,
            [this](const DisplayConfig& display)
            {
                imageViewer_->applyViewConfig(display.view);
            });
}

void VideoWindow::bindUiToApplicationSettings()
{
    assert(displayBar_ && videoSettingsDialog_);

    const auto& app = ApplicationSettings::instance();

    connect(displayBar_, &DisplaySettingsWidget::displayConfigChanged, &app,
            &ApplicationSettings::setVideoDisplayConfig);

    // Apply compute settings.
    connect(videoSettingsDialog_, &VideoSettingsDialog::videoComputeSettingsAccepted, &app,
            &ApplicationSettings::setVideoComputeSettings);
}

void VideoWindow::refreshSourceUi()
{
    assert(sourceTypeCombo_ && urlCombo_);

    const bool cameraMode = (sourceConfig_.type == SourceType::Camera);

    sourceConfigStack_->setCurrentWidget(cameraMode ? cameraConfigWidget_ : fileUrlConfigWidget_);
}

void VideoWindow::updateSourceConfigFromUi(int sourceTypeComboIndex)
{
    sourceConfig_ = {};

    sourceConfig_.type = sourceTypeCombo_->itemData(sourceTypeComboIndex).value<SourceType>();

    switch (sourceConfig_.type)
    {
        case SourceType::Camera:
            sourceConfig_.camera.deviceId = deviceSelector_->currentData().toByteArray();
            sourceConfig_.camera.deviceFormat = getSelectedFormat();
            return;

        case SourceType::Media:
            sourceConfig_.media.sourceUrl = QUrl::fromUserInput(urlCombo_->currentText().trimmed());
            return;

        case SourceType::None:
            return;
    }

    std::unreachable();
}

void VideoWindow::updateDeviceList(const QList<QCameraDevice>& devices)
{
    assert(deviceSelector_);

    ScopedUiUpdateGuard guard(isUpdatingUi_);

    QSignalBlocker blocker(deviceSelector_);

    QByteArray newlyAddedCamera{};
    QSet<QByteArray> currentIds;

    const QByteArray previousSelection = deviceSelector_->currentData().toByteArray();
    deviceSelector_->clear();

    for (const auto& dev : devices)
    {
        const auto deviceId = dev.id();

        currentIds.insert(deviceId);

        if (!lastKnownDeviceIds_.isEmpty() && !lastKnownDeviceIds_.contains(deviceId))
            newlyAddedCamera = deviceId;

        QIcon icon = deviceIdleIcon_;

        const auto state = deviceStreamingStatus_.value(deviceId, DeviceStreamingStatus::Idle);

        if (state == DeviceStreamingStatus::Streaming)
            icon = deviceActiveIcon_;
        else if (state == DeviceStreamingStatus::Error)
            icon = deviceErrorIcon_;

        deviceSelector_->addItem(icon, dev.description(), deviceId);
    }

    lastKnownDeviceIds_ = currentIds;

    const bool hasDevice = !devices.isEmpty();

    if (!hasDevice)
        formatSelector_->clear();

    setDeviceControlsEnabled(hasDevice);

    int currentIndex = -1;

    if (hasDevice)
        currentIndex = computeBestDeviceIndex(previousSelection, newlyAddedCamera);

    deviceSelector_->setCurrentIndex(currentIndex);

    qt_utils::copyComboBox(deviceSelector_, fullscreenBar_->cameraSelector());

    if (currentIndex >= 0)
        refreshFormatListFromSelection();
}

int VideoWindow::computeBestDeviceIndex(const QByteArray& previousSelection,
                                        const QByteArray& newlyPlugged)
{
    assert(deviceSelector_ && videoController_);

    const auto streamingDeviceId = videoController_->activeSource().camera.deviceId;

    int index = -1;

    // 1 newly plugged camera
    if (index < 0 && !newlyPlugged.isEmpty())
        index = deviceSelector_->findData(newlyPlugged);

    // 2 user's previous selection
    if (index < 0 && !previousSelection.isEmpty())
        index = deviceSelector_->findData(previousSelection);

    // 3 active camera
    if (index < 0 && !streamingDeviceId.isEmpty())
        index = deviceSelector_->findData(streamingDeviceId);

    // 4 saved camera
    if (index < 0)
        index = deviceSelector_->findData(loadSelectedCameraId());

    // 5 fallback
    if (index < 0)
        index = 0;

    return index;
}

void VideoWindow::setDeviceControlsEnabled(bool enabled)
{
    assert(deviceSelector_ && toggleStreamingButton_);

    deviceSelector_->setEnabled(enabled);
    formatSelector_->setEnabled(enabled);
}

void VideoWindow::onToggleStreaming()
{
    assert(deviceSelector_ && videoController_);

    if (restartPending_)
        return;

    if (videoController_->isStreaming())
        stopSource();
    else
        startSource();
}

void VideoWindow::onApplySelection()
{
    assert(videoController_);

    if (restartPending_)
        return;

    if (!videoController_->isStreaming())
        return;

    restartPending_ = true;
    stopSource();
}

void VideoWindow::onWindowDeviceChanged(int index)
{
    QSignalBlocker blocker(fullscreenBar_->cameraSelector());

    fullscreenBar_->cameraSelector()->setCurrentIndex(index);

    refreshFormatListFromSelection();
    updateApplyButton();
}

void VideoWindow::onFullscreenDeviceChanged(int index)
{
    QSignalBlocker blocker(deviceSelector_);

    deviceSelector_->setCurrentIndex(index);

    refreshFormatListFromSelection();

    if (hasPendingConfiguration())
        onApplySelection();
}

void VideoWindow::refreshFormatListFromSelection()
{
    assert(deviceSelector_ && formatSelector_ && videoController_);

    ScopedUiUpdateGuard guard(isUpdatingUi_);

    int index = deviceSelector_->currentIndex();
    if (index < 0)
    {
        formatSelector_->clear();
        return;
    }

    QByteArray deviceId = deviceSelector_->itemData(index).toByteArray();
    sourceConfig_.camera.deviceId = deviceId;

    // Retrieve the device directly from the current device list.
    const auto devices = videoController_->videoInputs();

    const QCameraDevice* device = nullptr;

    for (const auto& d : devices)
    {
        if (d.id() == deviceId)
        {
            device = &d;
            break;
        }
    }

    if (!device)
    {
        formatSelector_->clear();
        return;
    }

    updateFormatList(device->videoFormats());
}

void VideoWindow::updateFormatList(const QList<QCameraFormat>& formats)
{
    assert(formatSelector_ && videoController_);

    ScopedUiUpdateGuard guard(isUpdatingUi_);
    QSignalBlocker blocker(formatSelector_);

    formatSelector_->clear();

    int bestFormatIndex = camera_utils::findBestFormatIndex(formats);

    int indexToSelect = -1;
    const auto activeFormat = videoController_->activeSource().camera.deviceFormat;

    for (int i = 0; i < formats.size(); ++i)
    {
        const auto& fmt = formats[i];

        bool isActive = camera_utils::isSameCameraFormat(fmt, activeFormat);
        bool isRecommended = (i == bestFormatIndex);

        QString label = camera_utils::formatToString(fmt);

        if (isRecommended)
            label += "  *";

        formatSelector_->addItem(isActive ? formatActiveIcon_ : formatAvailableIcon_, label,
                                 QVariant::fromValue(fmt));

        if (isRecommended)
            formatSelector_->setItemData(i, tr("Recommended format"), Qt::ToolTipRole);
    }

    // 1. Highest priority: the preferred format for this device.
    if (!sourceConfig_.camera.deviceId.isEmpty())
    {
        auto preferred = preferredFormats_.value(sourceConfig_.camera.deviceId);

        if (!preferred.isNull())
        {
            for (int i = 0; i < formats.size(); ++i)
            {
                if (camera_utils::isSameCameraFormat(formats[i], preferred))
                {
                    indexToSelect = i;
                    break;
                }
            }
        }
    }

    // 2. Fall back to the recommended format.
    if (indexToSelect < 0 && !formats.isEmpty())
        indexToSelect = bestFormatIndex;

    // application
    if (indexToSelect < 0 && formatSelector_->count() > 0)
        indexToSelect = 0;

    if (indexToSelect >= 0)
        formatSelector_->setCurrentIndex(indexToSelect);
}

bool VideoWindow::hasPendingConfiguration() const
{
    if (!videoController_->isStreaming())
        return false;

    if (!canStartSource())
        return false;

    return !videoController_->activeSource().matches(sourceConfig_);
}

void VideoWindow::showEvent(QShowEvent* event)
{
    emit videoWindowShown();
    QMainWindow::showEvent(event);
}

void VideoWindow::closeEvent(QCloseEvent* event)
{
    stopSource();

    saveSelectedCameraId();
    savePreferredFormats();
    saveAudioSettings();

    QSettings settings;

    settings.setValue("ui_geometry/camera_window", saveGeometry());

    emit videoWindowClosed();
    QMainWindow::closeEvent(event);
}

#ifdef Q_OS_ANDROID
void VideoWindow::ensureCameraPermission()
{
    QCameraPermission permission;

    switch (qApp->checkPermission(permission))
    {
        case Qt::PermissionStatus::Undetermined:
            qApp->requestPermission(permission, this,
                                    [](const QPermission& p)
                                    {
                                        if (p.status() != Qt::PermissionStatus::Granted)
                                            qWarning() << "Camera permission denied";
                                    });
            break;

        case Qt::PermissionStatus::Denied:
            qWarning() << "Camera permission denied";
            break;

        case Qt::PermissionStatus::Granted:
            break;
    }
}
#endif

void VideoWindow::showPlaceholder(bool show)
{
    assert(imageViewer_);

    constexpr int kPlaceholderBlurRadius{6};

    // Idempotent: the image must be darkened only once.
    if (placeholderVisible_ == show)
        return;

    placeholderVisible_ = show;

    if (show)
    {
        const QImage& image = imageViewer_->image();

        if (!image.isNull())
            imageViewer_->setImage(qimage_utils::darkenImage(image));
    }

    imageViewer_->setBlurRadius(show ? kPlaceholderBlurRadius : 0);
    imageViewer_->setLayersDimmed(show);
}

void VideoWindow::onDisplayFrameReady(const DisplayFrame& frame)
{
    // The viewer shows a placeholder when the source is stopped, lost or in error:
    // the frames that could still arrive must not replace it.
    if (framesToView_)
        imageViewer_->setDisplayFrame(frame);
}

QCameraFormat VideoWindow::getSelectedFormat() const
{
    assert(formatSelector_);

    int index = formatSelector_->currentIndex();

    if (index < 0)
        return QCameraFormat();

    return formatSelector_->itemData(index).value<QCameraFormat>();
}

void VideoWindow::startSource()
{
    assert(videoController_ && sourceTypeCombo_);

    updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());

    if (!canStartSource())
        return;

    streamingInfo_ = {};
    mediaInfo_ = {};

    videoController_->start(sourceConfig_);
}

void VideoWindow::stopSource()
{
    assert(videoController_);

    videoController_->stop();
}

void VideoWindow::onStreamingStarting()
{
    refreshUi();
}

void VideoWindow::onStreamingStarted(const StreamingInfo& info)
{
    assert(imageViewer_);

    streamingInfo_ = info;

    if (info.source.type == SourceType::Camera)
    {
        deviceStreamingStatus_[info.source.camera.deviceId] = DeviceStreamingStatus::Streaming;

        preferredFormats_[info.source.camera.deviceId] = info.source.camera.deviceFormat;
    }
    else if (info.source.media.sourceUrl.isLocalFile())
    {
        saveLastVideoDirectory(QFileInfo(info.source.media.sourceUrl.toLocalFile()).absolutePath());
    }

    if (!restartPending_)
    {
        showPlaceholder(false);
        framesToView_ = true;
    }

    refreshUi();

    updateWindowTitle();

    if (info.source.type == SourceType::Camera)
    {
        saveSelectedCameraId();
        savePreferredFormats();
    }
    else
    {
        addSourceToHistory(info.source.media.sourceUrl);
    }

    if (streamingInfo_.source.type == SourceType::Camera)
        imageViewer_->showNotification(tr("Started"));

    switch (info.source.type)
    {
        case SourceType::Camera:
            statusBar()->showMessage(tr("Camera started: %1").arg(info.source.camera.description),
                                     5000);
            break;

        case SourceType::Media:
        {
            const QString source = info.source.media.sourceUrl.isLocalFile()
                                       ? info.source.media.sourceUrl.toLocalFile()
                                       : info.source.media.sourceUrl.toDisplayString();

            statusBar()->showMessage(tr("Opened video: %1").arg(source), 5000);

            break;
        }

        case SourceType::None:
            break;
    }

    restartPending_ = false;
}

QString VideoWindow::lastVideoDirectory() const
{
    QSettings settings;

    return settings.value(kLastVideoDirectory).toString();
}

void VideoWindow::saveLastVideoDirectory(const QString& directory)
{
    if (directory.isEmpty())
        return;

    QSettings settings;

    settings.setValue(kLastVideoDirectory, directory);
}

QString VideoWindow::sourceTitle(const StreamingInfo& info) const
{
    QString title;

    if (info.source.type == SourceType::Camera)
    {
        title = info.source.camera.description;
    }
    else if (info.source.type == SourceType::Media)
    {
        const QUrl& url = info.source.media.sourceUrl;

        title = info.source.media.description;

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
    }

    if (title.isEmpty())
        title = tr("Video");

    appendStreamingInfo(title, info);

    return title;
}

void VideoWindow::onStreamingStopped()
{
    assert(imageViewer_);

    streamingInfo_ = {};
    mediaInfo_ = {};
    updateDurationLabel();

    volumeButton_->setEnabled(false);
    fullscreenBar_->volumeController()->setControlsEnabled(false);

    for (auto& state : deviceStreamingStatus_)
    {
        if (state == DeviceStreamingStatus::Streaming)
            state = DeviceStreamingStatus::Idle;
    }

    if (restartPending_)
    {
        startSource();
    }
    else
    {
        framesToView_ = false;
        showPlaceholder(true);

        refreshUi();
        updateWindowTitle();

        imageViewer_->showNotification(tr("Stopped"));
    }
}

void VideoWindow::onCameraError(const CameraErrorInfo& errorInfo)
{
    assert(imageViewer_);

    restartPending_ = false;

    framesToView_ = false;
    showPlaceholder(true);

    QString message =
        tr("Source: %1\n\n%2").arg(errorInfo.sourceInfo.camera.description, errorInfo.errorString);

    QMessageBox::warning(this, tr("Camera error"), message);

    deviceStreamingStatus_[errorInfo.sourceInfo.camera.deviceId] = DeviceStreamingStatus::Error;

    refreshUi();
}

void VideoWindow::onMediaPlayerError(const MediaPlayerErrorInfo& errorInfo)
{
    assert(imageViewer_ && fullscreenBar_);

    if (!shouldShowMediaError(errorInfo))
        return;

    restartPending_ = false;

    framesToView_ = false;
    showPlaceholder(true);

    QString message =
        tr("Source: %1\n\n%2").arg(errorInfo.sourceInfo.media.description, errorInfo.errorString);

    QMessageBox::warning(this, tr("Media error"), message);

    refreshUi();

    volumeButton_->setEnabled(false);
    fullscreenBar_->volumeController()->setControlsEnabled(false);
}

bool VideoWindow::shouldShowMediaError(const MediaPlayerErrorInfo& errorInfo)
{
    if (errorInfo.state != StreamingState::Streaming)
        return true;

    constexpr int kDeduplicationDelayMs{5000};

    const bool sameSource = lastReportedError_.source == errorInfo.sourceInfo.media.description;

    const bool sameMessage = lastReportedError_.message == errorInfo.errorString;

    const bool recent = lastReportedError_.timer.isValid() &&
                        lastReportedError_.timer.elapsed() < kDeduplicationDelayMs;

    if (sameSource && sameMessage && recent)
        return false;

    lastReportedError_.source = errorInfo.sourceInfo.media.description;
    lastReportedError_.message = errorInfo.errorString;
    lastReportedError_.timer.restart();

    return true;
}

void VideoWindow::onStartupTimeout(const SourceInfo& sourceInfo, double timeoutSec)
{
    QMessageBox::warning(this, tr("Source startup failed"),
                         tr("The source did not produce a valid frame within %1 seconds.\n"
                            "The source may be unavailable or not responding.")
                             .arg(timeoutSec, 0, 'f', 1));

    if (sourceInfo.type == SourceType::Camera)
        deviceStreamingStatus_[sourceInfo.camera.deviceId] = DeviceStreamingStatus::Error;

    refreshUi();
}

void VideoWindow::onStreamingLost(const StreamingInfo& streamingInfo, double frameAgeSec)
{
    assert(imageViewer_);

    framesToView_ = false;
    showPlaceholder(true);

    QMessageBox::warning(this, tr("Source stream lost"),
                         tr("No valid frame was received for %1 seconds.\n"
                            "The source stream may have stalled or become unavailable.")
                             .arg(frameAgeSec, 0, 'f', 1));

    if (streamingInfo.source.type == SourceType::Camera)
        deviceStreamingStatus_[streamingInfo.source.camera.deviceId] = DeviceStreamingStatus::Error;

    refreshUi();
}

void VideoWindow::updateActionBar()
{
    updateStreamingButton();
    updateApplyButton();
}

bool VideoWindow::canStartSource() const
{
    switch (sourceConfig_.type)
    {
        case SourceType::Camera:
            return deviceSelector_->count() > 0 && deviceSelector_->currentIndex() >= 0;

        case SourceType::Media:
        {
            const QString text = urlCombo_->currentText().trimmed();

            if (text.isEmpty())
                return false;

            const QUrl url = QUrl::fromUserInput(text);

            if (!url.isValid())
                return false;

            if (url.isLocalFile())
                return file_utils::isSupportedVideoFile(url.toLocalFile());

            return true;
        }

        case SourceType::None:
            return false;
    }

    return false;
}

void VideoWindow::updateStreamingButton()
{
    assert(videoController_ && toggleStreamingButton_ && deviceSelector_);

    const bool canStart = canStartSource();

    switch (videoController_->streamingState())
    {
        case StreamingState::Stopped:
            toggleStreamingButton_->setEnabled(canStart);
            toggleStreamingButton_->setText(tr("Start"));
            toggleStreamingButton_->setToolTip(tr("Start selected source."));
            toggleStreamingButton_->setAnimatedIcon(startIcon_);

            fullscreenBar_->startStopButton()->setEnabled(canStart);
            fullscreenBar_->startStopButton()->setAnimatedIcon(startIconLight_,
                                                               TransitionDirection::Left);
            break;

        case StreamingState::Streaming:
            toggleStreamingButton_->setEnabled(true);
            toggleStreamingButton_->setText(tr("Stop"));
            toggleStreamingButton_->setToolTip(tr("Stop active source."));
            toggleStreamingButton_->setAnimatedIcon(stopIcon_);

            fullscreenBar_->startStopButton()->setAnimatedIcon(stopIconLight_,
                                                               TransitionDirection::Right);
            break;

        case StreamingState::Starting:
            toggleStreamingButton_->setEnabled(false);
            toggleStreamingButton_->setText(tr("Starting..."));
            toggleStreamingButton_->setToolTip(tr("Camera startup in progress."));
            // toggleStreamingButton_->setIcon(QIcon());
            break;
    }
}

void VideoWindow::updateApplyButton()
{
    applyButton_->setEnabled(hasPendingConfiguration());
}

void VideoWindow::refreshUi()
{
    assert(videoController_);

    updateDeviceList(videoController_->videoInputs());
    updateActionBar();
    updateMediaBar();
    updateFullscreenBar();
}

QByteArray VideoWindow::loadSelectedCameraId()
{
    QSettings settings;
    return settings.value(kCameraDeviceKey).toByteArray();
}

void VideoWindow::applyInitialAudioSettings()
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
    videoController_->setMuted(muted);
}

void VideoWindow::loadLastSourceType()
{
    QSettings settings;

    int value = settings.value(kLastSourceTypeKey, static_cast<int>(SourceType::Camera)).toInt();

    SourceType type = SourceType::Camera;

    switch (static_cast<SourceType>(value))
    {
        case SourceType::None:
        case SourceType::Camera:
        case SourceType::Media:
            type = static_cast<SourceType>(value);
            break;
    }

    int index = sourceTypeCombo_->findData(QVariant::fromValue(type));

    if (index >= 0)
    {
        QSignalBlocker blocker(sourceTypeCombo_);

        sourceTypeCombo_->setCurrentIndex(index);

        sourceConfig_.type = type;
    }
}

void VideoWindow::saveLastSourceType()
{
    QSettings settings;

    settings.setValue(kLastSourceTypeKey, static_cast<int>(sourceConfig_.type));
}

void VideoWindow::saveSelectedCameraId()
{
    QSettings settings;
    settings.setValue(kCameraDeviceKey, deviceSelector_->currentData().toByteArray());
}

void VideoWindow::savePreferredFormats()
{
    QSettings settings;

    settings.beginGroup(kCameraFormatsKey);
    settings.remove(""); // reset

    for (auto it = preferredFormats_.begin(); it != preferredFormats_.end(); ++it)
    {
        if (it.value().isNull())
            continue;

        const QString key = device::encodeDeviceId(it.key());
        const QCameraFormat& fmt = it.value();

        settings.beginGroup(key);
        settings.setValue("w", fmt.resolution().width());
        settings.setValue("h", fmt.resolution().height());
        settings.setValue("fps", fmt.maxFrameRate());
        settings.setValue("pf", static_cast<int>(fmt.pixelFormat()));
        settings.endGroup();
    }

    settings.endGroup();
}

void VideoWindow::loadPreferredFormats()
{
    assert(videoController_);

    QSettings settings;

    settings.beginGroup(kCameraFormatsKey);

    const auto devices = settings.childGroups();

    for (const QString& dev : devices)
    {
        settings.beginGroup(dev);

        QSize res(settings.value("w").toInt(), settings.value("h").toInt());

        float fps = settings.value("fps").toFloat();

        auto pf = static_cast<QVideoFrameFormat::PixelFormat>(settings.value("pf").toInt());

        settings.endGroup();

        // A QCameraFormat cannot be reconstructed directly.
        // Store the desired format parameters and match them later against the available formats.

        const auto inputs = videoController_->videoInputs();

        for (const auto& cam : inputs)
        {
            QByteArray deviceId = device::decodeDeviceId(dev);

            if (cam.id() != deviceId)
                continue;

            const auto formats = cam.videoFormats();

            for (const auto& fmt : formats)
            {
                if (fmt.resolution() == res && fmt.pixelFormat() == pf &&
                    std::abs(fmt.maxFrameRate() - fps) < 2.0f)
                {
                    preferredFormats_[deviceId] = fmt;
                    break;
                }
            }
        }
    }

    settings.endGroup();
}

void VideoWindow::addSourceToHistory(const QUrl& url)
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

void VideoWindow::loadSourceHistory()
{
    QSettings settings;

    QStringList values = settings.value(kSourceHistoryKey).toStringList();

    urlCombo_->addItems(values);

    updateSourceCompleter();
}

void VideoWindow::saveSourceHistory()
{
    QStringList values;

    for (int i = 0; i < urlCombo_->count(); ++i)
        values << urlCombo_->itemText(i);

    QSettings settings;
    settings.setValue(kSourceHistoryKey, values);
}

void VideoWindow::onDownscaleChanged(const DownscaleParams& downscaleParams)
{
    assert(videoController_);

    downscaleTitleStr_.clear();

    if (downscaleParams.downscaleEnabled)
        downscaleTitleStr_ = QString("(/%1)").arg(downscaleParams.downscaleFactor);

    updateWindowTitle();
}

void VideoWindow::updateWindowTitle()
{
    if (!videoController_ || !videoController_->isStreaming())
    {
        setWindowTitle(tr("Video"));
        return;
    }

    sourceTitleStr_ = buildSourceTitle();

    if (!downscaleTitleStr_.isEmpty())
        sourceTitleStr_ += " " + downscaleTitleStr_;

    setWindowTitle(sourceTitleStr_);
}

void VideoWindow::openFile()
{
    QString filename = QFileDialog::getOpenFileName(
        this, tr("Open Video File"), lastVideoDirectory(), file_utils::buildVideoFilter());

    openMediaFile(filename);
}

void VideoWindow::openMediaFile(const QString& filename)
{
    if (filename.isEmpty())
        return;

    if (const QString problem = file_utils::readableFileError(filename); !problem.isEmpty())
    {
        QMessageBox::warning(this, tr("Open Video File"), problem);
        return;
    }

    if (!file_utils::isSupportedVideoFile(filename))
    {
        QMessageBox::warning(this, tr("Open Video File"),
                             tr("Unsupported video format: %1").arg(QFileInfo(filename).fileName()));
        return;
    }

    int index = sourceTypeCombo_->findData(QVariant::fromValue(SourceType::Media));
    sourceTypeCombo_->setCurrentIndex(index);

    urlCombo_->setCurrentText(QUrl::fromLocalFile(filename).toString());

    if (videoController_->isStreaming())
    {
        restartPending_ = true;
        stopSource();
    }
    else
    {
        startSource();
    }
}

void VideoWindow::updateSourceCompleter()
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

void VideoWindow::onSourceContextMenuRequested(const QPoint& pos)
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

void VideoWindow::toggleTimeDisplayMode()
{
    if (timeDisplayMode_ == TimeDisplayMode::TotalDuration)
        timeDisplayMode_ = TimeDisplayMode::RemainingTime;
    else
        timeDisplayMode_ = TimeDisplayMode::TotalDuration;

    updateDurationLabel();
}

void VideoWindow::updateDurationLabel()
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
    fullscreenBar_->durationLabel()->setText(text);
}

void VideoWindow::onPlaybackPositionChanged(qint64 pos)
{
    assert(playbackSlider_ && playbackPositionLabel_ && playbackDurationLabel_ && fullscreenBar_);

    if (playbackSlider_->isSliderDown() || fullscreenBar_->playbackSlider()->isSliderDown())
        return;

    const int posInt = static_cast<int>(pos);

    playbackSlider_->setValue(posInt);
    fullscreenBar_->playbackSlider()->setValue(posInt);

    const auto position = time_utils::formatDuration(pos);

    playbackPositionLabel_->setText(position);
    fullscreenBar_->positionLabel()->setText(position);

    updateDurationLabel();
}

void VideoWindow::onResumeAvailable(qint64 positionMs)
{
    assert(videoController_);

    auto* box = new QMessageBox(QMessageBox::Question, tr("Resume playback"),
                                tr("Resume from %1?").arg(time_utils::formatDuration(positionMs)),
                                QMessageBox::NoButton, this);

    box->setAttribute(Qt::WA_DeleteOnClose);

    auto* resumeButton = box->addButton(tr("Resume"), QMessageBox::AcceptRole);
    box->addButton(tr("Start over"), QMessageBox::RejectRole);
    box->setDefaultButton(resumeButton);

    connect(box, &QDialog::finished, this,
            [this, box, resumeButton]
            {
                if (box->clickedButton() == resumeButton)
                    videoController_->acceptResume();
                else
                    videoController_->declineResume();
            });

    // Window-modal and non-blocking: the media keeps playing meanwhile.
    box->open();
}

void VideoWindow::onMediaInfoChanged(const MediaInfo& info)
{
    assert(playbackSlider_ && playbackDurationLabel_ && videoController_ && playPauseButton_ &&
           volumeButton_ && fullscreenBar_);

    mediaInfo_ = info;

    const int durationInt = static_cast<int>(mediaInfo_.durationMs);

    playbackSlider_->setRange(0, durationInt);
    fullscreenBar_->playbackSlider()->setRange(0, durationInt);

    updateDurationLabel();

    updatePlayPauseButton(videoController_->isPaused());

    refreshUi();

    updateWindowTitle();
}

QString VideoWindow::buildSourceTitle() const
{
    QString title;

    if (!mediaInfo_.title.isEmpty())
    {
        title = mediaInfo_.title;
        appendStreamingInfo(title, streamingInfo_);
    }
    else
    {
        title = sourceTitle(streamingInfo_);
    }

    return title;
}

void VideoWindow::appendStreamingInfo(QString& title, const StreamingInfo& info) const
{
    if (info.frameSize.isValid())
    {
        title += QString(" - %1x%2").arg(info.frameSize.width()).arg(info.frameSize.height());
    }

    if (info.pixelFormat != QVideoFrameFormat::Format_Invalid)
    {
        title += QString(" %1").arg(video_utils::pixelFormatToString(info.pixelFormat));
    }

    if (info.sourceFrameRate > 0.0)
    {
        title += QString(" @%1").arg(info.sourceFrameRate, 0, 'f', 0);
    }
    else if (mediaInfo_.frameRate > 0.0)
    {
        title += QString(" @%1").arg(mediaInfo_.frameRate, 0, 'f', 0);
    }
}

void VideoWindow::volumeRequested(int value)
{
    value = std::clamp(value, 0, 100);

    videoController_->setVolume(static_cast<float>(value) / 100.f);
}

void VideoWindow::toggleMute()
{
    if (!mediaInfo_.hasAudio)
        return;

    videoController_->setMuted(!videoController_->isMuted());
}

void VideoWindow::saveAudioSettings()
{
    QSettings settings;

    settings.setValue(kVolumeKey, qRound(videoController_->volume() * 100.f));

    settings.setValue(kMutedKey, videoController_->isMuted());
}

void VideoWindow::updateVolumeIcon(int volume, bool muted)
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

void VideoWindow::updatePlayPauseButton(bool paused)
{
    playPauseButton_->setAnimatedIcon(paused ? resumeIcon_ : pauseIcon_);

    fullscreenBar_->playPauseButton()->setAnimatedIcon(paused ? resumeIconLight_ : pauseIconLight_);
}

void VideoWindow::togglePause()
{
    if (!videoController_->isMediaActive())
        return;

    if (videoController_->isPaused())
    {
        videoController_->resume();
    }
    else
    {
        videoController_->pause();
    }
}

void VideoWindow::toggleFullscreen()
{
    if (!isFullScreen_)
    {
        enterFullscreen();
    }
    else
    {
        leaveFullscreen();
    }
}

void VideoWindow::enterFullscreen()
{
    imageViewer_->enterFullscreenMode();

    controlBar_->hide();
    mediaControlsWidget_->hide();
    displayBar_->hide();
    statusBar()->hide();

    showFullScreen();

    positionFullscreenBar();

    isFullScreen_ = true;
}

void VideoWindow::leaveFullscreen()
{
    fullscreenBar_->hide();
    imageViewer_->leaveFullscreenMode();

    showNormal();

    controlBar_->show();
    mediaControlsWidget_->show();
    displayBar_->show();
    statusBar()->show();

    isFullScreen_ = false;
}

void VideoWindow::positionFullscreenBar()
{
    constexpr int kBottomMargin{12};

    fullscreenBar_->layout()->activate();
    fullscreenBar_->adjustSize();

    const QSize size = fullscreenBar_->sizeHint();
    fullscreenBar_->resize(size);

    const QRect imageRect = imageViewer_->displayedImageRect();

    const int x = (imageViewer_->width() - size.width()) / 2;

    const int imageBottom = imageRect.y() + imageRect.height();
    const int bottomBandHeight = imageViewer_->height() - imageBottom;

    const int y = (bottomBandHeight >= size.height())
                      ? imageBottom + (bottomBandHeight - size.height()) / 2
                      : imageViewer_->height() - size.height() - kBottomMargin;

    fullscreenBar_->move(x, y);
}

void VideoWindow::onActivityDetected(const QPoint& pos)
{
    if (!isFullScreen_)
        return;

    constexpr int kTriggerZoneHeight{150};

    const bool inBottomZone = pos.y() > imageViewer_->height() - kTriggerZoneHeight;

    if (!inBottomZone)
        return;

    positionFullscreenBar();

    if (!fullscreenBar_->isVisible())
    {
        fullscreenBar_->show();

        showAnimation_->stop();
        hideAnimation_->stop();

        showAnimation_->start();
    }
}

void VideoWindow::onIdle()
{
    if (!isFullScreen_)
        return;

    if (fullscreenBar_->underMouse())
        return;

    if (fullscreenBar_->cameraSelector()->view()->isVisible())
        return;

    showAnimation_->stop();
    hideAnimation_->stop();

    hideAnimation_->start();
}

void VideoWindow::updateMediaBar()
{
    const bool mediaMode =
        streamingInfo_.source.type == SourceType::Media ||
        (streamingInfo_.source.type == SourceType::None && sourceConfig_.type == SourceType::Media);

    const bool hasPlayPause = videoController_->isMediaActive();
    const bool hasSeek = mediaMode && mediaInfo_.seekable;
    const bool hasAudio = mediaMode && mediaInfo_.hasAudio;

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
}

void VideoWindow::updateFullscreenBar()
{
    assert(videoController_ && fullscreenBar_);

    const bool mediaMode =
        streamingInfo_.source.type == SourceType::Media ||
        (streamingInfo_.source.type == SourceType::None && sourceConfig_.type == SourceType::Media);

    const bool cameraMode = streamingInfo_.source.type == SourceType::Camera ||
                            (streamingInfo_.source.type == SourceType::None &&
                             sourceConfig_.type == SourceType::Camera);

    const bool hasPlayPause = videoController_->isMediaActive();
    const bool hasSeek = mediaMode && mediaInfo_.seekable;
    const bool hasAudio = mediaMode && mediaInfo_.hasAudio;

    // Camera controls are only relevant for live camera sources.
    fullscreenBar_->cameraSelector()->setVisible(cameraMode);

    // Media playback controls are only available for media sources.
    fullscreenBar_->playPauseButton()->setVisible(mediaMode);
    fullscreenBar_->positionLabel()->setVisible(mediaMode);
    fullscreenBar_->durationLabel()->setVisible(mediaMode);
    fullscreenBar_->playbackSlider()->setVisible(mediaMode);
    fullscreenBar_->volumeController()->setControlsVisible(mediaMode);

    // Seeking controls remain visible but are disabled when seeking
    // is not supported by the current media.
    fullscreenBar_->playPauseButton()->setEnabled(hasPlayPause);
    fullscreenBar_->positionLabel()->setEnabled(hasSeek);
    fullscreenBar_->durationLabel()->setEnabled(hasSeek);
    fullscreenBar_->playbackSlider()->setEnabled(hasSeek);

    // Volume controls remain visible for media sources but are disabled
    // when the current media has no audio track.
    fullscreenBar_->volumeController()->setControlsEnabled(hasAudio);
}

void VideoWindow::stepPlayback(qint64 deltaMs)
{
    assert(videoController_);

    if (!videoController_->isMediaActive() || !mediaInfo_.seekable)
        return;

    const qint64 newPositionMs =
        std::clamp(videoController_->positionMs() + deltaMs, 0LL, videoController_->durationMs());

    videoController_->seek(newPositionMs);

    // Display the requested seek position immediately to provide
    // responsive user feedback. The actual playback position is
    // updated asynchronously by the media backend.
    imageViewer_->showNotification(
        QStringLiteral("%1 / %2").arg(time_utils::formatDuration(newPositionMs),
                                      time_utils::formatDuration(videoController_->durationMs())));
}

void VideoWindow::stepVolume(int deltaPercent)
{
    assert(videoController_);

    if (!mediaInfo_.hasAudio)
        return;

    const int volumePercent = qRound(videoController_->volume() * 100.f);

    const int newVolumePercent = std::clamp(volumePercent + deltaPercent, 0, 100);

    if (newVolumePercent == volumePercent)
    {
        imageViewer_->showNotification(tr("Volume %1%").arg(volumePercent));
        return;
    }

    videoController_->setVolume(static_cast<float>(newVolumePercent) / 100.f);
}

void VideoWindow::onVolumeChanged(float volume)
{
    assert(volumeSlider_ && fullscreenBar_ && volumeLabel_);
    assert(volume >= 0.f && volume <= 1.f);

    const int percent = qRound(volume * 100.f);

    QSignalBlocker b1(volumeSlider_);
    QSignalBlocker b2(fullscreenBar_->volumeController());

    volumeSlider_->setValue(percent);
    fullscreenBar_->volumeController()->setVolume(percent);

    volumeLabel_->setText(QString("%1%").arg(percent));

    updateVolumeIcon(percent, videoController_->isMuted());

    if (!videoController_->isMuted())
        imageViewer_->showNotification(tr("Volume %1%").arg(percent));

    saveAudioSettingsTimer_.start(kSaveAudioSettingsDelayMs);
}

void VideoWindow::onMutedChanged(bool muted)
{
    assert(fullscreenBar_ && videoController_);

    fullscreenBar_->volumeController()->setMuted(muted);

    const int volume = qRound(videoController_->volume() * 100.f);

    updateVolumeIcon(volume, muted);

    imageViewer_->showNotification(muted ? tr("Muted") : tr("Unmuted"));

    saveAudioSettingsTimer_.start(kSaveAudioSettingsDelayMs);
}

void VideoWindow::onPlaybackStateChanged(QMediaPlayer::PlaybackState state)
{
    assert(imageViewer_);

    switch (state)
    {
        case QMediaPlayer::PlayingState:
            imageViewer_->showNotification(tr("Play"));
            break;

        case QMediaPlayer::PausedState:
            imageViewer_->showNotification(tr("Pause"));
            break;

        case QMediaPlayer::StoppedState:
            break;
    }
}

#ifdef FLUVEL_USE_FFMPEG

void VideoWindow::connectFrameToCapture()
{
    disconnect(frameToCaptureConnection_);

    frameToCaptureConnection_ =
        connect(videoController_, &VideoController::displayFrameReady, this,
                [this](const DisplayFrame& displayFrame)
                {
                    if (!captureController_->isAcceptingFrames())
                        return;

                    VideoFrame videoFrame;
                    videoFrame.image = displayFrame.image;
                    videoFrame.presentationTimestampNs = displayFrame.receiveTimestampNs;

                    frame_rendering_utils::drawLayers(videoFrame.image, displayFrame.layers);

                    captureController_->submitFrame(videoFrame);
                });
}

void VideoWindow::onToggleRecording()
{
    if (captureController_->isRecording())
        captureController_->stopRecording();
    else
        captureController_->startRecording();
}

#endif

} // namespace fluvel
