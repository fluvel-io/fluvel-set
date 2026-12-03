// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_window.hpp"
#include "animated_push_button.hpp"
#include "application_settings.hpp"
#include "autofit_behavior.hpp"
#include "camera_source_panel.hpp"
#include "configuration_actions_widget.hpp"
#include "display_settings_widget.hpp"
#include "drag_drop_behavior.hpp"
#include "frame_rendering_utils.hpp"
#include "fullscreen_behavior.hpp"
#include "fullscreen_video_control_bar.hpp"
#include "icon_loader.hpp"
#include "interaction_set.hpp"
#include "media_source_panel.hpp"
#include "pan_behavior.hpp"
#include "pixel_info_behavior.hpp"
#include "preferences_dialog.hpp"
#include "qcolor_utils.hpp"
#include "qimage_utils.hpp"
#include "video_controller.hpp"
#include "video_format_utils.hpp"
#include "video_settings_dialog.hpp"
#include "video_types.hpp"

#include "capture_controller.hpp"
#include "capture_controls_widget.hpp"
#include "capture_status_presenter.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStackedLayout>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace
{
constexpr auto kLastSourceTypeKey = "sources/last_type";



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
    setupWindow();
    restoreSettings();

    createUi();
    setupView();
    setupController();
    setupLayout();

    cameraPanel_->bind(videoController_, fullscreenBar_->cameraSelector());
    mediaPanel_->bind(videoController_, fullscreenBar_, this);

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

    cameraPanel_ = new CameraSourcePanel(this);

    mediaPanel_ = new MediaSourcePanel(this);

    sourceTypeCombo_ = new QComboBox(this);
    sourceTypeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    sourceTypeCombo_->addItem(cameraPanel_->icon(), cameraPanel_->label(),
                              QVariant::fromValue(cameraPanel_->type()));
    sourceTypeCombo_->addItem(mediaPanel_->icon(), mediaPanel_->label(),
                              QVariant::fromValue(mediaPanel_->type()));
    sourceTypeCombo_->setToolTip(tr("Select a camera, video file, or network stream."));

    auto* sourceTypeLayout = new QHBoxLayout;
    sourceTypeLayout->setContentsMargins(0, 0, 0, 0);
    sourceTypeLayout->addWidget(sourceTypeLabel_);
    sourceTypeLayout->addWidget(sourceTypeCombo_);
    sourceTypeWidget_ = new QWidget;
    sourceTypeWidget_->setLayout(sourceTypeLayout);

    sourceConfigStack_ = new QStackedLayout;
    sourceConfigStack_->setContentsMargins(0, 0, 0, 0);

    sourceConfigStack_->addWidget(cameraPanel_->configWidget());
    sourceConfigStack_->addWidget(mediaPanel_->configWidget());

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
    imageLayout->addWidget(mediaPanel_->controlsWidget());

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

    connect(cameraPanel_, &VideoSourcePanel::configChanged, this,
            [this]
            {
                updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());
                updateApplyButton();
            });

    connect(cameraPanel_, &VideoSourcePanel::applyRequested, this,
            [this]
            {
                updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());

                if (hasPendingConfiguration())
                    onApplySelection();
            });

    connect(mediaPanel_, &VideoSourcePanel::configChanged, this,
            [this]
            {
                updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());
                updateActionBar();
            });

    connect(mediaPanel_, &VideoSourcePanel::startRequested, this, &VideoWindow::onMediaStartRequested);

    connect(mediaPanel_, &VideoSourcePanel::infoChanged, this,
            [this]
            {
                refreshUi();
                updateWindowTitle();
            });

    connect(mediaPanel_, &VideoSourcePanel::notificationRequested, imageViewer_,
            &ImageViewerWidget::showNotification);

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
    connect(imageViewer_, &ImageViewerWidget::imageDropped, mediaPanel_,
            &MediaSourcePanel::openMediaFile);

    // --- Streaming events ---

    connect(videoController_, &VideoController::streamingStarting, this,
            &VideoWindow::onStreamingStarting);

    connect(videoController_, &VideoController::streamingStarted, this,
            &VideoWindow::onStreamingStarted);

    connect(videoController_, &VideoController::streamingStopped, this,
            &VideoWindow::onStreamingStopped);

    connect(videoController_, &VideoController::cameraError, this, &VideoWindow::onCameraError);
    connect(videoController_, &VideoController::mediaPlayerError, this,
            &VideoWindow::onMediaPlayerError);

    connect(videoController_, &VideoController::streamingLost, this, &VideoWindow::onStreamingLost);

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

    mediaPanel_->connectController();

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

    connect(fullscreenBar_->mirrorButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setMirrorModeEnabled);

    connect(fullscreenBar_->smoothButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setSmoothDisplayEnabled);

    connect(fullscreenBar_->overlayButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setAlgorithmOverlayEnabled);

    connect(&shortcutManager_, &VideoShortcutManager::playPauseRequested, mediaPanel_,
            &MediaSourcePanel::togglePause);

    connect(&shortcutManager_, &VideoShortcutManager::toggleMuteRequested, mediaPanel_,
            &MediaSourcePanel::toggleMute);

    connect(&shortcutManager_, &VideoShortcutManager::seekRequested, mediaPanel_,
            &MediaSourcePanel::stepPlayback);

    connect(&shortcutManager_, &VideoShortcutManager::volumeRequested, mediaPanel_,
            &MediaSourcePanel::stepVolume);

    connect(&shortcutManager_, &VideoShortcutManager::toggleFullscreenRequested, this,
            &VideoWindow::toggleFullscreen);

    connect(&shortcutManager_, &VideoShortcutManager::escapeRequested, this,
            &VideoWindow::leaveFullscreen);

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

    mediaPanel_->applyInitialAudioSettings();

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
    assert(sourceTypeCombo_);

    const bool cameraMode = (sourceConfig_.type == SourceType::Camera);

    sourceConfigStack_->setCurrentWidget(cameraMode ? cameraPanel_->configWidget()
                                                    : mediaPanel_->configWidget());
}

void VideoWindow::updateSourceConfigFromUi(int sourceTypeComboIndex)
{
    sourceConfig_ = {};

    sourceConfig_.type = sourceTypeCombo_->itemData(sourceTypeComboIndex).value<SourceType>();

    switch (sourceConfig_.type)
    {
        case SourceType::Camera:
            sourceConfig_ = cameraPanel_->config();
            return;

        case SourceType::Media:
            sourceConfig_ = mediaPanel_->config();
            return;

        case SourceType::None:
            return;
    }

    std::unreachable();
}

void VideoWindow::onToggleStreaming()
{
    assert(videoController_);

    if (restartPending_)
        return;

    if (videoController_->isStreaming())
        stopSource();
    else
        startSource();
}

void VideoWindow::onMediaStartRequested()
{
    assert(videoController_ && sourceTypeCombo_);

    const int index = sourceTypeCombo_->findData(QVariant::fromValue(SourceType::Media));
    sourceTypeCombo_->setCurrentIndex(index);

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

    cameraPanel_->save();
    mediaPanel_->save();

    QSettings settings;

    settings.setValue("ui_geometry/camera_window", saveGeometry());

    emit videoWindowClosed();
    QMainWindow::closeEvent(event);
}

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

void VideoWindow::startSource()
{
    assert(videoController_ && sourceTypeCombo_);

    updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());

    if (!canStartSource())
        return;

    streamingInfo_ = {};
    mediaPanel_->resetInfo();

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
        cameraPanel_->onStreamingStarted(info);
    else if (info.source.type == SourceType::Media)
        mediaPanel_->onStreamingStarted(info);

    if (!restartPending_)
    {
        showPlaceholder(false);
        framesToView_ = true;
    }

    refreshUi();

    updateWindowTitle();

    if (info.source.type == SourceType::Camera)
        cameraPanel_->save();

    if (streamingInfo_.source.type == SourceType::Camera)
        imageViewer_->showNotification(tr("Started"));

    switch (info.source.type)
    {
        case SourceType::Camera:
            statusBar()->showMessage(cameraPanel_->startedMessage(info), 5000);
            break;

        case SourceType::Media:
            statusBar()->showMessage(mediaPanel_->startedMessage(info), 5000);
            break;

        case SourceType::None:
            break;
    }

    restartPending_ = false;
}

QString VideoWindow::sourceTitle(const StreamingInfo& info) const
{
    QString title;

    if (info.source.type == SourceType::Camera)
    {
        title = cameraPanel_->title(info);
    }
    else if (info.source.type == SourceType::Media)
    {
        title = mediaPanel_->title(info);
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

    cameraPanel_->onStreamingStopped();
    mediaPanel_->onStreamingStopped();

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

    cameraPanel_->onSourceFailed(errorInfo.sourceInfo);

    refreshUi();
}

void VideoWindow::onMediaPlayerError(const MediaPlayerErrorInfo& errorInfo)
{
    assert(imageViewer_ && fullscreenBar_);

    if (!mediaPanel_->shouldShowError(errorInfo))
        return;

    restartPending_ = false;

    framesToView_ = false;
    showPlaceholder(true);

    QString message =
        tr("Source: %1\n\n%2").arg(errorInfo.sourceInfo.media.description, errorInfo.errorString);

    QMessageBox::warning(this, tr("Media error"), message);

    refreshUi();

    mediaPanel_->onSourceFailed(errorInfo.sourceInfo);
}

void VideoWindow::onStartupTimeout(const SourceInfo& sourceInfo, double timeoutSec)
{
    QMessageBox::warning(this, tr("Source startup failed"),
                         tr("The source did not produce a valid frame within %1 seconds.\n"
                            "The source may be unavailable or not responding.")
                             .arg(timeoutSec, 0, 'f', 1));

    if (sourceInfo.type == SourceType::Camera)
        cameraPanel_->onSourceFailed(sourceInfo);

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
        cameraPanel_->onSourceFailed(streamingInfo.source);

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
            return cameraPanel_->canStart();

        case SourceType::Media:
            return mediaPanel_->canStart();

        case SourceType::None:
            return false;
    }

    return false;
}

void VideoWindow::updateStreamingButton()
{
    assert(videoController_ && toggleStreamingButton_);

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

    cameraPanel_->refresh();
    updateActionBar();
    updateFullscreenBar();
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

QString VideoWindow::buildSourceTitle() const
{
    return sourceTitle(streamingInfo_);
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
    else if (mediaPanel_->frameRateHint() > 0.0)
    {
        title += QString(" @%1").arg(mediaPanel_->frameRateHint(), 0, 'f', 0);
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
    mediaPanel_->controlsWidget()->hide();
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
    mediaPanel_->controlsWidget()->show();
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

void VideoWindow::updateFullscreenBar()
{
    assert(videoController_ && fullscreenBar_);

    const bool mediaMode =
        streamingInfo_.source.type == SourceType::Media ||
        (streamingInfo_.source.type == SourceType::None && sourceConfig_.type == SourceType::Media);

    const bool cameraMode = streamingInfo_.source.type == SourceType::Camera ||
                            (streamingInfo_.source.type == SourceType::None &&
                             sourceConfig_.type == SourceType::Camera);

    // Camera controls are only relevant for live camera sources.
    fullscreenBar_->cameraSelector()->setVisible(cameraMode);

    // Playback controls, under the viewer and in the fullscreen bar.
    mediaPanel_->updateControls(mediaMode);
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
