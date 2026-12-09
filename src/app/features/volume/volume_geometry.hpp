// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <array>
#include <optional>

namespace fluvel
{

/**
 * @brief Direction of the three axes of a volume relative to the patient.
 *
 * Only the case where the axes are aligned with the patient is described: x runs along the
 * left-right axis, y along the front-back axis and z along the head-feet axis. The default value
 * (nothing set) is x to the left, y to the back and z to the feet, which is what a file without
 * orientation is assumed to use: the volume is shown as stored, no axis is flipped. The DICOM
 * standard (LPS) differs from it on z, which goes toward the head: {false, false, true}.
 */
struct VolumeOrientation
{
    bool xToRight{false};    ///< x increases toward the right of the patient (else the left).
    bool yToAnterior{false}; ///< y increases toward the front of the patient (else the back).
    bool zToSuperior{false}; ///< z increases toward the head of the patient (else the feet).

    bool operator==(const VolumeOrientation&) const = default;
};

/**
 * @brief Where the voxels of a volume lie relative to the patient.
 *
 * The voxels (AnyVolume) are stored as in the file and never depend on it: the geometry only
 * tells how to show them (the radiological display of the views) and how to place a mask that
 * is written for them. So it can be changed without touching the voxels or the segmentation,
 * which works on the indices of the voxels.
 *
 * The spacing is not part of it: it belongs to the voxels, the algorithms use it.
 */
struct VolumeGeometry
{
    VolumeOrientation orientation;

    /// Position in millimeters of the first voxel (x right, y anterior, z superior), when the
    /// file gives it.
    std::optional<std::array<double, 3>> origin;

    bool operator==(const VolumeGeometry&) const = default;
};

} // namespace fluvel
