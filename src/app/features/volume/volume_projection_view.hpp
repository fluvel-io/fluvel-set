// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "contour_types.hpp"
#include "volume_contour.hpp"
#include "volume_geometry.hpp"
#include "volume_palette.hpp"
#include "volume_rendering.hpp"

#include <QImage>
#include <QWidget>

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

class QCheckBox;
class QComboBox;
class QGraphicsPixmapItem;
class QGraphicsPolygonItem;
class QLabel;
class QRadioButton;
class QSlider;
class QTimer;

namespace fluvel
{

class CompassOverlay;
class ImageViewerWidget;
class VolumeCursor;

/**
 * @brief Maximum intensity projection (MIP) of a volume that can be turned with the mouse.
 *
 * Dragging with the left button turns the volume (around the vertical axis and the horizontal
 * axis of the screen); the right button adjusts the contrast, as in the slice views. Four
 * radio buttons put the volume back in the oblique (three quarters, seen from above), axial,
 * coronal or sagittal view. The oblique view is the one shown at start. A small compass shows
 * where the patient is.
 *
 * A list chooses what a pixel takes from the voxels behind it: the largest value (MIP), the
 * largest value after a fade with the distance, so that what is near is not hidden by brighter
 * things behind, the top of the first structure above a threshold (local maximum), or the first
 * surface above a threshold, lit as a solid. A slider sets the fade or the threshold. These choices
 * are remembered between two runs.
 *
 * The planes of the slice views and the surface of the segmentation (see setContour()) are drawn
 * over the image; a check box hides each of them, and a list chooses the layer of the surface that
 * is drawn. A check box also hides the image itself (the display is black), to see the surface of
 * the segmentation alone. The choices are remembered too.
 *
 * The images are computed in a worker thread, so the window stays responsive. While the volume
 * is turned, a fast and coarse image is computed (from a reduced copy of a large volume); the
 * full image replaces it when the mouse is released. A new movement cancels the image in
 * progress, except a fast image, which is left to finish (the next one is then computed for the
 * latest direction): otherwise nothing would ever be shown if the mouse moves faster than the
 * images are computed.
 */
class VolumeProjectionView final : public QWidget
{
    Q_OBJECT

public:
    explicit VolumeProjectionView(QWidget* parent = nullptr);
    ~VolumeProjectionView() override;

    VolumeProjectionView(const VolumeProjectionView&) = delete;
    VolumeProjectionView& operator=(const VolumeProjectionView&) = delete;

    /// The widget that shows the image, without the buttons around it: what the controls of a
    /// maximized view are drawn over.
    [[nodiscard]]
    QWidget* displayWidget() const;

    /// The rows of widgets under the image (what the maximized view moves to its own panel).
    [[nodiscard]]
    QWidget* controlsWidget() const;

    /// Gives the view the volume to display (shared, not copied), which lies as @p orientation
    /// tells relative to the patient. The direction and the intensity window are kept: the window
    /// is not a property of the volume, the owner of the view gives it with setWindow().
    void setVolume(std::shared_ptr<const AnyVolume> volume, const VolumeOrientation& orientation);

    /// The volume lies otherwise relative to the patient: the image is made again, with the same
    /// direction, window and segmentation.
    void setOrientation(const VolumeOrientation& orientation);

    /// Sets the range of voxel values shown from black to white.
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /// Sets the colors of the image (a surface takes the color of its threshold, lit).
    void setPalette(VolumePalette palette);

    /// Puts the volume back in the axial, coronal or sagittal view.
    void setView(fluvel_ip::VolumeAxis axis);

    /// Puts the volume in the oblique view: three quarters, seen from above.
    void setObliqueView();

    /// Direction of the view.
    fluvel_ip::ProjectionCamera camera() const;

    /// Turns the volume to the given direction, with the full quality image at the end.
    void setCamera(const fluvel_ip::ProjectionCamera& camera);

    /**
     * @brief Draws the three planes of the slice views, through the point of a cursor.
     *
     * The planes are rectangles in the color of each view, that turn with the volume. A check box
     * hides them. The cursor is not owned.
     */
    void setCursor(VolumeCursor* cursor);

    /**
     * @brief Gives the segmentation to draw (null to remove it).
     *
     * The boundaries of the contour are drawn as a translucent lit shell over the image, whatever
     * the mode: they lie inside the body, so a surface rendering would otherwise hide them. A
     * check box hides it. The contours of a running segmentation come faster than they can be
     * drawn: the shell is made for the last one every few tenths of a second, the others are
     * dropped.
     */
    void setContour(VolumeContour contour);

    /// Sets the color of the shell (the one of the outer boundary), and whether it is shown.
    void setContourStyle(const ContourStyleConfig& style);

    /// The projection with the shell of the segmentation, at its own resolution (without the
    /// planes and the compass): the zoom and the size of the window do not change it.
    [[nodiscard]]
    QImage nativeImage() const;

    /// What a pixel takes from the voxels behind it.
    fluvel_ip::RenderMode mode() const;

    /// Chooses what a pixel takes from the voxels behind it.
    void setMode(fluvel_ip::RenderMode mode);

    /// Fade (depth mode) or threshold (local mode), from 0 to 100 %.
    int strength() const;

    /// Sets the fade of the current mode (depth) or its threshold (local), from 0 to 100 %.
    void setStrength(int percent);

    /// True while an image is being computed (for the tests).
    bool isBusy() const;

signals:
    /// Emitted when the shell of the segmentation has been drawn again from a new contour.
    void contourRefreshed();

    /// Emitted by a double click on the image: the window maximizes this view (or restores it).
    void toggleFullscreenRequested();

    /// Emitted when the user chooses other colors with the combo of the view.
    void paletteChanged(fluvel::VolumePalette palette);

    /// Emitted while the right button is dragged on the image, with the movement in pixels.
    void windowDragged(int dx, int dy);

    /// Emitted when an image has been computed and displayed. @p preview is true for the fast
    /// and coarse image.
    void imageShown(bool preview);

protected:
    /// Makes the image that was skipped while the view was hidden (see requestImage()).
    void showEvent(QShowEvent* event) override;

private:
    /// @param finalImage Also computes the full quality image after the fast one.
    void requestImage(bool finalImage);

    /// Stops the image in progress and waits for its thread.
    void stopWorker();

    /// Result of the worker thread (runs in the thread of the widget).
    void showResult(quint64 generation, fluvel_ip::VoxelProjection projection,
                    fluvel_ip::RenderMode mode, const fluvel_ip::ProjectionCamera& camera,
                    bool preview, bool last, std::shared_ptr<const AnyVolume> reduced);

    void updateCanvas();

    /**
     * @brief Places the planes for the current cursor.
     *
     * With a surface (modes Surface and Local) the planes are an image drawn with the depth of
     * the surface, so that what lies behind it is hidden. Otherwise they are three rectangles
     * that follow the camera at once.
     */
    void updatePlanes();

    /**
     * @brief Draws the shell of the segmentation for the image shown.
     *
     * A ray may cross several layers of the surface (a segmentation of a head has the skin, the
     * skull, the brain...): the list next to the check box chooses the one that is drawn, counted
     * from the viewer (1st, 2nd...) or from the back (last, 2nd from last...).
     *
     * In the modes with a surface (Surface and Local) the part of the shell that lies behind the
     * surface of the rendering is fainter: it is seen through a glass, and what is in front stays
     * clear.
     *
     * Made in the thread of the widget from the camera of the image (the shell and the image
     * always agree), so it costs a few passes over the boundary voxels and one over the pixels.
     */
    void updateContour();

    /// Lists the boundary voxels of the last contour received (if it has not been done yet).
    void collectContour();
    /// Checks the button of the given view (none after the volume has been turned by hand).
    void updateButtons(std::optional<fluvel_ip::VolumeAxis> checked, bool obliqueChecked = false);

    /// True for the modes where the slider is a threshold (local and surface).
    bool usesThreshold() const;

    /// Shows the slider and its label for the current mode.
    void updateModeControls();

    /// Options of the rendering for the current mode, window and volume.
    fluvel_ip::RenderOptions modeOptions() const;

    /// A change of the mode, the fade, the threshold or (in local mode) the window: a fast image
    /// at once, and the full one when nothing has changed for a moment.
    void settingsChanged();

    fluvel_ip::ProjectionCamera camera_;
    fluvel_ip::VoxelWindow window_;
    VolumePalette palette_{VolumePalette::Gray};
    std::shared_ptr<const AnyVolume> volume_;
    VolumeOrientation orientation_;

    /// Light copy of a large volume for the fast images (built by the worker, on demand).
    std::shared_ptr<const AnyVolume> reduced_;

    /// Last image computed, kept so that the window can change without a new computation.
    fluvel_ip::VoxelProjection projection_;

    /// Mode of the image kept (it can differ from the current mode until the new image comes).
    fluvel_ip::RenderMode projectionMode_{fluvel_ip::RenderMode::Maximum};

    /// Camera that made projection_ (the camera of the view may have moved since).
    fluvel_ip::ProjectionCamera projectionCamera_;

    std::thread worker_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    quint64 generation_{0};
    bool busy_{false};

    /// An image was asked for while the view was hidden (another tab, a closed dock): it is
    /// made when the view is shown again.
    bool imageStale_{false};

    /// True while the worker computes only a fast image (it is then left to finish).
    bool previewOnly_{false};

    /// A new fast image is wanted as soon as the one in progress is done.
    bool previewPending_{false};

    fluvel_ip::RenderMode mode_{fluvel_ip::RenderMode::Maximum};

    /// Fade of the depth mode and threshold of the local mode, in percent.
    int depthPercent_{60};
    int thresholdPercent_{50};

    ImageViewerWidget* viewer_{nullptr};
    CompassOverlay* compass_{nullptr};
    QCheckBox* imageCheck_{nullptr};
    QCheckBox* planesCheck_{nullptr};
    QCheckBox* contourCheck_{nullptr};

    /// Layer of the surface of the segmentation that is drawn (see updateContour()).
    QComboBox* contourLayerCombo_{nullptr};
    VolumeCursor* cursor_{nullptr};

    /// Rectangles of the planes of the sagittal (x), coronal (y) and axial (z) views.
    std::array<QGraphicsPolygonItem*, 3> planeItems_{};

    /// The planes as an image, when they are hidden behind a surface.
    QGraphicsPixmapItem* planeImageItem_{nullptr};

    /// The shell of the segmentation, as an image.
    QGraphicsPixmapItem* contourItem_{nullptr};

    /// Groups the contours of a running segmentation (only the last one is drawn).
    QTimer* contourTimer_{nullptr};

    /// Last contour received, and its voxels in the volume once listed (collectContour()).
    VolumeContour contour_;
    std::vector<fluvel_ip::VoxelIndex> contourVoxels_;
    /// Voxels of the volume per voxel of the grid of the contour (1 without downscale).
    double contourVoxelScale_{1.0};
    bool contourStale_{false};
    ContourStyleConfig contourStyle_{};

    QRadioButton* obliqueButton_{nullptr};
    std::array<QRadioButton*, 3> buttons_{};
    QComboBox* modeCombo_{nullptr};
    QComboBox* paletteCombo_{nullptr};
    QWidget* controls_{nullptr};
    QSlider* strengthSlider_{nullptr};
    QLabel* strengthLabel_{nullptr};
    QTimer* settleTimer_{nullptr};
};

} // namespace fluvel
