// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "frame_pipeline.hpp"
#include "point_layer.hpp"

#include <QImage>
#include <QQuickPaintedItem>
#include <QRectF>
#include <QVector>
#include <QtQml/qqmlregistration.h>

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

    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageChanged)
    Q_PROPERTY(FillMode fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged)
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY mirroredChanged)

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
    bool hasImage() const;

    [[nodiscard]]
    FillMode fillMode() const;
    void setFillMode(FillMode mode);

    [[nodiscard]]
    bool mirrored() const;
    void setMirrored(bool mirrored);

    /// Rectangle where the image is drawn; with PreserveAspectCrop, it goes beyond the item.
    [[nodiscard]]
    QRectF displayRect() const;

    void paint(QPainter* painter) override;

public slots:
    /// Show a frame; its layers replace the current ones unless it keeps them.
    void setDisplayFrame(const fluvel::DisplayFrame& frame);

    /// Replace the layers (restyled contour) without changing the image.
    void setLayers(const QVector<fluvel::PointLayer>& layers);

    /// Remove the image and the layers.
    void clear();

signals:
    void imageChanged();
    void fillModeChanged();
    void mirroredChanged();

    /// Emitted for each new frame, for the animations of the interface.
    void frameShown();

    /// Emitted once a frame was handed to the scene graph, for the display statistics.
    void frameDisplayed(const fluvel::FrameTimestamps& timestamps);

private:
    void drawLayer(QPainter* painter, const PointLayer& layer, const QRectF& target) const;

    QImage image_;
    QVector<PointLayer> layers_;
    FillMode fillMode_{PreserveAspectFit};
    bool mirrored_{false};
};

} // namespace fluvel
