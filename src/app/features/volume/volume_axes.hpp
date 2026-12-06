// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_owner.hpp"

#include <array>
#include <cstddef>

/**
 * @file volume_axes.hpp
 * @brief Puts the slices of a file in a volume whose axes are in the order of the patient.
 *
 * The axes of a file (columns, rows, slices) are not always the axes of the volume (a file of
 * sagittal slices where the volume expects axial ones): @c order tells, for each axis of the
 * volume (x, y, z), which axis of the file it is (see volume_formats::Header::axisOrder).
 */
namespace fluvel::volume_axes
{

/// Size of the volume made from a file whose axes are put in @p order (see Header::axisOrder).
inline std::array<int, 3> volumeSizes(int width, int height, int depth,
                                      const std::array<int, 3>& order)
{
    const std::array<int, 3> file{width, height, depth};
    return {file[static_cast<std::size_t>(order[0])], file[static_cast<std::size_t>(order[1])],
            file[static_cast<std::size_t>(order[2])]};
}

/// Spacing of the volume made from a file whose axes are put in @p order.
inline fluvel_ip::VoxelSpacing volumeSpacing(const fluvel_ip::VoxelSpacing& spacing,
                                             const std::array<int, 3>& order)
{
    const std::array<double, 3> file{spacing.x, spacing.y, spacing.z};
    return {file[static_cast<std::size_t>(order[0])], file[static_cast<std::size_t>(order[1])],
            file[static_cast<std::size_t>(order[2])]};
}

inline bool isIdentity(const std::array<int, 3>& order)
{
    return order[0] == 0 && order[1] == 1 && order[2] == 2;
}

/// Puts slice @p slice of a file (@p width x @p height voxels) in a volume whose axes are the
/// ones of the file put in @p order.
template <fluvel_ip::Voxel T>
void placeSlice(fluvel_ip::VolumeOwner<T>& volume, const std::array<int, 3>& order, int width,
                int height, int slice, const T* voxels)
{
    for (int j = 0; j < height; ++j)
    {
        for (int i = 0; i < width; ++i)
        {
            const std::array<int, 3> file{i, j, slice};
            volume.at(file[static_cast<std::size_t>(order[0])],
                      file[static_cast<std::size_t>(order[1])],
                      file[static_cast<std::size_t>(order[2])]) =
                voxels[static_cast<std::size_t>(j) * static_cast<std::size_t>(width) +
                       static_cast<std::size_t>(i)];
        }
    }
}

} // namespace fluvel::volume_axes
