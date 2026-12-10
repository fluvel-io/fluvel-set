// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "contrast_control.hpp"

#include "histogram_strip.hpp"
#include "range_slider.hpp"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>

#include <algorithm>
#include <cmath>

namespace fluvel
{

namespace
{

/// Number of positions of the sliders.
constexpr int kSliderSteps = 1000;

} // namespace

ContrastControl::ContrastControl(QWidget* parent)
    : QWidget(parent)
{
    histogram_ = new HistogramStrip(this);
    histogram_->setToolTip(tr("Number of voxels for each value.") + QLatin1Char(' ') +
                           tr("Drag the tinted part to move the displayed range."));

    logCheck_ = new QCheckBox(tr("Log histogram"), this);
    logCheck_->setToolTip(tr("Draw the histogram on a logarithmic scale, which shows the small "
                             "numbers of voxels next to the large ones."));

    {
        const QSettings settings;
        const bool logarithmic = settings.value("volume/histogram_log", true).toBool();

        logCheck_->setChecked(logarithmic);
        histogram_->setLogarithmic(logarithmic);
    }

    slider_ = new RangeSlider(this);
    slider_->setRange(0, kSliderSteps);

    lowSpin_ = new QDoubleSpinBox(this);
    highSpin_ = new QDoubleSpinBox(this);

    for (QDoubleSpinBox* spin : {lowSpin_, highSpin_})
        spin->setKeyboardTracking(false);

    resetButton_ = new QPushButton(tr("Reset"), this);
    resetButton_->setToolTip(
        tr("Values below the minimum are shown black, values above the maximum white."));

    auto* grid = new QGridLayout(this);
    grid->addWidget(histogram_, 0, 0, 1, 2);
    grid->addWidget(logCheck_, 1, 0, 1, 2);
    grid->addWidget(slider_, 2, 0, 1, 2);
    grid->addWidget(new QLabel(tr("Minimum"), this), 3, 0);
    grid->addWidget(lowSpin_, 3, 1);
    grid->addWidget(new QLabel(tr("Maximum"), this), 4, 0);
    grid->addWidget(highSpin_, 4, 1);
    grid->addWidget(resetButton_, 5, 0, 1, 2);
    grid->setRowStretch(6, 1);

    connect(histogram_, &HistogramStrip::windowShiftRequested, this, &ContrastControl::shiftWindow);

    connect(slider_, &RangeSlider::lowValueChanged, this,
            [this](int position)
            {
                moveEdge(Edge::Low, fromSliderPosition(position));
            });
    connect(slider_, &RangeSlider::highValueChanged, this,
            [this](int position)
            {
                moveEdge(Edge::High, fromSliderPosition(position));
            });
    connect(lowSpin_, &QDoubleSpinBox::valueChanged, this,
            [this](double value)
            {
                moveEdge(Edge::Low, value);
            });
    connect(highSpin_, &QDoubleSpinBox::valueChanged, this,
            [this](double value)
            {
                moveEdge(Edge::High, value);
            });

    connect(logCheck_, &QCheckBox::toggled, this,
            [this](bool logarithmic)
            {
                histogram_->setLogarithmic(logarithmic);

                QSettings settings;
                settings.setValue("volume/histogram_log", logarithmic);
            });

    connect(resetButton_, &QPushButton::clicked, this,
            [this]
            {
                current_ = default_;
                showWindow();
                emit windowChanged(current_);
            });

    setEnabled(false);
}

void ContrastControl::setLimits(double lowest, double highest,
                                const fluvel_ip::VoxelWindow& defaultWindow, bool integerValues,
                                const fluvel_ip::VoxelHistogram& histogram,
                                const std::optional<fluvel_ip::VoxelWindow>& window)
{
    const fluvel_ip::VoxelWindow current = window.value_or(defaultWindow);

    // The sliders must reach the default range too (0..255 for an 8-bit volume whose values
    // only span a part of it), and the range kept.
    lowest = std::min({lowest, defaultWindow.low, current.low});
    highest = std::max({highest, defaultWindow.high, current.high});

    lowest_ = lowest;
    highest_ = highest;
    integerValues_ = integerValues;
    default_ = defaultWindow;
    current_ = current;

    const double span = highest - lowest;

    // Smallest distance kept between the two edges.
    minGap_ = integerValues ? 1.0 : std::max(span / kSliderSteps, 1e-12);

    int decimals = 0;

    if (!integerValues && span > 0.0)
        decimals = std::clamp(3 - static_cast<int>(std::floor(std::log10(span))), 0, 6);

    const double step = integerValues ? 1.0 : std::max(span / 100.0, 1e-12);

    for (QDoubleSpinBox* spin : {lowSpin_, highSpin_})
    {
        const QSignalBlocker blocker(spin);
        spin->setDecimals(decimals);
        spin->setRange(lowest, highest);
        spin->setSingleStep(step);
    }

    histogram_->setHistogram(histogram, lowest, highest);

    setEnabled(span >= minGap_);
    showWindow();
    alignHistogram();
}

void ContrastControl::alignHistogram()
{
    // The slider and the histogram have the same width: the positions of the handles of the
    // slider are also the ones of the ends of the histogram.
    const auto [left, right] = slider_->handleTravel();
    histogram_->setTravel(left, right);
}

void ContrastControl::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    alignHistogram();
}

void ContrastControl::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    alignHistogram();
}

fluvel_ip::VoxelWindow ContrastControl::window() const
{
    return current_;
}

void ContrastControl::moveEdge(Edge edge, double value)
{
    fluvel_ip::VoxelWindow next = current_;

    if (edge == Edge::Low)
        next.low = std::clamp(value, lowest_, std::max(lowest_, next.high - minGap_));
    else
        next.high = std::clamp(value, std::min(highest_, next.low + minGap_), highest_);

    if (integerValues_)
    {
        next.low = std::round(next.low);
        next.high = std::round(next.high);
    }

    // Exact comparison on purpose: the value is the one that was stored or one rounded.
    // NOLINTNEXTLINE(clang-diagnostic-float-equal)
    const bool changed = next.low != current_.low || next.high != current_.high;

    current_ = next;

    // The widgets are always updated: a value refused by the clamp goes back to the edge.
    showWindow();

    if (changed)
        emit windowChanged(current_);
}

void ContrastControl::showWindow()
{
    const QSignalBlocker b1(lowSpin_);
    const QSignalBlocker b2(highSpin_);

    slider_->setValues(toSliderPosition(current_.low), toSliderPosition(current_.high));
    lowSpin_->setValue(current_.low);
    highSpin_->setValue(current_.high);

    histogram_->setWindow(current_);
}

void ContrastControl::dragWindow(int dx, int dy)
{
    if (!isEnabled())
        return;

    const double span = highest_ - lowest_;
    const double unit = span / kDragPixelsForFullRange;

    double width = (current_.high - current_.low) - dx * unit;
    double level = (current_.high + current_.low) / 2.0 + dy * unit;

    width = std::clamp(width, minGap_, span);
    level = std::clamp(level, lowest_, highest_);

    fluvel_ip::VoxelWindow next{level - width / 2.0, level + width / 2.0};

    // Keep the range inside the limits by shifting it, so its width is preserved.
    if (next.low < lowest_)
    {
        next.high += lowest_ - next.low;
        next.low = lowest_;
    }

    if (next.high > highest_)
    {
        next.low -= next.high - highest_;
        next.high = highest_;
    }

    if (integerValues_)
    {
        next.low = std::round(next.low);
        next.high = std::round(next.high);
    }

    // NOLINTNEXTLINE(clang-diagnostic-float-equal)
    if (next.low == current_.low && next.high == current_.high)
        return;

    current_ = next;
    showWindow();
    emit windowChanged(current_);
}

void ContrastControl::shiftWindow(double low)
{
    if (!isEnabled())
        return;

    const double width = current_.high - current_.low;

    // The range slides until it meets a limit, its width does not change.
    low = std::clamp(low, lowest_, std::max(lowest_, highest_ - width));

    fluvel_ip::VoxelWindow next{low, low + width};

    if (integerValues_)
    {
        next.low = std::round(next.low);
        next.high = next.low + std::round(width);
    }

    // NOLINTNEXTLINE(clang-diagnostic-float-equal)
    if (next.low == current_.low && next.high == current_.high)
        return;

    current_ = next;
    showWindow();
    emit windowChanged(current_);
}

int ContrastControl::toSliderPosition(double value) const
{
    const double span = highest_ - lowest_;

    if (span <= 0.0)
        return 0;

    return static_cast<int>(std::lround((value - lowest_) / span * kSliderSteps));
}

double ContrastControl::fromSliderPosition(int position) const
{
    return lowest_ + (highest_ - lowest_) * position / kSliderSteps;
}

} // namespace fluvel
