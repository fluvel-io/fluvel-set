// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "hud_overlay_controller.hpp"
#include "font_scale.hpp"
#include "overlay_text_item.hpp"

#include <QGraphicsItem>
#include <QPropertyAnimation>

namespace fluvel
{

namespace
{
// Sizes of the messages, as factors of the font of the application: a little bigger than the
// menus to stay readable over an image, and much bigger for a notification.
constexpr double kSmallHudScale{1.2};
constexpr double kNotificationHudScale{2.0};
} // namespace

HudOverlayController::HudOverlayController(OverlayTextItem* item, HudPreset preset, QObject* parent)
    : QObject(parent)
    , item_(item)
{
    assert(item_);

    item_->setOpacity(1.0);
    item_->setVisible(false);

    timer_.setSingleShot(true);

    anim_.setTargetObject(item_);
    anim_.setPropertyName("opacity");

    applyPreset(preset);

    connect(&timer_, &QTimer::timeout, this, &HudOverlayController::onTimeout);
    connect(&anim_, &QPropertyAnimation::finished, this, &HudOverlayController::onFadeFinished);
}

void HudOverlayController::show(const QString& text)
{
    anim_.stop();

    item_->setOpacity(1.0);
    item_->setText(text);
    item_->setVisible(true);

    timer_.start(displayDurationMs_);
}

void HudOverlayController::onTimeout()
{
    startFade();
}

void HudOverlayController::startFade()
{
    anim_.stop();

    anim_.setDuration(fadeDurationMs_);
    anim_.setStartValue(1.0);
    anim_.setEndValue(0.0);

    anim_.start();
}

void HudOverlayController::onFadeFinished()
{
    item_->setVisible(false);
    item_->setOpacity(1.0);
}

void HudOverlayController::applyPreset(HudPreset preset)
{
    QFont font = item_->font();

    switch (preset)
    {
        case HudPreset::Cursor:

            font_scale::apply(font, kSmallHudScale);
            font.setBold(true);

            item_->setFont(font);

            displayDurationMs_ = 500;
            fadeDurationMs_ = 150;

            break;

        case HudPreset::Notification:

            font_scale::apply(font, kNotificationHudScale);
            font.setBold(true);

            item_->setFont(font);

            displayDurationMs_ = 900;
            fadeDurationMs_ = 180;

            break;

        case HudPreset::Corner:

            font_scale::apply(font, kSmallHudScale);
            font.setBold(true);

            item_->setFont(font);

            displayDurationMs_ = 800;
            fadeDurationMs_ = 150;

            break;
    }
}

} // namespace fluvel
