// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

/**
 * @file file_utils.hpp
 * @brief Utility functions for file and image-format handling.
 *
 * This module provides helper functions for:
 * - building file dialog filters
 * - querying supported image formats
 * - manipulating file names and paths
 */

#pragma once

#include <QString>
#include <QStringList>

namespace fluvel::file_utils
{

/**
 * @brief Build a file dialog filter for supported image formats.
 *
 * Typically used with QFileDialog to restrict selectable image types.
 *
 * @return A filter string (e.g. "Images (*.png *.jpg ...)").
 */
QString buildImageFilter();

/**
 * @brief Builds a string containing all supported image file extensions.
 *
 * The returned extensions are queried dynamically from Qt image plugins
 * using QImageReader::supportedImageFormats().
 *
 * Example:
 * "*.bmp *.jpg *.png *.tif"
 *
 * @param includeDicom Also list the DICOM extensions (when this version reads DICOM). Only the
 *        image session reads DICOM as an image: a volume does not take it as a list of images.
 *
 * @return Space-separated list of supported image file extensions.
 */
QString supportedImageExtensions(bool includeDicom = false);

/**
 * @brief Normalize an image format name.
 *
 * Converts image format aliases to a canonical representation
 * in order to simplify format comparisons.
 *
 * Examples:
 * - "jpeg" -> "jpg"
 * - "tiff" -> "tif"
 *
 * The comparison is case-insensitive.
 *
 * @param format Image format name or file extension.
 * @return Normalized image format string.
 */
QString normalizeImageFormat(QString format);

/**
 * @brief Builds a QFileDialog filter string for writable image formats.
 *
 * The supported formats are queried dynamically from Qt image writer plugins
 * using QImageWriter::supportedImageFormats().
 *
 * Example:
 * "PNG (*.png);;JPG (*.jpg);;BMP (*.bmp)"
 *
 * @return A QFileDialog-compatible filter string containing writable image formats.
 */
QString buildWritableImageFilter();

/**
 * @brief Extracts the default file extension from a QFileDialog filter string.
 *
 * Example:
 * "PNG (*.png)" -> "png"
 *
 * @param selectedFilter Selected QFileDialog filter string.
 *
 * @return The extracted extension without the leading dot,
 *         or an empty string if no extension could be detected.
 */
QString defaultExtensionFromFilter(const QString& selectedFilter);

/**
 * @brief Check whether a file is a supported image (a DICOM file when this version reads DICOM).
 *
 * @param path File path to test.
 * @return true if the file extension or format is supported.
 */
bool isSupportedImage(const QString& path);

/**
 * @brief Checks that a path designates a regular file that can be opened for reading.
 *
 * Meant to be called before opening a file, to report a precise reason to the user
 * (missing file, folder, no read permission) instead of a generic "unsupported format".
 *
 * @param path File path to test.
 * @return An empty string if the file can be read, otherwise a translated message.
 */
QString readableFileError(const QString& path);

/**
 * @brief Extract the base name of a file without path.
 *
 * @param fullFilename Full file path.
 * @return File name without directory components.
 */
QString strippedName(const QString& fullFilename);

/**
 * @brief Generate a unique file name from a base path.
 *
 * If the file already exists, a suffix is typically added to avoid overwriting.
 *
 * @param filePath Input file path.
 * @return A modified file path that does not collide with existing files.
 */
QString makeUniqueFileName(const QString& filePath);

/**
 * @brief Returns the image formats available for writing.
 *
 * @return Supported writable image formats.
 */
QList<QByteArray> writableImageFormats();

/**
 * @brief Builds a unique output filename.
 *
 * Constructs a filename from a directory, base name and extension.
 * A timestamp is optionally appended to the base name, and the resulting
 * path is made unique if a file with the same name already exists.
 *
 * @param directory Output directory.
 * @param baseName Base filename without extension.
 * @param extension File extension without leading dot.
 * @param appendTimestamp Whether to append a timestamp to the base name.
 * @return Unique output file path.
 */
QString buildOutputFileName(const QString& directory, const QString& baseName,
                            const QString& extension, bool appendTimestamp);

/**
 * @brief Folder of the licenses of the libraries distributed with the application.
 *
 * The packages install it next to the application: next to the executable on Windows, in
 * Contents/Resources of the bundle on macOS, in share/licenses in the AppImage and in the Flatpak.
 * It is recognized by the README.txt it holds (see packaging/licenses).
 *
 * @return Its path, or an empty string when there is none (a development build).
 */
QString thirdPartyLicensesFolder();

} // namespace fluvel::file_utils
