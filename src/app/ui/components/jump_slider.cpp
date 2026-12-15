// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "jump_slider.hpp"

#include <QMouseEvent>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QWidget>

namespace fluvel
{

JumpSlider::JumpSlider(QWidget* parent, Qt::Orientation orientation)
    : QSlider(orientation, parent)
{
    setMouseTracking(true);
}

void JumpSlider::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        QStyleOptionSlider option;
        initStyleOption(&option);

        // A press on the handle grabs it where it is: the handle does not jump.
        const QRect handle = style()->subControlRect(QStyle::CC_Slider, &option,
                                                     QStyle::SC_SliderHandle, this);

        if (!handle.contains(event->position().toPoint()))
            setValue(valueAtPosition(event->position()));
    }

    QSlider::mousePressEvent(event);
}

int JumpSlider::valueAtPosition(const QPointF& position) const
{
    QStyleOptionSlider option;
    initStyleOption(&option);

    const QRect groove = style()->subControlRect(QStyle::CC_Slider, &option,
                                                 QStyle::SC_SliderGroove, this);
    const QRect handle = style()->subControlRect(QStyle::CC_Slider, &option,
                                                 QStyle::SC_SliderHandle, this);

    // The same area and the same conversion as QSlider: the handle is centered under the cursor.
    int start;
    int length;
    int center;

    if (orientation() == Qt::Horizontal)
    {
        start = groove.x();
        length = groove.width() - handle.width();
        center = static_cast<int>(position.x()) - handle.width() / 2;
    }
    else
    {
        start = groove.y();
        length = groove.height() - handle.height();
        center = static_cast<int>(position.y()) - handle.height() / 2;
    }

    return QStyle::sliderValueFromPosition(minimum(), maximum(), center - start, length,
                                           option.upsideDown);
}

} // namespace fluvel