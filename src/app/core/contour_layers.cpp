// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "contour_layers.hpp"
#include "application_settings_types.hpp"
#include "color_adapters.hpp"

#include <QPoint>
#include <QSet>
#include <QtMath>

namespace fluvel::contour_layers
{

qreal scaleFor(const DisplayConfig& displayConfig, const DownscaleParams& downscaleParams)
{
    if (downscaleParams.downscaleEnabled && displayConfig.background == BackgroundImage::Source)
        return static_cast<qreal>(downscaleParams.downscaleFactor);

    return 1.0;
}

namespace
{

/// A point is the center of its pixel: (x + 0.5, y + 0.5).
QPoint pixelOf(const QPointF& point)
{
    return {qFloor(point.x()), qFloor(point.y())};
}

quint64 pixelKey(int x, int y)
{
    return (static_cast<quint64>(static_cast<quint32>(x)) << 32) | static_cast<quint32>(y);
}

/// The pixels of a contour, each widened by the side which does not face the other contour.
QVector<QRectF> widen(const QVector<QPointF>& points, const QVector<QPointF>& other, int thickness)
{
    QSet<quint64> facing;
    facing.reserve(other.size());

    for (const QPointF& p : other)
    {
        const QPoint pixel = pixelOf(p);
        facing.insert(pixelKey(pixel.x(), pixel.y()));
    }

    const int growth = thickness - 1;

    QVector<QRectF> rects;
    rects.reserve(points.size());

    for (const QPointF& p : points)
    {
        const QPoint pixel = pixelOf(p);
        const int x = pixel.x();
        const int y = pixel.y();

        // Where the other contour is, seen from this pixel.
        int towardX = 0;
        int towardY = 0;

        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (facing.contains(pixelKey(x + dx, y + dy)))
                {
                    towardX += dx;
                    towardY += dy;
                }
            }
        }

        const int left = towardX > 0 ? growth : 0;
        const int right = towardX < 0 ? growth : 0;
        const int top = towardY > 0 ? growth : 0;
        const int bottom = towardY < 0 ? growth : 0;

        rects.push_back(QRectF(x - left, y - top, 1 + left + right, 1 + top + bottom));
    }

    return rects;
}

} // namespace

QVector<PointLayer> make(const QVector<QPointF>& outer, const QVector<QPointF>& inner,
                         const DisplayConfig& displayConfig, qreal scale)
{
    QVector<PointLayer> layers(2);

    layers[kOuter] = {outer, toQColor(displayConfig.contour.outerColor),
                      displayConfig.contour.outerVisible, scale};

    layers[kInner] = {inner, toQColor(displayConfig.contour.innerColor),
                      displayConfig.contour.innerVisible, scale};

    if (displayConfig.contour.thickness > 1)
    {
        layers[kOuter].rects = widen(outer, inner, displayConfig.contour.thickness);
        layers[kInner].rects = widen(inner, outer, displayConfig.contour.thickness);
    }

    return layers;
}

QVector<PointLayer> restyle(const QVector<PointLayer>& layers, const DisplayConfig& displayConfig,
                            qreal scale)
{
    const QVector<QPointF> outer = layers.size() > kOuter ? layers[kOuter].points : QVector<QPointF>{};
    const QVector<QPointF> inner = layers.size() > kInner ? layers[kInner].points : QVector<QPointF>{};

    return make(outer, inner, displayConfig, scale);
}

} // namespace fluvel::contour_layers
