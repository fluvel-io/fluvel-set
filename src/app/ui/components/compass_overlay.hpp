// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QPointF>
#include <QWidget>

#include <array>
#include <optional>

namespace fluvel
{

/**
 * @brief Small compass drawn over the bottom left corner of a widget showing a volume that can
 *        be turned.
 *
 * It is a child of the widget it decorates, follows its size, and lets the mouse go through.
 * The letters follow the usual medical convention (not translated): Left, Right, Inferior
 * (feet), Superior (head), Posterior (back) and Anterior (front). Each axis has the color of the
 * plane it is perpendicular to (see planeColor()), so it cannot be mistaken for another plane.
 */
class CompassOverlay final : public QWidget
{
public:
    /// @param target Widget to decorate; it becomes the parent of the compass.
    explicit CompassOverlay(QWidget* target);

    /**
     * @param axes Direction on the screen (x to the right, y to the bottom, between -1 and 1;
     *             the length is the part of the axis that lies in the screen plane) of the left
     *             of the patient, of the feet and of the back, in this order. Their opposites
     *             are the right, the head and the front. Pass an empty value to hide it.
     */
    void setAxes(const std::optional<std::array<QPointF, 3>>& axes);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void place();

    std::optional<std::array<QPointF, 3>> axes_;
};

} // namespace fluvel
