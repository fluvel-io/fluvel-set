// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "volume_geometry.hpp"

#include <QString>
#include <QStringList>

#include <array>
#include <functional>
#include <memory>
#include <optional>

namespace fluvel::volume_loader
{

/**
 * @brief Outcome of a volume loading.
 *
 * On success @c volume is set. Otherwise @c error describes the failure, except when the
 * user cancelled the loading (@c cancelled is true and @c error is empty).
 */
struct Result
{
    std::shared_ptr<const AnyVolume> volume;
    QString error;

    /// What the user should know about the volume that was read (empty when nothing): for
    /// example that the voxels were converted to another type.
    QString note;

    /// Where the volume lies relative to the patient, as the file tells it (nothing set when it
    /// does not): used by the views and to write a mask that has the geometry of the volume.
    VolumeGeometry geometry;

    /// True when the file gives the orientation of the volume (else the volume is shown as
    /// stored, see VolumeOrientation).
    bool orientationGiven{false};

    /// True when the file gives the spacing of the voxels (else it is 1 along each axis).
    bool spacingGiven{false};

    bool cancelled{false};

    bool ok() const
    {
        return volume != nullptr;
    }
};

/**
 * @brief Called after each loaded slice with (loaded, total).
 *
 * Returning false cancels the loading.
 */
using ProgressCallback = std::function<bool(int, int)>;

/**
 * @brief Maximum size in memory of a loaded volume, in bytes.
 */
constexpr qint64 kMaxVolumeBytes = 2LL * 1024 * 1024 * 1024;

/**
 * @brief Lists the image files of a folder, in natural order (img2 before img10).
 *
 * Only the formats supported by the Qt image plugins are kept. Sub-folders are ignored.
 */
QStringList imageFilesInFolder(const QString& folder);

/**
 * @brief Sorts file paths in natural order (numbers compared by value, not by digits).
 */
QStringList sortedNaturally(QStringList files);

/**
 * @brief Layout of a raw volume file: the voxels one after the other, without any header.
 *
 * A raw file does not describe itself, so the sizes, the voxel type and the byte order must be
 * given by the user. The voxels are stored row by row, then slice by slice.
 */
struct RawParameters
{
    int width{0};
    int height{0};
    int depth{0};

    /// Number of bytes to skip at the beginning of the file.
    qint64 headerBytes{0};

    /// Type of the voxels.
    VoxelType type{VoxelType::UInt8};

    /// Byte order of the voxels of 16 bits or more (false = little endian).
    bool bigEndian{false};

    /// Side of the patient toward which each axis goes (a raw file does not say it).
    VolumeOrientation orientation{};

    /// Distance between the voxels along each axis, in millimeters (a raw file does not say it).
    fluvel_ip::VoxelSpacing spacing{};

    /// Size in bytes the file must have for these parameters.
    qint64 expectedFileSize() const
    {
        return headerBytes + static_cast<qint64>(width) * height * depth * bytesPerVoxel(type);
    }
};

/**
 * @brief Guesses the sizes of a raw volume from its file name.
 *
 * Recognizes names like "tooth_103x94x161_uint8.raw" (width x height x depth). The voxel type
 * is also read from the name when it contains uint8, int8, uint16, int16, uint32, int32 or float
 * (uint8 otherwise).
 *
 * @return The parameters found, with no header, or std::nullopt if the name does not contain
 *         the sizes.
 */
std::optional<RawParameters> guessRawParameters(const QString& fileName);

/**
 * @brief Tells whether the file name announces a voxel type that is not supported
 *        (64-bit integers, double).
 */
bool nameSuggestsUnsupportedVoxelType(const QString& fileName);

/**
 * @brief Loads a raw volume.
 *
 * The file size must match the parameters exactly, which catches most mistakes on the
 * sizes and on the voxel type. When the size would match another voxel type, the error says so.
 *
 * @param path Raw file.
 * @param parameters Sizes, voxel type, byte order and header of the file.
 * @param progress Optional progress and cancellation callback (called after each slice).
 */
Result loadRaw(const QString& path, const RawParameters& parameters,
               const ProgressCallback& progress = {});

/**
 * @brief Loads a NRRD volume (".nrrd", or ".nhdr" with its data file).
 *
 * Supports 3D volumes of 8, 16 or 32-bit integers (signed or not) and of 32 and 64-bit floats
 * (read as 32-bit ones), raw or gzip-compressed (gzip needs zlib, see the CMake option), in both
 * byte orders. The voxel spacing is read from the header, and so is the orientation in space when
 * each axis of the array follows an axis of the patient: the axes are then put in the order of the
 * patient (see volume_formats::Header::axisOrder).
 *
 * @param path NRRD file.
 * @param progress Optional progress and cancellation callback (called after each slice).
 */
Result loadNrrd(const QString& path, const ProgressCallback& progress = {});

/**
 * @brief Loads a MetaImage volume (".mha", or ".mhd" with its data file).
 *
 * Supports the same voxel types as loadNrrd(), raw or zlib-compressed. The voxel spacing and
 * the orientation ("AnatomicalOrientation", in any order of the axes) are read from the header,
 * as for loadNrrd().
 *
 * @param path MetaImage file.
 * @param progress Optional progress and cancellation callback (called after each slice).
 */
Result loadMetaImage(const QString& path, const ProgressCallback& progress = {});

/**
 * @brief Loads a NIfTI-1 volume (".nii" or ".nii.gz").
 *
 * Supports 3D volumes (or 2D: one slice) of 8, 16 and 32-bit integers (signed or not) and of
 * 32 and 64-bit floats, in both byte orders, with the gzip compression (which needs zlib, see
 * the CMake option; it is recognized from the content of the file). A volume is made of the same
 * type of voxels when it can hold it: 64-bit floats become 32-bit floats (Result::note says
 * so), and so do the values that the file asks to scale (scl_slope and scl_inter). The spacing is
 * read in millimeters, and the orientation from the sform or the qform when each axis of the voxels
 * follows an axis of the patient: the axes are put in the order of the patient, as for loadNrrd().
 * The files of more than 3 dimensions, NIfTI-2 and the pairs ".hdr" and ".img" are not supported.
 *
 * @param path NIfTI file.
 * @param progress Optional progress and cancellation callback (called after each slice).
 */
Result loadNifti(const QString& path, const ProgressCallback& progress = {});

/**
 * @brief Loads a NRRD, MetaImage, NIfTI or DICOM volume, according to the file.
 *
 * Extensions: .nrrd, .nhdr, .mha, .mhd, .nii, .nii.gz. A DICOM file (.dcm, .dicom, or any file
 * that starts like one) is read as dicom_loader::loadFile(): its frames are the slices. Any other
 * file gives an error.
 */
Result loadVolumeFile(const QString& path, const ProgressCallback& progress = {});

/**
 * @brief Loads a stack of images as an 8-bit grayscale volume.
 *
 * Each file gives one axial slice, in the order given. A single multi-page file (for example
 * a multi-page TIFF) gives one slice per page. Color images are converted to grayscale.
 * All the slices must have the same size.
 *
 * @param files Image files (not sorted by this function, see sortedNaturally()).
 * @param progress Optional progress and cancellation callback.
 */
Result loadImageSeries(const QStringList& files, const ProgressCallback& progress = {});

} // namespace fluvel::volume_loader
