// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "volume_view.hpp"

#include <QByteArray>
#include <QString>
#include <QtGlobal>

/**
 * @file volume_formats.hpp
 * @brief Headers of the NRRD and MetaImage volume formats.
 *
 * Both formats are a text header followed by the voxels, in the same file or in a separate data
 * file. The functions here only read the header: they do not open any file.
 *
 * The direction of the axes relative to the patient is read when the axes are aligned with the
 * patient (see VolumeOrientation). A volume with tilted or permuted axes, or without any
 * orientation, is shown as it is stored. The origin is not used.
 */
namespace fluvel::volume_formats
{

/**
 * @brief How the voxels are stored in the data.
 */
enum class Compression
{
    None,
    Deflate ///< gzip (NRRD) or zlib (MetaImage) stream, both read the same way.
};

/**
 * @brief What a volume header says about its data.
 *
 * When @c error is not empty the header is not valid or describes a volume that cannot be
 * read (other voxel type, more than 3 dimensions...), and the other fields are meaningless.
 */
struct Header
{
    int width{0};
    int height{0};
    int depth{0};

    VoxelType type{VoxelType::UInt8};

    /// Byte order of the voxels of 2 bytes or more (false = little endian).
    bool bigEndian{false};

    fluvel_ip::VoxelSpacing spacing;

    VolumeOrientation orientation;

    Compression compression{Compression::None};

    /**
     * @brief Bytes to skip at the beginning of the data.
     *
     * -1 means that the voxels are the last bytes of the file (uncompressed data only).
     */
    qint64 byteSkip{0};

    /// Name of the data file. Empty when the voxels follow the header in the same file.
    QString dataFile;

    /// Size of the header in the file (where the voxels start when @c dataFile is empty).
    qint64 headerLength{0};

    /// Description of the problem, empty when the header is valid.
    QString error;

    bool ok() const
    {
        return error.isEmpty();
    }
};

/// Reads the header of a NRRD file (".nrrd" or ".nhdr") from its first bytes.
Header parseNrrdHeader(const QByteArray& bytes);

/// Reads the header of a MetaImage file (".mha" or ".mhd") from its first bytes.
Header parseMetaImageHeader(const QByteArray& bytes);

} // namespace fluvel::volume_formats
