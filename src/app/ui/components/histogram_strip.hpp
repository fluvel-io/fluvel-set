// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_display.hpp"

#include <QWidget>

#include <vector>

namespace fluvel
{

/**
 * @brief Strip showing how many voxels have each value, with the displayed range marked.
 *
 * It is drawn above the double handle slider of ContrastControl. The height of a column is
 * the number of voxels of a range of values, on a logarithmic scale: a volume has so many voxels
 * of air that on a linear scale everything else would be flat. Two vertical lines mark the
 * minimum and the maximum of the displayed range, and the part between them is tinted.
 */
class HistogramStrip final : public QWidget
{
    Q_OBJECT

public:
    explicit HistogramStrip(QWidget* parent = nullptr);

    /**
     * @brief Sets the histogram and the values at the two ends of the strip.
     *
     * @param histogram Counts of the voxels (an empty histogram draws nothing).
     * @param lowest Value at the left end of the strip.
     * @param highest Value at the right end of the strip.
     */
    void setHistogram(const fluvel_ip::VoxelHistogram& histogram, double lowest, double highest);

    /// Sets the displayed range, marked by the two lines.
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /**
     * @brief Sets the horizontal positions of the two ends of the strip.
     *
     * They are the positions of the center of a handle at the lowest and at the highest value
     * of the slider drawn below, so that the lines are above the handles.
     *
     * @param left Position (in pixels, in the coordinates of this widget) of @c lowest.
     * @param right Position of @c highest.
     */
    void setTravel(int left, int right);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    /// Heights (0 to 1) of the columns, one per pixel between the two ends.
    void computeColumns();

    int xOf(double value) const;

    fluvel_ip::VoxelHistogram histogram_;
    fluvel_ip::VoxelWindow window_;
    double lowest_{0.0};
    double highest_{1.0};
    int left_{0};
    int right_{0};
    std::vector<double> columns_;
};

} // namespace fluvel
