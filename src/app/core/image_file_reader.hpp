// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QImage>
#include <QString>

#include <functional>

/**
 * @file image_file_reader.hpp
 * @brief A reader of image files that Qt cannot read, given to the image session by a feature.
 *
 * The image session reads its images with QImageReader. The formats that need more (DICOM, read
 * by the volume session) are read by a function of this type, which the image window gives to
 * ImageController: the application core does not depend on the feature that reads them.
 */
namespace fluvel
{

/**
 * @brief An image file read as an 8-bit image.
 */
struct ImageFileResult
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

/// Reads an image file (see ImageFileResult).
using ImageFileReader = std::function<ImageFileResult(const QString& path)>;

} // namespace fluvel
