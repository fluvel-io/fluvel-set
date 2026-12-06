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

#include <QMediaFormat>
#include <QString>
#include <QStringList>

#include <array>

namespace fluvel::file_utils
{

/**
 * @brief Associates a Qt multimedia container format with file extensions.
 *
 * This structure is used as a central mapping between
 * QMediaFormat::FileFormat values reported by Qt Multimedia
 * and the corresponding filename extensions used by Fluvel.
 */
struct MediaFormatInfo
{
    QMediaFormat::FileFormat format{QMediaFormat::UnspecifiedFormat};
    QStringList extensions;
};

namespace detail
{
inline const std::array<MediaFormatInfo, 7> kVideoFormats = {{{QMediaFormat::WMV, {"wmv"}},
                                                              {QMediaFormat::AVI, {"avi"}},
                                                              {QMediaFormat::Matroska, {"mkv"}},
                                                              {QMediaFormat::MPEG4, {"mp4", "m4v"}},
                                                              {QMediaFormat::Ogg, {"ogg", "ogv"}},
                                                              {QMediaFormat::QuickTime, {"mov"}},
                                                              {QMediaFormat::WebM, {"webm"}}}};
}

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
 * @brief Returns the list of supported video file extensions.
 *
 * The returned extensions are derived from the multimedia backend
 * capabilities reported by Qt Multimedia for media decoding.
 *
 * Example:
 * "*.avi *.m4v *.mkv *.mov *.mp4 *.webm"
 */
QString supportedVideoExtensions();

/**
 * @brief Builds a QFileDialog filter for supported video files.
 *
 * The filter is generated from the multimedia formats supported
 * by the current Qt Multimedia backend.
 *
 * Example:
 * "Video Files (*.avi *.m4v *.mkv *.mov *.mp4 *.webm)"
 */
QString buildVideoFilter();

/**
 * @brief Checks whether the file extension is supported for video decoding.
 *
 * This function validates the filename extension against the list of
 * video formats reported by Qt Multimedia. It does not verify that
 * the file can actually be opened or decoded.
 */
bool isSupportedVideoFile(const QString& path);

/**
 * @brief Returns the list of supported media container formats.
 *
 * The returned list is built from the multimedia backend and
 * contains the supported file container extensions (for example
 * MP4, MKV or AVI).
 *
 * @return Comma-separated list of supported video containers.
 */
QString supportedMediaContainers();

/**
 * @brief Returns the list of supported video codecs.
 *
 * The returned list depends on the multimedia backend available
 * on the current system (Qt Multimedia / FFmpeg backend).
 *
 * Codec names are returned in a human-readable form and sorted
 * alphabetically.
 *
 * @return Comma-separated list of supported video codecs.
 */
QString supportedVideoCodecs();

/**
 * @brief Returns the list of supported audio codecs.
 *
 * The returned list depends on the multimedia backend available
 * on the current system (Qt Multimedia / FFmpeg backend).
 *
 * Codec names are returned in a human-readable form and sorted
 * alphabetically.
 *
 * @return Comma-separated list of supported audio codecs.
 */
QString supportedAudioCodecs();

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

} // namespace fluvel::file_utils
