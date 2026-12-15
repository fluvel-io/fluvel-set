// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "styled_slider.hpp"
#include "font_scale.hpp"
#include "ui_theme.hpp"

#include <QMouseEvent>
#include <QToolTip>

#include <algorithm>

namespace fluvel
{

StyledSlider::StyledSlider(QWidget* parent, ui::Appearance appearance, const SliderStyle& style)
    : JumpSlider(parent)
    , style_(style)
    , appearance_(appearance)
{
    if (appearance_ == ui::Appearance::Modern)
        setFixedHeight(style_.sliderHeight);

    constexpr int kHoverDurationMs{130};

    hoverAnimation_.setDuration(kHoverDurationMs);
    hoverAnimation_.setEasingCurve(QEasingCurve::OutCubic);

    connect(&hoverAnimation_, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& value)
            {
                hoverProgress_ = value.toReal();
                update();
            });
}

void StyledSlider::setHover(bool hover)
{
    if (hover_ == hover)
        return;

    hover_ = hover;

    if (!isModernStyle())
        return;

    hoverAnimation_.stop();
    hoverAnimation_.setStartValue(hoverProgress_);
    hoverAnimation_.setEndValue(hover ? 1.0 : 0.0);
    hoverAnimation_.start();
}

void StyledSlider::mouseMoveEvent(QMouseEvent* event)
{
    setHover(true);

    const double r = std::clamp(event->position().x() / double(width()), 0.0, 1.0);

    bubbleText_ = hoverText(r);
    hoverPosition_ = event->position();

    if (isModernStyle())
    {
        showHoverBubble_ = !bubbleText_.isEmpty();
        update();
    }
    else
    {
        if (bubbleText_.isEmpty())
            QToolTip::hideText();
        else
            QToolTip::showText(event->globalPosition().toPoint(), bubbleText_, this);
    }

    JumpSlider::mouseMoveEvent(event);
}

void StyledSlider::leaveEvent(QEvent* event)
{
    setHover(false);
    showHoverBubble_ = false;

    if (isModernStyle())
        update();
    else
        QToolTip::hideText();

    JumpSlider::leaveEvent(event);
}

void StyledSlider::paintEvent(QPaintEvent* event)
{
    if (isModernStyle())
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        const QRect groove = grooveRect();
        const QRect progress = progressRect();
        const QPoint handle = handleCenter();

        const int grooveHeight = groove.height();
        const qreal grooveRadius = grooveHeight / 2.0; // half the height: pill-shaped groove

        const qreal hover = isEnabled() ? hoverProgress_ : 0.0;
        const int currentHandleRadius = qRound(
            style_.handleRadius + (style_.handleHoverRadius - style_.handleRadius) * hover);

        QColor grooveColor = ui::kSliderGrooveColor;
        QColor progressColor = ui::kSliderProgressColor;
        QColor handleColor = ui::kSliderHandleColor;
        QColor borderColor = ui::kSliderHandleBorderColor;

        if (!isEnabled())
        {
            constexpr qreal kDisabledOpacity{0.45};

            auto dim = [=](QColor c)
            {
                c.setAlphaF(c.alphaF() * kDisabledOpacity);
                return c;
            };

            grooveColor = dim(grooveColor);
            progressColor = dim(progressColor);
            handleColor = dim(handleColor);
            borderColor = dim(borderColor);
        }

        painter.setPen(Qt::NoPen);

        painter.setBrush(grooveColor);
        painter.drawRoundedRect(groove, grooveRadius, grooveRadius);

        painter.setBrush(progressColor);
        painter.drawRoundedRect(progress, grooveRadius, grooveRadius);

        painter.setBrush(handleColor);
        painter.setPen(QPen(borderColor, 1));

        painter.drawEllipse(handle, currentHandleRadius, currentHandleRadius);

        paintOverlay(painter);
        paintHoverBubble(painter);
    }
    else
    {
        QSlider::paintEvent(event);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        paintOverlay(painter);
    }
}

void StyledSlider::paintHoverBubble(QPainter& painter)
{
    if (!showHoverBubble_ || bubbleText_.isEmpty())
        return;

    QFont font = painter.font();
    font.setBold(true);
    font_scale::apply(font, style_.hoverFontScale);

    painter.setFont(font);

    const QMargins margins = style_.hoverBubbleMargins;

    const QRect bubbleContentRect =
        QFontMetrics(font)
            .boundingRect(bubbleText_)
            .adjusted(-margins.left(), -margins.top(), margins.right(), margins.bottom());

    QRect bubbleRect = bubbleContentRect;
    bubbleRect.moveCenter(
        QPoint(hoverPosition_.x(), grooveRect().top() - style_.hoverBubbleOffset));

    const int x = std::clamp(bubbleRect.left(), 4, width() - bubbleRect.width() - 4);

    bubbleRect.moveLeft(x);

    painter.setPen(Qt::NoPen);
    painter.setBrush(ui::kTooltipBackgroundColor);
    painter.drawRoundedRect(bubbleRect, style_.hoverBubbleRadius, style_.hoverBubbleRadius);

    painter.setPen(ui::kTooltipTextColor);
    painter.drawText(bubbleRect, Qt::AlignCenter, bubbleText_);
}

QRect StyledSlider::grooveRect() const
{
    const int currentGrooveHeight = qRound(
        style_.grooveHeight + (style_.grooveHoverHeight - style_.grooveHeight) * hoverProgress_);

    return QRect(style_.sideMargin,
                 style_.topMargin +
                     (height() - style_.topMargin - style_.bottomMargin - currentGrooveHeight) / 2,
                 width() - 2 * style_.sideMargin, currentGrooveHeight);
}

double StyledSlider::ratio() const
{
    if (maximum() == minimum())
        return 0.0;

    return double(value() - minimum()) / double(maximum() - minimum());
}

QRect StyledSlider::progressRect() const
{
    QRect r = grooveRect();

    r.setWidth(int(r.width() * ratio()));

    return r;
}

QPoint StyledSlider::handleCenter() const
{
    QRect groove = grooveRect();

    return QPoint(groove.left() + int(groove.width() * ratio()), groove.center().y());
}

int StyledSlider::valueAtPosition(const QPointF& position) const
{
    if (!isModernStyle())
        return JumpSlider::valueAtPosition(position);

    double ratio;

    if (orientation() == Qt::Horizontal)
        ratio = position.x() / width();
    else
        // Vertical sliders are inverted.
        ratio = 1.0 - (position.y() / height());

    ratio = std::clamp(ratio, 0.0, 1.0);

    return minimum() + static_cast<int>(ratio * (maximum() - minimum()));
}

bool StyledSlider::isModernStyle() const
{
    return appearance_ == ui::Appearance::Modern;
}

} // namespace fluvel