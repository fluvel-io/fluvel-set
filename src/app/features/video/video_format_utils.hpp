// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

/**
 * @file video_format_utils.hpp
 * @brief Utilities for video pixel format string conversion.
 *
 * Provides helper functions to convert
 * QVideoFrameFormat::PixelFormat values into human-readable
 * strings for logging and user interface display.
 */

#pragma once

#include "video_types.hpp"

#include <QString>
#include <QVideoFrameFormat>

namespace fluvel::video_utils
{

/**
 * @brief Converts a Qt video pixel format to a human-readable string.
 *
 * Returns the full name associated with the given
 * QVideoFrameFormat::PixelFormat value.
 *
 * @param format Pixel format to convert.
 * @return Human-readable pixel format name.
 */
QString pixelFormatToString(QVideoFrameFormat::PixelFormat format);

/**
 * @brief Converts a Qt video pixel format to a short display string.
 *
 * Returns a compact representation intended for UI display,
 * such as "NV12", "YUV420" or "MJPEG".
 *
 * @param format Pixel format to convert.
 * @return Short pixel format name.
 */
QString pixelFormatToShortString(QVideoFrameFormat::PixelFormat format);

/**
 * @brief Describes the frames of a stream: size, pixel format and frame rate, as in
 * "640x480 NV21 @30". Shown in the window title and over the video.
 *
 * @param info Running stream.
 * @param frameRateHint Frame rate used when the stream does not give one.
 * @return Description, without what is unknown.
 */
QString streamFormatText(const StreamingInfo& info, double frameRateHint);

} // namespace fluvel::video_utils