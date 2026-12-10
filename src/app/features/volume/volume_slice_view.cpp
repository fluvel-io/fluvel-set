// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_slice_view.hpp"

#include "application_settings_types.hpp"
#include "autofit_behavior.hpp"
#include "color_adapters.hpp"
#include "drag_behavior.hpp"
#include "fullscreen_behavior.hpp"
#include "image_adapters.hpp"
#include "image_viewer_widget.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"
#include "point_layer.hpp"
#include "volume_cursor.hpp"
#include "volume_drawing.hpp"
#include "volume_plane_style.hpp"

#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace fluvel
{

QString windowDescription(const fluvel_ip::VoxelWindow& window)
{
    const double width = window.high - window.low;
    const double level = (window.high + window.low) / 2.0;

    // A few significant digits for the width, as in the fields of the intensity window, and no
    // useless zeros: a floating point volume would otherwise give a very long text.
    const int decimals =
        width > 0.0 ? std::clamp(3 - static_cast<int>(std::floor(std::log10(width))), 0, 6) : 3;

    const auto number = [decimals](double value)
    {
        QString text = QString::number(value, 'f', decimals);

        if (text.contains(QLatin1Char('.')))
        {
            while (text.endsWith(QLatin1Char('0')))
                text.chop(1);

            if (text.endsWith(QLatin1Char('.')))
                text.chop(1);
        }

        return text == QLatin1String("-0") ? QStringLiteral("0") : text;
    };

    return QStringLiteral("W: %1  L: %2").arg(number(width), number(level));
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

VolumeSliceView::VolumeSliceView(fluvel_ip::VolumeAxis axis, QWidget* parent)
    : QWidget(parent)
    , axis_(axis)
{
    // The window ("W: L:") is in the status bar of the volume window; the minimap helps once the
    // image is zoomed.
    ViewConfig view;
    view.algorithmOverlayEnabled = false;
    view.miniMapEnabled = true;

    viewer_ = new ImageViewerWidget(view, this);
    // The volume window takes the drops, wherever they fall on it.
    viewer_->setAcceptDrops(false);
    viewer_->setBackgroundBrush(Qt::black);
    viewer_->setMinimumSize(120, 120);

    viewer_->setToolTip(
        tr("Left-click or drag to move the point shown in the three views.\n"
           "Wheel to zoom, middle-drag to pan, right-drag to adjust the contrast.") +
        QLatin1Char('\n') + tr("Double-click to maximize the view."));

    // The left button picks a point, the middle one pans and the right one sets the contrast.
    auto* interaction = new InteractionSet;
    interaction->addBehavior(std::make_unique<AutoFitBehavior>());
    interaction->addBehavior(std::make_unique<PanBehavior>(Qt::MiddleButton));
    interaction->addBehavior(std::make_unique<DragBehavior>(Qt::RightButton,
                                                            [this](int dx, int dy)
                                                            {
                                                                emit windowDragged(dx, dy);

                                                                // The window is already the new
                                                                // one: shown in a corner, so that
                                                                // it does not move with the mouse.
                                                                viewer_->showCornerMessage(
                                                                    windowDescription(window_));
                                                            }));

    // The point before a click is kept: a double click maximizes the view without moving it.
    auto picker = std::make_unique<DragBehavior>(Qt::LeftButton, DragBehavior::DragCallback{},
                                                 [this]
                                                 {
                                                     clicking_ = false;
                                                 });
    picker->onPointer(
        [this](const QPoint& pos)
        {
            if (!clicking_ && cursor_)
            {
                positionBeforeClick_ = cursor_->position();
                clicking_ = true;
            }

            pick(pos);
        });
    interaction->addBehavior(std::move(picker));
    interaction->addBehavior(std::make_unique<FullscreenBehavior>());

    viewer_->setInteraction(interaction);

    connect(viewer_, &ImageViewerWidget::toggleFullscreenRequested, this,
            [this]
            {
                // The first click of the double click moved the point: it goes back.
                if (cursor_)
                {
                    cursor_->setPosition(positionBeforeClick_[0], positionBeforeClick_[1],
                                         positionBeforeClick_[2]);
                }

                emit toggleFullscreenRequested();
            });

    connect(viewer_, &ImageViewerWidget::zoomChanged, this,
            [this]
            {
                if (!applyingZoom_)
                    emit zoomChanged(viewer_->transform().m11(), viewer_->isAutoFitEnabled());
            });

    slider_ = new QSlider(Qt::Horizontal, this);
    slider_->setEnabled(false);

    indexLabel_ = new QLabel(this);
    indexLabel_->setMinimumWidth(70);
    indexLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* sliderRow = new QHBoxLayout;
    sliderRow->addWidget(slider_, 1);
    sliderRow->addWidget(indexLabel_);

    // The rows under the image are in one widget, so that a maximized view can move them.
    controls_ = new QWidget(this);

    auto* controlsLayout = new QVBoxLayout(controls_);
    controlsLayout->setContentsMargins(0, 0, 0, 0);
    controlsLayout->addLayout(sliderRow);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addWidget(viewer_, 1);
    layout->addWidget(controls_);

    ownCursor_ = new VolumeCursor(this);
    setCursor(ownCursor_);

    connect(slider_, &QSlider::valueChanged, this,
            [this](int index)
            {
                cursor_->setSliceIndex(axis_, index);
            });
}

QWidget* VolumeSliceView::controlsWidget() const
{
    return controls_;
}

QWidget* VolumeSliceView::displayWidget() const
{
    return viewer_;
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

void VolumeSliceView::setVolume(std::shared_ptr<const AnyVolume> volume,
                                const VolumeOrientation& orientation)
{
    volume_ = std::move(volume);
    orientation_ = orientation;
    shownIndex_ = -1;
    lastPixel_ = {-1, -1};

    const int count = volume_ ? volume_->sliceCount(axis_) : 0;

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

void VolumeSliceView::setOrientation(const VolumeOrientation& orientation)
{
    if (orientation == orientation_)
        return;

    orientation_ = orientation;
    lastPixel_ = {-1, -1};

    refresh();
    updateCrosshair();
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
    if (!cursor_ || !volume_ || volume_->isEmpty() || shownIndex_ < 0)
        return;

    const QPointF scenePos = viewer_->mapToScene(pos);
    const int column = static_cast<int>(std::floor(scenePos.x() / columnScale_));
    const int row = static_cast<int>(std::floor(scenePos.y()));

    // A click beside the image does not move anything.
    if (column < 0 || column >= columns_ || row < 0 || row >= rows_)
        return;

    const auto voxel =
        volume_drawing::voxelAt(*volume_, orientation_, axis_, shownIndex_, column, row);

    picking_ = true;
    cursor_->setPosition(voxel[0], voxel[1], voxel[2]);
    picking_ = false;
}

namespace
{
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

void VolumeSliceView::setZoom(double zoom, bool fitted)
{
    if (!volume_ || volume_->isEmpty() || columns_ <= 0)
        return;

    applyingZoom_ = true;

    viewer_->applyAutoFit();

    if (!fitted)
    {
        const double fit = viewer_->transform().m11();

        if (fit > 0.0 && std::abs(zoom / fit - 1.0) > 1e-3)
        {
            viewer_->scaleView(zoom / fit, zoom / fit);
            viewer_->userInteracted();
            viewer_->centerOn(cursorScenePos());
        }
    }

    applyingZoom_ = false;
}

QPointF VolumeSliceView::cursorScenePos() const
{
    const auto [x, y, z] = cursor_->position();
    const auto pixel = volume_drawing::pixelOf(*volume_, orientation_, axis_, x, y, z);

    return {(pixel[0] + 0.5) * columnScale_, pixel[1] + 0.5};
}

void VolumeSliceView::keepCursorVisible()
{
    if (!volume_ || volume_->isEmpty() || shownIndex_ < 0)
        return;

    const auto [x, y, z] = cursor_->position();
    const auto pixel = volume_drawing::pixelOf(*volume_, orientation_, axis_, x, y, z);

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

        // A frame in the color that marks this plane in the other views tells which line is
        // which. It follows the slice, so the empty background around it stays unframed.
        QPen framePen(planeColor(axis_), 2.0);
        framePen.setCosmetic(true);
        planeFrame_ = scene->addRect(QRectF(), framePen, Qt::NoBrush);
        planeFrame_->setZValue(49.0);
        planeFrame_->setAcceptedMouseButtons(Qt::NoButton);
    }

    if (!verticalLine_)
        return;

    const bool visible = volume_ && !volume_->isEmpty() && shownIndex_ >= 0;
    verticalLine_->setVisible(visible);
    horizontalLine_->setVisible(visible);
    planeFrame_->setVisible(visible);

    if (!visible)
        return;

    const auto [x, y, z] = cursor_->position();
    const auto pixel = volume_drawing::pixelOf(*volume_, orientation_, axis_, x, y, z);

    const double width = columns_ * columnScale_;
    const double height = rows_;

    const double px = (pixel[0] + 0.5) * columnScale_;
    const double py = pixel[1] + 0.5;

    planeFrame_->setRect(0.0, 0.0, width, height);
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
        contourLayers_.clear();
        viewer_->setLayers({});
        indexLabel_->clear();
        updateCrosshair();
        return;
    }

    shownIndex_ = std::clamp(cursor_->sliceIndex(axis_), 0, volume_->sliceCount(axis_) - 1);

    QImage image = toQImageCopy(
        volume_drawing::sliceToGray8(*volume_, orientation_, axis_, shownIndex_, window_));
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

    indexLabel_->setText(
        QStringLiteral("%1 / %2").arg(shownIndex_ + 1).arg(slider_->maximum() + 1));

    refreshContour();
}

void VolumeSliceView::setContour(VolumeContour contour)
{
    contour_ = std::move(contour);

    const int axis = cutAxis();
    const int count = contour_ ? contour_->extents[static_cast<std::size_t>(axis)] : 0;

    // A counting sort by slice: one pass to count, one pass to place. Used for a still contour
    // only, which is drawn on many slices before it changes.
    const auto group =
        [axis, count](const std::vector<fluvel_ip::Offset<3>>& points, SliceBuckets& buckets)
    {
        buckets.start.assign(static_cast<std::size_t>(std::max(count, 0)) + 1, 0);
        buckets.points.resize(points.size());

        if (count <= 0)
        {
            buckets.points.clear();
            return;
        }

        for (const auto& point : points)
        {
            const int slice = std::clamp(point[static_cast<std::size_t>(axis)], 0, count - 1);
            ++buckets.start[static_cast<std::size_t>(slice) + 1];
        }

        for (std::size_t i = 1; i < buckets.start.size(); ++i)
            buckets.start[i] += buckets.start[i - 1];

        std::vector<std::size_t> next(buckets.start.begin(), buckets.start.end() - 1);

        for (const auto& point : points)
        {
            const int slice = std::clamp(point[static_cast<std::size_t>(axis)], 0, count - 1);
            buckets.points[next[static_cast<std::size_t>(slice)]++] = point;
        }
    };

    // A running contour is filtered when drawn (see refreshContour()): the sorted points of the
    // previous still one are released.
    sorted_ = contour_ && !contour_->running;

    if (sorted_)
    {
        group(contour_->outer, buckets_[0]);
        group(contour_->inner, buckets_[1]);
    }
    else
        buckets_ = {};

    refreshContour();
}

int VolumeSliceView::cutAxis() const noexcept
{
    switch (axis_)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return 2;
        case fluvel_ip::VolumeAxis::Coronal:
            return 1;
        case fluvel_ip::VolumeAxis::Sagittal:
            return 0;
    }

    return 2;
}

QImage VolumeSliceView::nativeImage() const
{
    QImage image = viewer_->displayFrame().image.convertToFormat(QImage::Format_RGB32);

    if (image.isNull())
        return {};

    QPainter painter(&image);
    painter.setPen(Qt::NoPen);

    // The points of the contour as the viewer draws them: a block of the size of a voxel.
    for (const PointLayer& layer : contourLayers_)
    {
        if (!layer.visible)
            continue;

        painter.setBrush(layer.color);

        const double width = std::max(1.0, layer.pointSize.width());
        const double height = std::max(1.0, layer.pointSize.height());

        for (const QPointF& point : layer.points)
            painter.drawRect(
                QRectF(point.x() - width / 2.0, point.y() - height / 2.0, width, height));
    }

    return image;
}

void VolumeSliceView::setContourStyle(const ContourStyleConfig& style)
{
    contourStyle_ = style;

    refreshContour();
}

void VolumeSliceView::refreshContour()
{
    // The contour may come from a downscaled volume: its grid is then smaller than the volume
    // shown, and each of its voxels covers a block of voxels of the volume.
    const bool matches = contour_ && volume_ && !volume_->isEmpty() && shownIndex_ >= 0 &&
                         contour_->extents[0] > 0 && contour_->extents[1] > 0 &&
                         contour_->extents[2] > 0 && contour_->extents[0] <= volume_->width() &&
                         contour_->extents[1] <= volume_->height() &&
                         contour_->extents[2] <= volume_->depth();

    if (!matches)
    {
        contourLayers_.clear();
        viewer_->setLayers({});
        return;
    }

    constexpr int kOuter = 0;
    constexpr int kInner = 1;

    QVector<PointLayer> layers(2);

    // Same drawing as the 2D contour: a point at the center of each pixel of the boundary.
    constexpr qreal kPixelCenterOffset{0.5};

    const std::array<int, 3> volumeSize{volume_->width(), volume_->height(), volume_->depth()};
    const std::array<int, 3>& gridSize = contour_->extents;

    // Voxels of the volume per voxel of the grid, along each axis (1 without downscale).
    const std::array<double, 3> ratio{static_cast<double>(volumeSize[0]) / gridSize[0],
                                      static_cast<double>(volumeSize[1]) / gridSize[1],
                                      static_cast<double>(volumeSize[2]) / gridSize[2]};

    // The axis fixed by the slice, and the axes along the columns and the rows of the image.
    const int cut = cutAxis();
    const int columnAxis = cut == 0 ? 1 : 0;
    const int rowAxis = cut == 2 ? 1 : 2;

    // The slice of the grid under the displayed slice.
    const auto cutSize = static_cast<std::size_t>(cut);
    const int cutIndex =
        std::min(gridSize[cutSize] - 1, static_cast<int>(shownIndex_ / ratio[cutSize]));

    // Index in the volume of the center of the block of a voxel of the grid.
    const auto centerOf = [&](int axis, int index)
    {
        return std::min(volumeSize[static_cast<std::size_t>(axis)] - 1,
                        static_cast<int>((index + 0.5) * ratio[static_cast<std::size_t>(axis)]));
    };

    const std::array<bool, 2> visible{contourStyle_.outerVisible, contourStyle_.innerVisible};

    for (int layer : {kOuter, kInner})
    {
        if (!visible[static_cast<std::size_t>(layer)])
            continue;

        auto& points = layers[layer].points;

        const auto add = [&](const fluvel_ip::Offset<3>& p)
        {
            // The displayed slice is the one of the cursor, not the center of the block.
            const int vx = cut == 0 ? shownIndex_ : centerOf(0, p[0]);
            const int vy = cut == 1 ? shownIndex_ : centerOf(1, p[1]);
            const int vz = cut == 2 ? shownIndex_ : centerOf(2, p[2]);

            const auto [column, row] =
                volume_drawing::pixelOf(*volume_, orientation_, axis_, vx, vy, vz);

            // The image is stretched along x when the voxels are not cubic.
            points.emplace_back((column + kPixelCenterOffset) * columnScale_,
                                row + kPixelCenterOffset);
        };

        if (sorted_)
        {
            // A still contour: only the points of the slice are gone through.
            const SliceBuckets& buckets = buckets_[static_cast<std::size_t>(layer)];

            if (static_cast<std::size_t>(cutIndex) + 1 >= buckets.start.size())
                continue;

            const std::size_t first = buckets.start[static_cast<std::size_t>(cutIndex)];
            const std::size_t last = buckets.start[static_cast<std::size_t>(cutIndex) + 1];

            points.reserve(static_cast<qsizetype>(last - first));

            for (std::size_t i = first; i < last; ++i)
                add(buckets.points[i]);
        }
        else
        {
            // A running contour: the points of the slice are picked out of the whole boundary.
            const auto& boundary = layer == kOuter ? contour_->outer : contour_->inner;

            for (const auto& p : boundary)
            {
                if (p[cutSize] == cutIndex)
                    add(p);
            }
        }
    }

    layers[kOuter].color = toQColor(contourStyle_.outerColor);
    layers[kInner].color = toQColor(contourStyle_.innerColor);

    // A point is a voxel of the grid: as wide as the stretched image shows it, so that the
    // boundary of a slice is not a dotted line when the voxels are not cubic. After a downscale
    // it covers a whole block.
    const QSizeF pointSize{columnScale_ * ratio[columnAxis], ratio[rowAxis]};

    layers[kOuter].pointSize = pointSize;
    layers[kInner].pointSize = pointSize;

    contourLayers_ = layers;
    viewer_->setLayers(layers);
}

} // namespace fluvel
