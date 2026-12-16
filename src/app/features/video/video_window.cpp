// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_window.hpp"
#include "animated_push_button.hpp"
#include "application_settings.hpp"
#include "audio_volume_controller.hpp"
#include "autofit_behavior.hpp"
#include "configuration_actions_widget.hpp"
#include "display_settings_widget.hpp"
#include "drag_drop_behavior.hpp"
#include "frame_rendering_utils.hpp"
#include "fullscreen_behavior.hpp"
#include "fullscreen_video_control_bar.hpp"
#include "resume_prompt_widget.hpp"
#include "icon_loader.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"
#include "pixel_info_behavior.hpp"
#include "preferences_dialog.hpp"
#include "qcolor_utils.hpp"
#include "qimage_utils.hpp"
#include "timeline_slider.hpp"
#include "video_controller.hpp"
#include "video_format_utils.hpp"
#include "video_settings_dialog.hpp"
#include "video_source_panel.hpp"
#include "video_types.hpp"

#include "capture_controls_widget.hpp"
#include "capture_status_presenter.hpp"
#include "recording_controller.hpp"
#include "snapshot_controller.hpp"

#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
#include "camera_source_panel.hpp"
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
#include "media_source_panel.hpp"
#else
#include "clickable_label.hpp"
#endif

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
    startCancelTimer_.setSingleShot(true);
    startCancelTimer_.setInterval(2000);

    connect(&startCancelTimer_, &QTimer::timeout, this,
            [this]
            {
                startCancellable_ = true;
                refreshUi();
            });

    setupWindow();
    restoreSettings();

    createUi();
    setupView();
    setupController();
    setupLayout();

    bindSourcePanels();

    applyInitialSettings();
    setupConnections();
}

void VideoWindow::createSourcePanels()
{
    // The only place that knows which sources are built.
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    cameraPanel_ = new CameraSourcePanel(this);
    panels_.append(cameraPanel_);
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    mediaPanel_ = new MediaSourcePanel(this);
    panels_.append(mediaPanel_);
#endif
}

void VideoWindow::bindSourcePanels()
{
#ifdef FLUVEL_ENABLE_CAMERA_SOURCE
    cameraPanel_->bind(videoController_);
#endif

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    mediaPanel_->bind(videoController_, this);
#endif
}

VideoSourcePanel* VideoWindow::panelFor(SourceType type) const
{
    for (VideoSourcePanel* panel : panels_)
    {
        if (panel->type() == type)
            return panel;
    }

    return nullptr;
}

VideoSourcePanel* VideoWindow::activePanel() const
{
    return panelFor(sourceConfig_.type);
}

void VideoWindow::setPanelControlsVisible(bool visible)
{
    for (VideoSourcePanel* panel : std::as_const(panels_))
    {
        if (QWidget* controls = panel->controlsWidget())
            controls->setVisible(visible);
    }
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

    createSourcePanels();

    sourceTypeCombo_ = new QComboBox(this);
    sourceTypeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    for (VideoSourcePanel* panel : std::as_const(panels_))
        sourceTypeCombo_->addItem(panel->icon(), panel->label(),
                                  QVariant::fromValue(panel->type()));

    sourceTypeCombo_->setToolTip(tr("Select a camera, video file, or network stream."));

    auto* sourceTypeLayout = new QHBoxLayout;
    sourceTypeLayout->setContentsMargins(0, 0, 0, 0);
    sourceTypeLayout->addWidget(sourceTypeLabel_);
    sourceTypeLayout->addWidget(sourceTypeCombo_);
    sourceTypeWidget_ = new QWidget;
    sourceTypeWidget_->setLayout(sourceTypeLayout);

    sourceConfigStack_ = new QStackedLayout;
    sourceConfigStack_->setContentsMargins(0, 0, 0, 0);

    for (VideoSourcePanel* panel : std::as_const(panels_))
        sourceConfigStack_->addWidget(panel->configWidget());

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

    snapshotController_ = new SnapshotController(this);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    recordingController_ = new RecordingController(this);
#endif

    // The capture controller does not read the application settings itself:
    // it receives the preferences now and whenever they change.
    {
        auto& settings = ApplicationSettings::instance();

        snapshotController_->setSnapshotPreferences(settings.snapshotPreferences());

        connect(&settings, &ApplicationSettings::snapshotPreferencesChanged, snapshotController_,
                &SnapshotController::setSnapshotPreferences);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
        recordingController_->setVideoRecordingPreferences(settings.videoRecordingPreferences());
        recordingController_->setRecordingBufferSettings(settings.recordingBufferSettings());

        connect(&settings, &ApplicationSettings::videoRecordingPreferencesChanged,
                recordingController_, &RecordingController::setVideoRecordingPreferences);

        connect(&settings, &ApplicationSettings::recordingBufferSettingsChanged, recordingController_,
                &RecordingController::setRecordingBufferSettings);
#endif
    }
    captureWidget_ = new CaptureControlsWidget(central_);
    captureWidget_->setSnapshotController(snapshotController_);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    captureWidget_->setRecordingController(recordingController_);
#endif

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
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
#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    // Only the media source opens a dropped video file.
    interaction->addBehavior(std::make_unique<DragDropBehavior>(
        DragDropContent::Videos, tr("Drop a video here\n\nor click Open...")));
#endif
    imageViewer_->setInteraction(interaction.release());

    const auto& config = ApplicationSettings::instance().videoSettings();
    fullscreenBar_ = new FullscreenVideoControlBar(config.display, imageViewer_);
    fullscreenBar_->hide();

    for (VideoSourcePanel* panel : std::as_const(panels_))
        fullscreenBar_->addSourceControls(panel->fullscreenControls());

    fullscreenBar_->startStopButton()->setIcon(startIconLight_);

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    resumePrompt_ = new ResumePromptWidget(imageViewer_);
    mediaPanel_->setFullscreenResumePrompt(resumePrompt_);
#endif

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
    for (VideoSourcePanel* panel : std::as_const(panels_))
    {
        if (QWidget* controls = panel->controlsWidget())
            imageLayout->addWidget(controls);
    }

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

    for (VideoSourcePanel* panel : std::as_const(panels_))
    {
        connect(panel, &VideoSourcePanel::configChanged, this,
                [this]
                {
                    updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());
                    updateActionBar();
                });

        connect(panel, &VideoSourcePanel::applyRequested, this,
                [this]
                {
                    updateSourceConfigFromUi(sourceTypeCombo_->currentIndex());

                    if (hasPendingConfiguration())
                        onApplySelection();
                });

        connect(panel, &VideoSourcePanel::startRequested, this,
                [this, panel]
                {
                    onSourceStartRequested(panel->type());
                });

        connect(panel, &VideoSourcePanel::infoChanged, this,
                [this]
                {
                    refreshUi();
                    updateWindowTitle();
                });

        connect(panel, &VideoSourcePanel::notificationRequested, imageViewer_,
                &ImageViewerWidget::showNotification);
    }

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

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    // Load a video dropped onto the viewer.
    connect(imageViewer_, &ImageViewerWidget::imageDropped, mediaPanel_,
            &MediaSourcePanel::openMediaFile);
#endif

    // --- Streaming events ---

    connect(videoController_, &VideoController::streamingStarting, this,
            &VideoWindow::onStreamingStarting);

    connect(videoController_, &VideoController::streamingStarted, this,
            &VideoWindow::onStreamingStarted);

    connect(videoController_, &VideoController::streamingStopped, this,
            &VideoWindow::onStreamingStopped);

    connect(videoController_, &VideoController::sourceError, this, &VideoWindow::onSourceError);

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

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    mediaPanel_->connectController();
#endif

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

    // A source can show or hide controls while the bar is visible: keep the bar at the bottom.
    connect(fullscreenBar_, &FullscreenVideoControlBar::sizeHintChanged, this,
            [this]
            {
                if (isFullScreen_ && fullscreenBar_->isVisible())
                    positionFullscreenBar();
            });

    connect(fullscreenBar_->startStopButton(), &QPushButton::clicked, this,
            &VideoWindow::onToggleStreaming);

    connect(fullscreenBar_->mirrorButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setMirrorModeEnabled);

    connect(fullscreenBar_->smoothButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setSmoothDisplayEnabled);

    connect(fullscreenBar_->overlayButton(), &QToolButton::toggled, displayBar_,
            &DisplaySettingsWidget::setAlgorithmOverlayEnabled);

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    connect(&shortcutManager_, &VideoShortcutManager::playPauseRequested, mediaPanel_,
            &MediaSourcePanel::togglePause);

    connect(&shortcutManager_, &VideoShortcutManager::toggleMuteRequested, mediaPanel_,
            &MediaSourcePanel::toggleMute);

    connect(&shortcutManager_, &VideoShortcutManager::seekRequested, mediaPanel_,
            &MediaSourcePanel::stepPlayback);

    connect(&shortcutManager_, &VideoShortcutManager::volumeRequested, mediaPanel_,
            &MediaSourcePanel::stepVolume);
#endif

    connect(&shortcutManager_, &VideoShortcutManager::toggleFullscreenRequested, this,
            &VideoWindow::toggleFullscreen);

    connect(&shortcutManager_, &VideoShortcutManager::escapeRequested, this,
            &VideoWindow::leaveFullscreen);

    connect(videoController_, &VideoController::streamingStarted, snapshotController_,
            [this]
            {
                snapshotController_->setStreaming(true);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
                recordingController_->setStreaming(true);
#endif
            });

    connect(videoController_, &VideoController::streamingStopped, snapshotController_,
            [this]
            {
                snapshotController_->setStreaming(false);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
                recordingController_->setStreaming(false);
#endif
            });

    connect(videoController_, &VideoController::streamingLost, snapshotController_,
            [this]
            {
                snapshotController_->setStreaming(false);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
                recordingController_->setStreaming(false);
#endif
            });

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    connectFrameToCapture();

#endif

    // Reports recording and snapshot events (status bar, message boxes).
    auto* capturePresenter = new CaptureStatusPresenter(this, snapshotController_);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    capturePresenter->setRecordingController(recordingController_);
#endif

    connect(snapshotController_, &SnapshotController::snapshotRequested, this,
            [this]
            {
                const DisplayFrame frame = imageViewer_->displayFrame();

                if (frame.image.isNull())
                {
                    snapshotController_->saveSnapshot({});
                    return;
                }

                if (snapshotController_->saveMaskWithSnapshot())
                {
                    // The mask and the contours drawn on the image must come from the
                    // same state of the algorithm, which keeps evolving while we wait:
                    // the processing thread gives both (see segmentationReady below).
                    pendingSnapshotImage_ = frame.image;
                    videoController_->requestSegmentation();
                    return;
                }

                QImage image = frame.image;

                frame_rendering_utils::drawLayers(image, frame.layers);

                snapshotController_->saveSnapshot(image);
            });

    connect(videoController_, &VideoController::segmentationReady, this,
            [this](const QImage& mask, const QVector<PointLayer>& layers)
            {
                QImage image = std::move(pendingSnapshotImage_);
                pendingSnapshotImage_ = QImage();

                if (image.isNull())
                    return; // not asked for by a snapshot

                if (mask.isNull())
                {
                    emit snapshotController_->snapshotError(tr("No segmentation available."));
                    return;
                }

                frame_rendering_utils::drawLayers(image, layers);

                snapshotController_->saveSnapshot(image, mask);
            });
}

void VideoWindow::applyInitialSettings()
{
    assert(imageViewer_ && displayBar_);

    const auto& app = ApplicationSettings::instance();

    imageViewer_->applyViewConfig(viewForSource(app.videoSettings().display.view));

    bool preprocessing = app.videoSettings().compute.downscale.downscaleEnabled ||
                         app.videoSettings().compute.temporalFilteringEnabled;

    displayBar_->updateBackgroundAvailability(preprocessing);

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    mediaPanel_->applyInitialAudioSettings();
#endif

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
                imageViewer_->applyViewConfig(viewForSource(display.view));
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

    if (VideoSourcePanel* panel = activePanel())
        sourceConfigStack_->setCurrentWidget(panel->configWidget());
}

void VideoWindow::updateSourceConfigFromUi(int sourceTypeComboIndex)
{
    sourceConfig_ = {};

    sourceConfig_.type = sourceTypeCombo_->itemData(sourceTypeComboIndex).value<SourceType>();

    if (const VideoSourcePanel* panel = activePanel())
        sourceConfig_ = panel->config();
}

void VideoWindow::onToggleStreaming()
{
    assert(videoController_);

    if (restartPending_)
        return;

    // While starting, ignored until the startup can be cancelled: the full screen button
    // is not greyed for such a short state.
    if (videoController_->streamingState() == StreamingState::Starting && !startCancellable_)
        return;

    if (videoController_->streamingState() == StreamingState::Stopped)
        startSource();
    else
        stopSource();
}

void VideoWindow::onSourceStartRequested(SourceType type)
{
    assert(videoController_ && sourceTypeCombo_);

    sourceTypeCombo_->setCurrentIndex(sourceTypeCombo_->findData(QVariant::fromValue(type)));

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

    for (VideoSourcePanel* panel : std::as_const(panels_))
        panel->save();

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
    // The first frames of a source are shown as they come, before its stream is
    // established.
    if (!framesToView_ && videoController_->streamingState() == StreamingState::Starting)
    {
        showPlaceholder(false);
        framesToView_ = true;
    }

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

    if (VideoSourcePanel* panel = activePanel())
        panel->onSourceStarting();

    videoController_->start(sourceConfig_);
}

void VideoWindow::stopSource()
{
    assert(videoController_);

    videoController_->stop();
}

void VideoWindow::onStreamingStarting()
{
    startCancellable_ = false;
    startCancelTimer_.start();

    refreshUi();
}

void VideoWindow::onStreamingStarted(const StreamingInfo& info)
{
    assert(imageViewer_);

    startCancelTimer_.stop();
    startCancellable_ = false;

    streamingInfo_ = info;

    VideoSourcePanel* panel = panelFor(info.source.type);

    if (panel)
        panel->onStreamingStarted(info);

    if (!restartPending_)
    {
        showPlaceholder(false);
        framesToView_ = true;
    }

    refreshUi();

    updateWindowTitle();

    if (panel)
        panel->save();

    if (streamingInfo_.source.type == SourceType::Camera)
        imageViewer_->showNotification(tr("Started"));

    if (panel)
        statusBar()->showMessage(panel->startedMessage(info), 5000);

    restartPending_ = false;
}

QString VideoWindow::sourceTitle(const StreamingInfo& info) const
{
    QString title;

    if (const VideoSourcePanel* panel = panelFor(info.source.type))
        title = panel->title(info);

    if (title.isEmpty())
        title = tr("Video");

    appendStreamingInfo(title, info);

    return title;
}

void VideoWindow::onStreamingStopped()
{
    assert(imageViewer_);

    startCancelTimer_.stop();
    startCancellable_ = false;

    streamingInfo_ = {};

    for (VideoSourcePanel* panel : std::as_const(panels_))
        panel->onStreamingStopped();

    if (restartPending_)
    {
        // Restarted once: a startup which fails must not start again.
        restartPending_ = false;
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

void VideoWindow::onSourceError(const SourceErrorInfo& errorInfo)
{
    assert(imageViewer_);

    VideoSourcePanel* panel = panelFor(errorInfo.sourceInfo.type);

    if (!panel || !panel->shouldReportError(errorInfo))
        return;

    restartPending_ = false;

    framesToView_ = false;
    showPlaceholder(true);

    const QString message =
        tr("Source: %1\n\n%2").arg(errorInfo.sourceInfo.description(), errorInfo.errorString);

    QMessageBox::warning(this, panel->errorTitle(), message);

    panel->onSourceFailed(errorInfo.sourceInfo);

    refreshUi();
}

void VideoWindow::onStartupTimeout(const SourceInfo& sourceInfo, double timeoutSec)
{
    QMessageBox::warning(this, tr("Source startup failed"),
                         tr("No stable stream was obtained within %1 seconds.\n"
                            "The source may be unavailable or not responding.")
                             .arg(timeoutSec, 0, 'f', 1));

    if (VideoSourcePanel* panel = panelFor(sourceInfo.type))
        panel->onSourceFailed(sourceInfo);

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

    if (VideoSourcePanel* panel = panelFor(streamingInfo.source.type))
        panel->onSourceFailed(streamingInfo.source);

    refreshUi();
}

void VideoWindow::updateActionBar()
{
    updateStreamingButton();
    updateApplyButton();
}

bool VideoWindow::canStartSource() const
{
    const VideoSourcePanel* panel = activePanel();

    return panel && panel->canStart();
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
            if (startCancellable_)
            {
                toggleStreamingButton_->setEnabled(true);
                toggleStreamingButton_->setText(tr("Stop"));
                toggleStreamingButton_->setToolTip(tr("Stop active source."));
                toggleStreamingButton_->setAnimatedIcon(stopIcon_);

                fullscreenBar_->startStopButton()->setAnimatedIcon(stopIconLight_,
                                                                   TransitionDirection::Right);
                break;
            }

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

    for (VideoSourcePanel* panel : std::as_const(panels_))
        panel->refresh();

    updateActionBar();
    updateFullscreenBar();

    updateMirrorAvailability();
}

void VideoWindow::loadLastSourceType()
{
    if (panels_.isEmpty())
        return;

    QSettings settings;

    const int value =
        settings.value(kLastSourceTypeKey, static_cast<int>(SourceType::Camera)).toInt();

    // A source that is not built in this configuration falls back to the first one.
    int index = sourceTypeCombo_->findData(QVariant::fromValue(static_cast<SourceType>(value)));

    if (index < 0)
        index = 0;

    QSignalBlocker blocker(sourceTypeCombo_);

    sourceTypeCombo_->setCurrentIndex(index);

    sourceConfig_.type = sourceTypeCombo_->itemData(index).value<SourceType>();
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
    const VideoSourcePanel* panel = panelFor(info.source.type);
    const QString format =
        video_utils::streamFormatText(info, panel ? panel->frameRateHint() : 0.0);

    if (!format.isEmpty())
        title += " - " + format;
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
    setPanelControlsVisible(false);
    displayBar_->hide();
    statusBar()->hide();

    showFullScreen();

    positionFullscreenBar();

    isFullScreen_ = true;

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    mediaPanel_->setFullscreen(true);
#endif
}

void VideoWindow::leaveFullscreen()
{
    fullscreenBar_->hide();
    imageViewer_->leaveFullscreenMode();

    showNormal();

    controlBar_->show();
    setPanelControlsVisible(true);
    displayBar_->show();
    statusBar()->show();

    isFullScreen_ = false;

#ifdef FLUVEL_ENABLE_MEDIA_SOURCE
    mediaPanel_->setFullscreen(false);
#endif
}

void VideoWindow::positionFullscreenBar()
{
    constexpr int kBottomMargin{12};

    fullscreenBar_->refreshLayout();

    const QSize size = fullscreenBar_->size();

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

    for (const VideoSourcePanel* panel : std::as_const(panels_))
    {
        if (panel->hasOpenPopup())
            return;
    }

    showAnimation_->stop();
    hideAnimation_->stop();

    hideAnimation_->start();
}

void VideoWindow::updateFullscreenBar()
{
    assert(videoController_ && fullscreenBar_);

    // The panel of the streaming source, or of the selected one when nothing is streaming.
    const SourceType activeType = activeSourceType();

    for (VideoSourcePanel* panel : std::as_const(panels_))
        panel->updateControls(panel->type() == activeType);
}

SourceType VideoWindow::activeSourceType() const
{
    return streamingInfo_.source.type != SourceType::None ? streamingInfo_.source.type
                                                          : sourceConfig_.type;
}

ViewConfig VideoWindow::viewForSource(ViewConfig view) const
{
    if (!mirrorAvailable_)
        view.mirrorMode = false;

    return view;
}

void VideoWindow::updateMirrorAvailability()
{
    assert(imageViewer_ && displayBar_ && fullscreenBar_);

    const bool available = activeSourceType() == SourceType::Camera;

    if (available == mirrorAvailable_)
        return;

    mirrorAvailable_ = available;

    displayBar_->setMirrorModeAvailable(available);
    fullscreenBar_->mirrorButton()->setVisible(available);

    // The source changed, not the option of the user: no notification.
    imageViewer_->applyViewConfig(
        viewForSource(ApplicationSettings::instance().videoSettings().display.view), false);
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void VideoWindow::connectFrameToCapture()
{
    disconnect(frameToCaptureConnection_);

    frameToCaptureConnection_ =
        connect(videoController_, &VideoController::displayFrameReady, this,
                [this](const DisplayFrame& displayFrame)
                {
                    if (!recordingController_->isAcceptingFrames())
                        return;

                    VideoFrame videoFrame;
                    videoFrame.image = displayFrame.image;
                    videoFrame.presentationTimestampNs = displayFrame.receiveTimestampNs;

                    frame_rendering_utils::drawLayers(videoFrame.image, displayFrame.layers);

                    recordingController_->submitFrame(videoFrame);
                });
}

void VideoWindow::onToggleRecording()
{
    if (recordingController_->isRecording())
        recordingController_->stopRecording();
    else
        recordingController_->startRecording();
}

#endif

} // namespace fluvel
