// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_display.hpp"

#include <QColor>

namespace fluvel
{

/// Color that marks the plane of a slice view in the other views (the usual convention).
inline QColor planeColor(fluvel_ip::VolumeAxis axis)
{
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return {240, 70, 70};
        case fluvel_ip::VolumeAxis::Coronal:
            return {70, 220, 100};
        case fluvel_ip::VolumeAxis::Sagittal:
            return {255, 220, 0};
    }

    return Qt::white;
}

} // namespace fluvel
