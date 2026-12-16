// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "run_controls.hpp"
#include "animated_push_button.hpp"
#include "fullscreen_image_control_bar.hpp"
#include "icon_loader.hpp"

#include <QString>
#include <QStringList>

namespace fluvel
{

namespace
{

constexpr auto kStartIcon = ":/icons/media/media-playback-start-symbolic.svg";
constexpr auto kRestartIcon = ":/icons/media/media-playlist-repeat-symbolic.svg";
constexpr auto kPauseIcon = ":/icons/media/media-playback-pause-symbolic.svg";
constexpr auto kStepIcon = ":/icons/actions/go-next-symbolic.svg";
constexpr auto kConvergeIcon = ":/icons/media/media-seek-forward-symbolic.svg";

} // namespace

RunControls::RunControls(QObject* parent)
    : QObject(parent)
{
    row_.showText = true;
    row_.startResumeIcon =
        il::loadIcon(QIcon::ThemeIcon::MediaPlaybackStart, kStartIcon);
    row_.restartIcon = il::loadIcon(QIcon::ThemeIcon::MediaPlaylistRepeat, kRestartIcon);
    row_.pauseIcon = il::loadIcon(QIcon::ThemeIcon::MediaPlaybackPause, kPauseIcon);

    row_.restart = new AnimatedPushButton(tr("Start"));
    row_.restart->setClickAnimation(ClickAnimation::None);
    row_.restart->setToolTip(tr("Run the active contour."));
    row_.restart->setIcon(row_.startResumeIcon);

    row_.pause = new AnimatedPushButton(tr("Resume"));
    row_.pause->setTransitionEffect(TransitionEffect::Flip);
    row_.pause->setClickAnimation(ClickAnimation::None);
    row_.pause->setToolTip(tr("Resume the active contour execution."));
    row_.pause->setIcon(row_.pauseIcon);

    row_.step = new AnimatedPushButton(tr("Step"));
    row_.step->setClickAnimation(ClickAnimation::None);
    row_.step->setToolTip(tr("Advance the active contour by one iteration."));
    row_.step->setIcon(il::loadIcon(QIcon::ThemeIcon::GoNext, kStepIcon));
    row_.step->setAutoRepeat(true);
    row_.step->setAutoRepeatDelay(300);
    row_.step->setAutoRepeatInterval(100);

    row_.converge = new AnimatedPushButton(tr("Converge"));
    row_.converge->setClickAnimation(ClickAnimation::None);
    row_.converge->setToolTip(tr("Run until completion without displaying intermediate steps."));
    row_.converge->setIcon(il::loadIcon(QIcon::ThemeIcon::MediaSeekForward, kConvergeIcon));

    const int width = AnimatedPushButton::recommendedWidth(
        *row_.restart,
        {tr("Start"), tr("Restart"), tr("Pause"), tr("Resume"), tr("Step"), tr("Converge")});

    for (AnimatedPushButton* button : {row_.restart, row_.pause, row_.step, row_.converge})
    {
        button->setFixedWidth(width);
        button->setEnabled(false); // until the worker is ready
    }

    connectSet(row_);
}

AnimatedPushButton* RunControls::restartButton() const
{
    return row_.restart;
}

AnimatedPushButton* RunControls::pauseButton() const
{
    return row_.pause;
}

AnimatedPushButton* RunControls::stepButton() const
{
    return row_.step;
}

AnimatedPushButton* RunControls::convergeButton() const
{
    return row_.converge;
}

void RunControls::attachBar(FullscreenImageControlBar* bar)
{
    ButtonSet set;
    set.restart = bar->restartButton();
    set.pause = bar->pauseButton();
    set.step = bar->stepButton();
    set.converge = bar->convergeButton();
    set.showText = false;

    // Over an image: the light icons.
    set.startResumeIcon = il::loadIcon(kStartIcon, il::IconMode::Light);
    set.restartIcon = il::loadIcon(kRestartIcon, il::IconMode::Light);
    set.pauseIcon = il::loadIcon(kPauseIcon, il::IconMode::Light);

    set.restart->setIcon(set.startResumeIcon);
    set.pause->setIcon(set.pauseIcon);
    set.step->setIcon(il::loadIcon(kStepIcon, il::IconMode::Light));
    set.converge->setIcon(il::loadIcon(kConvergeIcon, il::IconMode::Light));

    for (AnimatedPushButton* button : {set.restart, set.pause, set.step, set.converge})
        button->setEnabled(false); // until the worker is ready

    connectSet(set);
    bars_.push_back(set);
}

void RunControls::setState(WorkerState state)
{
    updateSet(row_, state);

    for (const ButtonSet& set : std::as_const(bars_))
        updateSet(set, state);
}

void RunControls::connectSet(const ButtonSet& set)
{
    connect(set.restart, &QPushButton::clicked, this, &RunControls::restartRequested);
    connect(set.pause, &QPushButton::clicked, this, &RunControls::pauseRequested);
    connect(set.step, &QPushButton::clicked, this, &RunControls::stepRequested);
    connect(set.converge, &QPushButton::clicked, this, &RunControls::convergeRequested);
}

void RunControls::updateSet(const ButtonSet& set, WorkerState state)
{
    const bool enabled = state != WorkerState::Uninitialized && state != WorkerState::Initializing;
    const bool pauseEnabled = state == WorkerState::Running || state == WorkerState::Suspended;

    set.restart->setEnabled(enabled);
    set.pause->setEnabled(pauseEnabled);
    set.step->setEnabled(enabled);
    set.converge->setEnabled(enabled);

    // The text and the tool tips are only for the buttons that show them.
    const auto setTexts = [&set](AnimatedPushButton* button, const QString& text,
                                 const QString& toolTip)
    {
        if (!set.showText)
            return;

        button->setText(text);
        button->setToolTip(toolTip);
    };

    // Start / Restart
    if (state == WorkerState::Ready)
    {
        setTexts(set.restart, tr("Start"), tr("Run the active contour."));
        set.restart->setIcon(set.startResumeIcon);
    }
    else if (state == WorkerState::Running || state == WorkerState::Suspended)
    {
        setTexts(set.restart, tr("Restart"),
                 tr("Restart the active contour from its initial state."));
        set.restart->setIcon(set.restartIcon);
    }

    // Pause / Resume
    if (state == WorkerState::Running)
    {
        setTexts(set.pause, tr("Pause"), tr("Suspend execution and display the current state."));
        set.pause->setAnimatedIcon(set.pauseIcon);
    }
    else if (state == WorkerState::Suspended)
    {
        setTexts(set.pause, tr("Resume"), tr("Resume the active contour execution."));
        set.pause->setAnimatedIcon(set.startResumeIcon);
    }
}

} // namespace fluvel
