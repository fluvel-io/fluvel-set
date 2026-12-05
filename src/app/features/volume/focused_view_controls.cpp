// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "focused_view_controls.hpp"

#include "fullscreen_image_control_bar.hpp"

#include <QApplication>
#include <QBoxLayout>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QPropertyAnimation>
#include <QWheelEvent>

#include <algorithm>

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

/// Widest the panel gets: the rows of the views do not need more.
constexpr int kMaxPanelWidth = 900;

} // namespace

FocusedViewControls::FocusedViewControls(QWidget* window)
    : QObject(window)
    , window_(window)
{
    panel_ = new QWidget(window);
    panel_->hide();

    bar_ = new FullscreenImageControlBar(panel_);

    // The widgets of the view, on the same kind of dark background as the buttons.
    strip_ = new QWidget(panel_);
    strip_->setObjectName("focusStrip");
    strip_->setAttribute(Qt::WA_StyledBackground);
    strip_->setStyleSheet(R"(
QWidget#focusStrip
{
    background-color: rgba(0,0,0,180);
    border: 1px solid rgba(255,255,255,40);
    border-radius: 8px;
}

QWidget#focusStrip QLabel,
QWidget#focusStrip QCheckBox,
QWidget#focusStrip QRadioButton
{
    background: transparent;
    color: white;
}

QWidget#focusStrip QCheckBox:disabled,
QWidget#focusStrip QRadioButton:disabled,
QWidget#focusStrip QLabel:disabled
{
    color: rgba(255,255,255,100);
}

QWidget#focusStrip QCheckBox::indicator,
QWidget#focusStrip QRadioButton::indicator
{
    width: 12px;
    height: 12px;
    border: 1px solid rgba(255,255,255,170);
    background: transparent;
}

QWidget#focusStrip QCheckBox::indicator
{
    border-radius: 3px;
}

QWidget#focusStrip QRadioButton::indicator
{
    border-radius: 7px;
}

QWidget#focusStrip QCheckBox::indicator:checked,
QWidget#focusStrip QRadioButton::indicator:checked
{
    background-color: white;
}

QWidget#focusStrip QComboBox
{
    color: white;
    background-color: rgba(255,255,255,30);
    border: 1px solid rgba(255,255,255,70);
    border-radius: 4px;
    padding: 2px 8px;
}

QWidget#focusStrip QComboBox:disabled
{
    color: rgba(255,255,255,100);
}

QWidget#focusStrip QComboBox QAbstractItemView
{
    color: white;
    background-color: #202020;
    selection-background-color: #4a4a4a;
}

QWidget#focusStrip QSlider::groove:horizontal
{
    height: 4px;
    border-radius: 2px;
    background: rgba(255,255,255,70);
}

QWidget#focusStrip QSlider::sub-page:horizontal
{
    height: 4px;
    border-radius: 2px;
    background: rgba(255,255,255,170);
}

QWidget#focusStrip QSlider::handle:horizontal
{
    width: 12px;
    margin: -5px 0;
    border-radius: 6px;
    background: white;
}

QWidget#focusStrip QSlider::handle:horizontal:disabled
{
    background: rgba(255,255,255,100);
}
)");

    stripLayout_ = new QVBoxLayout(strip_);
    stripLayout_->setContentsMargins(10, 6, 10, 6);
    strip_->hide();

    auto* panelLayout = new QVBoxLayout(panel_);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    panelLayout->setSpacing(8);
    panelLayout->addWidget(bar_, 0, Qt::AlignHCenter);
    panelLayout->addWidget(strip_);

    opacity_ = new QGraphicsOpacityEffect(panel_);
    opacity_->setOpacity(0.0);
    panel_->setGraphicsEffect(opacity_);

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
                    panel_->hide();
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

void FocusedViewControls::start(QWidget* display, QWidget* controls)
{
    stop();

    if (!display)
        return;

    display_ = display;

    panel_->setParent(display);
    panel_->hide();
    opacity_->setOpacity(0.0);

    // The widgets of the view leave its layout for the strip, and come back at the same place.
    strip_->hide();

    if (controls && controls->parentWidget())
    {
        auto* box = qobject_cast<QBoxLayout*>(controls->parentWidget()->layout());

        if (box)
        {
            controls_ = controls;
            controlsParent_ = controls->parentWidget();
            controlsIndex_ = box->indexOf(controls);

            box->removeWidget(controls);
            stripLayout_->addWidget(controls);
            controls->show();
            strip_->show();
        }
    }

    // The moves of the mouse without a button are only sent to the widgets that ask for them.
    display->setMouseTracking(true);

    const auto children = display->findChildren<QWidget*>();
    for (QWidget* child : children)
        child->setMouseTracking(true);

    qApp->installEventFilter(this);

    // The cursor and the panel are hidden when the mouse stays still, even if it never moved.
    idleTimer_.start();
}

void FocusedViewControls::stop()
{
    qApp->removeEventFilter(this);

    idleTimer_.stop();
    showAnimation_->stop();
    hideAnimation_->stop();

    restoreCursor();

    panel_->hide();
    opacity_->setOpacity(0.0);

    // The widgets go back to their view, at their place.
    if (controls_ && controlsParent_)
    {
        stripLayout_->removeWidget(controls_);
        controls_->setParent(controlsParent_);

        if (auto* box = qobject_cast<QBoxLayout*>(controlsParent_->layout()))
            box->insertWidget(controlsIndex_, controls_);

        controls_->show();
    }

    controls_.clear();
    controlsParent_.clear();
    strip_->hide();

    // The panel goes back to the window, so that it does not die with the view.
    panel_->setParent(window_);
    panel_->hide();

    display_.clear();
}

bool FocusedViewControls::eventFilter(QObject* watched, QEvent* event)
{
    if (!display_)
        return QObject::eventFilter(watched, event);

    const QEvent::Type type = event->type();

    // No tooltip over a maximized view or its panel: the person knows what the controls do, and a
    // tooltip would be drawn over the image with the style of the application.
    if (type == QEvent::ToolTip)
    {
        auto* tipWidget = qobject_cast<QWidget*>(watched);

        if (tipWidget && (tipWidget == display_ || display_->isAncestorOf(tipWidget)))
            return true;

        return QObject::eventFilter(watched, event);
    }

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

    positionPanel();

    // The zone that makes the panel appear is the height of the panel, at least.
    const int zone = std::max(kTriggerZoneHeight, panel_->height() + 2 * kBottomMargin);

    if (position.y() > display_->height() - zone)
        showPanel();
}

void FocusedViewControls::onIdle()
{
    if (!display_)
        return;

    // The mouse is on the panel, or a list of it is open: the panel and the cursor stay.
    if ((panel_->isVisible() && panel_->underMouse()) || QApplication::activePopupWidget())
    {
        idleTimer_.start();
        return;
    }

    hidePanel();

    if (!cursorHidden_)
    {
        QGuiApplication::setOverrideCursor(Qt::BlankCursor);
        cursorHidden_ = true;
    }
}

void FocusedViewControls::positionPanel()
{
    // As wide as the widgets of the view need, within the view.
    const int maxWidth = display_->width() - 2 * kBottomMargin;

    panel_->setFixedWidth(std::max(0, std::min(maxWidth, kMaxPanelWidth)));
    panel_->adjustSize();

    const QSize size = panel_->size();

    panel_->move((display_->width() - size.width()) / 2,
                 display_->height() - size.height() - kBottomMargin);
}

void FocusedViewControls::showPanel()
{
    if (panel_->isVisible() && hideAnimation_->state() != QAbstractAnimation::Running)
        return;

    positionPanel();

    panel_->show();
    panel_->raise();

    showAnimation_->stop();
    hideAnimation_->stop();

    showAnimation_->start();
}

void FocusedViewControls::hidePanel()
{
    if (!panel_->isVisible())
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
