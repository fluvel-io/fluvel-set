// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_cursor.hpp"

#include <algorithm>

namespace fluvel
{

namespace
{
/// Coordinate (0 = x, 1 = y, 2 = z) that a slice of the given axis fixes.
int coordinateOf(fluvel_ip::VolumeAxis axis)
{
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return 2;
        case fluvel_ip::VolumeAxis::Coronal:
            return 1;
        case fluvel_ip::VolumeAxis::Sagittal:
            return 0;
    }

    return 2;
}
} // namespace

VolumeCursor::VolumeCursor(QObject* parent)
    : QObject(parent)
{
}

void VolumeCursor::setShape(int width, int height, int depth)
{
    size_ = {std::max(width, 0), std::max(height, 0), std::max(depth, 0)};
    position_ = {size_[0] / 2, size_[1] / 2, size_[2] / 2};

    emit positionChanged();
}

int VolumeCursor::sliceIndex(fluvel_ip::VolumeAxis axis) const noexcept
{
    return position_[coordinateOf(axis)];
}

void VolumeCursor::setPosition(int x, int y, int z)
{
    const std::array<int, 3> wanted{x, y, z};
    std::array<int, 3> next = position_;

    for (int k = 0; k < 3; ++k)
        next[k] = std::clamp(wanted[k], 0, std::max(size_[k] - 1, 0));

    if (next == position_)
        return;

    position_ = next;
    emit positionChanged();
}

void VolumeCursor::setSliceIndex(fluvel_ip::VolumeAxis axis, int index)
{
    std::array<int, 3> next = position_;
    next[coordinateOf(axis)] = index;

    setPosition(next[0], next[1], next[2]);
}

} // namespace fluvel
