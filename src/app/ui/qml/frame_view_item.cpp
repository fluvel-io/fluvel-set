// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "frame_view_item.hpp"

#include "frame_clock.hpp"

#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace fluvel
{

namespace
{

// A point smaller than this could vanish when the image is shown reduced. In physical pixels:
// on a phone, a logical one covers several, and neighbouring points would hide each other.
constexpr int kMinPointDevicePixels{1};

} // namespace

FrameViewItem::FrameViewItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    setOpaquePainting(false);
}

bool FrameViewItem::frozen() const
{
    return frozen_;
}

void FrameViewItem::setFrozen(bool frozen)
{
    if (frozen_ == frozen)
        return;

    frozen_ = frozen;
    emit frozenChanged();

    if (!frozen_ && heldFrame_)
        setDisplayFrame(*std::exchange(heldFrame_, std::nullopt));
}

void FrameViewItem::dropHeldFrame()
{
    heldFrame_.reset();
}

bool FrameViewItem::hasImage() const
{
    return !image_.isNull();
}

FrameViewItem::FillMode FrameViewItem::fillMode() const
{
    return fillMode_;
}

void FrameViewItem::setFillMode(FillMode mode)
{
    if (fillMode_ == mode)
        return;

    fillMode_ = mode;
    update();
    emit fillModeChanged();
}

bool FrameViewItem::mirrored() const
{
    return mirrored_;
}

void FrameViewItem::setMirrored(bool mirrored)
{
    if (mirrored_ == mirrored)
        return;

    mirrored_ = mirrored;
    update();
    emit mirroredChanged();
}

bool FrameViewItem::smoothScaling() const
{
    return smoothScaling_;
}

void FrameViewItem::setSmoothScaling(bool enabled)
{
    if (smoothScaling_ == enabled)
        return;

    smoothScaling_ = enabled;
    update();
    emit smoothScalingChanged();
}

int FrameViewItem::brightness() const
{
    return view_.brightness;
}

void FrameViewItem::setBrightness(int brightness)
{
    if (view_.brightness == brightness)
        return;

    view_.brightness = brightness;
    refreshAdjustments();
}

int FrameViewItem::contrast() const
{
    return view_.contrast;
}

void FrameViewItem::setContrast(int contrast)
{
    if (view_.contrast == contrast)
        return;

    view_.contrast = contrast;
    refreshAdjustments();
}

bool FrameViewItem::autoContrast() const
{
    return view_.autoContrast;
}

void FrameViewItem::setAutoContrast(bool enabled)
{
    if (view_.autoContrast == enabled)
        return;

    view_.autoContrast = enabled;
    refreshAdjustments();
}

void FrameViewItem::refreshAdjustments()
{
    if (!image_.isNull())
        shownImage_ = adjuster_.adjust(image_, view_, false);

    update();
    emit adjustmentsChanged();
}

QRectF FrameViewItem::displayRect() const
{
    if (image_.isNull() || image_.width() <= 0 || image_.height() <= 0)
        return {};

    const QRectF target = boundingRect();
    const qreal scaleX = target.width() / image_.width();
    const qreal scaleY = target.height() / image_.height();

    // The item paints in its own bounds: what goes beyond them is cut.
    const qreal scale =
        fillMode_ == PreserveAspectCrop ? std::max(scaleX, scaleY) : std::min(scaleX, scaleY);

    const QSizeF size(image_.width() * scale, image_.height() * scale);

    return {target.center() - QPointF(size.width() / 2.0, size.height() / 2.0), size};
}

QSize FrameViewItem::imageSize() const
{
    return image_.size();
}

void FrameViewItem::setDisplayFrame(const DisplayFrame& frame)
{
    if (frozen_)
    {
        heldFrame_ = frame;
        emit frameHeld();
        return;
    }

    const bool hadImage = hasImage();
    const QSize previousSize = image_.size();

    image_ = frame.image;
    shownImage_ = image_.isNull() ? QImage() : adjuster_.adjust(image_, view_, true);

    if (!frame.keepLayers)
        layers_ = frame.layers;

    update();

    if (hadImage != hasImage())
        emit imageChanged();

    if (previousSize != image_.size())
        emit imageSizeChanged();

    emit frameShown();

    // The frame is drawn at the next rendering of the window: report it from the event loop,
    // like the widget viewer does.
    QTimer::singleShot(
        0, this,
        [this, receive = frame.receiveTimestampNs, process = frame.processTimestampNs]()
        {
            emit frameDisplayed(FrameTimestamps{receive, process, FrameClock::nowNs()});
        });
}

DisplayFrame FrameViewItem::displayFrame() const
{
    DisplayFrame frame;
    frame.image = image_;
    frame.layers = layers_;
    return frame;
}

void FrameViewItem::setLayers(const QVector<PointLayer>& layers)
{
    layers_ = layers;
    update();
}

void FrameViewItem::clear()
{
    const bool hadImage = hasImage();

    heldFrame_.reset();
    image_ = {};
    shownImage_ = {};
    layers_.clear();
    update();

    if (hadImage)
    {
        emit imageChanged();
        emit imageSizeChanged();
    }
}

bool FrameViewItem::isOnImage(const QPointF& position) const
{
    return displayRect().contains(position);
}

void FrameViewItem::paint(QPainter* painter)
{
    const QRectF target = displayRect();

    if (target.isEmpty())
        return;

    painter->save();

    // A widened contour may go beyond the image: nothing is drawn around it.
    painter->setClipRect(target);

    if (mirrored_)
    {
        painter->translate(target.center().x() * 2.0, 0.0);
        painter->scale(-1.0, 1.0);
    }

    painter->setRenderHint(QPainter::SmoothPixmapTransform, smoothScaling_);
    painter->drawImage(target, shownImage_);

    for (const PointLayer& layer : std::as_const(layers_))
    {
        if (layer.visible && !layer.points.isEmpty())
            drawLayer(painter, layer, target);
    }

    painter->restore();
}

void FrameViewItem::drawLayer(QPainter* painter, const PointLayer& layer,
                              const QRectF& target) const
{
    // From the layer coordinates to the item coordinates.
    const qreal toImage = layer.scale;
    const qreal toItem = target.width() / image_.width();
    const qreal k = toImage * toItem;

    // The rectangles to fill, in the layer coordinates.
    QVector<QRectF> cells = layer.rects;

    if (cells.isEmpty())
    {
        const qreal width = layer.pointSize.width();
        const qreal height = layer.pointSize.height();

        cells.reserve(layer.points.size());

        // A point is already the center of its pixel: (x + 0.5, y + 0.5).
        for (const QPointF& p : layer.points)
            cells.push_back(QRectF(p.x() - 0.5 * width, p.y() - 0.5 * height, width, height));
    }

    // The cells touch each other in the image. Their edges are snapped to the physical pixels,
    // with the same formula on both sides of an edge: no gap and no overlap, whatever the scale.
    const QTransform toDevice = painter->deviceTransform();
    const QTransform fromDevice = toDevice.inverted();

    QVector<QRectF> rects;
    rects.reserve(cells.size());

    for (const QRectF& cell : std::as_const(cells))
    {
        const QRectF onDevice = toDevice.mapRect(
            QRectF(target.topLeft() + cell.topLeft() * k, cell.size() * k));

        const int left = qRound(onDevice.left());
        const int top = qRound(onDevice.top());

        const QRect snapped(
            left, top, std::max(kMinPointDevicePixels, qRound(onDevice.right()) - left),
            std::max(kMinPointDevicePixels, qRound(onDevice.bottom()) - top));

        rects.push_back(fromDevice.mapRect(QRectF(snapped)));
    }

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(Qt::NoPen);
    painter->setBrush(layer.color);
    painter->drawRects(rects.constData(), static_cast<int>(rects.size()));
}

} // namespace fluvel
