// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "animated_types.hpp"

#include <QIcon>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QSize>

class QPainter;
class QPropertyAnimation;
class QWidget;

namespace fluvel
{

/**
 * @brief Animates transitions between two icons.
 *
 * AnimatedIcon renders animated transitions between icons while
 * preserving the visual state (enabled/disabled and checked/unchecked)
 * of the owning widget.
 *
 * The class is independent from any specific button type and can be
 * reused by QToolButton, QPushButton or any custom widget able to
 * delegate icon painting.
 *
 * @note The transition progress is exposed as a Qt property to allow
 * QPropertyAnimation to drive the animation automatically.
 */
class AnimatedIcon : public QObject
{
    Q_OBJECT
    // Target of a QPropertyAnimation: nothing listens to it, so there is no signal.
    // clazy:excludeall=qproperty-without-notify
    Q_PROPERTY(qreal transitionProgress READ transitionProgress WRITE setTransitionProgress)

public:
    /**
     * @brief Constructs an animated icon renderer.
     *
     * @param owner Widget updated while the animation is running.
     */
    explicit AnimatedIcon(QWidget* owner);

    /**
     * @brief Returns the current transition effect.
     */
    TransitionEffect transitionEffect() const;

    /**
     * @brief Sets the transition effect.
     *
     * @param effect New transition effect.
     */
    void setTransitionEffect(TransitionEffect effect);

    /**
     * @brief Draws either the current icon or the animated transition.
     *
     * If no transition is active, @p defaultIcon is rendered.
     * Otherwise the internal animation state is used to draw
     * the outgoing and incoming icons.
     *
     * The icon is rendered using the current visual state of the
     * owner widget (enabled/disabled and checked/unchecked).
     *
     * @param painter Painter used for rendering.
     * @param rect Drawing rectangle.
     * @param iconSize Requested icon size.
     * @param defaultIcon Icon displayed when no animation is active.
     */
    void paint(QPainter& painter, const QRect& rect, const QSize& iconSize,
               const QIcon& defaultIcon);

    /**
     * @brief Starts an animated transition between two icons.
     *
     * @param current Currently displayed icon.
     * @param next Target icon.
     * @param direction Transition direction.
     */
    void setAnimatedIcon(const QIcon& current, const QIcon& next,
                         TransitionDirection direction = TransitionDirection::Auto);

    /**
     * @brief Returns whether a transition is currently running.
     */
    bool isAnimating() const;

private:
    /**
     * @brief Returns the animation progress.
     */
    qreal transitionProgress() const;

    /**
     * @brief Updates the animation progress.
     *
     * This function is driven automatically by
     * QPropertyAnimation.
     *
     * @param progress Animation progress in the range [0, 1].
     */
    void setTransitionProgress(qreal progress);

    /**
     * @brief Updates the transition direction.
     */
    void updateTransitionDirection(TransitionDirection direction);

private:
    /**
     * @brief Paints the icon transition using a flip animation.
     */
    void paintFlip(QPainter& painter, const QRect& rect, const QSize& iconSize,
                   const QIcon& defaultIcon);

    /**
     * @brief Paints the icon transition using a horizontal slide animation.
     */
    void paintSlide(QPainter& painter, const QRect& rect, const QSize& iconSize,
                    const QIcon& defaultIcon);

    /**
     * @brief Draws an icon using the specified visual transformation.
     *
     * The icon variant is selected automatically according to the
     * current state of the owner widget (enabled/disabled and
     * checked/unchecked).
     *
     * @param painter Painter used for rendering.
     * @param center Icon center.
     * @param iconSize Requested icon size.
     * @param icon Icon to draw.
     * @param opacity Icon opacity.
     * @param angle Rotation angle in degrees.
     * @param offsetX Horizontal translation.
     * @param scale Additional scale factor.
     */
    void drawIcon(QPainter& painter, const QPointF& center, const QSize& iconSize,
                  const QIcon& icon, qreal opacity, qreal angle, qreal offsetX, qreal scale) const;

    /**
     * @brief Returns the geometric center of a rectangle using floating-point coordinates.
     *
     * Unlike QRect::center(), this function preserves subpixel precision,
     * which produces smoother icon animations.
     *
     * @param rect Source rectangle.
     * @return Rectangle center.
     */
    static QPointF rectCenter(const QRect& rect);

    /// Owner widget used for repaint requests and icon state.
    QPointer<QWidget> owner_;

    /// Icon leaving the screen.
    QIcon currentIcon_;

    /// Icon entering the screen.
    QIcon nextIcon_;

    /// Animation progress in the range [0, 1].
    qreal transitionProgress_{0.0};

    /// Direction used by transition effects.
    qreal transitionDirection_{-1.0};

    /// Transition animation.
    QPointer<QPropertyAnimation> animation_;

    /// Visual effect used for icon transitions.
    TransitionEffect transitionEffect_{TransitionEffect::Slide};
};

} // namespace fluvel