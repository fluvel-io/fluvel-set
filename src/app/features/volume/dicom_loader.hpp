// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_loader.hpp"

#include <QImage>
#include <QString>
#include <QStringList>

#include <vector>

/**
 * @file dicom_loader.hpp
 * @brief Reads DICOM images as volumes.
 *
 * DICOM is read with GDCM, which is optional at build time (see FLUVEL_ENABLE_DICOM): without it
 * the functions here still exist, and report that DICOM is not supported.
 *
 * Only grayscale images are read, in the formats a volume can hold (8, 16 and 32 bits, signed or
 * not), uncompressed or compressed (JPEG 2000, lossless JPEG...). The values are those of the
 * images after the rescale slope and intercept (the Hounsfield units of a CT, for example). The
 * slices are put in the order of their position in space, the spacing and the orientation come
 * from the position and the orientation of the images. No patient data is read, except the
 * description of a series.
 */
namespace fluvel::dicom_loader
{

/**
 * @brief Tells whether this version can read DICOM (it was built with GDCM).
 */
constexpr bool isAvailable() noexcept
{
#ifdef FLUVEL_ENABLE_DICOM
    return true;
#else
    return false;
#endif
}

/**
 * @brief One series of images found in a folder: the images of one acquisition.
 *
 * A series is either several files (one slice each) or one file holding all the slices
 * (a multi-frame file).
 */
struct Series
{
    /// Series Instance UID: tells the images of a series from the ones of another.
    QString uid;

    QString modality;    ///< For example "CT" or "MR" (may be empty).
    QString description; ///< Series description (may be empty).
    int number{0};       ///< Series number (0 when the images do not give it).

    int width{0};  ///< Columns of an image.
    int height{0}; ///< Rows of an image.

    /// Number of slices: the number of files, or the number of frames of a multi-frame file.
    int imageCount{0};

    /// Files of the series, in no particular order.
    QStringList files;

    /// Why the series cannot be opened (empty when it can).
    QString problem;

    bool canOpen() const
    {
        return problem.isEmpty();
    }
};

/**
 * @brief The series found in a folder.
 */
struct Scan
{
    /// The series that hold images, the biggest first.
    std::vector<Series> series;

    /// Set when nothing can be said (DICOM not supported, folder unreadable).
    QString error;
};

/**
 * @brief Tells whether a file starts like a DICOM file (the "DICM" mark after 128 bytes).
 *
 * Does not need GDCM, and reads 132 bytes only. A few old files do not have the mark: they are
 * not recognized.
 */
bool hasDicomPreamble(const QString& path);

/**
 * @brief Tells whether a file is a DICOM file: it has the extension .dcm or .dicom, or it starts
 *        like a DICOM file (many of them have no extension).
 *
 * Does not need GDCM.
 */
bool isDicomFile(const QString& path);

/**
 * @brief Tells whether a folder (or a sub-folder) holds a file that starts like a DICOM file.
 *
 * Only the first files are looked at, so that a big folder of images is answered quickly.
 */
bool folderHoldsDicom(const QString& folder);

/**
 * @brief Finds the series of the images of a folder and of its sub-folders.
 *
 * Reads the header of the files only. The files that are not DICOM images are ignored.
 */
Scan scanFolder(const QString& folder);

/**
 * @brief Loads a series as a volume.
 *
 * @param series A series of scanFolder(), which can be opened.
 * @param progress Optional progress and cancellation callback (called after each slice).
 */
volume_loader::Result loadSeries(const Series& series,
                                 const volume_loader::ProgressCallback& progress = {});

/**
 * @brief Loads a DICOM file as a volume: its frames are the slices (one for a single image).
 *
 * @param path DICOM file.
 * @param progress Optional progress and cancellation callback.
 */
volume_loader::Result loadFile(const QString& path,
                               const volume_loader::ProgressCallback& progress = {});

/**
 * @brief A DICOM file read as an 8-bit grayscale image, for the image session.
 *
 * DICOM is made for volumes, so this is a reduced mode: no windowing and no 16-bit image. The
 * values are brought to 8 bits like the default view of a volume (see AnyVolume::defaultWindow()):
 * the values between the 1st and the 99th percentile are spread over the 256 gray levels, which
 * keeps the useful part of the signal, and the ones outside are clipped. An 8-bit image is kept
 * as it is.
 */
struct ImageResult
{
    QImage image;
    QString error; ///< Set when the file cannot be read as an image.

    /// The file holds several images (frames): only the first one is shown.
    bool firstFrameOnly{false};

    /// The values were reduced to 8 bits (the stored ones had more precision).
    bool reducedTo8Bits{false};

    bool ok() const
    {
        return !image.isNull();
    }
};

/**
 * @brief Reads a DICOM file as an 8-bit image: the single image of the file, or the first frame
 *        of a multi-frame file.
 */
ImageResult loadImage(const QString& path);

} // namespace fluvel::dicom_loader
