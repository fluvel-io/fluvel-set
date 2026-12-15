// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "fullscreen_image_control_bar.hpp"
#include "animated_push_button.hpp"

#include <QHBoxLayout>

namespace fluvel
{

FullscreenImageControlBar::FullscreenImageControlBar(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground);

    // Round buttons on a grey veil, as in the QML user interface: they stay readable over a
    // bright image, and their disc is still seen on the black borders around it. The press
    // only changes the shade.
    setStyleSheet(R"(
QPushButton
{
    background-color: rgba(0,0,0,180);

    border: none;

    border-radius: 28px;

    padding: 10px;

    min-width: 56px;
    min-height: 56px;
}

QPushButton:hover
{
    background-color: rgba(80,80,80,205);
}

QPushButton:pressed
{
    background-color: rgba(110,110,110,225);
}

QPushButton:disabled
{
    background-color: rgba(64,64,64,90);
}
)");

    restartButton_ = new AnimatedPushButton;

    pauseButton_ = new AnimatedPushButton;
    pauseButton_->setTransitionEffect(TransitionEffect::Flip);

    stepButton_ = new AnimatedPushButton;
    stepButton_->setAutoRepeat(true);
    stepButton_->setAutoRepeatDelay(300);
    stepButton_->setAutoRepeatInterval(100);

    convergeButton_ = new AnimatedPushButton;

    // No animation of the button when it is pressed: the shade of the style is the feedback.
    for (auto* button : {restartButton_, pauseButton_, stepButton_, convergeButton_})
        button->setClickAnimation(ClickAnimation::None);

    constexpr QSize kIconSize(32, 32);

    restartButton_->setIconSize(kIconSize);
    pauseButton_->setIconSize(kIconSize);
    stepButton_->setIconSize(kIconSize);
    convergeButton_->setIconSize(kIconSize);

    auto* layout = new QHBoxLayout(this);

    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(12);

    layout->addWidget(restartButton_);
    layout->addWidget(pauseButton_);
    layout->addWidget(stepButton_);
    layout->addWidget(convergeButton_);

    setLayout(layout);
}

AnimatedPushButton* FullscreenImageControlBar::restartButton() const
{
    return restartButton_;
}

AnimatedPushButton* FullscreenImageControlBar::pauseButton() const
{
    return pauseButton_;
}

AnimatedPushButton* FullscreenImageControlBar::stepButton() const
{
    return stepButton_;
}

AnimatedPushButton* FullscreenImageControlBar::convergeButton() const
{
    return convergeButton_;
}

} // namespace fluvel