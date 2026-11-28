// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"

#include <QImage>
#include <QPointF>
#include <QString>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>

class QLabel;
class QMouseEvent;
class QPaintEvent;
class QSlider;

namespace fluvel
{

class ImageViewerWidget;

/// "W: width  L: level" of a displayed range (the usual way to describe a window).
QString windowDescription(const fluvel_ip::VoxelWindow& window);

/// Width of a pixel divided by its height for an image cut along @p axis (from the voxel spacing).
double pixelAspectOf(const fluvel_ip::VoxelSpacing& spacing, fluvel_ip::VolumeAxis axis);

/**
 * @brief Paints one image, scaled to fit while keeping its aspect ratio.
 */
class SliceCanvas final : public QWidget
{
    Q_OBJECT

public:
    explicit SliceCanvas(QWidget* parent = nullptr);

    void setImage(const QImage& image);

    /**
     * @brief Width of a pixel divided by its height (1 for square pixels).
     *
     * Voxels are not always cubic: the image is drawn stretched by this ratio so that the
     * proportions of the body are right.
     */
    void setPixelAspect(double aspect);

    /// Text drawn in the top left corner (nothing when empty).
    void setOverlayText(const QString& text);

    /**
     * @brief Draws a small compass in the bottom left corner, for a volume that can be turned.
     *
     * @param axes Direction on the screen (x to the right, y to the bottom, between -1 and 1;
     *             the length is the part of the axis that lies in the screen plane) of the left
     *             of the patient, of the feet and of the back, in this order. Their opposites
     *             are the right, the head and the front. Pass an empty value to hide it.
     */
    void setCompass(const std::optional<std::array<QPointF, 3>>& axes);

    QSize sizeHint() const override;

signals:
    /// Emitted while the right button is dragged, with the movement in pixels.
    void dragged(int dx, int dy);

    /// Emitted while the left button is dragged, with the movement in pixels.
    void turned(int dx, int dy);

    /// Emitted when the left button is released after a drag.
    void turnFinished();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QImage image_;
    double pixelAspect_{1.0};
    QString overlayText_;
    std::optional<std::array<QPointF, 3>> compass_;
    QPoint lastDragPos_;
    bool dragging_{false};
    bool turning_{false};
};

/**
 * @brief View of one slice of a volume, with a slider to move through the slices.
 */
class VolumeSliceView final : public QWidget
{
    Q_OBJECT

public:
    explicit VolumeSliceView(fluvel_ip::VolumeAxis axis, QWidget* parent = nullptr);

    /// Gives the view the volume to display (shared, not copied). The slider goes to the middle.
    void setVolume(std::shared_ptr<const AnyVolume> volume);

    int sliceIndex() const;

    /// Sets the range of voxel values shown from black to white.
    void setWindow(const fluvel_ip::VoxelWindow& window);

signals:
    /// Emitted when the displayed slice changes.
    void sliceChanged(int index);

    /// Emitted while the middle button is dragged on the image, with the movement in pixels.
    void windowDragged(int dx, int dy);

private:
    void refresh();

    /// Width of a pixel of the slice divided by its height, from the voxel spacing.
    double pixelAspect() const;

    fluvel_ip::VolumeAxis axis_;
    fluvel_ip::VoxelWindow window_;
    std::shared_ptr<const AnyVolume> volume_;

    ImageViewerWidget* viewer_{nullptr};
    QSlider* slider_{nullptr};
    QLabel* indexLabel_{nullptr};
};

} // namespace fluvel
