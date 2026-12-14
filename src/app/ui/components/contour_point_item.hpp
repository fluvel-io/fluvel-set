// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QGraphicsItem>
#include <QPoint>
#include <QSizeF>
#include <QVector>

class QPainter;

namespace fluvel
{

/**
 * @brief Graphics item displaying contour points.
 *
 * This item renders a set of 2D points as a contour overlay
 * on top of the image viewer.
 *
 * Points can be updated dynamically and are drawn using a
 * configurable color.
 */
class ContourPointsItem : public QGraphicsItem
{
public:
    /**
     * @brief Constructs the contour item.
     *
     * @param parent Optional parent graphics item.
     */
    explicit ContourPointsItem(QGraphicsItem* parent = nullptr);

    /**
     * @name Data
     * @brief Manage contour points.
     * @{
     */

    /// Sets the contour points.
    void setPoints(const QVector<QPointF>& points);

    /**
     * @brief Returns the current contour points.
     */
    [[nodiscard]]
    const QVector<QPointF>& points() const noexcept
    {
        return points_;
    }

    /// Clears all contour points.
    void clearPoints();

    /** @} */

    /**
     * @brief Draws the points as a smooth line of at least a few screen pixels.
     *
     * The width on the screen then does not shrink with the zoom, and the
     * line is anti-aliased. By default the points are drawn as they are, one
     * pen width wide in image pixels.
     */
    void setSmooth(bool smooth);

    /**
     * @brief Sets the size of a point, in the coordinates of the points.
     *
     * The default size (1 x 1) draws the points with the pen. Any other size draws each
     * point as a filled rectangle of this size, centered on the point, so that the points of
     * a boundary touch each other when the image is stretched.
     */
    void setPointSize(const QSizeF& size);

    /**
     * @brief Sets rectangles to fill in place of the points, in the coordinates of the points.
     *
     * When empty, the points are drawn.
     */
    void setRects(const QVector<QRectF>& rects);

    /// Returns the rectangles drawn in place of the points, if any.
    [[nodiscard]]
    const QVector<QRectF>& rects() const noexcept
    {
        return rects_;
    }

    /**
     * @brief Sets the drawing color.
     *
     * @param color Contour color.
     */
    void setColor(QColor color)
    {
        if (color_ == color)
            return;

        color_ = color;
        update();
    }

protected:
    /**
     * @name Rendering
     * @{
     */

    /// Returns the bounding rectangle of the contour.
    QRectF boundingRect() const override;

    /// Paints the contour points.
    void paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*) override;

    /** @} */

private:
    /// Draws each point as a filled rectangle of the point size.
    void paintRects(QPainter* painter) const;

    /// Computes the bounding rectangle of the current points (stroke included).
    QRectF computeBoundingRect() const;

    QVector<QPointF> points_;
    QVector<QRectF> rects_;
    QRectF boundingRect_{0.0, 0.0, 1.0, 1.0};
    QColor color_{Qt::red};
    bool smooth_{false};
    QSizeF pointSize_{1.0, 1.0};
};

} // namespace fluvel
