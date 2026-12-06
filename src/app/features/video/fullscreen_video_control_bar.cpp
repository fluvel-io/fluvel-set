// SPDX-License-Identifier: CeCILL-2.1

#include "fullscreen_video_control_bar.hpp"

#include "icon_loader.hpp"
#include "qcolor_utils.hpp"
#include "ui_theme.hpp"

#include <QColor>
#include <QEvent>
#include <QHBoxLayout>

namespace fluvel
{

FullscreenVideoControlBar::FullscreenVideoControlBar(const DisplayConfig& config, QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground);

    auto* background = new QWidget(this);
    background_ = background;
    background->setObjectName("fullscreenBackground");

    background->setStyleSheet(R"(
#fullscreenBackground {
    background-color: rgba(32,36,42,210);
    border-radius: 16px;
}
)");

    setStyleSheet(QString(R"(
QLabel {
    color: %1;
}

QLabel:disabled {
    color: %2;
}

QComboBox {
    color: %1;
    background-color: %3;
    border: 1px solid %4;
    border-radius: 15px;
    padding: 4px 28px 4px 10px;
    min-height: 30px;
}

QComboBox:hover {
    background-color: %5;
}

QComboBox:focus {
    border: 1px solid %6;
}

QComboBox::drop-down {
    border: none;
    width: 24px;
}

QComboBox::down-arrow {
    image: none;
}

QComboBox QAbstractItemView {
    background: %7;
    color: %1;
    border: 1px solid %10;
    border-radius: 12px;
    selection-background-color: %8;
    outline: 0;
}

QComboBox QAbstractItemView::viewport {
    background: %7;
}

QComboBox QAbstractItemView::item:selected {
    background-color: %8;
}

QComboBox QAbstractItemView::item:hover {
    background-color: %9;
}

QScrollBar:vertical {
    width: 0px;
}

QScrollBar:horizontal {
    height: 0px;
}
)")
                      .arg(qcolor_utils::rgba(ui::kTextColor))
                      .arg(qcolor_utils::rgba(ui::kDisabledTextColor))
                      .arg(qcolor_utils::rgba(ui::kControlBackground))
                      .arg(qcolor_utils::rgba(ui::kControlBorder))
                      .arg(qcolor_utils::rgba(ui::kControlHover))
                      .arg(qcolor_utils::rgba(ui::kAccentColor))
                      .arg(qcolor_utils::rgba(ui::kPanelBackground))
                      .arg(qcolor_utils::rgba(ui::kSelectionBackground))
                      .arg(qcolor_utils::rgba(ui::kSelectionHover))
                      .arg(qcolor_utils::rgba(ui::kPopupBorderColor)));

    startStopButton_ = new StyledToolButton(this, ui::Appearance::Modern);
    startStopButton_->setTransitionEffect(TransitionEffect::Slide);
    startStopButton_->setClickAnimation(ClickAnimation::None);

    mirrorButton_ = new StyledToolButton(this, ui::Appearance::Modern);
    mirrorButton_->setCheckAnimation(CheckAnimation::Pop);

    smoothButton_ = new StyledToolButton(this, ui::Appearance::Modern);
    smoothButton_->setCheckAnimation(CheckAnimation::Pop);

    overlayButton_ = new StyledToolButton(this, ui::Appearance::Modern);
    overlayButton_->setCheckAnimation(CheckAnimation::Pop);

    mirrorButton_->setCheckable(true);
    smoothButton_->setCheckable(true);
    overlayButton_->setCheckable(true);

    mirrorButton_->setChecked(config.view.mirrorMode);
    smoothButton_->setChecked(config.view.smoothDisplay);
    overlayButton_->setChecked(config.view.algorithmOverlayEnabled);

    mirrorButton_->setIcon(il::loadIcon(":/icons/view/mirror-symbolic.svg", il::IconMode::Light));
    smoothButton_->setIcon(
        il::loadIcon(":/icons/actions/smooth_rendering-symbolic.svg", il::IconMode::Light));
    overlayButton_->setIcon(
        il::loadIcon(":/icons/actions/help-about-symbolic.svg", il::IconMode::Light));

    constexpr QSize kIconSize(ui::kButtonIconSize, ui::kButtonIconSize);
    constexpr QSize kButtonSize(ui::kButtonSize, ui::kButtonSize);

    for (auto* b : {startStopButton_, mirrorButton_, smoothButton_, overlayButton_})
    {
        b->setIconSize(kIconSize);
        b->setFixedSize(kButtonSize);
        b->setCursor(Qt::PointingHandCursor);
    }

    auto* topLayout = new QHBoxLayout;
    topLayout->setSpacing(ui::kControlSpacing);
    topLayout_ = topLayout;

    topLayout->addWidget(startStopButton_);

    topLayout->addWidget(mirrorButton_);
    topLayout->addWidget(smoothButton_);
    topLayout->addWidget(overlayButton_);

    auto* bottomLayout = new QHBoxLayout;
    bottomLayout->setSpacing(ui::kControlSpacing);
    bottomLayout_ = bottomLayout;

    auto* layout = new QVBoxLayout;
    layout->setContentsMargins(18, 8, 18, 8);
    layout->setSpacing(0);

    layout->addLayout(topLayout);
    layout->addLayout(bottomLayout);

    background->setLayout(layout);

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(background, 0, Qt::AlignCenter);
}

void FullscreenVideoControlBar::addSourceControls(const VideoSourcePanel::FullscreenControls& controls)
{
    if (controls.beforeStart)
        topLayout_->insertWidget(beforeStartCount_++, controls.beforeStart);

    // The start/stop button comes right after the widgets that go before it.
    if (controls.afterStart)
        topLayout_->insertWidget(beforeStartCount_ + 1 + afterStartCount_++, controls.afterStart);

    if (controls.bottom)
        bottomLayout_->addWidget(controls.bottom, 1);
}

void FullscreenVideoControlBar::refreshLayout()
{
    // The layout of the inner widget comes first: the one of the bar reads its size hint.
    background_->layout()->activate();
    layout()->activate();

    adjustSize();
}

bool FullscreenVideoControlBar::event(QEvent* event)
{
    const bool handled = QWidget::event(event);

    // Qt has just applied the pending layout change, so the size hint is the new one.
    if (event->type() == QEvent::LayoutRequest && sizeHint() != lastSizeHint_)
    {
        lastSizeHint_ = sizeHint();

        emit sizeHintChanged();
    }

    return handled;
}

StyledToolButton* FullscreenVideoControlBar::startStopButton() const
{
    return startStopButton_;
}

StyledToolButton* FullscreenVideoControlBar::mirrorButton() const
{
    return mirrorButton_;
}

StyledToolButton* FullscreenVideoControlBar::smoothButton() const
{
    return smoothButton_;
}

StyledToolButton* FullscreenVideoControlBar::overlayButton() const
{
    return overlayButton_;
}

} // namespace fluvel
