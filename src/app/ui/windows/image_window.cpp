// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "image_window.hpp"

#include "about_dialog.hpp"
#include "application_settings.hpp"
#include "preferences_dialog.hpp"
#include "settings_dialog.hpp"

#include "animated_push_button.hpp"
#include "configuration_actions_widget.hpp"
#include "display_settings_widget.hpp"
#include "fullscreen_image_control_bar.hpp"
#include "icon_loader.hpp"

#include "autofit_behavior.hpp"
#include "drag_drop_behavior.hpp"
#include "fullscreen_behavior.hpp"
#include "image_viewer_widget.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"
#include "pixel_info_behavior.hpp"
#include "recent_files_menu.hpp"

#include "capture_controller.hpp"
#include "capture_controls_widget.hpp"
#include "capture_status_presenter.hpp"

#include "frame_rendering_utils.hpp"

#include "file_utils.hpp"
#include "image_controller.hpp"

#ifdef FLUVEL_ENABLE_DICOM
#include "dicom_loader.hpp"
#endif

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QSettings>
#include <QShowEvent>
#include <QStatusBar>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>

#include <cassert>

static constexpr int kControlSpacing{6};

namespace fluvel
{

ImageWindow::ImageWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setupUi();
    setupActions();
    setupMenus();
    setupControllers();
    setupChildWindows();

    applyInitialSettings();

    setupConnections();

    QSettings settings;
    lastDirectoryUsed_ = settings.value("history/last_directory", QDir().homePath()).toString();
}

void ImageWindow::setupUi()
{
    QSettings settings;

    if (settings.contains("ui_geometry/image_window"))
    {
        restoreGeometry(settings.value("ui_geometry/image_window").toByteArray());
    }
    else
    {
        resize(900, 600);
    }

    startResumeIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackStart,
                                    ":/icons/media/media-playback-start-symbolic.svg");
    restartIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaylistRepeat,
                                ":/icons/media/media-playlist-repeat-symbolic.svg");
    pauseIcon_ = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackPause,
                              ":/icons/media/media-playback-pause-symbolic.svg");

    startResumeIconFs_ =
        il::loadIcon(":/icons/media/media-playback-start-symbolic.svg", il::IconMode::Light);
    restartIconFs_ =
        il::loadIcon(":/icons/media/media-playlist-repeat-symbolic.svg", il::IconMode::Light);
    pauseIconFs_ =
        il::loadIcon(":/icons/media/media-playback-pause-symbolic.svg", il::IconMode::Light);

    restartButton_ = new AnimatedPushButton(tr("Start"));
    restartButton_->setClickAnimation(ClickAnimation::None);
    restartButton_->setToolTip(tr("Run the active contour."));
    restartButton_->setIcon(startResumeIcon_);

    togglePauseButton_ = new AnimatedPushButton(tr("Resume"));
    togglePauseButton_->setTransitionEffect(TransitionEffect::Flip);
    togglePauseButton_->setClickAnimation(ClickAnimation::None);

    togglePauseButton_->setToolTip(tr("Resume the active contour execution."));
    togglePauseButton_->setIcon(pauseIcon_);

    stepButton_ = new AnimatedPushButton(tr("Step"));
    stepButton_->setClickAnimation(ClickAnimation::None);
    stepButton_->setToolTip(tr("Advance the active contour by one iteration."));

    QIcon stepIcon = il::loadIcon(QIcon::ThemeIcon::GoNext, ":/icons/actions/go-next-symbolic.svg");
    QIcon stepIconFs = il::loadIcon(":/icons/actions/go-next-symbolic.svg", il::IconMode::Light);

    stepButton_->setIcon(stepIcon);

    stepButton_->setAutoRepeat(true);
    stepButton_->setAutoRepeatDelay(300);
    stepButton_->setAutoRepeatInterval(100);

    convergeButton_ = new AnimatedPushButton(tr("Converge"));
    convergeButton_->setClickAnimation(ClickAnimation::None);
    convergeButton_->setToolTip(tr("Run until completion without displaying intermediate steps."));

    QIcon convergeIcon = il::loadIcon(QIcon::ThemeIcon::MediaSeekForward,
                                      ":/icons/media/media-seek-forward-symbolic.svg");
    QIcon convergeIconFs =
        il::loadIcon(":/icons/media/media-seek-forward-symbolic.svg", il::IconMode::Light);

    convergeButton_->setIcon(convergeIcon);

    restartButton_->setEnabled(false);
    togglePauseButton_->setEnabled(false);
    stepButton_->setEnabled(false);
    convergeButton_->setEnabled(false);

    normalTheme_.buttons = {restartButton_, togglePauseButton_, stepButton_, convergeButton_};
    normalTheme_.showText = true;
    normalTheme_.showToolTips = true;

    const int w = AnimatedPushButton::recommendedWidth(
        *restartButton_,
        {tr("Start"), tr("Restart"), tr("Pause"), tr("Resume"), tr("Step"), tr("Converge")});

    restartButton_->setFixedWidth(w);
    togglePauseButton_->setFixedWidth(w);
    stepButton_->setFixedWidth(w);
    convergeButton_->setFixedWidth(w);

    configurationActions_ = new ConfigurationActionsWidget(this);

    // Central widget
    QWidget* central = new QWidget(this);

    captureWidget_ = new CaptureControlsWidget(central);

    // Main vertical layout
    QVBoxLayout* vLayout = new QVBoxLayout(central);
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->setSpacing(0);

    // --- Control bar ---
    controlBar_ = new QWidget(central);
    QHBoxLayout* controlLayout = new QHBoxLayout(controlBar_);
    controlLayout->setContentsMargins(8, 4, 8, 4);
    controlLayout->setSpacing(kControlSpacing);

    controlLayout->addWidget(restartButton_);
    controlLayout->addWidget(togglePauseButton_);
    controlLayout->addWidget(stepButton_);
    controlLayout->addWidget(convergeButton_);
    controlLayout->addSpacing(3 * kControlSpacing);
    controlLayout->addWidget(captureWidget_);
    controlLayout->addStretch();
    controlLayout->addWidget(configurationActions_);

    // --- Image view ---

    const auto& config = ApplicationSettings::instance().imageSettings();
    imageViewer_ = new ImageViewerWidget(config.display.view, central);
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
        DragDropContent::Images, tr("Drop an image here\n\nor choose File → Open")));
    imageViewer_->setInteraction(interaction.release());

    fullscreenBar_ = new FullscreenImageControlBar(imageViewer_);

    fullscreenTheme_.buttons = {fullscreenBar_->restartButton(), fullscreenBar_->pauseButton(),
                                fullscreenBar_->stepButton(), fullscreenBar_->convergeButton()};

    fullscreenBar_->restartButton()->setIcon(startResumeIconFs_);
    fullscreenBar_->pauseButton()->setIcon(pauseIconFs_);
    fullscreenBar_->stepButton()->setIcon(stepIconFs);
    fullscreenBar_->convergeButton()->setIcon(convergeIconFs);

    fullscreenTheme_.showText = false;
    fullscreenTheme_.showToolTips = false;

    fullscreenBar_->hide();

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

    // --- Display panel (right side) ---
    displayBar_ = new DisplaySettingsWidget(config.display, central);

    // A still image is not a live stream: no selfie mirror.
    displayBar_->setMirrorModeAvailable(false);

    // --- Main horizontal layout ---
    QHBoxLayout* contentLayout = new QHBoxLayout();
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    contentLayout->addWidget(imageViewer_, 1); // takes all the space
    contentLayout->addWidget(displayBar_, 0);  // natural width

    // Assemble the main layout
    vLayout->addWidget(controlBar_);
    vLayout->addLayout(contentLayout);

    setCentralWidget(central);

    setStatusBar(new QStatusBar(this));
    statusBar()->setStyleSheet("border: none;");
}

void ImageWindow::setupActions()
{
    ////////////////////////////////////////////////////////////////////////////////////////
    /////////////                          Create Actions                /////////////////////
    ////////////////////////////////////////////////////////////////////////////////////////

    imageSessionAct_ = new QAction(tr("&Image"), this);
    imageSessionAct_->setShortcut(tr("Ctrl+I"));

    QIcon imageIcon = il::loadIcon(":/icons/actions/image-session-symbolic.svg");

    imageSessionAct_->setIcon(imageIcon);
    imageSessionAct_->setCheckable(true);
    imageSessionAct_->setChecked(true);
    imageSessionAct_->setEnabled(true);
    imageSessionAct_->setStatusTip(tr("Switch to the image session."));

#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
    videoSessionAct_ = new QAction(tr("&Video"), this);
    videoSessionAct_->setEnabled(true);
    videoSessionAct_->setShortcut(tr("Ctrl+V"));

    QIcon videoIcon = il::loadIcon(":/icons/file/video-symbolic.svg");

    videoSessionAct_->setIcon(videoIcon);

    videoSessionAct_->setCheckable(true);
    videoSessionAct_->setChecked(false);
    videoSessionAct_->setStatusTip(tr("Open a video session."));
#endif

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
    volumeSessionAct_ = new QAction(tr("Vo&lume"), this);
    volumeSessionAct_->setShortcut(tr("Ctrl+Shift+V"));
    volumeSessionAct_->setIcon(il::loadIcon(":/icons/actions/volume-session-symbolic.svg"));
    volumeSessionAct_->setCheckable(true);
    volumeSessionAct_->setChecked(false);
    volumeSessionAct_->setStatusTip(tr("Open a volume session."));
#endif

    quitAct_ = new QAction(tr("&Quit"), this);
    quitAct_->setShortcut(QKeySequence::Quit);

    QIcon quitIcon = il::loadIcon(QIcon::ThemeIcon::ApplicationExit,
                                  ":/icons/actions/application-exit-symbolic.svg");

    quitAct_->setIcon(quitIcon);

    openAct_ = new QAction(tr("&Open..."), this);
    openAct_->setShortcut(QKeySequence::Open);
    openAct_->setStatusTip(
        tr("Supported image formats: %1").arg(file_utils::supportedImageExtensions(true)));

    QIcon openIcon =
        il::loadIcon(QIcon::ThemeIcon::DocumentOpen, ":/icons/file/document-open-symbolic.svg");

    openAct_->setIcon(openIcon);

    compareMasksAct_ = new QAction(tr("&Compare masks..."), this);
    compareMasksAct_->setStatusTip(
        tr("Compare two masks (for example a segmentation and a reference) with the Dice "
           "coefficient and the distances between their contours."));
    compareMasksAct_->setShortcut(tr("Ctrl+A"));

    QIcon measureIcon = il::loadIcon(":/icons/actions/measure-symbolic.svg");
    compareMasksAct_->setIcon(measureIcon);

    histogramAct_ = new QAction(tr("&Histogram"), this);
    histogramAct_->setStatusTip(tr("Show the histogram of the displayed image."));
    histogramAct_->setShortcut(tr("Ctrl+H"));

    QIcon histogramIcon = il::loadIcon(":/icons/actions/histogram-symbolic.svg");
    histogramAct_->setIcon(histogramIcon);

    aboutAct_ = new QAction(tr("&About"), this);
    aboutAct_->setStatusTip(tr("Application information, license and home page."));

    QIcon aboutIcon =
        il::loadIcon(QIcon::ThemeIcon::HelpAbout, ":/icons/actions/help-about-symbolic.svg");

    aboutAct_->setIcon(aboutIcon);
}

void ImageWindow::setupMenus()
{
    sessionMenu_ = new QMenu(tr("&Session"), this);
    sessionMenu_->addAction(imageSessionAct_);
#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
    sessionMenu_->addAction(videoSessionAct_);
#endif
#ifdef FLUVEL_ENABLE_VOLUME_SESSION
    sessionMenu_->addAction(volumeSessionAct_);
#endif
    sessionMenu_->addSeparator();
    sessionMenu_->addAction(quitAct_);

    fileMenu_ = new QMenu(tr("&File"), this);
    fileMenu_->addAction(openAct_);

    recentFiles_ = new RecentFilesMenu(fileMenu_, "history/recent_files", kMaxRecentFiles,
                                       tr("Clear recent files"), this);

    analysisMenu_ = new QMenu(tr("&Analysis"), this);
    analysisMenu_->addAction(compareMasksAct_);
    analysisMenu_->addAction(histogramAct_);

    helpMenu_ = new QMenu(tr("&Help"), this);
    helpMenu_->addAction(aboutAct_);

    menuBar()->addMenu(sessionMenu_);
    menuBar()->addMenu(fileMenu_);
    menuBar()->addMenu(analysisMenu_);
    menuBar()->addMenu(helpMenu_);
}

void ImageWindow::setupControllers()
{
    const auto& config = ApplicationSettings::instance().imageSettings();
    imageController_ = new ImageController(config, this);

#ifdef FLUVEL_ENABLE_DICOM
    // DICOM is read by the volume session.
    imageController_->setDicomReader(&dicom_loader::loadImage);
#endif

    captureController_ = new CaptureController(this);

    // The capture controller does not read the application settings itself:
    // it receives the preferences now and whenever they change.
    {
        auto& settings = ApplicationSettings::instance();

        captureController_->setSnapshotPreferences(settings.snapshotPreferences());

        connect(&settings, &ApplicationSettings::snapshotPreferencesChanged, captureController_,
                &CaptureController::setSnapshotPreferences);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
        captureController_->setVideoRecordingPreferences(settings.videoRecordingPreferences());
        captureController_->setRecordingBufferSettings(settings.recordingBufferSettings());

        connect(&settings, &ApplicationSettings::videoRecordingPreferencesChanged,
                captureController_, &CaptureController::setVideoRecordingPreferences);

        connect(&settings, &ApplicationSettings::recordingBufferSettingsChanged, captureController_,
                &CaptureController::setRecordingBufferSettings);
#endif
    }
    captureWidget_->setCaptureController(captureController_);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    // Here the recording follows the processing, not the display of an image.
    captureController_->setAutoRecordOnStream(false);

    captureWidget_->setAutoRecordAvailable(
        true, "capture/auto_record_image",
        tr("Start recording automatically when the processing starts."));
#endif
}

void ImageWindow::setupChildWindows()
{
    const auto& config = ApplicationSettings::instance().imageSettings();

    // The video and volume windows are optional: they are created when first opened.
    maskComparisonWindow_ = std::make_unique<ImageMaskComparisonWindow>();
    histogramWindow_ = std::make_unique<HistogramWindow>();

    settingsDialog_ = new SettingsDialog(config.compute, this);
    aboutDialog_ = new AboutDialog(this);
}

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
void ImageWindow::createVolumeWindow()
{
    volumeWindow_ = std::make_unique<VolumeWindow>();

    // Keep the volume session action synchronized with the window state.
    connect(volumeWindow_.get(), &VolumeWindow::volumeWindowShown, this,
            &ImageWindow::onVolumeWindowShown);
    connect(volumeWindow_.get(), &VolumeWindow::volumeWindowClosed, this,
            &ImageWindow::onVolumeWindowClosed);
}
#endif

#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
void ImageWindow::createVideoWindow()
{
    videoWindow_ = std::make_unique<VideoWindow>();

    // Keep the video session action synchronized with the window state.
    connect(videoWindow_.get(), &VideoWindow::videoWindowShown, this,
            &ImageWindow::onVideoWindowShown);
    connect(videoWindow_.get(), &VideoWindow::videoWindowClosed, this,
            &ImageWindow::onVideoWindowClosed);
}
#endif

void ImageWindow::applyInitialSettings()
{
    assert(imageViewer_ && displayBar_);

    const auto& config = ApplicationSettings::instance().imageSettings();

    currentDownscale_ = config.compute.downscale;
    updateWindowTitle();

    imageViewer_->applyViewConfig(config.display.view);

    bool preprocessing = config.compute.downscale.downscaleEnabled ||
                         config.compute.processing.hasActiveProcessing();

    displayBar_->updateBackgroundAvailability(preprocessing);
}

void ImageWindow::setupConnections()
{
    setupUserActionsConnections();

    setupFileEventConnections();

    // --- Controller → View / Window updates ---

    // to refresh the view with a new image
    connect(imageController_, &ImageController::displayedImageReady, imageViewer_,
            &ImageViewerWidget::setImage);

    // The histogram follows the image sent to the viewer.
    connect(imageController_, &ImageController::displayedImageReady, histogramWindow_.get(),
            &HistogramWindow::setImage);

    connect(imageController_, &ImageController::displayedImageReady, this,
            [this](const QImage& image)
            {
                captureImage_ = image;

                if (!captureImage_.isNull())
                    captureController_->setStreaming(true);
            });

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    // Record video with the evolving contour.
    connect(
        imageController_, &ImageController::contourUpdated, this,
        [this](const QVector<PointLayer>& layers)
        {
            if (!captureController_->isAcceptingFrames())
                return;

            if (captureImage_.isNull())
                return;

            DisplayFrame displayFrame;
            displayFrame.image = captureImage_;
            displayFrame.layers = layers;

            VideoFrame videoFrame;
            videoFrame.image = captureImage_;

            frame_rendering_utils::drawLayers(videoFrame.image, displayFrame.layers);

            captureController_->submitFrame(videoFrame);
        },
        Qt::QueuedConnection);

    connect(imageController_, &ImageController::stateChanged, this,
            [this, previous = WorkerState::Uninitialized](WorkerState state) mutable
            {
                // A new run starts (resuming after a pause does not count).
                if (state == WorkerState::Running && previous != WorkerState::Suspended)
                    captureController_->requestAutoRecording();

                if (state != WorkerState::Running && state != WorkerState::Suspended)
                    captureController_->cancelAutoRecording();

                if (state == WorkerState::Finished && captureController_->isRecording())
                    captureController_->stopRecording();

                previous = state;
            });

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

                if (captureController_->saveMaskWithSnapshot())
                {
                    // The mask and the contours drawn on the image must come from the
                    // same state of the algorithm, which keeps running while we wait:
                    // the worker gives both (see segmentationReady below).
                    pendingSnapshotImage_ = frame.image;
                    imageController_->requestSegmentation();
                    return;
                }

                QImage image = frame.image;

                frame_rendering_utils::drawLayers(image, frame.layers);

                captureController_->saveSnapshot(image);
            });

    connect(imageController_, &ImageController::segmentationReady, this,
            [this](const QImage& mask, const QVector<PointLayer>& layers)
            {
                QImage image = std::move(pendingSnapshotImage_);
                pendingSnapshotImage_ = QImage();

                if (image.isNull())
                    return; // not asked for by a snapshot

                if (mask.isNull())
                {
                    emit captureController_->snapshotError(tr("No segmentation available."));
                    return;
                }

                frame_rendering_utils::drawLayers(image, layers);

                captureController_->saveSnapshot(image, mask);
            });

    // Update the displayed contour.
    connect(imageController_, &ImageController::contourUpdated, imageViewer_,
            &ImageViewerWidget::setLayers, Qt::QueuedConnection);

    // to refresh the view with a new text info algo overlay (mean out, iterations, ect)
    connect(imageController_, &ImageController::textDiagnosticsUpdated, imageViewer_,
            &ImageViewerWidget::setText);

    // Update the window title.
    connect(imageController_, &ImageController::inputImageReady, this,
            &ImageWindow::onInputImageReady);

    // ---  View -> Controller for display stats ---

    // --- Application settings synchronization ---

    bindApplicationSettingsToController();
    bindApplicationSettingsToView();
    bindUiToApplicationSettings();

    // to forward a new image for the image settings window view (preview)
    connect(imageController_, &ImageController::inputImageReady, settingsDialog_,
            &SettingsDialog::handleInputImageReady);

    // to retrieve worker events and refresh the buttons states (start/restart, pause/resume)
    connect(imageController_, &ImageController::stateChanged, this, &ImageWindow::onStateChanged);

    // to show an error message or a warning when a file format error/warning occured.
    connect(imageController_, &ImageController::errorOccurred, this,
            &ImageWindow::showErrorMessage);
    connect(imageController_, &ImageController::warningOccurred, this,
            &ImageWindow::showWarningMessage);

    // Update the UI to reflect the current settings.
    connect(&ApplicationSettings::instance(), &ApplicationSettings::imgSettingsChanged, this,
            [this](const ImageSessionSettings& conf)
            {
                bool hasPreprocessing = conf.compute.downscale.downscaleEnabled ||
                                        conf.compute.processing.hasActiveProcessing();

                displayBar_->updateBackgroundAvailability(hasPreprocessing);

                currentDownscale_ = conf.compute.downscale;

                updateWindowTitle();
            });

    // fullscreen bar connections

    connect(fullscreenBar_->restartButton(), &QPushButton::clicked, imageController_,
            &ImageController::restart);

    connect(fullscreenBar_->pauseButton(), &QPushButton::clicked, imageController_,
            &ImageController::togglePause);

    connect(fullscreenBar_->stepButton(), &QPushButton::clicked, imageController_,
            &ImageController::step);

    connect(fullscreenBar_->convergeButton(), &QPushButton::clicked, imageController_,
            &ImageController::converge);

    connect(imageViewer_, &ImageViewerWidget::activityDetected, this,
            &ImageWindow::onActivityDetected);

    connect(imageViewer_, &ImageViewerWidget::idle, this, &ImageWindow::onIdle);

    connect(hideAnimation_, &QPropertyAnimation::finished, this,
            [this]()
            {
                if (fullscreenOpacity_->opacity() < 0.01)
                    fullscreenBar_->hide();
            });
}

void ImageWindow::bindApplicationSettingsToController()
{
    assert(imageController_);

    const auto& config = ApplicationSettings::instance();

    connect(&config, &ApplicationSettings::imgSettingsChanged, imageController_,
            &ImageController::onImageSettingsChanged);

    connect(&config, &ApplicationSettings::imgDisplaySettingsChanged, imageController_,
            &ImageController::onImageDisplaySettingsChanged);
}

void ImageWindow::bindApplicationSettingsToView()
{
    const auto& config = ApplicationSettings::instance();

    connect(&config, &ApplicationSettings::imgDisplaySettingsChanged, this,
            [this](const DisplayConfig& display)
            {
                imageViewer_->applyViewConfig(display.view);
            });
}

void ImageWindow::bindUiToApplicationSettings()
{
    const auto& config = ApplicationSettings::instance();

    connect(settingsDialog_, &SettingsDialog::imageComputeSettingsAccepted, &config,
            &ApplicationSettings::setImageComputeSettings);

    connect(displayBar_, &DisplaySettingsWidget::displayConfigChanged, &config,
            &ApplicationSettings::setImageDisplayConfig);
}

void ImageWindow::setupUserActionsConnections()
{
    // ---   1st menu   ---

    connect(imageSessionAct_, &QAction::triggered, this,
            &ImageWindow::onImageSessionActionTriggered);

#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
    connect(videoSessionAct_, &QAction::triggered, this, &ImageWindow::onStartVideoActionTriggered);
#endif

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
    connect(volumeSessionAct_, &QAction::triggered, this,
            &ImageWindow::onStartVolumeActionTriggered);
#endif

    connect(quitAct_, &QAction::triggered, this, &ImageWindow::close);

    // ---   2nd menu   ---

    connect(openAct_, &QAction::triggered, this,
            [this]()
            {
                QFileDialog dialog(this);

                dialog.setWindowTitle(tr("Open Image"));
                dialog.setDirectory(lastDirectoryUsed_);

                dialog.setNameFilter(file_utils::buildImageFilter());
                dialog.setFileMode(QFileDialog::ExistingFile);

                if (dialog.exec() != QDialog::Accepted)
                    return;

                const QStringList files = dialog.selectedFiles();

                if (files.isEmpty())
                    return;

                const QString& fileName = files.first();

                if (fileName.isEmpty())
                    return;

                emit fileSelected(fileName);
            });

    connect(recentFiles_, &RecentFilesMenu::entryChosen, this, &ImageWindow::fileSelected);

    // ---   3rd menu   ---

    // Calling show() alone does not bring an already visible window to the front.
    const auto showAndRaise = [](QWidget* window)
    {
        window->show();
        window->raise();
        window->activateWindow();
    };

    connect(compareMasksAct_, &QAction::triggered, maskComparisonWindow_.get(),
            [this, showAndRaise]()
            {
                showAndRaise(maskComparisonWindow_.get());
            });

    connect(histogramAct_, &QAction::triggered, histogramWindow_.get(),
            [this, showAndRaise]()
            {
                showAndRaise(histogramWindow_.get());
            });

    // ---   4th menu   ---

    connect(aboutAct_, &QAction::triggered, aboutDialog_, &AboutDialog::show);

    // ---   6 buttons   ---

    connect(restartButton_, &QPushButton::clicked, imageController_, &ImageController::restart);

    connect(togglePauseButton_, &QPushButton::clicked, imageController_,
            &ImageController::togglePause);

    connect(stepButton_, &QPushButton::clicked, imageController_, &ImageController::step);

    connect(convergeButton_, &QPushButton::clicked, imageController_, &ImageController::converge);

    connect(configurationActions_, &ConfigurationActionsWidget::displayPanelToggled, displayBar_,
            &DisplaySettingsWidget::setPanelVisible);

    connect(configurationActions_, &ConfigurationActionsWidget::sessionSettingsRequested,
            settingsDialog_, &SettingsDialog::show);

    connect(configurationActions_, &ConfigurationActionsWidget::preferencesRequested, this,
            []()
            {
                PreferencesDialog::showDialog();
            });

    // Handle images dropped onto the viewer.
    connect(imageViewer_, &ImageViewerWidget::imageDropped, imageController_,
            &ImageController::loadImage);

    connect(imageViewer_, &ImageViewerWidget::toggleFullscreenRequested, this,
            &ImageWindow::toggleFullscreen);
}

void ImageWindow::setupFileEventConnections()
{
    connect(this, &ImageWindow::fileSelected, imageController_, &ImageController::loadImage);

    connect(imageController_, &ImageController::imageOpened, this, &ImageWindow::onFileOpened);
}

void ImageWindow::onImageSessionActionTriggered()
{
    assert(imageSessionAct_);

    // Keep the image session action checked. Unlike the video
    // session, the main image window is always available and
    // this action is used only to bring it to the foreground.
    imageSessionAct_->setChecked(true);
}

#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
void ImageWindow::onStartVideoActionTriggered()
{
    if (!videoWindow_)
        createVideoWindow();

    if (!videoWindow_->isVisible())
        videoWindow_->show();
    else
        videoWindow_->activateWindow();

    videoSessionAct_->setChecked(videoWindow_->isVisible());
}
#endif

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
void ImageWindow::onStartVolumeActionTriggered()
{
    if (!volumeWindow_)
        createVolumeWindow();

    if (!volumeWindow_->isVisible())
        volumeWindow_->show();
    else
        volumeWindow_->activateWindow();

    volumeSessionAct_->setChecked(volumeWindow_->isVisible());
}
#endif

void ImageWindow::closeEvent(QCloseEvent* event)
{
    auto& config = ApplicationSettings::instance();
    QSettings settings;

    settings.setValue("ui_geometry/image_window", saveGeometry());
    settings.setValue("history/last_directory", lastDirectoryUsed_);

    config.saveQuiet();

    QMainWindow::closeEvent(event);

    QApplication::quit();
}

void ImageWindow::onFileOpened(const QString& path)
{
    if (path.isEmpty())
        return;

    recentFiles_->add(path);

    lastDirectoryUsed_ = QFileInfo(path).absolutePath();

    fileName_ = file_utils::strippedName(path);
    fullPath_ = path;

    updateWindowTitle();

    statusBar()->showMessage(tr("Opened image: %1").arg(path), 5000);
}

void ImageWindow::onInputImageReady(const QImage& input)
{
    inputSize_ = input.size();

    channels_ = input.depth() / 8;

    if (channels_ > 3)
        channels_ = 3; // because this application processes only 3 channels
                       // even there are 4 channels, for example.

    updateWindowTitle();
}

void ImageWindow::updateWindowTitle()
{
    QString title;

    if (fileName_.isEmpty())
        title += tr("Image");
    else
        title = fileName_;

    if (!inputSize_.isValid())
    {
        setWindowTitle(title);
        return;
    }

    // --- Size ---
    title += QString(" - %1 x %2").arg(inputSize_.width()).arg(inputSize_.height());

    // --- Downscale ---
    if (currentDownscale_.downscaleEnabled && currentDownscale_.downscaleFactor > 1)
    {
        title += QString(" (/%1)").arg(currentDownscale_.downscaleFactor);
    }

    // --- Channels ---
    QString mode;
    switch (channels_)
    {
        case 1:
            mode = tr("Gray");
            break;
        case 3:
            mode = "RGB"; // tr() not needed
            break;
        default:
            mode = QString("%1ch").arg(channels_);
            break;
    }

    title += " - " + mode;

    setWindowTitle(title);
}

void ImageWindow::onStateChanged(WorkerState state)
{
    updateButtonState(normalTheme_, state);
    updateButtonState(fullscreenTheme_, state);
    updateButtonIcons(state);
}

#if defined(FLUVEL_ENABLE_CAMERA_SOURCE) || defined(FLUVEL_ENABLE_MEDIA_SOURCE)
void ImageWindow::onVideoWindowShown()
{
    videoSessionAct_->setChecked(true);
}

void ImageWindow::onVideoWindowClosed()
{
    videoSessionAct_->setChecked(false);
}
#endif

#ifdef FLUVEL_ENABLE_VOLUME_SESSION
void ImageWindow::onVolumeWindowShown()
{
    volumeSessionAct_->setChecked(true);
}

void ImageWindow::onVolumeWindowClosed()
{
    volumeSessionAct_->setChecked(false);
}
#endif

void ImageWindow::showErrorMessage(const QString& msg)
{
    QMessageBox::warning(this, tr("Error"), msg);
}

void ImageWindow::showWarningMessage(const QString& msg)
{
    auto* box = new QMessageBox(this);

    box->setWindowTitle(tr("Information"));
    box->setText(msg);
    box->setIcon(QMessageBox::Information);

    box->setStandardButtons(QMessageBox::Ok);

    if (auto* okButton = box->button(QMessageBox::Ok))
        okButton->hide();

    box->setModal(false);
    box->setAttribute(Qt::WA_DeleteOnClose);

    box->show();

    QTimer::singleShot(5000, box, &QMessageBox::accept);
}

void ImageWindow::showEvent(QShowEvent* event)
{
    il::applyWindowIcon(this);

    QMainWindow::showEvent(event);
}

void ImageWindow::toggleFullscreen()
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

void ImageWindow::enterFullscreen()
{
    imageViewer_->enterFullscreenMode();

    menuBar()->hide();

    controlBar_->hide();
    displayBar_->hide();

    statusBar()->hide();

    showFullScreen();

    positionFullscreenBar();

    isFullScreen_ = true;
}

void ImageWindow::leaveFullscreen()
{
    fullscreenBar_->hide();
    imageViewer_->leaveFullscreenMode();

    showNormal();

    menuBar()->show();

    controlBar_->show();
    displayBar_->show();

    statusBar()->show();

    isFullScreen_ = false;
}

void ImageWindow::positionFullscreenBar()
{
    if (!fullscreenBar_)
        return;

    fullscreenBar_->adjustSize();

    const QSize size = fullscreenBar_->size();

    constexpr int kBottomMargin{12};

    const int x = (imageViewer_->width() - size.width()) / 2;

    const int y = imageViewer_->height() - size.height() - kBottomMargin;

    fullscreenBar_->move(x, y);
}

void ImageWindow::updateButtonState(const ControlTheme& theme, WorkerState state)
{
    const bool enabled =
        (state != WorkerState::Uninitialized && state != WorkerState::Initializing);

    const bool pauseEnabled = (state == WorkerState::Running || state == WorkerState::Suspended);

    theme.buttons.restart->setEnabled(enabled);
    theme.buttons.pause->setEnabled(pauseEnabled);
    theme.buttons.step->setEnabled(enabled);
    theme.buttons.converge->setEnabled(enabled);

    auto setText = [&](QPushButton* button, const QString& text)
    {
        button->setText(theme.showText ? text : QString{});
    };

    auto setToolTip = [&](QPushButton* button, const QString& text)
    {
        button->setToolTip(theme.showToolTips ? text : QString{});
    };

    //
    // Restart / Start
    //

    if (state == WorkerState::Running || state == WorkerState::Suspended)
    {
        setText(theme.buttons.restart, tr("Restart"));

        setToolTip(theme.buttons.restart, tr("Restart the active contour from its initial state."));
    }
    else if (state == WorkerState::Ready)
    {
        setText(theme.buttons.restart, tr("Start"));

        setToolTip(theme.buttons.restart, tr("Run the active contour."));
    }

    //
    // Pause / Resume
    //

    if (state == WorkerState::Running)
    {
        setText(theme.buttons.pause, tr("Pause"));

        setToolTip(theme.buttons.pause, tr("Suspend execution and display the current state."));
    }
    else if (state == WorkerState::Suspended)
    {
        setText(theme.buttons.pause, tr("Resume"));

        setToolTip(theme.buttons.pause, tr("Resume the active contour execution."));
    }

    //
    // Step
    //

    setText(theme.buttons.step, tr("Step"));

    setToolTip(theme.buttons.step, tr("Advance the active contour by one iteration."));

    //
    // Converge
    //

    setText(theme.buttons.converge, tr("Converge"));

    setToolTip(theme.buttons.converge,
               tr("Run until completion without displaying intermediate steps."));
}

void ImageWindow::updateButtonIcons(WorkerState state)
{
    //
    // Start / Restart
    //
    if (state == WorkerState::Ready)
    {
        restartButton_->setIcon(startResumeIcon_);
        fullscreenBar_->restartButton()->setIcon(startResumeIconFs_);
    }
    else if (state == WorkerState::Running || state == WorkerState::Suspended)
    {
        restartButton_->setIcon(restartIcon_);
        fullscreenBar_->restartButton()->setIcon(restartIconFs_);
    }

    //
    // Pause / Resume
    //

    if (state == WorkerState::Running)
    {
        togglePauseButton_->setEnabled(true);
        fullscreenBar_->pauseButton()->setEnabled(true);

        togglePauseButton_->setAnimatedIcon(pauseIcon_);
        fullscreenBar_->pauseButton()->setAnimatedIcon(pauseIconFs_);
    }
    else if (state == WorkerState::Suspended)
    {
        togglePauseButton_->setEnabled(true);
        fullscreenBar_->pauseButton()->setEnabled(true);

        togglePauseButton_->setAnimatedIcon(startResumeIcon_);
        fullscreenBar_->pauseButton()->setAnimatedIcon(startResumeIconFs_);
    }
}

void ImageWindow::onActivityDetected(const QPoint& pos)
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

void ImageWindow::onIdle()
{
    if (!isFullScreen_)
        return;

    if (fullscreenBar_->underMouse())
        return;

    showAnimation_->stop();
    hideAnimation_->stop();

    hideAnimation_->start();
}

} // namespace fluvel
