// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "display_adjustment.hpp"
#endif

#include "frame_pipeline.hpp"
#include "point_layer.hpp"

#include <QImage>
#include <QQuickPaintedItem>
#include <QRectF>
#include <QVector>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace fluvel
{

/**
 * @brief QML view of a frame and of the point layers drawn over it (the contour).
 *
 * The QML counterpart of ImageViewerWidget: it only displays what the session gives it.
 * The image keeps its aspect ratio and is centered in the item, whole or cut to fill it;
 * the layers are drawn in image coordinates, scaled and cut like the image.
 */
class FrameViewItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(FrameView)

    // While true, the view keeps what it shows. The last frame received is held, and shown
    // afterwards.
    Q_PROPERTY(bool frozen READ frozen WRITE setFrozen NOTIFY frozenChanged)
    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageChanged)
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY imageSizeChanged)
    Q_PROPERTY(FillMode fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged)
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY mirroredChanged)
    Q_PROPERTY(
        bool smoothScaling READ smoothScaling WRITE setSmoothScaling NOTIFY smoothScalingChanged)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY adjustmentsChanged)
    Q_PROPERTY(int contrast READ contrast WRITE setContrast NOTIFY adjustmentsChanged)
    Q_PROPERTY(bool autoContrast READ autoContrast WRITE setAutoContrast NOTIFY adjustmentsChanged)

public:
    /// How the image fills the item: whole with borders, or the item filled and the image cut.
    enum FillMode
    {
        PreserveAspectFit,
        PreserveAspectCrop
    };
    Q_ENUM(FillMode)

    explicit FrameViewItem(QQuickItem* parent = nullptr);

    [[nodiscard]]
    bool frozen() const;
    void setFrozen(bool frozen);

    /// Forget the frame held while the view is frozen: its source is replaced.
    Q_INVOKABLE void dropHeldFrame();

    [[nodiscard]]
    bool hasImage() const;

    /// Size of the frame shown, in pixels; empty without a frame.
    [[nodiscard]]
    QSize imageSize() const;

    [[nodiscard]]
    FillMode fillMode() const;
    void setFillMode(FillMode mode);

    [[nodiscard]]
    bool mirrored() const;
    void setMirrored(bool mirrored);

    /// Interpolate the pixels when the image is scaled.
    [[nodiscard]]
    bool smoothScaling() const;
    void setSmoothScaling(bool enabled);

    /// Adjustments of the displayed image only: see display_adjustment.hpp.
    [[nodiscard]]
    int brightness() const;
    void setBrightness(int brightness);
    [[nodiscard]]
    int contrast() const;
    void setContrast(int contrast);
    [[nodiscard]]
    bool autoContrast() const;
    void setAutoContrast(bool enabled);

    /// Rectangle where the image is drawn; with PreserveAspectCrop, it goes beyond the item.
    [[nodiscard]]
    QRectF displayRect() const;

    /// True when the position, in item coordinates, is on the image and not on a border.
    [[nodiscard]]
    Q_INVOKABLE bool isOnImage(const QPointF& position) const;

    void paint(QPainter* painter) override;

    /// The image and the contours shown, to save them.
    [[nodiscard]] fluvel::DisplayFrame displayFrame() const;

public slots:
    /// Show a frame; its layers replace the current ones unless it keeps them.
    void setDisplayFrame(const fluvel::DisplayFrame& frame);

    /// Replace the layers (restyled contour) without changing the image.
    void setLayers(const QVector<fluvel::PointLayer>& layers);

    /// Remove the image and the layers.
    void clear();

signals:
    void imageChanged();
    void imageSizeChanged();
    void fillModeChanged();
    void mirroredChanged();
    void smoothScalingChanged();
    void adjustmentsChanged();

    /// Emitted for each new frame, for the animations of the interface.
    void frameShown();
    void frozenChanged();

    /// Emitted for each frame received while the view is frozen.
    void frameHeld();

    /// Emitted once a frame was handed to the scene graph, for the display statistics.
    void frameDisplayed(const fluvel::FrameTimestamps& timestamps);

private:
    /// Apply the adjustments again to the current image.
    void refreshAdjustments();

    void drawLayer(QPainter* painter, const PointLayer& layer, const QRectF& target) const;

    bool frozen_{false};
    std::optional<DisplayFrame> heldFrame_;

    QImage image_;

    /// The image that is drawn: image_ with the adjustments.
    QImage shownImage_;
    display::DisplayAdjuster adjuster_;
    ViewConfig view_{};
    bool smoothScaling_{false};

    QVector<PointLayer> layers_{};
    FillMode fillMode_{PreserveAspectFit};
    bool mirrored_{false};
};

} // namespace fluvel
