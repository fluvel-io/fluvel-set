// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_window.hpp"
#include "animated_push_button.hpp"
#include "application_settings.hpp"
#include "capture_controller.hpp"
#include "capture_controls_widget.hpp"
#include "capture_status_presenter.hpp"

#include "configuration_actions_widget.hpp"
#include "contrast_control.hpp"
#include "dicom_loader.hpp"
#include "dicom_series_dialog.hpp"
#include "focused_view_controls.hpp"
#include "fullscreen_image_control_bar.hpp"
#include "mask_comparison_window.hpp"
#include "raw_volume_dialog.hpp"
#include "raw_volume_store.hpp"
#include "recent_files_menu.hpp"
#include "ui_theme.hpp"
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
#include "volume_3d_panel.hpp"
#endif
#include "volume_cursor.hpp"
#include "volume_display_widget.hpp"
#include "volume_loader.hpp"
#include "volume_palette.hpp"
#include "volume_plane_style.hpp"
#include "volume_processing_worker.hpp"
#include "volume_projection_view.hpp"
#include "volume_settings_dialog.hpp"
#include "volume_slice_view.hpp"
#include "volume_writer.hpp"

#include "file_utils.hpp"
#include "icon_loader.hpp"
#include "preferences_dialog.hpp"

#include <QAction>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QProgressDialog>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QShowEvent>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
// Directory in which the next file dialog opens: the folder of a file, and the parent of a
// folder (the next folder looked for is more likely a neighbor than one of its sub-folders).
QString startDirectoryAfter(const QString& path, bool isFolder)
{
    const QString cleaned = QDir::cleanPath(path);

    return isFolder ? QFileInfo(cleaned).absolutePath() : QFileInfo(path).absolutePath();
}
} // namespace

namespace fluvel
{

namespace
{

/// Version of the saved layout of the docks: a layout of another version is not restored.
constexpr int kLayoutVersion = 4;

/// Size of the window when no size was saved.
constexpr int kDefaultWidth = 1300;
constexpr int kDefaultHeight = 900;

/// Width of the display panel: its own width, kept between these limits.
constexpr int kPanelMinimumWidth = 240;
constexpr int kPanelMaximumWidth = 380;

/// Duration of the slide of the display panel, as in the image and video windows.
constexpr int kPanelSlideMs = 200;

/// Time the video waits, after the end of the segmentation, for the last image of the shell.
constexpr int kLastFrameDelayMs = 300;

/// Time between two images of the 3D view in the video, and the side of these images.
constexpr int kView3dFrameMs = 100;
constexpr int kView3dVideoSide = 720;

/// What a drop on the window contains, and so how it is opened.
enum class DropKind
{
    None,       ///< Nothing that can be opened.
    Folder,     ///< A folder of images (a series), or of DICOM images.
    VolumeFile, ///< A NRRD, MetaImage, NIfTI or DICOM file.
    RawFile,    ///< A raw volume: its sizes are asked.
    Images      ///< One image (maybe multi-page) or several (the slices).
};

struct Drop
{
    DropKind kind{DropKind::None};
    QStringList paths;
};

bool endsWithOneOf(const QString& name, std::initializer_list<const char*> suffixes)
{
    return std::any_of(suffixes.begin(), suffixes.end(),
                       [&name](const char* suffix)
                       {
                           return name.endsWith(QLatin1String(suffix));
                       });
}

/// Tells what the dropped URLs are. Mixed or unknown files are refused.
Drop classifyDrop(const QList<QUrl>& urls)
{
    QStringList paths;

    for (const QUrl& url : urls)
    {
        if (!url.isLocalFile())
            return {};

        paths << url.toLocalFile();
    }

    if (paths.isEmpty())
        return {};

    if (paths.size() == 1)
    {
        const QFileInfo info(paths.first());
        const QString name = info.fileName().toLower();

        if (info.isDir())
            return {DropKind::Folder, paths};

        if (endsWithOneOf(name, {".nrrd", ".nhdr", ".mha", ".mhd", ".nii", ".nii.gz"}))
            return {DropKind::VolumeFile, paths};

        if (endsWithOneOf(name, {".raw", ".bin", ".vol", ".img", ".dat"}))
            return {DropKind::RawFile, paths};

        if (info.isFile() && dicom_loader::isDicomFile(info.filePath()))
            return {DropKind::VolumeFile, paths};
    }

    // Reading every file of a long series to check it would be slow: the first one is checked
    // and the loader reports a file that cannot be read.
    const bool onlyFiles = std::all_of(paths.begin(), paths.end(),
                                       [](const QString& path)
                                       {
                                           return QFileInfo(path).isFile();
                                       });

    if (onlyFiles && file_utils::isSupportedImage(paths.first()))
        return {DropKind::Images, paths};

    return {};
}

/// Demo volume embedded in the application (see resources/data/MRHead.README.md).
constexpr auto kDemoVolumePath = ":/data/MRHead.nrrd";

/**
 * @brief Builds a synthetic volume (a sphere with a cavity and a box).
 *
 * Used when the embedded demo volume cannot be read.
 */
fluvel_ip::VolumeOwner<std::uint8_t> makeTestVolume(int size)
{
    size = std::max(size, 8);

    fluvel_ip::VolumeOwner<std::uint8_t> volume(size, size, size, 20);

    const double c = (size - 1) / 2.0;
    const double outer = size * 0.36;
    const double inner = size * 0.20;

    for (int z = 0; z < size; ++z)
    {
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const double dx = x - c;
                const double dy = y - c;
                const double dz = z - c;
                const double r2 = dx * dx + dy * dy + dz * dz;

                std::uint8_t value = 20;

                if (r2 <= inner * inner)
                    value = 90; // cavity
                else if (r2 <= outer * outer)
                    value = 220; // shell

                // Off-center box, to tell the three orientations apart.
                if (x > size * 0.70 && y < size * 0.35 && z > size * 0.15 && z < size * 0.45)
                    value = 160;

                volume.at(x, y, z) = value;
            }
        }
    }

    return volume;
}

} // namespace

VolumeWindow::VolumeWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Volume"));

    // Wide enough for the three slices, the 3D view and the display panel, but never larger than
    // most of the screen. Set before the docks, which are sized from it; a saved size replaces it.
    QSize size(kDefaultWidth, kDefaultHeight);

    if (const QScreen* screen = QGuiApplication::primaryScreen())
    {
        const QRect available = screen->availableGeometry();
        size = size.boundedTo(QSize(available.width() * 9 / 10, available.height() * 9 / 10));
    }

    resize(size);

    // The views are docks on the left; the display panel is the central widget (see setupDocks()).
    setDockNestingEnabled(true);

    // A drop anywhere on the window opens a volume. The viewers do not take drops themselves.
    setAcceptDrops(true);

    dropOverlay_ = new QWidget(this);
    dropOverlay_->setAttribute(Qt::WA_TransparentForMouseEvents);
    dropOverlay_->setAttribute(Qt::WA_StyledBackground);
    dropOverlay_->setStyleSheet("background-color: rgba(100, 150, 255, 40);");
    dropOverlay_->hide();

    worker_ = std::make_unique<VolumeProcessingWorker>();

    connect(worker_.get(), &VolumeProcessingWorker::processedVolumeReady, this,
            [this](const ProcessedVolume& volume, quint64 generation)
            {
                // The volume may have been replaced since the request.
                if (generation != requestedGeneration_)
                    return;

                processed_ = volume;

                // The choice of the image only matters when the volume has been changed.
                displayWidget_->setPreprocessingAvailable(processed_ && processed_ != volume_);

                updateShownVolume(true);
            });

    connect(worker_.get(), &VolumeProcessingWorker::levelSetUpdated, this,
            [this](const VolumeLevelSet& phi, quint64 generation)
            {
                // The volume may have been replaced since the request.
                if (generation != requestedGeneration_)
                {
                    worker_->acknowledgeFrame();
                    return;
                }

                lastPhi_ = phi;
                updateExportAction();

                axialView_->setLevelSet(phi);
                coronalView_->setLevelSet(phi);
                sagittalView_->setLevelSet(phi);
                projectionView_->setLevelSet(phi);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
                view3d_->setLevelSet(phi);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
                // A new level set is a new image of the video, when the 3D view is the one recorded.
                if (view3dShown_ && captureController_ && captureController_->isAcceptingFrames() &&
                    !view3dFrameTimer_->isActive())
                    view3dFrameTimer_->start();
#endif
#endif

                // The worker computes the next frame once this one is shown.
                worker_->acknowledgeFrame();
            });

    connect(worker_.get(), &VolumeProcessingWorker::diagnosticsUpdated, this,
            [this](const fluvel_ip::ContourDiagnostics& d, bool streaming, quint64 generation)
            {
                if (generation != requestedGeneration_)
                    return;

                if (streaming)
                {
                    iterationLabel_->setText(tr("Iteration %1").arg(d.stepCount));
                    return;
                }

                iterationLabel_->setText(
                    tr("Iteration %1 (%2), %3 s, inside mean %4, outside mean %5")
                        .arg(d.stepCount)
                        .arg(QString::fromLatin1(fluvel_ip::toString(d.stoppingStatus)))
                        .arg(d.elapsedSec, 0, 'f', 2)
                        .arg(d.meanInside.values().front())
                        .arg(d.meanOutside.values().front()));
            });

    connect(worker_.get(), &VolumeProcessingWorker::stateChanged, this,
            [this](WorkerState state)
            {
                // The segmentation is prepared: the message of the preparation is no longer true.
                // Another message (a failure, an export...) is not touched.
                if (state == WorkerState::Ready &&
                    statusBar()->currentMessage() == tr("Preparing the segmentation..."))
                    statusBar()->clearMessage();

                updateButtonState(state);
                updateButtonIcons(state);
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
                followSegmentationState(state);
#endif
            });

    connect(worker_.get(), &VolumeProcessingWorker::initializationFailed, this,
            [this](quint64 generation, const QString& message)
            {
                if (generation != requestedGeneration_)
                    return;

                statusBar()->showMessage(tr("Segmentation failed: %1").arg(message));
            });

    setupMenus();
    setupControlBar();
    setupDocks();
    setupCapture();

    loadDemoVolume();

    QSettings settings;

    if (settings.contains("ui_geometry/volume_window"))
        restoreGeometry(settings.value("ui_geometry/volume_window").toByteArray());

    if (settings.contains("ui_geometry/volume_window_state"))
        restoreState(settings.value("ui_geometry/volume_window_state").toByteArray(),
                     kLayoutVersion);
}

VolumeWindow::~VolumeWindow() = default;

void VolumeWindow::setDisplayPanelVisible(bool visible)
{
    if (!panelContent_ || panelShown_ == visible)
        return;

    panelShown_ = visible;
    QSettings().setValue("volume/display_panel", visible);

    // The button and the menu follow, whoever asked.
    configurationActions_->setDisplayPanelChecked(visible);
    displayPanelAct_->setChecked(visible);

    if (!panelAnimation_)
    {
        panelAnimation_ = new QVariantAnimation(this);
        panelAnimation_->setDuration(kPanelSlideMs);

        connect(panelAnimation_, &QVariantAnimation::valueChanged, this,
                [this](const QVariant& width)
                {
                    panelContent_->setFixedWidth(width.toInt());
                });

        connect(panelAnimation_, &QVariantAnimation::finished, this,
                [this]
                {
                    panelContent_->setFixedWidth(panelWidth_);
                    panelContent_->setVisible(panelShown_);
                });
    }

    panelAnimation_->stop();

    // Nothing to slide while the window is not on screen.
    if (!isVisible())
    {
        panelContent_->setFixedWidth(panelWidth_);
        panelContent_->setVisible(visible);
        return;
    }

    // Shown at width 0 and widened, or narrowed to 0 and hidden. A slide that was running goes on
    // from where it stopped.
    const int start = panelContent_->isVisible() ? panelContent_->width() : 0;
    const int end = visible ? panelWidth_ : 0;

    panelContent_->setFixedWidth(start);
    panelContent_->show();

    panelAnimation_->setStartValue(start);
    panelAnimation_->setEndValue(end);
    panelAnimation_->setEasingCurve(visible ? QEasingCurve::OutCubic : QEasingCurve::InCubic);
    panelAnimation_->start();
}

QDockWidget* VolumeWindow::addSliceDock(const QString& title, const QString& objectName,
                                        fluvel_ip::VolumeAxis axis, VolumeSliceView*& view)
{
    view = new VolumeSliceView(axis, this);

    auto* dock = new QDockWidget(title, this);
    dock->setObjectName(objectName); // required by saveState()/restoreState()
    dock->setWidget(view);

    return dock;
}

void VolumeWindow::applyContourStyle(const ContourStyleConfig& style)
{
    for (VolumeSliceView* view : {axialView_, coronalView_, sagittalView_})
        view->setContourStyle(style);

    projectionView_->setContourStyle(style);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    view3d_->setContourStyle(style);
#endif
}

void VolumeWindow::setupDocks()
{
    auto* axialDock =
        addSliceDock(tr("Axial"), "volume_dock_axial", fluvel_ip::VolumeAxis::Axial, axialView_);
    auto* coronalDock = addSliceDock(tr("Coronal"), "volume_dock_coronal",
                                     fluvel_ip::VolumeAxis::Coronal, coronalView_);
    auto* sagittalDock = addSliceDock(tr("Sagittal"), "volume_dock_sagittal",
                                      fluvel_ip::VolumeAxis::Sagittal, sagittalView_);

    projectionView_ = new VolumeProjectionView(this);

    auto* mipDock = new QDockWidget(tr("MIP"), this);
    mipDock->setObjectName("volume_dock_mip");
    mipDock->setToolTip(tr("Maximum intensity projection: the largest value along each line of "
                           "voxels."));
    mipDock->setWidget(projectionView_);

    // Also emitted when the tab of the dock is selected or not.
    connect(mipDock, &QDockWidget::visibilityChanged, this,
            [this](bool visible)
            {
                mipShown_ = visible;
            });

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    auto* viewer3dDock = new QDockWidget(tr("3D"), this);
    viewer3dDock->setObjectName("volume_dock_3d");

    view3d_ = new Volume3DPanel(viewer3dDock);
    viewer3dDock->setWidget(view3d_);

    connect(viewer3dDock, &QDockWidget::visibilityChanged, this,
            [this](bool visible)
            {
                view3dShown_ = visible;
            });
#endif

    contrastControl_ = new ContrastControl(this);

    displayWidget_ =
        new VolumeDisplayWidget(ApplicationSettings::instance().volumeSettings().display, this);

    // The settings of the display form a panel on the right, as in the image and video windows,
    // from the first thing to set to the last: the intensity window (without it the image can be
    // black or white, and nothing else can be checked), the volume shown, then the contours. The
    // docks are for the views; the colors are chosen in the MIP and in the 3D view, which they
    // concern.
    intensityGroup_ = new QGroupBox(tr("Intensity window"));
    auto* intensityLayout = new QVBoxLayout(intensityGroup_);
    intensityLayout->addWidget(contrastControl_);

    // The display widget holds its own groups: the volume shown, the outer and the inner boundary.
    auto* panel = new QWidget;
    auto* panelLayout = new QVBoxLayout(panel);
    panelLayout->addWidget(intensityGroup_);
    panelLayout->addWidget(displayWidget_);
    panelLayout->addStretch();

    // The panel keeps its own width. As the central widget it takes that width and the docks of
    // the views take the rest of the window, whatever the size of the window: nothing is left
    // empty and nothing waits for a resize to be laid out.
    panelWidth_ = std::clamp(panel->sizeHint().width(), kPanelMinimumWidth, kPanelMaximumWidth);
    panel->setFixedWidth(panelWidth_);
    panelContent_ = panel;
    setCentralWidget(panel);

    panelShown_ = QSettings().value("volume/display_panel", true).toBool();
    panel->setVisible(panelShown_);

    // The three slice views look at the same point.
    cursor_ = new VolumeCursor(this);

    iterationLabel_ = new QLabel(this);
    statusBar()->addPermanentWidget(iterationLabel_);

    // The window of the intensities is shown here, always in view, and not on each image.
    windowLabel_ = new QLabel(this);
    windowLabel_->setToolTip(tr("Intensity window: the width (W) and the level (L), the center, "
                                "of the range of values shown from black to white."));
    statusBar()->addPermanentWidget(windowLabel_);

    probeLabel_ = new QLabel(this);
    statusBar()->addPermanentWidget(probeLabel_);
    connect(cursor_, &VolumeCursor::positionChanged, this, &VolumeWindow::updateProbe);

    for (VolumeSliceView* view : {axialView_, coronalView_, sagittalView_})
    {
        view->setCursor(cursor_);
        connect(view, &VolumeSliceView::windowDragged, contrastControl_,
                &ContrastControl::dragWindow);
    }

    // The zoom of a slice view goes to the other two (unless the user unlinks them).
    for (VolumeSliceView* source : {axialView_, coronalView_, sagittalView_})
    {
        connect(source, &VolumeSliceView::zoomChanged, this,
                [this, source](double zoom, bool fitted)
                {
                    if (!linkZoomAct_->isChecked())
                        return;

                    for (VolumeSliceView* view : {axialView_, coronalView_, sagittalView_})
                    {
                        if (view != source)
                            view->setZoom(zoom, fitted);
                    }
                });
    }

    projectionView_->setCursor(cursor_);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    view3d_->setCursor(cursor_);
#endif

    // The display settings of the volume session: the colors of the contour. A change made in
    // the display dock is applied at once.
    {
        auto& settings = ApplicationSettings::instance();

        applyContourStyle(settings.volumeSettings().display.contour);

        connect(&settings, &ApplicationSettings::volumeDisplaySettingsChanged, this,
                [this](const DisplayConfig& display)
                {
                    applyContourStyle(display.contour);

                    // The image behind the contour may have changed.
                    updateShownVolume(true);
                });

        connect(displayWidget_, &VolumeDisplayWidget::displayConfigChanged, &settings,
                &ApplicationSettings::setVolumeDisplayConfig);
    }

    connect(projectionView_, &VolumeProjectionView::windowDragged, contrastControl_,
            &ContrastControl::dragWindow);

    // The colors of the image, in the MIP and in the 3D view (the slices stay gray): the two views
    // have a combo each, which show the same colors.
    const auto applyPalette = [this](VolumePalette palette)
    {
        projectionView_->setPalette(palette);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
        view3d_->setPalette(palette);
#endif
    };

    applyPalette(static_cast<VolumePalette>(
        QSettings().value("volume/palette", static_cast<int>(VolumePalette::Anatomy)).toInt()));

    const auto choosePalette = [applyPalette](VolumePalette palette)
    {
        QSettings().setValue("volume/palette", static_cast<int>(palette));
        applyPalette(palette);
    };

    connect(projectionView_, &VolumeProjectionView::paletteChanged, this, choosePalette);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    connect(view3d_, &Volume3DPanel::paletteChanged, this, choosePalette);
#endif

    connect(contrastControl_, &ContrastControl::windowChanged, this,
            [this](const fluvel_ip::VoxelWindow& window)
            {
                showWindowText(window);

                axialView_->setWindow(window);
                coronalView_->setWindow(window);
                sagittalView_->setWindow(window);
                projectionView_->setWindow(window);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
                view3d_->setWindow(window);
#endif
            });

    // Default layout, in the area on the left of the panel: the three slices in a column, and
    // the projection (the 3D view or the MIP) taking the rest of the width.
    addDockWidget(Qt::LeftDockWidgetArea, axialDock);
    splitDockWidget(axialDock, mipDock, Qt::Horizontal);
    splitDockWidget(axialDock, coronalDock, Qt::Vertical);
    splitDockWidget(coronalDock, sagittalDock, Qt::Vertical);

    // The 3D view shares the tab of the MIP and is the one shown at start. It is replaced by the
    // MIP if it cannot show the volume (the graphics card, a volume larger than a texture). The
    // MIP is closed at start then, and shown again in that case. A layout saved by the user is
    // restored afterwards and keeps their choice.
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    tabifyDockWidget(mipDock, viewer3dDock);
    viewer3dDock->raise();
#endif

    resizeDocks({axialDock, mipDock}, {28, 72}, Qt::Horizontal);
    resizeDocks({axialDock, coronalDock, sagittalDock}, {1, 1, 1}, Qt::Vertical);

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    mipDock->hide();
#endif

    // A double click on a view maximizes it, another one (or Escape) puts the layout back.
    connect(axialView_, &VolumeSliceView::toggleFullscreenRequested, this,
            [this]
            {
                toggleFocusedView(axialView_);
            });
    connect(coronalView_, &VolumeSliceView::toggleFullscreenRequested, this,
            [this]
            {
                toggleFocusedView(coronalView_);
            });
    connect(sagittalView_, &VolumeSliceView::toggleFullscreenRequested, this,
            [this]
            {
                toggleFocusedView(sagittalView_);
            });
    connect(projectionView_, &VolumeProjectionView::toggleFullscreenRequested, this,
            [this]
            {
                toggleFocusedView(projectionView_);
            });
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    connect(view3d_, &Volume3DPanel::toggleFullscreenRequested, this,
            [this]
            {
                toggleFocusedView(view3d_);
            });
#endif

    leaveFocusShortcut_ = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    leaveFocusShortcut_->setEnabled(false);
    connect(leaveFocusShortcut_, &QShortcut::activated, this, &VolumeWindow::leaveFocusedView);

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    connect(view3d_, &Volume3DPanel::unavailable, this,
            [this, mipDock, viewer3dDock]
            {
                if (!viewer3dDock->isVisible())
                    return;

                mipDock->show();
                mipDock->raise();
                statusBar()->showMessage(
                    tr("The 3D view cannot show this volume: the MIP is shown instead."), 8000);
            });
#endif

    // The display button of the control bar and the View menu show or hide the panel.
    displayPanelAct_ = new QAction(tr("&Display panel"), this);
    displayPanelAct_->setCheckable(true);
    displayPanelAct_->setChecked(panelShown_);

    connect(displayPanelAct_, &QAction::toggled, this, &VolumeWindow::setDisplayPanelVisible);
    connect(configurationActions_, &ConfigurationActionsWidget::displayPanelToggled, this,
            &VolumeWindow::setDisplayPanelVisible);

    configurationActions_->setDisplayPanelChecked(panelShown_);

    // The View menu shows or hides each dock, so a closed dock can always be brought back.
    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(displayPanelAct_);
    viewMenu->addSeparator();

    QList<QDockWidget*> docks{axialDock, coronalDock, sagittalDock, mipDock};
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    docks.append(viewer3dDock);
#endif

    for (QDockWidget* dock : docks)
        viewMenu->addAction(dock->toggleViewAction());

    viewMenu->addSeparator();

    linkZoomAct_ = new QAction(tr("&Link the zoom of the slices"), this);
    linkZoomAct_->setCheckable(true);
    linkZoomAct_->setChecked(QSettings().value("volume/link_zoom", true).toBool());
    linkZoomAct_->setStatusTip(tr("Zooming one slice view zooms the other two the same way."));
    viewMenu->addAction(linkZoomAct_);

    connect(linkZoomAct_, &QAction::toggled, this,
            [](bool linked)
            {
                QSettings().setValue("volume/link_zoom", linked);
            });
}

void VolumeWindow::setupMenus()
{
    openSeriesAct_ = new QAction(tr("Open image &series..."), this);
    openSeriesAct_->setShortcut(QKeySequence::Open);
    openSeriesAct_->setStatusTip(
        tr("Load several images (or one multi-page TIFF) as a volume, one image per slice."));

    openFolderAct_ = new QAction(tr("Open &folder..."), this);
    openFolderAct_->setStatusTip(
        tr("Load all the images of a folder (or the DICOM series of a folder) as a volume."));

    openVolumeFileAct_ = new QAction(tr("Open &volume file..."), this);
    openVolumeFileAct_->setStatusTip(
        tr("Load a volume stored as a NRRD, MetaImage, NIfTI or DICOM file, which describes its "
           "own sizes and voxel type."));

    openRawAct_ = new QAction(tr("Open &raw volume..."), this);
    openRawAct_->setStatusTip(
        tr("Load a raw file of voxels. Its sizes and voxel type are asked, since the "
           "file does not contain them."));

    const QIcon openIcon =
        il::loadIcon(QIcon::ThemeIcon::DocumentOpen, ":/icons/file/document-open-symbolic.svg");

    openSeriesAct_->setIcon(openIcon);
    openVolumeFileAct_->setIcon(openIcon);
    openRawAct_->setIcon(openIcon);
    openFolderAct_->setIcon(il::loadIcon(":/icons/file/folder-symbolic.svg"));

    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(openSeriesAct_);
    fileMenu->addAction(openFolderAct_);
    fileMenu->addSeparator();
    fileMenu->addAction(openVolumeFileAct_);
    fileMenu->addAction(openRawAct_);

    // A recent entry is its kind and its path: the kind tells how to open it again.
    recentVolumes_ = new RecentFilesMenu(fileMenu, "history/recent_volumes", kMaxRecentVolumes,
                                         tr("Clear recent files"), this);

    recentVolumes_->setDescriber(
        [](const QString& entry)
        {
            const QString path = entry.mid(entry.indexOf(':') + 1);

            return RecentEntryView{QStringLiteral("&%1").arg(file_utils::strippedName(path)), path};
        });

    connect(recentVolumes_, &RecentFilesMenu::entryChosen, this, &VolumeWindow::openRecentEntry);

    exportMaskAct_ = new QAction(tr("&Export segmentation (mask)..."), this);
    exportMaskAct_->setStatusTip(
        tr("Save the inside of the surface as a volume (1 inside, 0 outside) "
           "with the geometry of the loaded volume."));
    exportMaskAct_->setEnabled(false);

    fileMenu->addSeparator();
    fileMenu->addAction(exportMaskAct_);

    // The comparison does not depend on the volume shown: it opens its own files.
    compareMasksAct_ = new QAction(tr("&Compare masks..."), this);
    compareMasksAct_->setStatusTip(
        tr("Compare two masks (for example a segmentation and a reference) with the Dice "
           "coefficient and the distances between their surfaces."));
    compareMasksAct_->setIcon(il::loadIcon(":/icons/actions/measure-symbolic.svg"));

    auto* analysisMenu = menuBar()->addMenu(tr("&Analysis"));
    analysisMenu->addAction(compareMasksAct_);

    connect(compareMasksAct_, &QAction::triggered, this, &VolumeWindow::showMaskComparison);

    connect(openSeriesAct_, &QAction::triggered, this, &VolumeWindow::openImageSeries);
    connect(openFolderAct_, &QAction::triggered, this, &VolumeWindow::openFolder);
    connect(openVolumeFileAct_, &QAction::triggered, this, &VolumeWindow::openVolumeFile);
    connect(openRawAct_, &QAction::triggered, this, &VolumeWindow::openRawVolume);
    connect(exportMaskAct_, &QAction::triggered, this, &VolumeWindow::exportMask);
}

void VolumeWindow::openImageSeries()
{
    QSettings settings;
    const QString start =
        settings.value("history/last_volume_directory", QDir::homePath()).toString();

    const QString filter = tr("Images (%1)").arg(file_utils::supportedImageExtensions());

    const QStringList files =
        QFileDialog::getOpenFileNames(this, tr("Open image series"), start, filter);

    if (files.isEmpty())
        return;

    settings.setValue("history/last_volume_directory", QFileInfo(files.first()).absolutePath());

    // A single file is a multi-page file: its pages are the slices.
    const QStringList ordered = files.size() == 1 ? files : volume_loader::sortedNaturally(files);

    if (!loadFiles(ordered, QFileInfo(ordered.first()).fileName()))
        return;

    // A selection of several files cannot be stored as one path: its folder is kept instead.
    if (ordered.size() == 1)
        recentVolumes_->add("series:" + ordered.first());
    else
        recentVolumes_->add("folder:" + QFileInfo(ordered.first()).absolutePath());
}

void VolumeWindow::openFolder()
{
    QSettings settings;
    const QString start =
        settings.value("history/last_volume_directory", QDir::homePath()).toString();

    const QString folder = QFileDialog::getExistingDirectory(this, tr("Open folder"), start);

    if (folder.isEmpty())
        return;

    settings.setValue("history/last_volume_directory", startDirectoryAfter(folder, true));

    if (loadFolderAt(folder))
        recentVolumes_->add("folder:" + folder);
}

bool VolumeWindow::loadFolderAt(const QString& folder)
{
    // A folder exported by a scanner holds DICOM images, which are not read as plain images.
    if (dicom_loader::folderHoldsDicom(folder))
        return loadDicomFolderAt(folder);

    const QStringList files = volume_loader::imageFilesInFolder(folder);

    if (files.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), tr("No supported image found in this folder."));
        return false;
    }

    return loadFiles(files, QFileInfo(folder).fileName());
}

bool VolumeWindow::loadDicomFolderAt(const QString& folder)
{
    // Reading the headers of a long series takes a moment.
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const dicom_loader::Scan scan = dicom_loader::scanFolder(folder);
    QGuiApplication::restoreOverrideCursor();

    if (!scan.error.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), scan.error);
        return false;
    }

    if (scan.series.empty())
    {
        QMessageBox::warning(this, tr("Error"), tr("No supported image found in this folder."));
        return false;
    }

    // The series that can be opened come first: when the first one cannot, none can.
    if (!scan.series.front().canOpen())
    {
        QMessageBox::warning(this, tr("Error"), scan.series.front().problem);
        return false;
    }

    const auto openable =
        std::count_if(scan.series.begin(), scan.series.end(),
                      [](const dicom_loader::Series& s)
                      {
                          return s.canOpen();
                      });

    int index = 0;

    if (openable > 1)
    {
        const auto choice = DicomSeriesDialog::ask(scan.series, this);

        if (!choice.has_value())
            return false;

        index = *choice;
    }

    const dicom_loader::Series& series = scan.series[static_cast<std::size_t>(index)];

    return runLoad(
        [&series](const volume_loader::ProgressCallback& progress)
        {
            return dicom_loader::loadSeries(series, progress);
        },
        series.description.isEmpty() ? QFileInfo(folder).fileName() : series.description);
}

bool VolumeWindow::loadFiles(const QStringList& files, const QString& sourceName)
{
    return runLoad(
        [&files](const volume_loader::ProgressCallback& progress)
        {
            return volume_loader::loadImageSeries(files, progress);
        },
        sourceName);
}

void VolumeWindow::showMaskComparison()
{
    if (!maskComparisonWindow_)
        maskComparisonWindow_ = new MaskComparisonWindow(this);

    // Calling show() alone does not bring an already visible window to the front.
    maskComparisonWindow_->show();
    maskComparisonWindow_->raise();
    maskComparisonWindow_->activateWindow();
}

void VolumeWindow::openVolumeFile()
{
    QSettings settings;
    const QString start =
        settings.value("history/last_volume_directory", QDir::homePath()).toString();

    const QString filter = tr("Volumes: NRRD, MetaImage, NIfTI, DICOM "
                              "(*.nrrd *.nhdr *.mha *.mhd *.nii *.nii.gz *.dcm *.dicom);;"
                              "All files (*)");

    const QString path = QFileDialog::getOpenFileName(this, tr("Open volume file"), start, filter);

    if (path.isEmpty())
        return;

    settings.setValue("history/last_volume_directory", QFileInfo(path).absolutePath());

    if (loadVolumeFileAt(path))
        recentVolumes_->add("volume:" + path);
}

bool VolumeWindow::loadVolumeFileAt(const QString& path)
{
    if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), problem);
        return false;
    }

    return runLoad(
        [&path](const volume_loader::ProgressCallback& progress)
        {
            return volume_loader::loadVolumeFile(path, progress);
        },
        QFileInfo(path).fileName());
}

void VolumeWindow::openRawVolume()
{
    QSettings settings;
    const QString start =
        settings.value("history/last_volume_directory", QDir::homePath()).toString();

    const QString filter = tr("Raw volumes (*.raw *.bin *.vol *.img *.dat);;All files (*)");

    const QString path = QFileDialog::getOpenFileName(this, tr("Open raw volume"), start, filter);

    if (path.isEmpty())
        return;

    settings.setValue("history/last_volume_directory", QFileInfo(path).absolutePath());

    if (loadRawVolumeAt(path))
        recentVolumes_->add("raw:" + path);
}

bool VolumeWindow::loadRawVolumeAt(const QString& path)
{
    if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), problem);
        return false;
    }

    // The parameters are always asked: nothing tells that a raw file was read as its author
    // meant. The dialog starts from those of the last loading, so that a wrong voxel type or
    // orientation is fixed without entering the sizes again.
    const RawVolumeStore store;
    const auto parameters = RawVolumeDialog::ask(path, store.parametersFor(path), this);

    if (!parameters.has_value())
        return false;

    const bool loaded = runLoad(
        [&path, &parameters](const volume_loader::ProgressCallback& progress)
        {
            return volume_loader::loadRaw(path, *parameters, progress);
        },
        QFileInfo(path).fileName());

    if (loaded)
        store.save(path, *parameters);

    return loaded;
}

void VolumeWindow::openRecentEntry(const QString& entry)
{
    const qsizetype colon = entry.indexOf(':');

    if (colon <= 0)
        return;

    const QString kind = entry.left(colon);
    const QString path = entry.mid(colon + 1);

    // On success, the next file dialog opens next to the entry and the entry goes first again.
    bool loaded = false;

    if (kind == "folder")
        loaded = loadFolderAt(path);
    else if (kind == "volume")
        loaded = loadVolumeFileAt(path);
    else if (kind == "raw")
        loaded = loadRawVolumeAt(path);
    else if (kind == "series")
    {
        if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
            QMessageBox::warning(this, tr("Error"), problem);
        else
            loaded = loadFiles({path}, QFileInfo(path).fileName());
    }

    if (!loaded)
        return;

    QSettings().setValue("history/last_volume_directory",
                         startDirectoryAfter(path, kind == "folder"));

    recentVolumes_->add(entry);
}

bool VolumeWindow::runLoad(
    const std::function<volume_loader::Result(const volume_loader::ProgressCallback&)>& job,
    const QString& sourceName)
{
    QProgressDialog progress(tr("Loading the volume..."), tr("Cancel"), 0, 100, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(400);

    const auto result = job(
        [&progress](int done, int total)
        {
            progress.setMaximum(total);
            progress.setValue(done);

            return !progress.wasCanceled();
        });

    progress.close();

    if (result.cancelled)
        return false;

    if (!result.ok())
    {
        QMessageBox::warning(this, tr("Error"), result.error);
        return false;
    }

    setVolume(result.volume, result.geometry);

    sourceName_ = sourceName;

    setTitleFor(sourceName);

    const QString typeName = QString::fromLatin1(voxelTypeName(result.volume->type()));

    QString message = tr("Volume loaded: %1 x %2 x %3, %4")
                          .arg(result.volume->width())
                          .arg(result.volume->height())
                          .arg(result.volume->depth())
                          .arg(typeName);

    if (!result.note.isEmpty())
        message += QStringLiteral(" - ") + result.note;

    statusBar()->showMessage(message, 12000);

    return true;
}

void VolumeWindow::setTitleFor(const QString& sourceName)
{
    // The name of the application is added by Qt, as for the other sessions.
    setWindowTitle(QString("%1 - %2 x %3 x %4, %5")
                       .arg(sourceName)
                       .arg(volume_->width())
                       .arg(volume_->height())
                       .arg(volume_->depth())
                       .arg(QString::fromLatin1(voxelTypeName(volume_->type()))));
}

void VolumeWindow::loadDemoVolume()
{
    const auto result = volume_loader::loadVolumeFile(kDemoVolumePath);

    if (result.ok())
    {
        setVolume(result.volume, result.geometry);
        setTitleFor(tr("MRHead (demo)"));
        return;
    }

    // The embedded volume cannot be read: start on a synthetic one instead.
    setVolume(std::make_shared<const AnyVolume>(makeTestVolume(96)));
}

void VolumeWindow::setupControlBar()
{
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
    restartButton_->setToolTip(tr("Run the active contour."));
    restartButton_->setIcon(startResumeIcon_);

    togglePauseButton_ = new AnimatedPushButton(tr("Resume"));
    togglePauseButton_->setTransitionEffect(TransitionEffect::Flip);
    togglePauseButton_->setClickAnimation(ClickAnimation::None);
    togglePauseButton_->setToolTip(tr("Resume the active contour execution."));
    togglePauseButton_->setIcon(pauseIcon_);

    stepButton_ = new AnimatedPushButton(tr("Step"));
    stepButton_->setToolTip(tr("Advance the active contour by one iteration."));
    stepButton_->setIcon(
        il::loadIcon(QIcon::ThemeIcon::GoNext, ":/icons/actions/go-next-symbolic.svg"));
    stepButton_->setAutoRepeat(true);
    stepButton_->setAutoRepeatDelay(300);
    stepButton_->setAutoRepeatInterval(100);

    convergeButton_ = new AnimatedPushButton(tr("Converge"));
    convergeButton_->setToolTip(tr("Run until completion without displaying intermediate steps."));
    convergeButton_->setIcon(il::loadIcon(QIcon::ThemeIcon::MediaSeekForward,
                                          ":/icons/media/media-seek-forward-symbolic.svg"));

    const int w = AnimatedPushButton::recommendedWidth(
        *restartButton_,
        {tr("Start"), tr("Restart"), tr("Pause"), tr("Resume"), tr("Step"), tr("Converge")});

    for (AnimatedPushButton* button :
         {restartButton_, togglePauseButton_, stepButton_, convergeButton_})
    {
        button->setFixedWidth(w);
        button->setEnabled(false); // until the worker is ready
    }

    configurationActions_ = new ConfigurationActionsWidget(this);
    captureWidget_ = new CaptureControlsWidget(this);

    // Same layout as the control bar of the image session: margins, spacing and a stretch that
    // pushes the configuration buttons to the right.
    auto* controlBar = new QWidget(this);
    auto* controlLayout = new QHBoxLayout(controlBar);
    controlLayout->setContentsMargins(8, 4, 8, 4);
    controlLayout->setSpacing(ui::kControlSpacing);

    controlLayout->addWidget(restartButton_);
    controlLayout->addWidget(togglePauseButton_);
    controlLayout->addWidget(stepButton_);
    controlLayout->addWidget(convergeButton_);
    controlLayout->addSpacing(3 * ui::kControlSpacing);
    controlLayout->addWidget(captureWidget_);
    controlLayout->addStretch();
    controlLayout->addWidget(configurationActions_);

    auto* bar = new QToolBar(tr("Segmentation"), this);
    bar->setObjectName("volume_toolbar_segmentation"); // required by saveState()/restoreState()
    bar->setMovable(false);
    bar->addWidget(controlBar);

    addToolBar(Qt::TopToolBarArea, bar);

    connect(configurationActions_, &ConfigurationActionsWidget::sessionSettingsRequested, this,
            &VolumeWindow::openSettingsDialog);

    connect(configurationActions_, &ConfigurationActionsWidget::preferencesRequested, this,
            []()
            {
                PreferencesDialog::showDialog();
            });

    // New algorithm settings are applied right away: the segmentation starts again.
    connect(&ApplicationSettings::instance(), &ApplicationSettings::volumeSettingsChanged, this,
            [this]
            {
                if (!volume_ || volume_->isEmpty())
                    return;

                worker_->cancel();
                requestedGeneration_ = 0;
                clearSegmentation();

                // The worker prepares the volume again (downscale, noise) and sends it back.
                initializeSegmentation();
            });

    // The buttons over a maximized view do the same as those of the control bar.
    focusControls_ = new FocusedViewControls(this);

    auto* focusBar = focusControls_->bar();

    focusBar->restartButton()->setIcon(startResumeIconFs_);
    focusBar->pauseButton()->setIcon(pauseIconFs_);
    focusBar->stepButton()->setIcon(
        il::loadIcon(":/icons/actions/go-next-symbolic.svg", il::IconMode::Light));
    focusBar->convergeButton()->setIcon(
        il::loadIcon(":/icons/media/media-seek-forward-symbolic.svg", il::IconMode::Light));

    for (AnimatedPushButton* button : {focusBar->restartButton(), focusBar->pauseButton(),
                                       focusBar->stepButton(), focusBar->convergeButton()})
        button->setEnabled(false); // until the worker is ready

    const auto connectButtons = [this](AnimatedPushButton* button, AnimatedPushButton* focusButton,
                                       void (VolumeProcessingWorker::*action)())
    {
        const auto run = [this, action]
        {
            (worker_.get()->*action)();
        };

        connect(button, &QPushButton::clicked, this, run);
        connect(focusButton, &QPushButton::clicked, this, run);
    };

    connectButtons(restartButton_, focusBar->restartButton(), &VolumeProcessingWorker::restart);
    connectButtons(togglePauseButton_, focusBar->pauseButton(),
                   &VolumeProcessingWorker::togglePause);
    connectButtons(stepButton_, focusBar->stepButton(), &VolumeProcessingWorker::step);
    connectButtons(convergeButton_, focusBar->convergeButton(),
                   &VolumeProcessingWorker::converge);
}

void VolumeWindow::openSettingsDialog()
{
    // A fresh dialog each time: it always starts from the settings in force.
    // The preview shows the slice that the cursor is on.
    const int slice =
        volume_ && !volume_->isEmpty() ? cursor_->sliceIndex(fluvel_ip::VolumeAxis::Axial) : 0;

    // The point of the views, in voxels of the volume as loaded (the views may show a smaller
    // volume, the one that the segmentation works on).
    std::array<int, 3> cursorVoxel{-1, -1, -1};

    if (volume_ && !volume_->isEmpty() && shown_ && !shown_->isEmpty())
    {
        const auto position = cursor_->position();

        const std::array<int, 3> shownSize{shown_->width(), shown_->height(), shown_->depth()};
        const std::array<int, 3> loadedSize{volume_->width(), volume_->height(), volume_->depth()};

        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            const double share = (position[axis] + 0.5) / shownSize[axis];

            cursorVoxel[axis] = std::clamp(static_cast<int>(share * loadedSize[axis]), 0,
                                           loadedSize[axis] - 1);
        }
    }

    auto* dialog =
        new VolumeSettingsDialog(ApplicationSettings::instance().volumeSettings().compute, volume_,
                                 geometry_.orientation, slice, cursorVoxel, this);

    dialog->setAttribute(Qt::WA_DeleteOnClose);

    connect(dialog, &VolumeSettingsDialog::volumeComputeSettingsAccepted,
            &ApplicationSettings::instance(), &ApplicationSettings::setVolumeComputeSettings);

    dialog->open();
}

void VolumeWindow::initializeSegmentation()
{
    if (!volume_ || volume_->isEmpty())
        return;

    // The worker publishes the initial contour once ready: the slices show it.
    requestedGeneration_ =
        worker_->initialize(volume_, ApplicationSettings::instance().volumeSettings().compute);

    iterationLabel_->clear();
    statusBar()->showMessage(tr("Preparing the segmentation..."));
}

void VolumeWindow::updateButtonState(WorkerState state)
{
    const bool enabled = state != WorkerState::Uninitialized && state != WorkerState::Initializing;

    const bool pauseEnabled = state == WorkerState::Running || state == WorkerState::Suspended;

    restartButton_->setEnabled(enabled);
    stepButton_->setEnabled(enabled);
    convergeButton_->setEnabled(enabled);
    togglePauseButton_->setEnabled(pauseEnabled);

    // The buttons over a maximized view have no text.
    auto* focusBar = focusControls_->bar();

    focusBar->restartButton()->setEnabled(enabled);
    focusBar->stepButton()->setEnabled(enabled);
    focusBar->convergeButton()->setEnabled(enabled);
    focusBar->pauseButton()->setEnabled(pauseEnabled);

    if (state == WorkerState::Ready)
    {
        restartButton_->setText(tr("Start"));
        restartButton_->setToolTip(tr("Run the active contour."));
    }
    else if (state == WorkerState::Running || state == WorkerState::Suspended)
    {
        restartButton_->setText(tr("Restart"));
        restartButton_->setToolTip(tr("Restart the active contour from its initial state."));
    }

    if (state == WorkerState::Running)
    {
        togglePauseButton_->setText(tr("Pause"));
        togglePauseButton_->setToolTip(tr("Suspend execution and display the current state."));
    }
    else if (state == WorkerState::Suspended)
    {
        togglePauseButton_->setText(tr("Resume"));
        togglePauseButton_->setToolTip(tr("Resume the active contour execution."));
    }
}

void VolumeWindow::updateButtonIcons(WorkerState state)
{
    auto* focusBar = focusControls_->bar();

    if (state == WorkerState::Ready)
    {
        restartButton_->setIcon(startResumeIcon_);
        focusBar->restartButton()->setIcon(startResumeIconFs_);
    }
    else if (state == WorkerState::Running || state == WorkerState::Suspended)
    {
        restartButton_->setIcon(restartIcon_);
        focusBar->restartButton()->setIcon(restartIconFs_);
    }

    if (state == WorkerState::Running)
    {
        togglePauseButton_->setAnimatedIcon(pauseIcon_);
        focusBar->pauseButton()->setAnimatedIcon(pauseIconFs_);
    }
    else if (state == WorkerState::Suspended)
    {
        togglePauseButton_->setAnimatedIcon(startResumeIcon_);
        focusBar->pauseButton()->setAnimatedIcon(startResumeIconFs_);
    }
}

void VolumeWindow::clearSegmentation()
{
    lastPhi_.reset();
    updateExportAction();

    axialView_->setLevelSet(nullptr);
    coronalView_->setLevelSet(nullptr);
    sagittalView_->setLevelSet(nullptr);
    projectionView_->setLevelSet(nullptr);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    view3d_->setLevelSet(nullptr);
#endif
}

namespace
{

/// The image as a frame of the video: 32 bits, the size of the first frame (an image that has
/// another size is fitted in it, on a black background). An empty size is set by this image.
QImage videoFrameOf(const QImage& image, QSize& size)
{
    if (image.isNull())
        return {};

    QImage rgb = image.convertToFormat(QImage::Format_RGB32);

    if (!size.isValid())
    {
        // The encoders want even sizes.
        size = QSize(rgb.width() & ~1, rgb.height() & ~1);

        if (size.isEmpty())
        {
            size = QSize();
            return {};
        }
    }

    if (rgb.size() == size)
        return rgb;

    QImage frame(size, QImage::Format_RGB32);
    frame.fill(Qt::black);

    const QImage fitted = rgb.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    QPainter painter(&frame);
    painter.drawImage((size.width() - fitted.width()) / 2, (size.height() - fitted.height()) / 2,
                      fitted);

    return frame;
}

} // namespace

void VolumeWindow::setupCapture()
{
    captureController_ = new CaptureController(this);

    // The capture controller does not read the application settings itself: it receives the
    // preferences now and whenever they change.
    auto& settings = ApplicationSettings::instance();

    captureController_->setSnapshotPreferences(settings.snapshotPreferences());

    connect(&settings, &ApplicationSettings::snapshotPreferencesChanged, captureController_,
            &CaptureController::setSnapshotPreferences);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    captureController_->setVideoRecordingPreferences(settings.videoRecordingPreferences());
    captureController_->setRecordingBufferSettings(settings.recordingBufferSettings());

    connect(&settings, &ApplicationSettings::videoRecordingPreferencesChanged, captureController_,
            &CaptureController::setVideoRecordingPreferences);

    connect(&settings, &ApplicationSettings::recordingBufferSettingsChanged, captureController_,
            &CaptureController::setRecordingBufferSettings);

    // The recording follows the segmentation, not the display of a volume.
    captureController_->setAutoRecordOnStream(false);

    captureWidget_->setAutoRecordAvailable(
        true, "capture/auto_record_volume",
        tr("Start recording automatically when the segmentation starts."));

    // A new image of the shell is a new frame of the video: the MIP view is the one recorded.
    connect(projectionView_, &VolumeProjectionView::contourRefreshed, this,
            [this]
            {
                // The 3D view is the one recorded when it is shown, as for the snapshot.
                if (captureController_->isAcceptingFrames() && mipShown_ && !view3dShown_)
                    submitRecordingFrame(projectionView_->nativeImage());
            });

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    view3dFrameTimer_ = new QTimer(this);
    view3dFrameTimer_->setSingleShot(true);
    view3dFrameTimer_->setInterval(kView3dFrameMs);

    connect(view3dFrameTimer_, &QTimer::timeout, this, &VolumeWindow::submitView3dFrame);
#endif

    // The next video can have the size of the view when it starts.
    connect(captureController_, &CaptureController::recordingStateChanged, this,
            [this](RecorderState state)
            {
                if (state == RecorderState::Stopped)
                    recordingSize_ = QSize();
            });
#endif

    captureWidget_->setCaptureController(captureController_);

    // Reports recording and snapshot events (status bar, message boxes).
    new CaptureStatusPresenter(this, captureController_);

    connect(captureController_, &CaptureController::snapshotRequested, this,
            [this]
            {
                captureController_->saveSnapshot(composedSnapshot());
            });
}

QImage VolumeWindow::composedSnapshot() const
{
    // Each view is drawn at its own resolution, as the image windows do: the size of the window
    // and the zoom do not change the snapshot.
    QList<QImage> images;
    // The color of the frame of each image: the one of its plane (none for the projections).
    QList<QColor> frames;
    int side = 0;

    using fluvel_ip::VolumeAxis;

    const std::array<std::pair<const VolumeSliceView*, VolumeAxis>, 3> slices{
        {{axialView_, VolumeAxis::Axial},
         {coronalView_, VolumeAxis::Coronal},
         {sagittalView_, VolumeAxis::Sagittal}}};

    for (const auto& [view, axis] : slices)
    {
        if (!view->isVisible())
            continue;

        const QImage image = view->nativeImage();

        if (image.isNull())
            continue;

        side = std::max({side, image.width(), image.height()});
        images.append(image);
        frames.append(planeColor(axis));
    }

    // One view of the volume as a whole: the 3D view when it is shown (it looks better), else
    // the MIP view.
    QImage projection;

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    // Drawn again as big as the biggest slice.
    if (view3dShown_)
        projection = view3d_->renderedImage(std::clamp(side > 0 ? side : 512, 256, 1024));
#endif

    if (projection.isNull() && mipShown_)
        projection = projectionView_->nativeImage();

    if (!projection.isNull())
    {
        images.append(projection);
        frames.append(QColor());
    }

    if (images.isEmpty())
        return {};

    // A grid of two columns, with cells as big as the biggest image, which is not scaled. A
    // margin around each image holds its frame, which shows where the data stop without
    // covering any pixel of them.
    constexpr int kFrame = 2;

    QSize cell;

    for (const QImage& image : images)
        cell = cell.expandedTo(image.size());

    cell += QSize(2 * kFrame, 2 * kFrame);

    const int count = static_cast<int>(images.size());
    const int columns = std::min(count, 2);
    const int rows = (count + columns - 1) / columns;

    QImage result(cell.width() * columns, cell.height() * rows, QImage::Format_RGB32);
    result.fill(Qt::black);

    QPainter painter(&result);

    for (int i = 0; i < count; ++i)
    {
        const int x = (i % columns) * cell.width() + (cell.width() - images[i].width()) / 2;
        const int y = (i / columns) * cell.height() + (cell.height() - images[i].height()) / 2;

        if (frames[i].isValid())
            painter.fillRect(QRect(QPoint(x - kFrame, y - kFrame),
                                   images[i].size() + QSize(2 * kFrame, 2 * kFrame)),
                             frames[i]);

        painter.drawImage(x, y, images[i]);
    }

    return result;
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void VolumeWindow::submitRecordingFrame(const QImage& image)
{
    VideoFrame frame;
    frame.image = videoFrameOf(image, recordingSize_);

    if (!frame.image.isNull())
        captureController_->submitFrame(frame);
}

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D

void VolumeWindow::submitView3dFrame()
{
    if (captureController_->isAcceptingFrames() && view3dShown_)
        submitRecordingFrame(view3d_->renderedImage(kView3dVideoSide));
}

#endif

void VolumeWindow::followSegmentationState(WorkerState state)
{
    if (!captureController_)
        return;

    // A new run starts (resuming after a pause does not count).
    if (state == WorkerState::Running && previousState_ != WorkerState::Suspended)
        captureController_->requestAutoRecording();

    if (state != WorkerState::Running && state != WorkerState::Suspended)
        captureController_->cancelAutoRecording();

    // The last shell is drawn a moment after the last level set: the video waits for it.
    if (state == WorkerState::Finished && captureController_->isRecording())
    {
        QTimer::singleShot(kLastFrameDelayMs, this,
                           [this]
                           {
                               if (captureController_->isRecording())
                                   captureController_->stopRecording();
                           });
    }

    previousState_ = state;
}

#endif

void VolumeWindow::updateExportAction()
{
    if (exportMaskAct_)
        exportMaskAct_->setEnabled(lastPhi_ != nullptr && volume_ != nullptr);
}

void VolumeWindow::exportMask()
{
    if (!lastPhi_ || !volume_)
        return;

    namespace vf = volume_formats;

    const bool compressed = vf::compressionAvailable();

    const QString nrrdFilter = QStringLiteral("NRRD (*.nrrd)");
    const QString niftiGzFilter = QStringLiteral("NIfTI (*.nii.gz)");
    const QString niftiFilter = QStringLiteral("NIfTI (*.nii)");

    QStringList filters{nrrdFilter};

    if (compressed)
        filters << niftiGzFilter;

    filters << niftiFilter;

    // The mask is saved in the family of the volume that was read, NRRD for the others.
    const QString lowerName = sourceName_.toLower();
    const bool niftiSource =
        lowerName.endsWith(QLatin1String(".nii")) || lowerName.endsWith(QLatin1String(".nii.gz"));

    QString selectedFilter = niftiSource ? (compressed ? niftiGzFilter : niftiFilter) : nrrdFilter;

    const QString baseName = sourceName_.isEmpty() ? QStringLiteral("volume")
                                                   : QFileInfo(sourceName_).completeBaseName();

    // "volume.nii.gz" has the complete base name "volume.nii": the second suffix goes too.
    const QString stem = baseName.endsWith(QLatin1String(".nii"), Qt::CaseInsensitive)
                             ? baseName.chopped(4)
                             : baseName;

    const QString suffix = selectedFilter == nrrdFilter      ? QStringLiteral(".nrrd")
                           : selectedFilter == niftiGzFilter ? QStringLiteral(".nii.gz")
                                                             : QStringLiteral(".nii");

    QSettings settings;
    const QString directory =
        settings
            .value("history/last_mask_directory",
                   settings.value("history/last_volume_directory", QDir::homePath()))
            .toString();

    QString path = QFileDialog::getSaveFileName(
        this, tr("Export segmentation"),
        QDir(directory).absoluteFilePath(stem + QStringLiteral("_mask") + suffix),
        filters.join(QStringLiteral(";;")), &selectedFilter);

    if (path.isEmpty())
        return;

    // A name without a known extension gets the one of the chosen format.
    auto format = vf::formatOfPath(path);

    if (!format)
    {
        path += selectedFilter == nrrdFilter      ? QStringLiteral(".nrrd")
                : selectedFilter == niftiGzFilter ? QStringLiteral(".nii.gz")
                                                  : QStringLiteral(".nii");
        format = vf::formatOfPath(path);
    }

    if (!format)
        return;

    settings.setValue("history/last_mask_directory", QFileInfo(path).absolutePath());

    if (*format == vf::FileFormat::Nifti &&
        path.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive) && !compressed)
    {
        QMessageBox::warning(this, tr("Error"), tr("This version cannot write compressed files."));
        return;
    }

    const auto& phi = *lastPhi_;

    const int width = volume_->width();
    const int height = volume_->height();
    const int depth = volume_->depth();

    if (phi.width() <= 0 || phi.height() <= 0 || phi.depth() <= 0 || phi.width() > width ||
        phi.height() > height || phi.depth() > depth)
        return;

    QGuiApplication::setOverrideCursor(Qt::WaitCursor);

    // The level set can be smaller than the volume (downscale): each of its voxels covers a
    // block of voxels, found as the views do (see VolumeSliceView::refreshContour()).
    const auto indexMap = [](int volumeSize, int phiSize)
    {
        std::vector<int> map(static_cast<std::size_t>(volumeSize));
        const double ratio = static_cast<double>(volumeSize) / phiSize;

        for (int i = 0; i < volumeSize; ++i)
            map[static_cast<std::size_t>(i)] = std::min(phiSize - 1, static_cast<int>(i / ratio));

        return map;
    };

    const std::vector<int> mapX = indexMap(width, phi.width());
    const std::vector<int> mapY = indexMap(height, phi.height());
    const std::vector<int> mapZ = indexMap(depth, phi.depth());

    std::vector<std::uint8_t> mask(static_cast<std::size_t>(width) * height * depth);
    std::size_t next = 0;

    for (int z = 0; z < depth; ++z)
    {
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                // The inside region and its boundary are negative, the outside is positive.
                const auto value = static_cast<std::int8_t>(
                    phi.at(mapX[static_cast<std::size_t>(x)], mapY[static_cast<std::size_t>(y)],
                           mapZ[static_cast<std::size_t>(z)]));

                mask[next++] = value < 0 ? 1 : 0;
            }
        }
    }

    vf::MaskGeometry geometry;
    geometry.width = width;
    geometry.height = height;
    geometry.depth = depth;
    geometry.spacing = volume_->spacing();
    geometry.orientation = geometry_.orientation;
    geometry.origin = geometry_.origin;

    const QString problem = vf::writeMask(path, *format, geometry, mask);

    QGuiApplication::restoreOverrideCursor();

    if (!problem.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), problem);
        return;
    }

    statusBar()->showMessage(tr("Segmentation exported: %1").arg(QDir::toNativeSeparators(path)), 12000);
}

void VolumeWindow::updateShownVolume(bool keepPosition)
{
    const bool preprocessed = ApplicationSettings::instance().volumeSettings().display.background ==
                              BackgroundImage::Preprocessed;

    const auto& wanted = (preprocessed && processed_) ? processed_ : volume_;

    if (wanted == shown_)
        return;

    // The place of the cursor, as a share of each side of the volume.
    std::array<double, 3> share{0.5, 0.5, 0.5};
    const bool hadVolume = shown_ && !shown_->isEmpty();

    if (keepPosition && hadVolume)
    {
        const auto position = cursor_->position();

        share = {(position[0] + 0.5) / shown_->width(), (position[1] + 0.5) / shown_->height(),
                 (position[2] + 0.5) / shown_->depth()};
    }

    shown_ = wanted;

    // The preprocessed volume lies as the loaded one: the same geometry is shown.
    axialView_->setVolume(shown_, geometry_.orientation);
    coronalView_->setVolume(shown_, geometry_.orientation);
    sagittalView_->setVolume(shown_, geometry_.orientation);
    projectionView_->setVolume(shown_, geometry_.orientation);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    view3d_->setVolume(shown_, geometry_.orientation);
#endif

    if (shown_ && !shown_->isEmpty())
    {
        cursor_->setShape(shown_->width(), shown_->height(), shown_->depth());

        if (keepPosition && hadVolume)
            cursor_->setPosition(static_cast<int>(share[0] * shown_->width()),
                                 static_cast<int>(share[1] * shown_->height()),
                                 static_cast<int>(share[2] * shown_->depth()));
    }
    else
        cursor_->setShape(0, 0, 0);

    // The views start with the default window of the volume: the control must show the same.
    if (shown_ && !shown_->isEmpty())
    {
        const auto [lowest, highest] = shown_->displayRange();
        contrastControl_->setLimits(lowest, highest, shown_->defaultWindow(),
                                    shown_->type() != VoxelType::Float32, shown_->histogram());

        // No signal when the window does not change: the status bar is set here too.
        showWindowText(contrastControl_->window());

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
        view3d_->setWindow(shown_->defaultWindow());
#endif
    }

    // The views forget the segmentation of the previous volume: they get the last one again.
    if (lastPhi_)
    {
        axialView_->setLevelSet(lastPhi_);
        coronalView_->setLevelSet(lastPhi_);
        sagittalView_->setLevelSet(lastPhi_);
        projectionView_->setLevelSet(lastPhi_);
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
        view3d_->setLevelSet(lastPhi_);
#endif
    }
}

void VolumeWindow::setVolume(std::shared_ptr<const AnyVolume> volume,
                             const VolumeGeometry& geometry)
{
    // A segmentation of the previous volume is abandoned, and its results are ignored.
    worker_->cancel();
    requestedGeneration_ = 0;

    volume_ = std::move(volume);
    geometry_ = geometry;
    processed_.reset();
    shown_.reset();

    if (captureController_)
    {
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
        // The video of the previous volume ends here.
        if (captureController_->isRecording())
            captureController_->stopRecording();
#endif
        captureController_->setStreaming(volume_ && !volume_->isEmpty());
    }

    // The name of the source is set by the loading, once the volume is shown.
    sourceName_.clear();

    clearSegmentation();

    displayWidget_->setPreprocessingAvailable(false);

    // The source volume is shown until the worker has prepared the volume to segment.
    updateShownVolume(false);

    initializeSegmentation();
}

void VolumeWindow::showWindowText(const fluvel_ip::VoxelWindow& window)
{
    const QString text = windowDescription(window);

    intensityGroup_->setTitle(tr("Intensity window") + QStringLiteral(" (%1)").arg(text));
    windowLabel_->setText(text);
}

void VolumeWindow::updateProbe()
{
    if (!shown_ || shown_->isEmpty())
    {
        probeLabel_->clear();
        return;
    }

    const auto [x, y, z] = cursor_->position();
    const double value = shown_->valueAt(x, y, z);

    // Whole numbers for integer voxels, a few significant digits for floating point ones.
    const QString text = shown_->type() == VoxelType::Float32 ? QString::number(value, 'g', 6)
                                                              : QString::number(value, 'f', 0);

    probeLabel_->setText(tr("Voxel (%1, %2, %3)   Value: %4").arg(x).arg(y).arg(z).arg(text));
}

void VolumeWindow::showDropOverlay(bool shown)
{
    if (shown)
    {
        dropOverlay_->setGeometry(rect());
        dropOverlay_->raise();
    }

    dropOverlay_->setVisible(shown);
}

void VolumeWindow::dragEnterEvent(QDragEnterEvent* event)
{
    // Checked once here: the mouse then moves over the window many times.
    dropPossible_ = classifyDrop(event->mimeData()->urls()).kind != DropKind::None;

    if (!dropPossible_)
    {
        event->ignore();
        return;
    }

    showDropOverlay(true);
    event->acceptProposedAction();
}

void VolumeWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (dropPossible_)
        event->acceptProposedAction();
    else
        event->ignore();
}

void VolumeWindow::dragLeaveEvent(QDragLeaveEvent* event)
{
    dropPossible_ = false;
    showDropOverlay(false);
    QMainWindow::dragLeaveEvent(event);
}

void VolumeWindow::dropEvent(QDropEvent* event)
{
    dropPossible_ = false;
    showDropOverlay(false);

    const Drop drop = classifyDrop(event->mimeData()->urls());

    if (drop.kind == DropKind::None)
    {
        event->ignore();
        return;
    }

    event->acceptProposedAction();

    // The loading blocks (progress dialog, raw dialog): leave the drop first, so that the file
    // manager is not kept waiting.
    QTimer::singleShot(0, this,
                       [this, drop]
                       {
                           const QString& first = drop.paths.first();

                           switch (drop.kind)
                           {
                               case DropKind::Folder:
                                   openRecentEntry("folder:" + first);
                                   break;

                               case DropKind::VolumeFile:
                                   openRecentEntry("volume:" + first);
                                   break;

                               case DropKind::RawFile:
                                   openRecentEntry("raw:" + first);
                                   break;

                               case DropKind::Images:
                               {
                                   // One file is a multi-page file: its pages are the slices.
                                   if (drop.paths.size() == 1)
                                   {
                                       openRecentEntry("series:" + first);
                                       break;
                                   }

                                   const QStringList ordered =
                                       volume_loader::sortedNaturally(drop.paths);
                                   const QString folder = QFileInfo(ordered.first()).absolutePath();

                                   QSettings().setValue("history/last_volume_directory", folder);

                                   // Several files are stored as their folder.
                                   if (loadFiles(ordered, QFileInfo(ordered.first()).fileName()))
                                       recentVolumes_->add("folder:" + folder);

                                   break;
                               }

                               case DropKind::None:
                                   break;
                           }
                       });
}

void VolumeWindow::showEvent(QShowEvent* event)
{
    il::applyWindowIcon(this);

    emit volumeWindowShown();
    QMainWindow::showEvent(event);
}

void VolumeWindow::setFocusedFrame(QWidget* view, bool focused)
{
    if (!view)
        return;

    // The margins of the views, taken away while one is maximized.
    constexpr int kMargin = 2;
    const int margin = focused ? 0 : kMargin;

    if (view->layout())
        view->layout()->setContentsMargins(margin, margin, margin, margin);
}

void VolumeWindow::toggleFocusedView(QWidget* source)
{
    if (focusedDock_)
    {
        leaveFocusedView();
        return;
    }

    // The dock that holds the view (a floating dock is already a window of its own).
    QWidget* parent = source;

    while (parent && !qobject_cast<QDockWidget*>(parent))
        parent = parent->parentWidget();

    auto* dock = qobject_cast<QDockWidget*>(parent);

    if (!dock || dock->isFloating())
        return;

    focusState_ = saveState();
    focusWasMaximized_ = isMaximized();
    focusedDock_ = dock;

    const auto docks = findChildren<QDockWidget*>();

    for (auto* other : docks)
    {
        if (other != dock)
            other->hide();
    }

    const auto toolBars = findChildren<QToolBar*>();

    for (auto* bar : toolBars)
        bar->hide();

    menuBar()->hide();
    statusBar()->hide();

    // The panel goes too, with the slide it may be doing.
    if (panelAnimation_)
        panelAnimation_->stop();

    panelContent_->setFixedWidth(panelWidth_);
    panelContent_->hide();

    // The whole window is for the view: no title bar, no margin and no colored frame around the
    // image (the light background of the window would show as a line at the edge).
    dock->setTitleBarWidget(new QWidget(dock));
    setFocusedFrame(dock->widget(), true);

    leaveFocusShortcut_->setEnabled(true);
    showFullScreen();

    // The four buttons of the segmentation, over the image of the view.
    // The widgets of the view under its image go with them, in the same floating panel.
    QWidget* display = dock->widget();
    QWidget* controls = nullptr;

    if (auto* slice = qobject_cast<VolumeSliceView*>(display))
    {
        display = slice->displayWidget();
        controls = slice->controlsWidget();
    }
    else if (auto* projection = qobject_cast<VolumeProjectionView*>(display))
    {
        display = projection->displayWidget();
        controls = projection->controlsWidget();
    }
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    else if (auto* panel3d = qobject_cast<Volume3DPanel*>(display))
    {
        display = panel3d->displayWidget();
        controls = panel3d->controlsWidget();
    }
#endif

    focusControls_->start(display, controls);
}

void VolumeWindow::leaveFocusedView()
{
    if (!focusedDock_)
        return;

    focusControls_->stop();

    setFocusedFrame(focusedDock_->widget(), false);

    QWidget* title = focusedDock_->titleBarWidget();

    focusedDock_->setTitleBarWidget(nullptr);
    delete title;
    focusedDock_.clear();

    leaveFocusShortcut_->setEnabled(false);

    // The docks and the toolbars come back as they were, with the tab that was on top.
    restoreState(focusState_);

    menuBar()->show();
    statusBar()->show();
    panelContent_->setVisible(panelShown_);

    if (focusWasMaximized_)
        showMaximized();
    else
        showNormal();
}

void VolumeWindow::closeEvent(QCloseEvent* event)
{
    // The layout saved is the one of the user, not the maximized view.
    const bool wasFocused = !focusedDock_.isNull();

    leaveFocusedView();

    QSettings settings;

    if (!wasFocused)
        settings.setValue("ui_geometry/volume_window", saveGeometry());

    settings.setValue("ui_geometry/volume_window_state", saveState(kLayoutVersion));

    emit volumeWindowClosed();
    QMainWindow::closeEvent(event);
}

} // namespace fluvel
