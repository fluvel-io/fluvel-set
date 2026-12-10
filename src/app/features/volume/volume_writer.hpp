// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "volume_geometry.hpp"
#include "volume_view.hpp"

#include <QString>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

/**
 * @file volume_writer.hpp
 * @brief Writes a mask (one byte per voxel) as a NRRD or NIfTI-1 volume.
 *
 * The file has the geometry of the volume it comes from: same sizes, spacing, orientation and
 * origin. It can then be loaded over this volume by other software (3D Slicer, ITK-SNAP,
 * ParaView...).
 */

namespace fluvel::volume_formats
{

enum class FileFormat
{
    Nrrd, ///< ".nrrd".
    Nifti ///< ".nii", or ".nii.gz" for a compressed file.
};

/// Where the voxels of a mask are and how big they are: the geometry of the volume it comes from.
struct MaskGeometry
{
    int width{0};
    int height{0};
    int depth{0};

    fluvel_ip::VoxelSpacing spacing;
    VolumeOrientation orientation;

    /// Position in millimeters of the first voxel (x right, y anterior, z superior), if known.
    std::optional<std::array<double, 3>> origin;
};

/// True when the files can be compressed (the program was built with zlib).
[[nodiscard]]
bool compressionAvailable() noexcept;

/// The format a file name asks for (".nrrd", ".nii" or ".nii.gz"), nothing for another name.
[[nodiscard]]
std::optional<FileFormat> formatOfPath(const QString& path);

/**
 * @brief Writes a mask to @p path.
 *
 * @p voxels holds width * height * depth bytes (x runs fastest, then y, then z). A NRRD file is
 * compressed when zlib is available. A NIfTI file is compressed when its name ends with ".gz"
 * (which fails when zlib is not available).
 *
 * @return The description of the problem, empty when the file was written.
 */
[[nodiscard]]
QString writeMask(const QString& path, FileFormat format, const MaskGeometry& geometry,
                  std::span<const std::uint8_t> voxels);

} // namespace fluvel::volume_formats
