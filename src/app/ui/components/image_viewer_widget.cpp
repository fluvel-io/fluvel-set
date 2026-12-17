// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "image_viewer_widget.hpp"
#include "color_adapters.hpp"
#include "color_palette.hpp"
#include "drag_drop_behavior.hpp"
#include "frame_clock.hpp"
#include "frame_throttle.hpp"
#include "hud_overlay_controller.hpp"
#include "image_viewer_interaction.hpp"
#include "interaction_set.hpp"
#include "mini_map_widget.hpp"
#include "overlay_text_item.hpp"
#include "qcolor_utils.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QThread>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cassert>
#include <cmath>

namespace
{
constexpr QPoint kCursorOverlayOffset{8, -8};

// Outline of the shape being placed (default colors of the phi boundaries).
const QColor kShapeMainColor{fluvel::toQColor(fluvel::palette::kDefaultInnerContour)};
const QColor kShapeOutlineColor{fluvel::toQColor(fluvel::palette::kDefaultOuterContour)};
constexpr qreal kShapeMainWidth{2.0};
constexpr qreal kShapeOutlineWidth{4.0};

/// Path item drawn with anti-aliasing (the view itself does not enable it,
/// which is right for the pixels of the image and of the contour points).
class SmoothPathItem : public QGraphicsPathItem
{
public:
    using QGraphicsPathItem::QGraphicsPathItem;

    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
               QWidget* widget) override
    {
        painter->setRenderHint(QPainter::Antialiasing, true);
        QGraphicsPathItem::paint(painter, option, widget);
    }
};
} // namespace

namespace fluvel
{

namespace
{
/// The mini-map takes this share (in percent) of the smaller side of the view...
constexpr int kMiniMapSharePercent{25};

/// ...but never less than this side in pixels (it would not be readable).
constexpr int kMinimumMiniMapSide{56};

/// Presentation of a plain viewer: mini-map only, no algorithm overlay.
fluvel::ViewConfig plainViewConfig()
{
    fluvel::ViewConfig view;
    view.algorithmOverlayEnabled = false;
    view.miniMapEnabled = true;
    return view;
}
} // namespace

ImageViewerWidget::ImageViewerWidget(QWidget* parent)
    : ImageViewerWidget(plainViewConfig(), parent)
{
}

ImageViewerWidget::ImageViewerWidget(const ViewConfig& viewConfig, QWidget* parent)
    : QGraphicsView(parent)
    , viewConfig_(viewConfig)
{
    initializeView();

    setupInfoOverlay();

    updateSmoothDisplay();
}

ImageViewerWidget::~ImageViewerWidget()
{
    delete interaction_;
    interaction_ = nullptr;
}

void ImageViewerWidget::initializeView()
{
    setupView();
    setupScene();
    setupItems();
    setupGlobalOverlays();
    setupMiniMap();
    setupTimers();
}

void ImageViewerWidget::setupView()
{
    // The contour item is repainted over a pixmap that changes often; the default
    // dirty-region computation left stale contour pixels on screen.
    setViewportUpdateMode(QGraphicsView::FullViewportUpdate);

    setFrameShape(QFrame::NoFrame);
    setFrameStyle(QFrame::NoFrame);

    setRenderHint(QPainter::SmoothPixmapTransform, false);
    setAlignment(Qt::AlignCenter);

    setTransformationAnchor(QGraphicsView::NoAnchor);
    setResizeAnchor(QGraphicsView::NoAnchor);
    setDragMode(QGraphicsView::NoDrag);
    setAcceptDrops(true);

    setMouseTracking(true);
    viewport()->setMouseTracking(true);
}

void ImageViewerWidget::setupScene()
{
    scene_ = new QGraphicsScene(this);
    setScene(scene_);

    contentRoot_ = new QGraphicsItemGroup;
    scene_->addItem(contentRoot_);
}

void ImageViewerWidget::setupItems()
{
    pixmapItem_ = new QGraphicsPixmapItem(contentRoot_);
    pixmapItem_->setZValue(0);

    // A widened contour may go beyond the image: its items are clipped to it.
    contourClipItem_ = new QGraphicsRectItem(contentRoot_);
    contourClipItem_->setPen(Qt::NoPen);
    contourClipItem_->setBrush(Qt::NoBrush);
    contourClipItem_->setFlag(QGraphicsItem::ItemClipsChildrenToShape, true);
    contourClipItem_->setAcceptedMouseButtons(Qt::NoButton);
    contourClipItem_->setZValue(100.0);

    // The outline is clipped to the image, as it was when it was drawn into it.
    shapeClipItem_ = new QGraphicsRectItem(contentRoot_);
    shapeClipItem_->setPen(Qt::NoPen);
    shapeClipItem_->setBrush(Qt::NoBrush);
    shapeClipItem_->setFlag(QGraphicsItem::ItemClipsChildrenToShape, true);
    shapeClipItem_->setAcceptedMouseButtons(Qt::NoButton);
    shapeClipItem_->setZValue(110.0);

    auto makeShapeItem = [this](const QColor& color, qreal width)
    {
        auto* item = new SmoothPathItem(shapeClipItem_);

        // Cosmetic pen: constant width on the screen, whatever the zoom.
        QPen pen(color, width);
        pen.setCosmetic(true);

        item->setPen(pen);
        item->setBrush(Qt::NoBrush);
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->hide();

        return item;
    };

    shapeOutlineItem_ = makeShapeItem(kShapeOutlineColor, kShapeOutlineWidth);
    shapeItem_ = makeShapeItem(kShapeMainColor, kShapeMainWidth);

    blur_ = new QGraphicsBlurEffect;
    pixmapItem_->setGraphicsEffect(blur_);
    blur_->setBlurRadius(0);
}

void ImageViewerWidget::setupGlobalOverlays()
{
    cursorOverlayItem_ = createOverlayItem();
    cursorOverlayController_ =
        new HudOverlayController(cursorOverlayItem_, HudPreset::Cursor, this);
    cursorOverlayItem_->hide();

    notificationOverlayItem_ = createOverlayItem();
    notificationOverlayController_ =
        new HudOverlayController(notificationOverlayItem_, HudPreset::Notification, this);
    notificationOverlayItem_->hide();

    cornerOverlayItem_ = createOverlayItem();
    cornerOverlayController_ =
        new HudOverlayController(cornerOverlayItem_, HudPreset::Corner, this);
    cornerOverlayItem_->hide();
}

OverlayTextItem* ImageViewerWidget::createOverlayItem()
{
    OverlayTextItem* item = new OverlayTextItem;

    item->setAcceptedMouseButtons(Qt::NoButton);
    item->setFlag(QGraphicsItem::ItemIsSelectable, false);
    item->setFlag(QGraphicsItem::ItemIsMovable, false);
    item->setAcceptHoverEvents(false);
    item->setZValue(1000);

    scene_->addItem(item);

    return item;
}

void ImageViewerWidget::setupMiniMap()
{
    miniMap_ = new MiniMapWidget(this);

    miniMap_->setSide(viewConfig_.miniMapSize);

    // The mini-map visibility follows the view configuration once an image is shown.
    miniMap_->hide();

    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this,
            &ImageViewerWidget::updateMiniMap);

    connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
            &ImageViewerWidget::updateMiniMap);

    connect(miniMap_, &MiniMapWidget::centerRequested, this,
            &ImageViewerWidget::onMiniMapCenterRequested);
}

void ImageViewerWidget::setupInfoOverlay()
{
    infoOverlay_ = new OverlayTextItem;
    scene_->addItem(infoOverlay_);

    infoOverlay_->setZValue(100.0);
    infoOverlay_->hide();
    infoOverlay_->setCursor(Qt::ArrowCursor);
}

void ImageViewerWidget::setShapeOverlay(const QPainterPath& path)
{
    shapeOutlineItem_->setPath(path);
    shapeItem_->setPath(path);

    shapeOutlineItem_->show();
    shapeItem_->show();
}

void ImageViewerWidget::clearShapeOverlay()
{
    shapeOutlineItem_->hide();
    shapeItem_->hide();
}

ContourPointsItem* ImageViewerWidget::layerItem(int index)
{
    // Items are created on demand and kept: a layer that disappears is
    // simply emptied, which avoids allocating graphics items on every frame.
    while (layerItems_.size() <= index)
    {
        auto* item = new ContourPointsItem(contourClipItem_);

        layerItems_.push_back(item);
        layerColors_.push_back(Qt::red);
        layerVisible_.push_back(true);
    }

    return layerItems_[index];
}

void ImageViewerWidget::applyLayerColors()
{
    for (int i = 0; i < layerItems_.size(); ++i)
    {
        QColor color = layerVisible_[i] ? layerColors_[i] : QColor(Qt::transparent);

        if (layersDimmed_)
            color = qcolor_utils::desaturateAndDarken(color, 0.4, 0.6);

        layerItems_[i]->setColor(color);
    }
}

void ImageViewerWidget::setupTimers()
{
    throttle_ = new FrameThrottle(this);

    connect(throttle_, &FrameThrottle::frameReady, this, &ImageViewerWidget::displayFrameNow);

    inactivityTimer_.setSingleShot(true);

    connect(&inactivityTimer_, &QTimer::timeout, this,
            [this]()
            {
                isUserActive_ = false;
                updateCursor(nullptr);
                emit idle();
            });
}

// ------------------------------------------------------------
// Public API
// ------------------------------------------------------------
void ImageViewerWidget::setMaxDisplayFps(double fps)
{
    throttle_->setMaxFps(fps);
}

void ImageViewerWidget::displayFrameNow(const DisplayFrame& f)
{
    updatePixmap(f.image);

    if (!f.keepLayers)
        setLayers(f.layers);

    QTimer::singleShot(0, this,
                       [this, f]()
                       {
                           int64_t displayTs = FrameClock::nowNs();

                           emit frameDisplayed(FrameTimestamps{f.receiveTimestampNs,
                                                               f.processTimestampNs, displayTs});
                       });
}

void ImageViewerWidget::setImage(const QImage& img)
{
    DisplayFrame f;
    f.image = img;
    f.keepLayers = true;

    int64_t now = FrameClock::nowNs();
    f.receiveTimestampNs = now;
    f.processTimestampNs = now;

    throttle_->submit(f);
}

void ImageViewerWidget::setLayers(const QVector<PointLayer>& layers)
{
    for (int i = 0; i < layers.size(); ++i)
    {
        ContourPointsItem* item = layerItem(i);
        item->setPoints(layers[i].points);
        item->setScale(layers[i].scale);
        item->setSmooth(layers[i].smooth);
        item->setPointSize(layers[i].pointSize);
        item->setRects(layers[i].rects);
        layerColors_[i] = layers[i].color;
        layerVisible_[i] = layers[i].visible;
    }

    // Layers that are no longer provided are emptied.
    for (int i = layers.size(); i < layerItems_.size(); ++i)
        layerItems_[i]->clearPoints();

    applyLayerColors();
}

void ImageViewerWidget::setDisplayFrame(const DisplayFrame& frame)
{
    throttle_->submit(frame);
}

DisplayFrame ImageViewerWidget::displayFrame() const
{
    DisplayFrame frame;
    frame.image = lastDisplayedImage_;

    frame.layers.reserve(layerItems_.size());

    for (int i = 0; i < layerItems_.size(); ++i)
    {
        PointLayer layer{layerItems_[i]->points(), layerColors_[i], layerVisible_[i],
                         layerItems_[i]->scale()};
        layer.rects = layerItems_[i]->rects();
        frame.layers.push_back(layer);
    }

    return frame;
}

// ------------------------------------------------------------
// Internal rendering
// ------------------------------------------------------------
void ImageViewerWidget::updatePixmap(const QImage& img)
{
    assert(pixmapItem_);

    if (img.isNull())
        return;

    const bool sizeChanged = (lastDisplayedImage_.size() != img.size());

    updatePixmapItem(img);
    updateSceneRect(img);

    if (sizeChanged)
        handleImageSizeChanged();
}

void ImageViewerWidget::updatePixmapItem(const QImage& img)
{
    assert(pixmapItem_);

    // The adjusted copy is only for the screen: lastDisplayedImage_ keeps the original.
    showPixmap(displayAdjuster_.adjust(img, viewConfig_, true));

#ifdef FLUVEL_DEBUG
    // qDebug() << "IMG null:" << img.isNull();
    // qDebug() << "IMG format:" << img.format();
    // qDebug() << "PIX null:" << pixmapItem_->pixmap().isNull();
    // qDebug() << "IMG size:" << img.size();
#endif

    lastDisplayedImage_ = img;
}

void ImageViewerWidget::showPixmap(const QImage& shown)
{
    pixmapItem_->setPixmap(QPixmap::fromImage(shown));

    thumbnail_ = shown;

    updateMiniMapThumbnail();
}

void ImageViewerWidget::refreshDisplayedPixmap()
{
    assert(pixmapItem_);

    if (lastDisplayedImage_.isNull())
        return;

    showPixmap(displayAdjuster_.adjust(lastDisplayedImage_, viewConfig_, false));
}

void ImageViewerWidget::updateSceneRect(const QImage& img)
{
    assert(scene_);

    scene_->setSceneRect(0.0, 0.0, static_cast<qreal>(img.width()),
                         static_cast<qreal>(img.height()));

    // The contour and the outline of the shape are clipped to the image.
    contourClipItem_->setRect(scene_->sceneRect());
    shapeClipItem_->setRect(scene_->sceneRect());
}

void ImageViewerWidget::handleImageSizeChanged()
{
    if (infoOverlay_)
    {
        constexpr QPoint kDefaultOverlayPos{10, 20};
        moveOverlay(infoOverlay_, kDefaultOverlayPos);
    }

    updateViewOptions();

    applyAutoFit();

    if (notificationOverlayItem_)
        anchorOverlay(notificationOverlayItem_);
}

void ImageViewerWidget::scaleView(double sx, double sy)
{
    keepOverlayInPlace([&] { scale(sx, sy); });

    updateMiniMap();
}

void ImageViewerWidget::translateView(double dx, double dy)
{
    keepOverlayInPlace([&] { translate(dx, dy); });

    updateMiniMap();
}

double ImageViewerWidget::currentZoom() const
{
    return transform().m11(); // scale X
}

void ImageViewerWidget::toggleFullscreen()
{
    emit toggleFullscreenRequested();
}

void ImageViewerWidget::enterFullscreenMode()
{
    const QPoint overlayPos = overlayPosition(infoOverlay_);

    previousAutoFitEnabled_ = autoFitEnabled_;
    previousTransform_ = transform();
    previousBackgroundBrush_ = backgroundBrush();
    previousHScrollPolicy_ = horizontalScrollBarPolicy();
    previousVScrollPolicy_ = verticalScrollBarPolicy();

    // previousSceneCenter_ = mapToScene(viewport()->rect().center());
    // qDebug() << "save center" << previousSceneCenter_;

    previousHScroll_ = horizontalScrollBar()->value();
    previousVScroll_ = verticalScrollBar()->value();

    // qDebug() << "save H" << previousHScroll_ << horizontalScrollBar()->maximum();
    // qDebug() << "save V" << previousVScroll_ << verticalScrollBar()->maximum();

    setBackgroundBrush(Qt::black);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    applyAutoFit();

    moveOverlay(infoOverlay_, overlayPos);

    if (!previousAutoFitEnabled_)
    {
        showNotification(tr("Auto Fit"));
    }

    updateMiniMap();

    isFullscreen_ = true;
}

void ImageViewerWidget::leaveFullscreenMode()
{
    const QPoint overlayPos = overlayPosition(infoOverlay_);

    setBackgroundBrush(previousBackgroundBrush_);
    setHorizontalScrollBarPolicy(previousHScrollPolicy_);
    setVerticalScrollBarPolicy(previousVScrollPolicy_);

    const bool shouldRestorePreviousState = autoFitEnabled_;

    // Restore the windowed view state only if the user did not modify
    // the zoom while in fullscreen mode. Otherwise keep the current
    // fullscreen zoom state.
    if (shouldRestorePreviousState)
    {
        if (previousAutoFitEnabled_)
        {
            applyAutoFit();
        }
        else
        {
            /*
            qDebug() << "before restore";
            qDebug() << transform();
            qDebug() << horizontalScrollBar()->maximum();
            qDebug() << verticalScrollBar()->maximum();*/

            setTransform(previousTransform_);

            /*qDebug() << "after transform";
            qDebug() << transform();
            qDebug() << horizontalScrollBar()->maximum();
            qDebug() << verticalScrollBar()->maximum();*/

            // centerOn(previousSceneCenter_);
            // qDebug() << "restored center" << mapToScene(viewport()->rect().center());

            /*qDebug() << "restore H" << previousHScroll_ << horizontalScrollBar()->maximum();
            qDebug() << "restore V" << previousVScroll_ << verticalScrollBar()->maximum();*/

            horizontalScrollBar()->setValue(previousHScroll_);
            verticalScrollBar()->setValue(previousVScroll_);

            autoFitEnabled_ = false;

            const int zoomPercent = qRound(currentZoom() * 100.0);

            QTimer::singleShot(0, this,
                               [this, zoomPercent]
                               {
                                   showNotification(QString("%1%").arg(zoomPercent));
                               });
        }
    }

    moveOverlay(infoOverlay_, overlayPos);
    updateMiniMap();

    isFullscreen_ = false;
}

void ImageViewerWidget::applyAutoFit()
{
    if (!hasImage())
        return;

    // Only a fit that undoes a zoom is a change worth telling (a resize fits again silently).
    const bool wasZoomed = !autoFitEnabled_;

    autoFitEnabled_ = true;

    keepOverlayInPlace(
        [&]
        {
            resetTransform();
            fitInView(pixmapItem_, Qt::KeepAspectRatio);
        });

    updateMiniMap();

    if (wasZoomed)
        emit zoomChanged();
}

bool ImageViewerWidget::isAutoFitEnabled() const
{
    return autoFitEnabled_;
}

void ImageViewerWidget::userInteracted()
{
    autoFitEnabled_ = false;
}

QPoint ImageViewerWidget::overlayPosition(const OverlayTextItem* textOverlay) const
{
    QPoint overlayPos = {0, 0};

    if (textOverlay)
    {
        overlayPos = mapFromScene(textOverlay->pos());

        if (overlayPos.x() < 0 || overlayPos.x() >= width() || overlayPos.y() < 0 ||
            overlayPos.y() >= height())
        {
            overlayPos = {10, 20};
        }
    }

    return overlayPos;
}

void ImageViewerWidget::moveOverlay(OverlayTextItem* textOverlay, const QPoint& position)
{
    if (textOverlay)
        textOverlay->setPos(mapToScene(position));
}

// ------------------------------------------------------------
// Interaction
// ------------------------------------------------------------
void ImageViewerWidget::wheelEvent(QWheelEvent* event)
{
    notifyUserActivity(event->position().toPoint());

    if (!hasImage())
    {
        event->ignore();
        return;
    }

    if (handleInteractionWheel(event))
        return;

    double factor = computeZoomFactor(event);

    const QPoint textPos = overlayPosition(infoOverlay_);

    if (!applyZoom(event, factor))
        return;

    updateOverlays(textPos);
    updateInteractionAfterZoom();

    updateCursor(nullptr);

    emit zoomChanged();
}

bool ImageViewerWidget::handleInteractionWheel(QWheelEvent* event)
{
    if ((event->modifiers() & Qt::ControlModifier) && interaction_)
    {
        if (interaction_->wheel(*this, event))
        {
            event->accept();
            return true;
        }
    }
    return false;
}

bool ImageViewerWidget::applyZoom(QWheelEvent* event, double factor)
{
    QPointF scenePosBefore = mapToScene(event->position().toPoint());

    double currZoom = currentZoom();
    double newZoom = currZoom * factor;

    if (newZoom < minZoom_ || newZoom > maxZoom_)
        return false;

    scale(factor, factor);

    QPointF scenePosAfter = mapToScene(event->position().toPoint());
    QPointF delta = scenePosAfter - scenePosBefore;
    translate(delta.x(), delta.y());

    autoFitEnabled_ = false;

#ifdef FLUVEL_DEBUG
    qDebug() << "mouseDelta =" << event->angleDelta().x() << event->angleDelta().y()
             << "zoom =" << currZoom << " new zoom =" << newZoom << "delta =" << delta.x()
             << delta.y();
#endif

    return true;
}

void ImageViewerWidget::updateOverlays(const QPoint& overlayPosition)
{
    moveOverlay(infoOverlay_, overlayPosition);

    if (notificationOverlayItem_ && notificationOverlayItem_->isVisible())
        anchorOverlay(notificationOverlayItem_);

    // zoom overlay
    double newZoom = currentZoom();
    int percent = static_cast<int>(std::round(newZoom * 100.0));

    showZoomHud(percent);

    updateMiniMap();
}

void ImageViewerWidget::updateInteractionAfterZoom()
{
    if (!interaction_)
        return;

    QPoint pos = viewport()->mapFromGlobal(QCursor::pos());

    QPointF localPos = pos;
    QPointF scenePos = mapToScene(pos);
    QPointF globalPos = QCursor::pos();

    QMouseEvent fake(QEvent::MouseMove, localPos, scenePos, globalPos, Qt::NoButton,
                     Qt::RightButton, Qt::NoModifier);

    interaction_->mouseMove(*this, &fake);
}

double ImageViewerWidget::computeZoomFactor(QWheelEvent* event) const
{
    constexpr double zoomFactor{1.1};
    return (event->angleDelta().y() > 0) ? zoomFactor : 1.0 / zoomFactor;
}

void ImageViewerWidget::resizeEvent(QResizeEvent* event)
{
    const QPoint overlayPos = overlayPosition(infoOverlay_);

    QGraphicsView::resizeEvent(event);

    if (!scene_ || viewport()->size().isEmpty())
        return;

    positionMiniMap();

    if (!hasImage())
    {
        if (notificationOverlayItem_ && notificationOverlayItem_->isVisible())
            anchorOverlay(notificationOverlayItem_);

        return;
    }

    if (autoFitEnabled_)
        applyAutoFit();

    moveOverlay(infoOverlay_, overlayPos);

    if (notificationOverlayItem_ && notificationOverlayItem_->isVisible())
        anchorOverlay(notificationOverlayItem_);

    updateMiniMap();
}

void ImageViewerWidget::setInteraction(ImageViewerInteraction* interaction)
{
    delete interaction_;
    interaction_ = interaction;
}

void ImageViewerWidget::mousePressEvent(QMouseEvent* event)
{
    notifyUserActivity(event->pos());

    QGraphicsItem* item = itemAt(event->pos());
    bool itemMovable = item && (item->flags() & QGraphicsItem::ItemIsMovable);

    if (!itemMovable && interaction_)
    {
        interaction_->mousePress(*this, event);
        updateCursor(event);
    }

    QGraphicsView::mousePressEvent(event);
}

void ImageViewerWidget::mouseMoveEvent(QMouseEvent* event)
{
    notifyUserActivity(event->pos());

    QGraphicsItem* item = itemAt(event->pos());
    bool itemMovable = item && (item->flags() & QGraphicsItem::ItemIsMovable);

    if (itemMovable)
    {
        if (interaction_)
            interaction_->cancel(); // stop pixel info

        QGraphicsView::mouseMoveEvent(event);
        return;
    }

    if (interaction_)
    {
        interaction_->mouseMove(*this, event);
        updateCursor(event);
    }

    QGraphicsView::mouseMoveEvent(event);
}

void ImageViewerWidget::mouseReleaseEvent(QMouseEvent* event)
{
    notifyUserActivity(event->pos());

    QGraphicsItem* item = itemAt(event->pos());
    bool itemMovable = item && (item->flags() & QGraphicsItem::ItemIsMovable);

    if (!itemMovable && interaction_)
    {
        interaction_->mouseRelease(*this, event);
        updateCursor(event);
    }

    QGraphicsView::mouseReleaseEvent(event);
}

void ImageViewerWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    notifyUserActivity(event->pos());

    if (interaction_)
        interaction_->mouseDoubleClick(*this, event);

    if (!event->isAccepted())
        QGraphicsView::mouseDoubleClickEvent(event);
}

void ImageViewerWidget::updateCursor(const QMouseEvent* e)
{
    if (!interaction_)
        return;

    QPoint pos = e ? e->pos() : viewport()->mapFromGlobal(QCursor::pos());

    const auto items = this->items(pos);

    // Movable UI items take priority
    for (auto* item : items)
    {
        if (item->flags() & QGraphicsItem::ItemIsMovable)
        {
            viewport()->setCursor(Qt::ArrowCursor);
            return;
        }
    }

    if (!isPixelVisible(pos))
    {
        viewport()->setCursor(Qt::ArrowCursor);
        return;
    }

    // Otherwise the interactions decide
    viewport()->setCursor(interaction_->cursorForEvent(*this, hasImage(), isPanRelevant(), e));
}

bool ImageViewerWidget::viewportEvent(QEvent* event)
{
    if (!interaction_)
        return QGraphicsView::viewportEvent(event);

    switch (event->type())
    {
        case QEvent::MouseMove:
        case QEvent::HoverMove:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        {
            auto* me = static_cast<QMouseEvent*>(event);

            updateCursor(me);

            break;
        }

        default:
            break;
    }

    return QGraphicsView::viewportEvent(event);
}

void ImageViewerWidget::dragEnterEvent(QDragEnterEvent* event)
{
    bool handled = false;

    if (interaction_)
        handled = interaction_->dragEnter(*this, event);

    if (!handled)
        event->ignore();
}

void ImageViewerWidget::dragMoveEvent(QDragMoveEvent* event)
{
    bool handled = false;

    if (interaction_)
        handled = interaction_->dragMove(*this, event);

    if (!handled)
        event->ignore();
}

void ImageViewerWidget::dragLeaveEvent(QDragLeaveEvent* event)
{
    if (interaction_)
        interaction_->dragLeave(*this, event);
}

void ImageViewerWidget::dropEvent(QDropEvent* event)
{
    bool handled = false;

    if (interaction_)
        handled = interaction_->drop(*this, event);

    if (!handled)
        event->ignore();
}

void ImageViewerWidget::drawForeground(QPainter* painter, const QRectF& rect)
{
    if (!supportsDragDrop())
        return;

    painter->save();

    if (dragHighlight_)
    {
        painter->fillRect(rect, QColor(100, 150, 255, 40));
    }

    if (!hasImage())
    {
        painter->setPen(QColor(150, 150, 150));

        QFont f = painter->font();
        f.setPointSize(f.pointSize() + 2);
        painter->setFont(f);

        QString text;

        if (interaction_)
            text = interaction_->placeholderText();

        painter->drawText(rect, Qt::AlignCenter, text);
    }

    painter->restore();
}

QPoint ImageViewerWidget::imageCoordinatesFromView(const QPoint& viewPos) const
{
    if (!pixmapItem_ || lastDisplayedImage_.isNull())
        return QPoint(-1, -1);

    const QPointF scenePos = mapToScene(viewPos);

    QPointF itemPos = pixmapItem_->mapFromScene(scenePos);

    const int x = static_cast<int>(itemPos.x());
    const int y = static_cast<int>(itemPos.y());
    const QPoint p(x, y);

    if (!lastDisplayedImage_.valid(p))
        return QPoint(-1, -1);

    return p;
}

void ImageViewerWidget::enterEvent(QEnterEvent*)
{
    if (!interaction_)
        return;

    QPoint pos = viewport()->mapFromGlobal(QCursor::pos());

    QPointF localPos = pos;
    QPointF scenePos = mapToScene(pos);
    QPointF globalPos = QCursor::pos();

    QMouseEvent fake(QEvent::MouseMove, localPos, scenePos, globalPos, Qt::NoButton, Qt::NoButton,
                     Qt::NoModifier);

    updateCursor(&fake);
}

QRgb ImageViewerWidget::pixelColorAt(const QPoint& imagePos) const
{
    if (!lastDisplayedImage_.valid(imagePos))
        return QRgb();

    return lastDisplayedImage_.pixel(imagePos);
}

void ImageViewerWidget::setListener(ImageViewerListener* listener)
{
    listener_ = listener;
}

void ImageViewerWidget::onColorPicked(const QColor& color, const QPoint& imagePos)
{
    if (listener_)
        listener_->onColorPicked(color, imagePos);
}

const QImage& ImageViewerWidget::image() const
{
    return lastDisplayedImage_;
}

QImage ImageViewerWidget::renderToImage() const
{
    assert(scene_);

    if (!hasImage())
        return QImage();

    if (scene_->sceneRect().isEmpty())
        return QImage();

    QRectF rect = scene_->sceneRect();

    QImage img(rect.size().toSize(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    scene_->render(&painter, QRectF(img.rect()), rect, Qt::IgnoreAspectRatio);

    return img;
}

bool ImageViewerWidget::hasImage() const
{
    return pixmapItem_ != nullptr && !lastDisplayedImage_.isNull();
}

bool ImageViewerWidget::isPanRelevant() const
{
    if (!hasImage())
        return false;

    const QRectF sceneRect = scene_->sceneRect();
    const QRectF viewRect = mapToScene(viewport()->rect()).boundingRect();

    return sceneRect.width() > viewRect.width() || sceneRect.height() > viewRect.height();
}

bool ImageViewerWidget::isGrayscale() const
{
    return lastDisplayedImage_.format() == QImage::Format_Grayscale8 ||
           lastDisplayedImage_.format() == QImage::Format_Grayscale16;
}

void ImageViewerWidget::applyViewConfig(const ViewConfig& view, bool notify)
{
    const bool previousMirrorMode = viewConfig_.mirrorMode;
    const bool previousSmoothDisplay = viewConfig_.smoothDisplay;
    const int previousMiniMapSize = viewConfig_.miniMapSize;
    const bool adjustmentChanged = !display::sameAdjustments(viewConfig_, view);

    viewConfig_ = view;

    if (adjustmentChanged)
        refreshDisplayedPixmap();

    if (previousMiniMapSize != viewConfig_.miniMapSize)
        positionMiniMap();

    updateViewOptions();

    if (!notify || !hasImage())
        return;

    if (previousMirrorMode != viewConfig_.mirrorMode)
    {
        showNotification(viewConfig_.mirrorMode ? tr("Mirror On") : tr("Mirror Off"));
    }

    if (previousSmoothDisplay != viewConfig_.smoothDisplay)
    {
        showNotification(viewConfig_.smoothDisplay ? tr("Smooth Display On")
                                                   : tr("Smooth Display Off"));
    }
}

void ImageViewerWidget::updateViewOptions()
{
    updateFlip();
    updateSmoothDisplay();
    updateTextOverlayVisibility();
    updateMiniMapVisibility();
}

void ImageViewerWidget::updateFlip()
{
    contentRoot_->setTransformOriginPoint(0.0, 0.0);

    if (viewConfig_.mirrorMode)
    {
        QTransform t;
        t.scale(-1.0, 1.0);
        contentRoot_->setTransform(t);

        contentRoot_->setPos(static_cast<qreal>(pixmapItem_->pixmap().width()), 0.0);
    }
    else
    {
        contentRoot_->setTransform(QTransform());
        contentRoot_->setPos(0.0, 0.0);
    }

    updateMiniMapThumbnail();
}

void ImageViewerWidget::updateSmoothDisplay()
{
    assert(pixmapItem_);

    if (viewConfig_.smoothDisplay)
        pixmapItem_->setTransformationMode(Qt::SmoothTransformation);
    else
        pixmapItem_->setTransformationMode(Qt::FastTransformation);
}

void ImageViewerWidget::updateTextOverlayVisibility()
{
    assert(infoOverlay_);

    infoOverlay_->setVisible(viewConfig_.algorithmOverlayEnabled);
}

void ImageViewerWidget::updateMiniMapVisibility()
{
    assert(miniMap_);

    if (!hasImage())
        return;

    miniMap_->setVisible(viewConfig_.miniMapEnabled);
}

void ImageViewerWidget::setText(const QString& text)
{
    if (infoOverlay_)
        infoOverlay_->setText(text);
}

void ImageViewerWidget::setOverlayAlignment(Qt::Alignment align)
{
    if (infoOverlay_)
        infoOverlay_->setAlignment(align);
}

void ImageViewerWidget::setOverlayMinWidth(qreal minW)
{
    if (infoOverlay_)
        infoOverlay_->setMinWidth(minW);
}

void ImageViewerWidget::setBlurRadius(int radius)
{
    assert(blur_);

    blur_->setBlurRadius(radius);
}

void ImageViewerWidget::setLayersDimmed(bool dimmed)
{
    if (layersDimmed_ == dimmed)
        return;

    layersDimmed_ = dimmed;

    applyLayerColors();
}

void ImageViewerWidget::notifyImageDropped(const QString& path)
{
    emit imageDropped(path);
}

void ImageViewerWidget::setDragHighlight(bool enabled)
{
    dragHighlight_ = enabled;
    viewport()->update();
}

bool ImageViewerWidget::supportsDragDrop() const
{
    auto set = dynamic_cast<const InteractionSet*>(interaction_);

    return set && set->hasBehavior<DragDropBehavior>();
}

bool ImageViewerWidget::isPixelVisible(const QPoint& viewPos) const
{
    QPoint pixel = imageCoordinatesFromView(viewPos);
    if (pixel.x() < 0)
        return false;

    QPointF scenePos = mapToScene(viewPos);

    QRectF visibleSceneRect = mapToScene(viewport()->rect()).boundingRect();

    return visibleSceneRect.contains(scenePos);
}

void ImageViewerWidget::updateMiniMap()
{
    if (!miniMap_)
        return;

    miniMap_->setSceneRect(scene_->sceneRect());

    miniMap_->setVisibleRect(mapToScene(viewport()->rect()).boundingRect());
}

void ImageViewerWidget::positionMiniMap()
{
    constexpr int margin{10};

    // The side follows the view: a share of its smaller side, between a minimum that stays
    // readable and the largest side of the configuration (which wins when it is smaller).
    const int smallerSide = std::min(viewport()->width(), viewport()->height());
    const int largest = std::max(1, viewConfig_.miniMapSize);
    const int side = std::clamp(smallerSide * kMiniMapSharePercent / 100,
                                std::min(kMinimumMiniMapSide, largest), largest);

    if (side != miniMap_->side())
    {
        miniMap_->setSide(side);
        updateMiniMapThumbnail();
    }

    miniMap_->move(viewport()->width() - miniMap_->width() - margin,
                   viewport()->height() - miniMap_->height() - margin);
}

void ImageViewerWidget::onMiniMapCenterRequested(const QPointF& scenePoint)
{
    keepOverlayInPlace(
        [&]
        {
            centerOn(scenePoint);
            updateMiniMap();
        });
}

void ImageViewerWidget::updateMiniMapThumbnail()
{
    assert(miniMap_);

    if (thumbnail_.isNull())
        return;

    if (viewConfig_.mirrorMode)
        miniMap_->setImage(thumbnail_.flipped(Qt::Horizontal));
    else
        miniMap_->setImage(thumbnail_);
}

bool ImageViewerWidget::isUserActive() const
{
    return isUserActive_;
}

bool ImageViewerWidget::isFullscreen() const
{
    return isFullscreen_;
}

void ImageViewerWidget::notifyUserActivity(const QPoint& viewPos)
{
    isUserActive_ = true;
    inactivityTimer_.start(kUserIdleTimeoutMs);
    emit activityDetected(viewPos);
}

void ImageViewerWidget::showNotification(const QString& text)
{
    assert(notificationOverlayController_);

    notificationOverlayController_->show(text);

    anchorOverlay(notificationOverlayItem_);

    // Force a viewport repaint when replacing an already visible notification.
    // Without this, some Qt backends may leave text rendering artifacts until the
    // next viewport update (e.g. zoom or pan).
    viewport()->update();
}

void ImageViewerWidget::showCursorMessage(const QString& text)
{
    assert(cursorOverlayController_);

    cursorOverlayController_->show(text);

    positionCursorOverlay();
}

void ImageViewerWidget::showCornerMessage(const QString& text)
{
    assert(cornerOverlayController_);

    cornerOverlayController_->show(text);

    anchorOverlay(cornerOverlayItem_, OverlayPosition::TopLeft);

    // As for the notification: no artifact when a visible text is replaced.
    viewport()->update();
}

void ImageViewerWidget::showZoomHud(int percent)
{
    assert(cursorOverlayController_);

    cursorOverlayController_->show(QString("%1%").arg(percent));

    positionCursorOverlay();
}

void ImageViewerWidget::positionCursorOverlay()
{
    const QPoint localPos = mapFromGlobal(QCursor::pos());

    const QSize overlaySize{
        static_cast<int>(std::ceil(cursorOverlayItem_->boundingRect().width())),
        static_cast<int>(std::ceil(cursorOverlayItem_->boundingRect().height()))};

    QPoint preferred = kCursorOverlayOffset;
    preferred.ry() -= overlaySize.height();

    const QPoint pos = adjustOverlayPosition(localPos, overlaySize, preferred);

    moveOverlay(cursorOverlayItem_, pos);
}

void ImageViewerWidget::anchorOverlay(OverlayTextItem* overlay, OverlayPosition position,
                                      const QPointF& offset)
{
    if (!overlay)
        return;

    static constexpr int kMargin{10};

    const QRect viewportRect = viewport()->rect();

    const QSize overlaySize{static_cast<int>(std::ceil(overlay->boundingRect().width())),
                            static_cast<int>(std::ceil(overlay->boundingRect().height()))};

    QPoint pos;

    switch (position)
    {
        case OverlayPosition::TopLeft:
            pos = QPoint(kMargin, kMargin);
            break;

        case OverlayPosition::TopRight:
            pos = QPoint(viewportRect.width() - overlaySize.width() - kMargin, kMargin);
            break;

        case OverlayPosition::BottomLeft:
            pos = QPoint(kMargin, viewportRect.height() - overlaySize.height() - kMargin);
            break;

        case OverlayPosition::BottomRight:
            pos = QPoint(viewportRect.width() - overlaySize.width() - kMargin,
                         viewportRect.height() - overlaySize.height() - kMargin);
            break;

        case OverlayPosition::Center:
            pos = QPoint((viewportRect.width() - overlaySize.width()) / 2,
                         (viewportRect.height() - overlaySize.height()) / 2);
            break;
    }

    const QPointF scenePos = mapToScene(pos) + offset;

    overlay->setPos(scenePos);
}

QPoint ImageViewerWidget::adjustOverlayPosition(const QPoint& anchorViewPos,
                                                const QSize& overlaySize,
                                                const QPoint& preferredOffset) const
{
    constexpr int kMargin{8};

    const QRect viewportRect = viewport()->rect();

    QPoint pos = anchorViewPos + preferredOffset;

    QRect overlayRect(pos, overlaySize);

    if (overlayRect.right() > viewportRect.right())
        pos.setX(anchorViewPos.x() - overlaySize.width() - preferredOffset.x());

    if (overlayRect.bottom() > viewportRect.bottom())
        pos.setY(anchorViewPos.y() - overlaySize.height() - preferredOffset.y());

    pos.setX(std::max(pos.x(), viewportRect.left() + kMargin));
    pos.setY(std::max(pos.y(), viewportRect.top() + kMargin));

    return pos;
}

QRect ImageViewerWidget::displayedImageRect() const
{
    if (!pixmapItem_ || pixmapItem_->pixmap().isNull())
        return {};

    return mapFromScene(pixmapItem_->sceneBoundingRect()).boundingRect();
}

} // namespace fluvel
