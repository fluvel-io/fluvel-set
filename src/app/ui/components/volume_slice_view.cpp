// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_slice_view.hpp"

#include "autofit_behavior.hpp"
#include "drag_behavior.hpp"
#include "image_adapters.hpp"
#include "image_viewer_widget.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QSlider>
#include <QVBoxLayout>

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
    viewer_->setToolTip(tr("Wheel to zoom, left-drag to pan, middle-drag to adjust the contrast."));

    // Same gestures as an image window; the middle button is free for the contrast.
    auto interaction = std::make_unique<InteractionSet>();
    interaction->addBehavior(std::make_unique<AutoFitBehavior>());
    interaction->addBehavior(std::make_unique<PanBehavior>());
    interaction->addBehavior(std::make_unique<DragBehavior>(Qt::MiddleButton,
                                                            [this](int dx, int dy)
                                                            {
                                                                emit windowDragged(dx, dy);
                                                            }));
    viewer_->setInteraction(interaction.release());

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

    connect(slider_, &QSlider::valueChanged, this,
            [this](int index)
            {
                refresh();
                emit sliceChanged(index);
            });
}

void VolumeSliceView::setVolume(std::shared_ptr<const AnyVolume> volume)
{
    volume_ = std::move(volume);

    const int count = volume_ ? volume_->sliceCount(axis_) : 0;
    window_ = volume_ ? volume_->defaultWindow() : fluvel_ip::VoxelWindow{};

    // Block the signals so the display is refreshed only once, after the new range is set.
    slider_->blockSignals(true);
    slider_->setRange(0, count > 0 ? count - 1 : 0);
    slider_->setValue(count / 2);
    slider_->setEnabled(count > 1);
    slider_->blockSignals(false);

    refresh();
    emit sliceChanged(slider_->value());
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

void VolumeSliceView::refresh()
{
    if (!volume_ || volume_->isEmpty())
    {
        viewer_->setImage({});
        viewer_->setText({});
        indexLabel_->clear();
        return;
    }

    QImage image = toQImageCopy(volume_->sliceToGray8(axis_, slider_->value(), window_));

    // The viewer draws square pixels: stretch the slice so that the body keeps its proportions
    // when the voxels are not cubic.
    const double aspect = pixelAspect();
    if (std::abs(aspect - 1.0) > 1e-3)
        image = image.scaled(qRound(image.width() * aspect), image.height(), Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);

    viewer_->setImage(image);
    viewer_->setText(windowDescription(window_));

    indexLabel_->setText(
        QStringLiteral("%1 / %2").arg(slider_->value() + 1).arg(slider_->maximum() + 1));
}

} // namespace fluvel
