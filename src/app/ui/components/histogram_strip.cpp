// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "histogram_strip.hpp"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace fluvel
{

HistogramStrip::HistogramStrip(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    // To show the hand over the part that can be moved.
    setMouseTracking(true);
}

void HistogramStrip::setHistogram(const fluvel_ip::VoxelHistogram& histogram, double lowest,
                                  double highest)
{
    histogram_ = histogram;
    lowest_ = lowest;
    highest_ = highest;

    computeColumns();
    update();
}

void HistogramStrip::setLogarithmic(bool logarithmic)
{
    if (logarithmic == logarithmic_)
        return;

    logarithmic_ = logarithmic;

    computeHeights();
    update();
}

void HistogramStrip::setWindow(const fluvel_ip::VoxelWindow& window)
{
    window_ = window;
    update();
}

void HistogramStrip::setTravel(int left, int right)
{
    if (left == left_ && right == right_)
        return;

    left_ = left;
    right_ = right;

    computeColumns();
    update();
}

QSize HistogramStrip::sizeHint() const
{
    return {200, 64};
}

QSize HistogramStrip::minimumSizeHint() const
{
    return {60, 40};
}

int HistogramStrip::xOf(double value) const
{
    const double span = highest_ - lowest_;
    const double t = span > 0.0 ? (value - lowest_) / span : 0.0;

    return left_ + static_cast<int>(std::lround(std::clamp(t, 0.0, 1.0) * (right_ - left_)));
}

bool HistogramStrip::inWindow(int x) const
{
    return right_ > left_ && x >= xOf(window_.low) && x <= xOf(window_.high);
}

void HistogramStrip::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !inWindow(event->position().toPoint().x()))
    {
        QWidget::mousePressEvent(event);
        return;
    }

    dragging_ = true;
    pressX_ = event->position().toPoint().x();
    pressLow_ = window_.low;

    setCursor(Qt::ClosedHandCursor);
}

void HistogramStrip::mouseMoveEvent(QMouseEvent* event)
{
    const int x = event->position().toPoint().x();

    if (!dragging_)
    {
        setCursor(inWindow(x) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }

    // Value of one pixel of the strip.
    const double perPixel = (highest_ - lowest_) / static_cast<double>(right_ - left_);

    emit windowShiftRequested(pressLow_ + (x - pressX_) * perPixel);
}

void HistogramStrip::mouseReleaseEvent(QMouseEvent* event)
{
    if (!dragging_)
    {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    dragging_ = false;

    setCursor(inWindow(event->position().toPoint().x()) ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

void HistogramStrip::computeColumns()
{
    counts_.clear();
    columns_.clear();

    const int count = right_ - left_ + 1;

    if (histogram_.isEmpty() || count <= 0 || !(highest_ > lowest_))
        return;

    std::vector<double> sums(static_cast<std::size_t>(count), 0.0);
    std::vector<bool> filled(static_cast<std::size_t>(count), false);

    // Each bin goes to the column of its middle value (several bins can share a column).
    for (std::size_t i = 0; i < histogram_.counts.size(); ++i)
    {
        const double value = histogram_.binValue(i);

        // Values outside the strip (a padding value) are not drawn.
        if (value < lowest_ || value > highest_)
            continue;

        const auto x = static_cast<std::size_t>(xOf(value) - left_);
        filled[x] = true;

        sums[x] += static_cast<double>(histogram_.counts[i]);
    }

    // When there are fewer bins than columns, a column without any bin takes the bin that
    // contains its value, instead of leaving gaps between the bars.
    const double binWidth = histogram_.exact ? 1.0
                                             : (histogram_.high - histogram_.low) /
                                                   static_cast<double>(histogram_.counts.size());

    for (int c = 0; c < count; ++c)
    {
        const auto column = static_cast<std::size_t>(c);

        if (filled[column] || binWidth <= 0.0)
            continue;

        const double t = count > 1 ? static_cast<double>(c) / (count - 1) : 0.0;
        const double value = lowest_ + t * (highest_ - lowest_);

        // An exact bin i is centered on low + i, the others start at low + i * binWidth.
        const double position =
            histogram_.exact ? value - histogram_.low + 0.5 : (value - histogram_.low) / binWidth;

        if (position < 0.0 || position >= static_cast<double>(histogram_.counts.size()))
            continue;

        sums[column] = static_cast<double>(histogram_.counts[static_cast<std::size_t>(position)]);
    }

    counts_ = std::move(sums);
    computeHeights();
}

void HistogramStrip::computeHeights()
{
    columns_ = counts_;

    double tallest = 0.0;

    for (double& s : columns_)
    {
        // log1p: a column with a single voxel is still visible, an empty one has height 0.
        if (logarithmic_)
            s = std::log1p(s);

        tallest = std::max(tallest, s);
    }

    if (tallest > 0.0)
    {
        for (double& s : columns_)
            s /= tallest;
    }
}

void HistogramStrip::paintEvent(QPaintEvent*)
{
    QPainter painter(this);

    const int bottom = height() - 1;
    const int usable = std::max(1, height() - 4);

    // Displayed range: tinted background and the two lines.
    const QColor accent = palette().color(QPalette::Highlight);
    const int xLow = xOf(window_.low);
    const int xHigh = xOf(window_.high);

    QColor tint = accent;
    tint.setAlpha(50);
    painter.fillRect(QRect(QPoint(xLow, 0), QPoint(xHigh, bottom)), tint);

    QColor bar = palette().color(QPalette::Mid);

    for (std::size_t i = 0; i < columns_.size(); ++i)
    {
        const int h = static_cast<int>(std::lround(columns_[i] * usable));

        if (h > 0)
            painter.fillRect(left_ + static_cast<int>(i), bottom - h + 1, 1, h, bar);
    }

    painter.setPen(QPen(palette().color(QPalette::WindowText), 1));
    painter.drawLine(left_, bottom, right_, bottom);

    painter.setPen(QPen(accent, 2));
    painter.drawLine(xLow, 0, xLow, bottom);
    painter.drawLine(xHigh, 0, xHigh, bottom);
}

} // namespace fluvel
