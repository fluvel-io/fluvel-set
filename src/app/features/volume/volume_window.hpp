// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "contour_types.hpp"
#include "processing_worker_types.hpp"
#include "volume_loader.hpp"
#include "volume_processing_worker.hpp"

#include <QIcon>
#include <QImage>
#include <QMainWindow>
#include <QPointer>
#include <QSize>

#include <array>
#include <functional>
#include <memory>
#include <optional>

class QCloseEvent;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QAction;
class QTimer;
class QDockWidget;
class QGroupBox;
class QShortcut;
class QLabel;
class QProgressDialog;
class QShowEvent;
class QVariantAnimation;

namespace fluvel
{

struct ContourStyleConfig;

class AnimatedPushButton;
class CaptureController;
class CaptureControlsWidget;
class ConfigurationActionsWidget;
class ContrastControl;
class FocusedViewControls;
class MaskComparisonWindow;
class RecentFilesMenu;
class VolumeDisplayWidget;
class VolumeCursor;
class VolumeController;
class VolumeProjectionView;
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
class Volume3DPanel;
#endif
class VolumeSliceView;

/**
 * @brief Window of the volume session.
 *
 * Shows a volume through three orthogonal slice views (axial, coronal, sagittal), each with
 * its own slider, a maximum intensity projection (MIP) of the volume, a dock to choose the
 * range of values shown, and a dock reserved for the future 3D view. The views are dock
 * widgets: they can be moved, floated or closed, and the layout is saved with the window.
 *
 * The window is the view of the session, as ImageWindow and VideoWindow: the state of the
 * session (the volume, its geometry, the segmentation and its worker) belongs to
 * VolumeController. The window asks the controller on the actions of the user and shows what it
 * sends. It opens with the demo volume.
 */
class VolumeWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit VolumeWindow(QWidget* parent = nullptr);

    ~VolumeWindow() override;

signals:
    /// Emitted each time the window is shown.
    void volumeWindowShown();

    /// Emitted when the window is closed by the user.
    void volumeWindowClosed();

protected:
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

    /// Files, a folder or a series of images dropped on the window are opened as a volume.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void setupMenus();
    void openImageSeries();
    void openFolder();

    /// Shows the place and the value of the voxel under the cursor in the status bar.
    void updateProbe();

    /// Shows the intensity window in the title of its group and in the status bar.
    void showWindowText(const fluvel_ip::VoxelWindow& window);
    void openVolumeFile();
    void openRawVolume();

    /// Asks where to save, then writes the inside of the contour as a volume of 0 and 1.
    void exportMask();

    /// Shows the end of an export (see VolumeController::exportMask()).
    void onMaskExported(const QString& path, const QString& problem);

    /// Shows the window that compares two masks.
    void showMaskComparison();

    /// What to remember once a loading succeeds: its recent entry, and the folder where the next
    /// file dialog opens (empty: unchanged).
    struct AfterLoad
    {
        QString recentEntry;
        QString directory;
    };

    /**
     * @name Loading
     *
     * Loads what the user asked in the dialogs, or what a recent entry describes. The controller
     * reads the files in another thread (see VolumeController); the window shows the progress,
     * and remembers @p after once the volume is loaded. Nothing is done during another loading.
     * @{
     */
    void loadFolderAt(const QString& folder, const AfterLoad& after);
    void loadVolumeFileAt(const QString& path, const AfterLoad& after);
    void loadRawVolumeAt(const QString& path, const AfterLoad& after);
    void loadFiles(const QStringList& files, const QString& sourceName, const AfterLoad& after);
    /** @} */

    /// A loading starts: the wait cursor, then the progress dialog after a moment.
    void onLoadingStarted();

    /// Shows the progress of the reading.
    void onLoadingProgress(int done, int total);

    /// A loading ended: hides the progress, and remembers the entry when it succeeded.
    void onLoadingFinished(bool loaded);

    /// Opens a recent entry: its kind (folder, series, volume, raw) then a colon and its path.
    void openRecentEntry(const QString& entry);

    /// Shows (or hides) a light veil over the window while something is dragged over it.
    void showDropOverlay(bool shown);

    /// Creates the toolbar that drives the segmentation (start, pause, step, converge).
    void setupControlBar();

    /// Opens the dialog of the volume session settings.
    void openSettingsDialog();

    /// Enables the buttons and sets their texts and tooltips according to the worker state.
    void updateButtonState(WorkerState state);

    /// Sets the icons of the buttons according to the worker state.
    void updateButtonIcons(WorkerState state);

    /// Creates the controller of the session and shows what it sends.
    void setupController();

    /// Gives the intensity window to the views and to the status bar.
    void applyWindow(const fluvel_ip::VoxelWindow& window);

    /// Gives the new orientation of the volume to the views.
    void showOrientation(const VolumeOrientation& orientation);

    /// Gives the boundaries of a new state of the segmentation to the slice views and to the
    /// MIP (null: no segmentation).
    void showContour(const VolumeContour& contour);

    /// Gives the inside of the contour to the 3D view (null: no segmentation).
    void showInside(const VolumeInside& inside);

    /// Shows the status of the segmentation of the volume.
    void showDiagnostics(const fluvel_ip::ContourDiagnostics& d, bool streaming);

    /// Creates the capture of the views: the snapshot and, with FFmpeg, the video of the
    /// segmentation.
    void setupCapture();

    /// The views that are shown, side by side as they look now (null if none is shown).
    [[nodiscard]]
    QImage composedSnapshot() const;

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    /// Gives the image of the view shown in the video (with the contour) to the recording.
    void submitRecordingFrame(const QImage& image);

#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    /// Draws the 3D view again, with the last contour, and gives it to the recording.
    void submitView3dFrame();
#endif

    /// Starts and stops the recording with the segmentation, when asked to.
    void followSegmentationState(WorkerState state);
#endif

    /// Enables the export of the mask when there is a contour to export.
    void updateExportAction();

    /**
     * @brief Shows on the views the volume that the controller chose (see
     *        VolumeController::shownVolumeChanged()).
     *
     * @param volume The source volume, or the volume that the algorithm works on.
     * @param geometry Where it lies relative to the patient.
     * @param keepPosition The same volume shown otherwise (another spacing, prepared or not): the
     *                     cursor stays at the same place and the intensity window is kept,
     *                     instead of the middle and the default window of a new volume.
     */
    void showVolume(std::shared_ptr<const AnyVolume> volume, const VolumeGeometry& geometry,
                    bool keepPosition);

    /// Shows the wait cursor (or the normal one again) while a loading reads without a dialog.
    void setBusyCursor(bool busy);

    /// Shows the volume that the controller has just loaded: the title and a status message.
    void onVolumeOpened(const QString& sourceName, const QString& note);

    /// Sets the window title from the name of the source and the current volume.
    void setTitleFor(const QString& sourceName);

    QDockWidget* addSliceDock(const QString& title, const QString& objectName,
                              fluvel_ip::VolumeAxis axis, VolumeSliceView*& view);
    void setupDocks();

    /// Shows or hides the display panel with a short slide (the width goes from 0 to its own).
    /// The button of the control bar and the View menu follow it.
    void setDisplayPanelVisible(bool visible);

    /**
     * @brief Maximizes the view that sent a double click, or puts the layout back.
     *
     * The window goes full screen with this view alone (the menu, the toolbars, the status bar
     * and the other docks are hidden), as the other windows of the application do for their
     * image. Another double click, or Escape, restores the layout that was there.
     */
    void toggleFocusedView(QWidget* source);

    /// Takes the margins and the colored frame of a view away (or gives them back).
    static void setFocusedFrame(QWidget* view, bool focused);
    void leaveFocusedView();

    /// Gives the colors of the contour (and which boundaries are shown) to the views.
    void applyContourStyle(const ContourStyleConfig& style);

    /// The state of the session: the volume, its segmentation and the worker.
    VolumeController* controller_{nullptr};

    /// The volume that the views show (see showVolume()): kept to put the cursor at the same
    /// place of the next one.
    std::shared_ptr<const AnyVolume> shown_;

    /// True while the wait cursor is shown (see setBusyCursor()).
    bool busyCursor_{false};

    /// The progress of a loading (one dialog, shown again for each loading), and what to
    /// remember once it succeeds.
    QProgressDialog* loadProgress_{nullptr};
    AfterLoad afterLoad_;

    /// Whether the MIP and 3D views are the ones a tab shows (or are not hidden): the dock of a
    /// view hidden behind another tab still says it is visible.
    bool mipShown_{false};
    bool view3dShown_{false};

    CaptureController* captureController_{nullptr};
    CaptureControlsWidget* captureWidget_{nullptr};

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    /// Size of the images of the video being recorded (the first one sets it), and the state of
    /// the segmentation before the last change.
    QSize recordingSize_;

    /// Waits a little between two images of the 3D view, which is not drawn again for each level
    /// set.
    QTimer* view3dFrameTimer_{nullptr};
    WorkerState previousState_{WorkerState::Uninitialized};
#endif

    VolumeDisplayWidget* displayWidget_{nullptr};

    /// Display settings: the central widget of the window (the views are docks on its left), the
    /// slide that shows it, and whether it is shown (or going to be, when a slide is running).
    QWidget* panelContent_{nullptr};
    QAction* displayPanelAct_{nullptr};
    bool panelShown_{true};
    QVariantAnimation* panelAnimation_{nullptr};
    int panelWidth_{0};

    /// State of the window before a view was maximized (see toggleFocusedView()).
    QByteArray focusState_;
    QPointer<QDockWidget> focusedDock_;
    QShortcut* leaveFocusShortcut_{nullptr};
    bool focusWasMaximized_{false};

    /// Veil shown over the window while a drop is possible.
    QWidget* dropOverlay_{nullptr};

    /// True while what is dragged over the window can be opened (checked when it enters).
    bool dropPossible_{false};

    VolumeCursor* cursor_{nullptr};
    QGroupBox* intensityGroup_{nullptr};
    QLabel* windowLabel_{nullptr};
    QLabel* probeLabel_{nullptr};

    /// Shows the progress of the segmentation in the status bar, apart from the messages (capture,
    /// export...) which would otherwise be overwritten by each iteration.
    QLabel* iterationLabel_{nullptr};
    QAction* linkZoomAct_{nullptr};

    VolumeSliceView* axialView_{nullptr};
    VolumeSliceView* coronalView_{nullptr};
    VolumeSliceView* sagittalView_{nullptr};
    VolumeProjectionView* projectionView_{nullptr};
#ifdef FLUVEL_ENABLE_VOLUME_RENDERING_3D
    Volume3DPanel* view3d_{nullptr};
#endif
    ContrastControl* contrastControl_{nullptr};

    QAction* openSeriesAct_{nullptr};
    QAction* openFolderAct_{nullptr};
    QAction* openVolumeFileAct_{nullptr};
    QAction* openRawAct_{nullptr};
    QAction* exportMaskAct_{nullptr};
    QAction* compareMasksAct_{nullptr};

    /// Compares two masks read from files; created when first opened.
    MaskComparisonWindow* maskComparisonWindow_{nullptr};

    static constexpr qsizetype kMaxRecentVolumes{5};
    RecentFilesMenu* recentVolumes_{nullptr};

    ConfigurationActionsWidget* configurationActions_{nullptr};
    AnimatedPushButton* restartButton_{nullptr};
    AnimatedPushButton* togglePauseButton_{nullptr};
    AnimatedPushButton* stepButton_{nullptr};
    AnimatedPushButton* convergeButton_{nullptr};

    QIcon startResumeIcon_;
    QIcon restartIcon_;
    QIcon pauseIcon_;

    /// The same icons, light, for the buttons over a maximized view.
    QIcon startResumeIconFs_;
    QIcon restartIconFs_;
    QIcon pauseIconFs_;

    /// The four buttons shown over a maximized view.
    FocusedViewControls* focusControls_{nullptr};
};

} // namespace fluvel
