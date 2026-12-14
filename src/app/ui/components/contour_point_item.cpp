// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "contour_point_item.hpp"

#include <QPainter>

#include <algorithm>
#include <cmath>

namespace
{
// Width of the pen used to draw the contour points, in image pixels
// (the pen is not cosmetic, so it is scaled with the zoom).
constexpr qreal kPenWidth{1.1};

// Smallest width on the screen of a smooth line, in screen pixels.
constexpr qreal kSmoothMinScreenWidth{2.0};

// Zoom out factor up to which the bounding rectangle contains the whole
// stroke of a smooth line (its width in image pixels grows when zooming out).
constexpr qreal kSmoothMaxZoomOut{16.0};

// Smallest size on the screen of a point drawn as a rectangle, in screen pixels
// (a smaller rectangle may not be drawn at all).
constexpr qreal kMinRectScreenSize{1.5};
} // namespace

namespace fluvel
{

ContourPointsItem::ContourPointsItem(QGraphicsItem* parent)
    : QGraphicsItem(parent)
{
    setTransformOriginPoint(0.0, 0.0);

    setAcceptedMouseButtons(Qt::NoButton);
    setAcceptHoverEvents(false);
    setFlag(QGraphicsItem::ItemIsSelectable, false);
    setFlag(QGraphicsItem::ItemIsFocusable, false);
}

void ContourPointsItem::setPoints(const QVector<QPointF>& points)
{
    prepareGeometryChange();
    points_ = points;
    boundingRect_ = computeBoundingRect();
}

void ContourPointsItem::setSmooth(bool smooth)
{
    if (smooth_ == smooth)
        return;

    prepareGeometryChange();
    smooth_ = smooth;
    boundingRect_ = computeBoundingRect();
    update();
}

void ContourPointsItem::setPointSize(const QSizeF& size)
{
    if (pointSize_ == size)
        return;

    prepareGeometryChange();
    pointSize_ = size;
    boundingRect_ = computeBoundingRect();
    update();
}

void ContourPointsItem::setRects(const QVector<QRectF>& rects)
{
    if (rects_ == rects)
        return;

    prepareGeometryChange();
    rects_ = rects;
    boundingRect_ = computeBoundingRect();
    update();
}

void ContourPointsItem::clearPoints()
{
    prepareGeometryChange();
    points_.clear();
    rects_.clear();
    boundingRect_ = computeBoundingRect();
}

QRectF ContourPointsItem::boundingRect() const
{
    // Cached: the rectangle only changes with the points, and the scene
    // queries it on every update.
    return boundingRect_;
}

QRectF ContourPointsItem::computeBoundingRect() const
{
    if (points_.isEmpty())
        return QRectF(0.0, 0.0, 1.0, 1.0);

    qreal minX = points_.first().x();
    qreal maxX = minX;
    qreal minY = points_.first().y();
    qreal maxY = minY;

    for (const auto& p : points_)
    {
        minX = std::min(minX, p.x());
        maxX = std::max(maxX, p.x());
        minY = std::min(minY, p.y());
        maxY = std::max(maxY, p.y());
    }

    QRectF rf(minX, minY, maxX - minX, maxY - minY);

    // Widened rectangles may go beyond the points.
    for (const QRectF& rect : rects_)
        rf = rf.united(rect);

    // Pixel (x, y) spans [x, x+1) × [y, y+1) in image space.
    // Its geometric center is therefore at (x + 0.5, y + 0.5).
    //
    // The bounding rectangle must also contain the whole stroke of the
    // outermost points: half of the pen width goes beyond the pixel.

    const bool drawsRects = pointSize_ != QSizeF(1.0, 1.0);

    qreal strokeWidth =
        smooth_ ? std::max(kPenWidth, kSmoothMinScreenWidth * kSmoothMaxZoomOut) : kPenWidth;

    if (drawsRects)
        strokeWidth = std::max(
            {pointSize_.width(), pointSize_.height(), kMinRectScreenSize * kSmoothMaxZoomOut});

    const qreal margin = 0.5 + strokeWidth;
    rf.adjust(-margin, -margin, margin, margin);

    return rf;
}

void ContourPointsItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    if (!rects_.isEmpty())
    {
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(Qt::NoPen);
        painter->setBrush(color_);
        painter->drawRects(rects_.constData(), static_cast<int>(rects_.size()));
        return;
    }

    if (pointSize_ != QSizeF(1.0, 1.0))
    {
        paintRects(painter);
        return;
    }

    painter->setRenderHint(QPainter::Antialiasing, smooth_);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter->setRenderHint(QPainter::TextAntialiasing, false);

    qreal width = kPenWidth;

    if (smooth_)
    {
        // Scale from image pixels to screen pixels (zoom and layer scale).
        const QTransform& t = painter->worldTransform();
        const qreal zoom = std::hypot(t.m11(), t.m12());

        if (zoom > 0.0)
            width = std::max(kPenWidth, kSmoothMinScreenWidth / zoom);
    }

    QPen pen(color_);
    pen.setWidthF(width);
    pen.setCosmetic(false);

    if (smooth_)
        pen.setCapStyle(Qt::RoundCap);

    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);

    painter->drawPoints(points_.data(), static_cast<int>(points_.size()));
}

void ContourPointsItem::paintRects(QPainter* painter) const
{
    painter->setRenderHint(QPainter::Antialiasing, false);

    // Scale from image pixels to screen pixels (zoom and layer scale).
    const QTransform& t = painter->worldTransform();
    const qreal zoom = std::hypot(t.m11(), t.m12());

    qreal width = pointSize_.width();
    qreal height = pointSize_.height();

    // A rectangle smaller than a screen pixel could vanish: keep it visible when zooming out.
    if (zoom > 0.0)
    {
        width = std::max(width, kMinRectScreenSize / zoom);
        height = std::max(height, kMinRectScreenSize / zoom);
    }

    QVector<QRectF> rects;
    rects.reserve(points_.size());

    for (const QPointF& p : points_)
        rects.push_back(QRectF(p.x() - 0.5 * width, p.y() - 0.5 * height, width, height));

    painter->setPen(Qt::NoPen);
    painter->setBrush(color_);
    painter->drawRects(rects.constData(), static_cast<int>(rects.size()));
}

} // namespace fluvel
