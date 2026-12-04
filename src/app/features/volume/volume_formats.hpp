// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "volume_view.hpp"

#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include <array>
#include <optional>

/**
 * @file volume_formats.hpp
 * @brief Headers of the NRRD, MetaImage and NIfTI volume formats.
 *
 * NRRD and MetaImage are a text header followed by the voxels, in the same file or in a separate
 * data file. NIfTI-1 is a binary header of 348 bytes followed by the voxels, in the same file.
 * The functions here only read the header: they do not open any file.
 *
 * The direction of the axes relative to the patient is read when it is given and each axis of the
 * file follows an axis of the patient (see VolumeOrientation): the axes are put in the order of
 * the patient, and a slight tilt is ignored. A volume without orientation, or with axes too
 * oblique to tell, is shown as it is stored. The origin is only kept to write a volume that
 * has the same geometry (a mask): it does not change what is shown.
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

    /**
     * @brief True when the file holds 64-bit floats.
     *
     * A volume cannot hold them: it is made of 32-bit floats (@c type is Float32) and the
     * values are converted when they are read.
     */
    bool storedAsDouble{false};

    /// The value of a voxel is @c slope * stored value + @c intercept (when scaled()).
    double slope{1.0};
    double intercept{0.0};

    /// True when the stored values are not the values of the volume (slope and intercept).
    bool scaled() const
    {
        return slope != 1.0 || intercept != 0.0;
    }

    /// Byte order of the voxels of 2 bytes or more (false = little endian).
    bool bigEndian{false};

    fluvel_ip::VoxelSpacing spacing;

    /**
     * @brief Which axis of the file is x, y and z of the volume (0: columns, 1: rows, 2: slices).
     *
     * The identity unless the axes of the file are not in the order of the patient (for
     * example slices that are sagittal where the volume expects axial ones): the voxels are
     * then stored in the order of the volume when the file is read. The sizes and the spacing
     * above are those of the file, in its own order; @c orientation is that of the volume.
     */
    std::array<int, 3> axisOrder{0, 1, 2};

    VolumeOrientation orientation;

    /**
     * @brief Position in millimeters of the center of the first voxel (x right, y anterior,
     * z superior), when the file gives it and its orientation is known.
     */
    std::optional<std::array<double, 3>> origin;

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

/**
 * @brief Type in which the voxels are stored in a NIfTI file.
 *
 * It can be a type that a volume cannot hold (see NiftiHeader::type for the one that is used).
 */
enum class NiftiStoredType
{
    UInt8,
    Int8,
    UInt16,
    Int16,
    UInt32,
    Int32,
    Float32,
    Float64
};

/**
 * @brief What the header of a NIfTI-1 file says about its voxels.
 *
 * @c type is the type of the volume that is made: the stored type when a volume can hold it,
 * otherwise a type that holds its values (64-bit floats become 32-bit floats). When the file asks
 * for a scaling of the values (see scaled()) the volume is made of 32-bit floats.
 *
 * @c bigEndian is the byte order of the file, @c headerLength is where the voxels start in the
 * data (decompressed when the file is). @c compression is always None: whether the file is
 * compressed is known from the file and not from its header.
 */
struct NiftiHeader : Header
{
    NiftiStoredType storedType{NiftiStoredType::UInt8};
};

/**
 * @brief Reads the header of a NIfTI-1 file (".nii") from its first bytes.
 *
 * The bytes must be the ones of the file once decompressed, and at least the first 348 (the
 * size of the header). The NIfTI-2 format and the pairs of files (".hdr" and ".img") are not
 * supported, nor are the files of more than 3 dimensions. The spacing is given in
 * millimeters. The orientation comes from the sform, else from the qform, when each axis of
 * the voxels follows an axis of the patient (see NiftiHeader and Header::axisOrder).
 */
NiftiHeader parseNiftiHeader(const QByteArray& bytes);

} // namespace fluvel::volume_formats
