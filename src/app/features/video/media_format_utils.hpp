// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

/**
 * @file media_format_utils.hpp
 * @brief Video file formats and codecs reported by Qt Multimedia.
 *
 * Only built with the media source (FLUVEL_ENABLE_MEDIA_SOURCE), so that the rest of the
 * application does not depend on Qt Multimedia.
 */

#pragma once

#include <QMediaFormat>
#include <QString>
#include <QStringList>

#include <array>

namespace fluvel::media_format_utils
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

} // namespace fluvel::media_format_utils
