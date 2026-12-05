// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "focused_view_controls.hpp"

#include "fullscreen_image_control_bar.hpp"

#include <QApplication>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QWheelEvent>

namespace fluvel
{

namespace
{

/// Time without any move of the mouse after which the bar and the cursor are hidden (the same as
/// in the image session).
constexpr int kIdleTimeoutMs = 2000;

/// The bar appears when the mouse is in this height at the bottom of the view.
constexpr int kTriggerZoneHeight = 150;

constexpr int kBottomMargin = 12;

} // namespace

FocusedViewControls::FocusedViewControls(QWidget* window)
    : QObject(window)
    , window_(window)
{
    bar_ = new FullscreenImageControlBar(window);
    bar_->hide();

    opacity_ = new QGraphicsOpacityEffect(bar_);
    opacity_->setOpacity(0.0);
    bar_->setGraphicsEffect(opacity_);

    showAnimation_ = new QPropertyAnimation(opacity_, "opacity", this);
    showAnimation_->setDuration(100);
    showAnimation_->setStartValue(0.0);
    showAnimation_->setEndValue(1.0);

    hideAnimation_ = new QPropertyAnimation(opacity_, "opacity", this);
    hideAnimation_->setDuration(250);
    hideAnimation_->setStartValue(1.0);
    hideAnimation_->setEndValue(0.0);

    connect(hideAnimation_, &QPropertyAnimation::finished, this,
            [this]
            {
                if (opacity_->opacity() < 0.01)
                    bar_->hide();
            });

    idleTimer_.setSingleShot(true);
    idleTimer_.setInterval(kIdleTimeoutMs);
    connect(&idleTimer_, &QTimer::timeout, this, &FocusedViewControls::onIdle);
}

FocusedViewControls::~FocusedViewControls()
{
    restoreCursor();
}

FullscreenImageControlBar* FocusedViewControls::bar() const
{
    return bar_;
}

void FocusedViewControls::start(QWidget* display)
{
    stop();

    if (!display)
        return;

    display_ = display;

    // The moves of the mouse without a button are only sent to the widgets that ask for them.
    display->setMouseTracking(true);

    const auto children = display->findChildren<QWidget*>();
    for (QWidget* child : children)
        child->setMouseTracking(true);

    bar_->setParent(display);
    bar_->hide();
    opacity_->setOpacity(0.0);

    qApp->installEventFilter(this);

    // The cursor and the bar are hidden when the mouse stays still, even if it never moved.
    idleTimer_.start();
}

void FocusedViewControls::stop()
{
    qApp->removeEventFilter(this);

    idleTimer_.stop();
    showAnimation_->stop();
    hideAnimation_->stop();

    restoreCursor();

    bar_->hide();
    opacity_->setOpacity(0.0);

    // Back to the window, so that the bar does not die with the view.
    bar_->setParent(window_);
    bar_->hide();

    display_.clear();
}

bool FocusedViewControls::eventFilter(QObject* watched, QEvent* event)
{
    if (!display_)
        return QObject::eventFilter(watched, event);

    const QEvent::Type type = event->type();

    if (type != QEvent::MouseMove && type != QEvent::MouseButtonPress && type != QEvent::Wheel)
        return QObject::eventFilter(watched, event);

    auto* widget = qobject_cast<QWidget*>(watched);

    if (!widget || (widget != display_ && !display_->isAncestorOf(widget)))
        return QObject::eventFilter(watched, event);

    QPoint global;

    if (type == QEvent::Wheel)
        global = static_cast<QWheelEvent*>(event)->globalPosition().toPoint();
    else
        global = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();

    onActivity(display_->mapFromGlobal(global));

    // Never consumed: the view reacts as usual.
    return false;
}

void FocusedViewControls::onActivity(const QPoint& position)
{
    restoreCursor();
    idleTimer_.start();

    if (position.y() > display_->height() - kTriggerZoneHeight)
    {
        positionBar();
        showBar();
    }
}

void FocusedViewControls::onIdle()
{
    if (!display_)
        return;

    // The mouse is on the buttons: the bar and the cursor stay.
    if (bar_->isVisible() && bar_->underMouse())
        return;

    hideBar();

    if (!cursorHidden_)
    {
        QGuiApplication::setOverrideCursor(Qt::BlankCursor);
        cursorHidden_ = true;
    }
}

void FocusedViewControls::positionBar()
{
    bar_->adjustSize();

    const QSize size = bar_->size();

    bar_->move((display_->width() - size.width()) / 2,
               display_->height() - size.height() - kBottomMargin);
}

void FocusedViewControls::showBar()
{
    if (bar_->isVisible() && hideAnimation_->state() != QAbstractAnimation::Running)
        return;

    bar_->show();
    bar_->raise();

    showAnimation_->stop();
    hideAnimation_->stop();

    showAnimation_->start();
}

void FocusedViewControls::hideBar()
{
    if (!bar_->isVisible())
        return;

    showAnimation_->stop();
    hideAnimation_->stop();

    hideAnimation_->start();
}

void FocusedViewControls::restoreCursor()
{
    if (!cursorHidden_)
        return;

    QGuiApplication::restoreOverrideCursor();
    cursorHidden_ = false;
}

} // namespace fluvel
