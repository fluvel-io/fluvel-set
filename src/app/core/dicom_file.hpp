// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QString>

/**
 * @file dicom_file.hpp
 * @brief Tells whether a file or a folder holds DICOM images.
 *
 * Only the start of the files is looked at: none of these functions needs GDCM, so they exist in
 * every build. Reading the images is done by the volume session (see dicom_loader.hpp), which the
 * image session receives through ImageController::setDicomReader().
 */
namespace fluvel::dicom_file
{

/**
 * @brief Tells whether a file starts like a DICOM file (the "DICM" mark after 128 bytes).
 *
 * Reads 132 bytes only. A few old files do not have the mark: they are not recognized.
 */
bool hasDicomPreamble(const QString& path);

/**
 * @brief Tells whether a file is a DICOM file: it has the extension .dcm or .dicom, or it starts
 *        like a DICOM file (many of them have no extension).
 */
bool isDicomFile(const QString& path);

/**
 * @brief Tells whether a folder (or a sub-folder) holds a file that starts like a DICOM file.
 *
 * Only the first files are looked at, so that a big folder of images is answered quickly.
 */
bool folderHoldsDicom(const QString& folder);

} // namespace fluvel::dicom_file
