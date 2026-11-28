// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_slice_view.hpp"

#include "autofit_behavior.hpp"
#include "drag_behavior.hpp"
#include "image_adapters.hpp"
#include "image_viewer_widget.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"
#include "volume_cursor.hpp"

#include <QGraphicsLineItem>
#include <QGraphicsScene>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace fluvel
{

QString windowDescription(const fluvel_ip::VoxelWindow& window)
{
    const double width = window.high - window.low;
    const double level = (window.high + window.low) / 2.0;

    return QStringLiteral("W: %1  L: %2").arg(width, 0, 'g', 6).arg(level, 0, 'g', 6);
}

double pixelAspectOf(const fluvel_ip::VoxelSpacing& s, fluvel_ip::VolumeAxis axis)
{
    // Columns and rows of the image: x/y (axial), x/z (coronal), y/z (sagittal).
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return s.x / s.y;
        case fluvel_ip::VolumeAxis::Coronal:
            return s.x / s.z;
        case fluvel_ip::VolumeAxis::Sagittal:
            return s.y / s.z;
    }

    return 1.0;
}

SliceCanvas::SliceCanvas(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(120, 120);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void SliceCanvas::setImage(const QImage& image)
{
    image_ = image;
    update();
}

void SliceCanvas::setPixelAspect(double aspect)
{
    pixelAspect_ = aspect > 0.0 ? aspect : 1.0;
    update();
}

void SliceCanvas::setOverlayText(const QString& text)
{
    overlayText_ = text;
    update();
}

void SliceCanvas::setCompass(const std::optional<std::array<QPointF, 3>>& axes)
{
    compass_ = axes;
    update();
}

QSize SliceCanvas::sizeHint() const
{
    return {320, 320};
}

void SliceCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);

    if (image_.isNull())
        return;

    const QSize shape(qRound(image_.width() * pixelAspect_), image_.height());
    const QSize target = shape.scaled(size(), Qt::KeepAspectRatio);
    const QRect area(QPoint((width() - target.width()) / 2, (height() - target.height()) / 2),
                     target);

    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(area, image_);

    if (!overlayText_.isEmpty())
    {
        painter.setPen(QColor(255, 235, 59));
        painter.drawText(rect().adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop, overlayText_);
    }

    if (compass_)
    {
        // Letters of the usual medical convention (not translated): Left, Right, Inferior (feet),
        // Superior (head), Posterior (back), Anterior (front).
        static const char* const kNegative[3] = {"R", "S", "A"};
        static const char* const kPositive[3] = {"L", "I", "P"};

        constexpr double kRadius = 28.0;
        const QPointF center(kRadius + 16.0, height() - kRadius - 16.0);

        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(255, 235, 59, 200), 1.5));

        for (int k = 0; k < 3; ++k)
        {
            const QPointF tip((*compass_)[k].x() * kRadius, (*compass_)[k].y() * kRadius);

            // An axis that points mostly toward or away from the viewer has no length to draw.
            if (std::hypot(tip.x(), tip.y()) < 6.0)
                continue;

            painter.drawLine(center - tip, center + tip);

            const double length = std::hypot(tip.x(), tip.y());
            const QPointF out = tip / length * 9.0;

            painter.drawText(QRectF(center + tip + out - QPointF(6, 6), QSizeF(12, 12)),
                             Qt::AlignCenter, QString::fromLatin1(kPositive[k]));
            painter.drawText(QRectF(center - tip - out - QPointF(6, 6), QSizeF(12, 12)),
                             Qt::AlignCenter, QString::fromLatin1(kNegative[k]));
        }
    }
}

void SliceCanvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        turning_ = true;
        lastDragPos_ = event->position().toPoint();
        event->accept();
        return;
    }

    if (event->button() != Qt::RightButton)
    {
        QWidget::mousePressEvent(event);
        return;
    }

    dragging_ = true;
    lastDragPos_ = event->position().toPoint();
    event->accept();
}

void SliceCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (!dragging_ && !turning_)
    {
        QWidget::mouseMoveEvent(event);
        return;
    }

    const QPoint pos = event->position().toPoint();
    const QPoint delta = pos - lastDragPos_;
    lastDragPos_ = pos;

    if (!delta.isNull())
    {
        if (turning_)
            emit turned(delta.x(), delta.y());
        else
            emit dragged(delta.x(), delta.y());
    }

    event->accept();
}

void SliceCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton)
        dragging_ = false;

    if (event->button() == Qt::LeftButton && turning_)
    {
        turning_ = false;
        emit turnFinished();
    }

    QWidget::mouseReleaseEvent(event);
}

VolumeSliceView::VolumeSliceView(fluvel_ip::VolumeAxis axis, QWidget* parent)
    : QWidget(parent)
    , axis_(axis)
{
    // The overlay carries the window ("W: L:"); the minimap helps once the image is zoomed.
    ViewConfig view;
    view.algorithmOverlayEnabled = true;
    view.miniMapEnabled = true;

    viewer_ = new ImageViewerWidget(view, this);
    viewer_->setBackgroundBrush(Qt::black);
    viewer_->setMinimumSize(120, 120);
    viewer_->setOverlayAlignment(Qt::AlignLeft | Qt::AlignTop);
    viewer_->setToolTip(
        tr("Left-click or drag to move the point shown in the three views.\n"
           "Wheel to zoom, middle-drag to pan, right-drag to adjust the contrast."));

    // The left button picks a point, the middle one pans and the right one sets the contrast.
    auto* interaction = new InteractionSet;
    interaction->addBehavior(std::make_unique<AutoFitBehavior>());
    interaction->addBehavior(std::make_unique<PanBehavior>(Qt::MiddleButton));
    interaction->addBehavior(std::make_unique<DragBehavior>(Qt::RightButton,
                                                            [this](int dx, int dy)
                                                            {
                                                                emit windowDragged(dx, dy);
                                                            }));

    auto picker = std::make_unique<DragBehavior>(Qt::LeftButton, DragBehavior::DragCallback{});
    picker->onPointer(
        [this](const QPoint& pos)
        {
            pick(pos);
        });
    interaction->addBehavior(std::move(picker));

    viewer_->setInteraction(interaction);

    connect(viewer_, &ImageViewerWidget::zoomChanged, this,
            [this]
            {
                if (!applyingZoom_)
                    emit zoomChanged(zoomRatio());
            });

    slider_ = new QSlider(Qt::Horizontal, this);
    slider_->setEnabled(false);

    indexLabel_ = new QLabel(this);
    indexLabel_->setMinimumWidth(70);
    indexLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* sliderRow = new QHBoxLayout;
    sliderRow->addWidget(slider_, 1);
    sliderRow->addWidget(indexLabel_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addWidget(viewer_, 1);
    layout->addLayout(sliderRow);

    ownCursor_ = new VolumeCursor(this);
    setCursor(ownCursor_);

    connect(slider_, &QSlider::valueChanged, this,
            [this](int index)
            {
                cursor_->setSliceIndex(axis_, index);
            });
}

void VolumeSliceView::setCursor(VolumeCursor* cursor)
{
    if (!cursor || cursor == cursor_)
        return;

    if (cursor_)
        disconnect(cursor_, &VolumeCursor::positionChanged, this, nullptr);

    cursor_ = cursor;
    connect(cursor_, &VolumeCursor::positionChanged, this, &VolumeSliceView::onCursorMoved);

    onCursorMoved();
}

void VolumeSliceView::setVolume(std::shared_ptr<const AnyVolume> volume)
{
    volume_ = std::move(volume);
    shownIndex_ = -1;
    lastPixel_ = {-1, -1};

    const int count = volume_ ? volume_->sliceCount(axis_) : 0;
    window_ = volume_ ? volume_->defaultWindow() : fluvel_ip::VoxelWindow{};

    // Block the signals so the display is refreshed only once, after the new range is set.
    slider_->blockSignals(true);
    slider_->setRange(0, count > 0 ? count - 1 : 0);
    slider_->setEnabled(count > 1);
    slider_->blockSignals(false);

    // A view that has no shared cursor puts its own in the middle of the volume.
    if (cursor_ == ownCursor_ && volume_)
        ownCursor_->setShape(volume_->width(), volume_->height(), volume_->depth());

    onCursorMoved();
}

void VolumeSliceView::onCursorMoved()
{
    if (!volume_ || volume_->isEmpty())
    {
        refresh();
        return;
    }

    const int index = std::clamp(cursor_->sliceIndex(axis_), 0, volume_->sliceCount(axis_) - 1);

    if (slider_->value() != index)
    {
        const QSignalBlocker blocker(slider_);
        slider_->setValue(index);
    }

    if (index != shownIndex_)
    {
        refresh();
        emit sliceChanged(index);
    }

    updateCrosshair();
    keepCursorVisible();
}

void VolumeSliceView::setWindow(const fluvel_ip::VoxelWindow& window)
{
    window_ = window;
    refresh();
}

double VolumeSliceView::pixelAspect() const
{
    return volume_ ? pixelAspectOf(volume_->spacing(), axis_) : 1.0;
}

int VolumeSliceView::sliceIndex() const
{
    return slider_->value();
}

void VolumeSliceView::pick(const QPoint& pos)
{
    if (!volume_ || volume_->isEmpty() || shownIndex_ < 0)
        return;

    const QPointF scenePos = viewer_->mapToScene(pos);
    const int column = static_cast<int>(std::floor(scenePos.x() / columnScale_));
    const int row = static_cast<int>(std::floor(scenePos.y()));

    // A click beside the image does not move anything.
    if (column < 0 || column >= columns_ || row < 0 || row >= rows_)
        return;

    const auto voxel = volume_->voxelAt(axis_, shownIndex_, column, row);

    picking_ = true;
    cursor_->setPosition(voxel[0], voxel[1], voxel[2]);
    picking_ = false;
}

namespace
{
/// Color of the line that marks a plane in the other views (the usual convention of viewers).
QColor planeColor(fluvel_ip::VolumeAxis axis)
{
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return {240, 70, 70};
        case fluvel_ip::VolumeAxis::Coronal:
            return {70, 220, 100};
        case fluvel_ip::VolumeAxis::Sagittal:
            return {255, 220, 0};
    }

    return Qt::white;
}

/// Planes that cut a slice of @p axis along its columns (a vertical line) and its rows.
std::pair<fluvel_ip::VolumeAxis, fluvel_ip::VolumeAxis> cuttingPlanes(fluvel_ip::VolumeAxis axis)
{
    using fluvel_ip::VolumeAxis;

    switch (axis)
    {
        case VolumeAxis::Axial:
            return {VolumeAxis::Sagittal, VolumeAxis::Coronal};
        case VolumeAxis::Coronal:
            return {VolumeAxis::Sagittal, VolumeAxis::Axial};
        case VolumeAxis::Sagittal:
            return {VolumeAxis::Coronal, VolumeAxis::Axial};
    }

    return {VolumeAxis::Sagittal, VolumeAxis::Coronal};
}
} // namespace

double VolumeSliceView::zoomRatio() const
{
    if (viewer_->isAutoFitEnabled() || columns_ <= 0 || rows_ <= 0)
        return 1.0;

    // fitInView() keeps a margin of 2 pixels around the image.
    const double fit = std::min((viewer_->viewport()->width() - 4.0) / (columns_ * columnScale_),
                                (viewer_->viewport()->height() - 4.0) / rows_);

    return fit > 0.0 ? viewer_->transform().m11() / fit : 1.0;
}

void VolumeSliceView::setZoomRatio(double ratio)
{
    if (!volume_ || volume_->isEmpty() || columns_ <= 0)
        return;

    applyingZoom_ = true;

    viewer_->applyAutoFit();

    if (ratio > 1.001)
    {
        viewer_->scaleView(ratio, ratio);
        viewer_->userInteracted();
        viewer_->centerOn(cursorScenePos());
    }

    applyingZoom_ = false;
}

QPointF VolumeSliceView::cursorScenePos() const
{
    const auto [x, y, z] = cursor_->position();
    const auto pixel = volume_->pixelOf(axis_, x, y, z);

    return {(pixel[0] + 0.5) * columnScale_, pixel[1] + 0.5};
}

void VolumeSliceView::keepCursorVisible()
{
    if (!volume_ || volume_->isEmpty() || shownIndex_ < 0)
        return;

    const auto [x, y, z] = cursor_->position();
    const auto pixel = volume_->pixelOf(axis_, x, y, z);

    // Only a move of the point inside this slice can take it out of the view.
    const bool moved = pixel != lastPixel_;
    lastPixel_ = pixel;

    if (!moved || picking_ || viewer_->isAutoFitEnabled())
        return;

    const QPoint where = viewer_->mapFromScene(cursorScenePos());

    if (!viewer_->viewport()->rect().adjusted(16, 16, -16, -16).contains(where))
        viewer_->centerOn(cursorScenePos());
}

void VolumeSliceView::updateCrosshair()
{
    QGraphicsScene* scene = viewer_->scene();

    if (!verticalLine_ && scene)
    {
        const auto [vertical, horizontal] = cuttingPlanes(axis_);

        const auto make = [scene](fluvel_ip::VolumeAxis plane)
        {
            QPen pen(planeColor(plane), 1.0);
            pen.setCosmetic(true);

            auto* line = scene->addLine(QLineF(), pen);
            line->setZValue(50.0);
            line->setAcceptedMouseButtons(Qt::NoButton);
            return line;
        };

        verticalLine_ = make(vertical);
        horizontalLine_ = make(horizontal);
    }

    if (!verticalLine_)
        return;

    const bool visible = volume_ && !volume_->isEmpty() && shownIndex_ >= 0;
    verticalLine_->setVisible(visible);
    horizontalLine_->setVisible(visible);

    if (!visible)
        return;

    const auto [x, y, z] = cursor_->position();
    const auto pixel = volume_->pixelOf(axis_, x, y, z);

    const double width = columns_ * columnScale_;
    const double height = rows_;

    const double px = (pixel[0] + 0.5) * columnScale_;
    const double py = pixel[1] + 0.5;

    verticalLine_->setLine(px, 0.0, px, height);
    horizontalLine_->setLine(0.0, py, width, py);
}

void VolumeSliceView::refresh()
{
    if (!volume_ || volume_->isEmpty())
    {
        shownIndex_ = -1;
        viewer_->setImage({});
        viewer_->setText({});
        indexLabel_->clear();
        updateCrosshair();
        return;
    }

    shownIndex_ = std::clamp(cursor_->sliceIndex(axis_), 0, volume_->sliceCount(axis_) - 1);

    QImage image = toQImageCopy(volume_->sliceToGray8(axis_, shownIndex_, window_));
    columns_ = image.width();
    rows_ = image.height();

    // The viewer draws square pixels: stretch the slice so that the body keeps its proportions
    // when the voxels are not cubic.
    const double aspect = pixelAspect();
    if (std::abs(aspect - 1.0) > 1e-3)
        image = image.scaled(qRound(image.width() * aspect), image.height(), Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);

    columnScale_ = static_cast<double>(image.width()) / columns_;

    viewer_->setImage(image);
    viewer_->setText(windowDescription(window_));

    indexLabel_->setText(
        QStringLiteral("%1 / %2").arg(shownIndex_ + 1).arg(slider_->maximum() + 1));
}

} // namespace fluvel
