// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_display.hpp"

#include <QObject>

#include <array>

namespace fluvel
{

/**
 * @brief Point of a volume that all the views look at.
 *
 * The three slice views show the planes through this point, and a click in one of them moves
 * it, so the other two follow. The point is a voxel: its indices follow the memory layout of the
 * volume (x, y, z), whatever the orientation shown on the screen.
 */
class VolumeCursor final : public QObject
{
    Q_OBJECT

public:
    explicit VolumeCursor(QObject* parent = nullptr);

    /// Sets the size of the volume (in voxels) and puts the point in its middle.
    void setShape(int width, int height, int depth);

    [[nodiscard]]
    std::array<int, 3> position() const noexcept
    {
        return position_;
    }

    /// Index of the slice of @p axis that goes through the point.
    [[nodiscard]]
    int sliceIndex(fluvel_ip::VolumeAxis axis) const noexcept;

    /// Moves the point, clamped to the volume. Emits positionChanged() if it moved.
    void setPosition(int x, int y, int z);

    /// Moves the point to another slice of @p axis, keeping its place in that slice.
    void setSliceIndex(fluvel_ip::VolumeAxis axis, int index);

signals:
    /// Emitted when the point moves (or when the volume changes).
    void positionChanged();

private:
    std::array<int, 3> size_{0, 0, 0};
    std::array<int, 3> position_{0, 0, 0};
};

} // namespace fluvel
