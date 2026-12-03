// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "image_viewer_behavior.hpp"
#include "image_viewer_widget.hpp"

#include <QMouseEvent>
#include <QPoint>

#include <functional>
#include <utility>

namespace fluvel
{

/**
 * @brief Behavior reporting the movement of a mouse button dragged over the viewer.
 *
 * It does not move anything by itself: the owner decides what a drag means (adjusting a
 * contrast, turning a volume, moving a point...) through the callbacks. It captures the interaction
 * while the button is held, and has a higher priority than the panning so it can share a button
 * with it through the keyboard modifiers.
 */
class DragBehavior : public ImageViewerBehavior
{
public:
    /// Called with the movement in widget pixels since the previous call.
    using DragCallback = std::function<void(int dx, int dy)>;

    /// Called with the position in widget pixels, on the press and on every movement.
    using PointerCallback = std::function<void(const QPoint& pos)>;

    /// Called when the button is released after the drag has begun.
    using FinishCallback = std::function<void()>;

    /**
     * @param button Mouse button that starts the drag.
     * @param onDrag Called for every movement.
     * @param onFinished Called once on release (optional).
     * @param modifiers Keyboard modifiers that must be held when the button is pressed.
     */
    DragBehavior(Qt::MouseButton button, DragCallback onDrag, FinishCallback onFinished = {},
                 Qt::KeyboardModifiers modifiers = Qt::NoModifier)
        : button_(button)
        , modifiers_(modifiers)
        , onDrag_(std::move(onDrag))
        , onFinished_(std::move(onFinished))
    {
    }

    /// Also reports the absolute position of the pointer (for a click that picks a point).
    DragBehavior& onPointer(PointerCallback callback)
    {
        onPointer_ = std::move(callback);
        return *this;
    }

    bool mousePress(ImageViewerWidget& view, QMouseEvent* e) override
    {
        if (e->button() != button_ || e->modifiers() != modifiers_ || !view.hasImage())
            return false;

        capturing_ = true;
        lastPos_ = e->pos();

        if (onPointer_)
            onPointer_(e->pos());

        e->accept();
        return true;
    }

    bool mouseMove(ImageViewerWidget&, QMouseEvent* e) override
    {
        if (!capturing_)
            return false;

        const QPoint delta = e->pos() - lastPos_;
        lastPos_ = e->pos();

        if (!delta.isNull() && onDrag_)
            onDrag_(delta.x(), delta.y());

        if (onPointer_)
            onPointer_(e->pos());

        e->accept();
        return true;
    }

    bool mouseRelease(ImageViewerWidget&, QMouseEvent* e) override
    {
        if (e->button() != button_ || !capturing_)
            return false;

        capturing_ = false;

        if (onFinished_)
            onFinished_();

        e->accept();
        return true;
    }

    bool isCapturing() const override
    {
        return capturing_;
    }

    Qt::CursorShape activeCursor() const override
    {
        return Qt::SizeAllCursor;
    }

    int priority() const override
    {
        return 10;
    }

    void cancel() override
    {
        capturing_ = false;
    }

private:
    Qt::MouseButton button_;
    Qt::KeyboardModifiers modifiers_;
    DragCallback onDrag_;
    FinishCallback onFinished_;
    PointerCallback onPointer_;
    QPoint lastPos_;
    bool capturing_{false};
};

} // namespace fluvel
