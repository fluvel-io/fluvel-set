// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QSlider>

class QMouseEvent;
class QPointF;

namespace fluvel
{

/**
 * @brief Slider supporting direct positioning.
 *
 * Unlike the default QSlider behavior, clicking on the slider groove
 * immediately moves the handle to the clicked position, which is centered
 * under the cursor: the handle is then grabbed, and the drag goes on from there.
 */
class JumpSlider : public QSlider
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a jump slider with the specified orientation.
     *
     * @param parent Parent widget.
     * @param orientation Orientation of the slider.
     */
    explicit JumpSlider(QWidget* parent = nullptr, Qt::Orientation orientation = Qt::Horizontal);

protected:
    /**
     * @brief Handles mouse press events.
     *
     * Updates the slider position according to the clicked location.
     *
     * @param event Mouse event.
     */
    void mousePressEvent(QMouseEvent* event) override;

    /**
     * @brief Returns the value whose handle is centered at a position.
     *
     * The handle does not go over the whole widget: the area it moves in is the
     * groove of the style, less the size of the handle. A slider with another
     * geometry overrides this.
     *
     * @param position Position in the widget.
     */
    [[nodiscard]]
    virtual int valueAtPosition(const QPointF& position) const;
};

} // namespace fluvel