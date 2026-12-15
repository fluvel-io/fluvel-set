// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "contour_types.hpp"
#include "point_layer.hpp"
#include "volume_contour.hpp"
#include "volume_geometry.hpp"

#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

class QGraphicsLineItem;
class QGraphicsRectItem;
class QLabel;
class QSlider;

namespace fluvel
{

class ImageViewerWidget;
class VolumeCursor;

/// "W: width  L: level" of a displayed range (the usual way to describe a window).
QString windowDescription(const fluvel_ip::VoxelWindow& window);

/// Width of a pixel divided by its height for an image cut along @p axis (from the voxel spacing).
double pixelAspectOf(const fluvel_ip::VoxelSpacing& spacing, fluvel_ip::VolumeAxis axis);

/**
 * @brief View of one slice of a volume, with a slider to move through the slices.
 *
 * The slice shown is the one that goes through the point of a VolumeCursor, which the views can
 * share: a left click or drag on the image moves the point, and lines mark where the planes of
 * the other views cut this one.
 */
class VolumeSliceView final : public QWidget
{
    Q_OBJECT

public:
    explicit VolumeSliceView(fluvel_ip::VolumeAxis axis, QWidget* parent = nullptr);

    /// Gives the view the volume to display (shared, not copied), which lies as @p orientation
    /// tells relative to the patient. The slider goes to the middle. The intensity window is kept:
    /// it is not a property of the volume, the owner of the view gives it with setWindow().
    void setVolume(std::shared_ptr<const AnyVolume> volume, const VolumeOrientation& orientation);

    /// The volume lies otherwise relative to the patient: the slice is shown again, at the same
    /// place and with the same window.
    void setOrientation(const VolumeOrientation& orientation);

    int sliceIndex() const;

    /**
     * @brief Makes the view follow (and move) the point of a cursor shared with other views.
     *
     * Without this call the view uses a cursor of its own. The cursor is not owned.
     */
    void setCursor(VolumeCursor* cursor);

    /// The widget that shows the image, without the buttons around it: what the controls of a
    /// maximized view are drawn over.
    [[nodiscard]]
    QWidget* displayWidget() const;

    /// The rows of widgets under the image (what the maximized view moves to its own panel).
    [[nodiscard]]
    QWidget* controlsWidget() const;

    /**
     * @brief Gives the view the zoom of another one (same size of a pixel on the screen).
     *
     * Used to give the views of one volume the same zoom. @p fitted tells that the other view
     * shows its whole slice, so this one does too. A zoomed view is centered on the point of the
     * cursor. It does not emit zoomChanged().
     *
     * @param zoom Scale of the image (1 = one image pixel for one screen pixel).
     * @param fitted True when the other view shows its whole slice.
     */
    void setZoom(double zoom, bool fitted);

    /// Sets the range of voxel values shown from black to white.
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /**
     * @brief Draws the boundaries of a contour over the slices (shared, not copied).
     *
     * The inner and the outer boundary are drawn like the 2D contour. A null pointer, or a
     * contour whose grid is larger than the volume, removes them.
     *
     * The points of a running contour are filtered when the slice is drawn: the next contour
     * comes soon, sorting them would cost more. The points of a still contour (pause, step, end)
     * are sorted by slice once here: moving through the slices then only goes through the points
     * of the slice shown.
     */
    void setContour(VolumeContour contour);

    /// Sets the colors of the boundaries, and whether each of them is shown.
    void setContourStyle(const ContourStyleConfig& style);

    /// The slice with its contour, at the resolution of the volume (stretched like the view when
    /// the voxels are not cubic): the zoom and the size of the window do not change it.
    [[nodiscard]]
    QImage nativeImage() const;

signals:
    /// Emitted when the displayed slice changes.
    void sliceChanged(int index);

    /// Emitted when the user zooms this view: its scale (1 = one image pixel for one screen
    /// pixel) and whether it shows the whole slice.
    void zoomChanged(double zoom, bool fitted);

    /// Emitted while the middle button is dragged on the image, with the movement in pixels.
    void windowDragged(int dx, int dy);

    /// Emitted by a double click on the image: the window maximizes this view (or restores it).
    void toggleFullscreenRequested();

private:
    void refresh();

    /// Shows the boundaries of the contour that cross the displayed slice.
    void refreshContour();

    /// The axis of the volume that the slices cut (x = 0, y = 1, z = 2).
    int cutAxis() const noexcept;

    /// Follows the cursor: shows the right slice and places the crosshair.
    void onCursorMoved();

    /// Moves the cursor to the voxel under a point of the viewer (in viewer pixels).
    void pick(const QPoint& pos);

    void updateCrosshair();

    /// Position of the cursor in the scene of the viewer.
    QPointF cursorScenePos() const;

    /// Scrolls a zoomed view when the cursor has left it.
    void keepCursorVisible();

    /// Width of a pixel of the slice divided by its height, from the voxel spacing.
    double pixelAspect() const;

    fluvel_ip::VolumeAxis axis_;
    fluvel_ip::VoxelWindow window_;
    std::shared_ptr<const AnyVolume> volume_;
    VolumeOrientation orientation_;
    VolumeContour contour_;

    /// The points of a boundary grouped by slice of the grid of the segmentation: those of the
    /// slice i are points[start[i]] to points[start[i + 1]] (excluded).
    struct SliceBuckets
    {
        std::vector<std::size_t> start;
        std::vector<fluvel_ip::Offset<3>> points;
    };

    /// The outer and the inner boundary, grouped by slice for a still contour (see
    /// setContour()); empty for a running one.
    std::array<SliceBuckets, 2> buckets_;
    bool sorted_{false};
    ContourStyleConfig contourStyle_{};

    VolumeCursor* ownCursor_{nullptr};
    VolumeCursor* cursor_{nullptr};

    /// Index of the slice drawn in the viewer (-1 when none).
    int shownIndex_{-1};

    /// Number of columns and rows of the slice.
    int columns_{0};
    int rows_{0};

    /// Width of the image given to the viewer divided by the number of columns of the slice.
    /// The contour as the viewer shows it, to draw it on the native image.
    QVector<PointLayer> contourLayers_;

    double columnScale_{1.0};

    /// Pixel of the slice the cursor was at, to see whether the cursor moved inside the slice.
    std::array<int, 2> lastPixel_{-1, -1};

    /// True while this view moves the cursor itself (it must not scroll under the mouse).
    bool picking_{false};

    /// The point of the cursor before the click in progress, and whether a click is in progress.
    std::array<int, 3> positionBeforeClick_{0, 0, 0};
    bool clicking_{false};

    /// True while a zoom coming from another view is applied (not to be sent back).
    bool applyingZoom_{false};

    QGraphicsRectItem* planeFrame_{nullptr};
    QGraphicsLineItem* verticalLine_{nullptr};
    QGraphicsLineItem* horizontalLine_{nullptr};

    ImageViewerWidget* viewer_{nullptr};
    QWidget* controls_{nullptr};
    QSlider* slider_{nullptr};
    QLabel* indexLabel_{nullptr};
};

} // namespace fluvel
