// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "audio_volume_slider.hpp"

namespace fluvel
{

AudioVolumeSlider::AudioVolumeSlider(QWidget* parent, ui::Appearance appearance)
    : StyledSlider(parent, appearance, SliderStyle::volume())
{
}

QString AudioVolumeSlider::hoverText(double ratio) const
{
    const int volume = minimum() + ratio * (maximum() - minimum());

    return QString("%1 %").arg(volume);
}

} // namespace fluvel