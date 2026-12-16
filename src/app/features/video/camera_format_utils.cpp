// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "camera_format_utils.hpp"
#include "video_format_utils.hpp"

#include <cstdlib>
#include <tuple>

namespace fluvel::camera_utils
{

bool isSameCameraFormat(const QCameraFormat& a, const QCameraFormat& b)
{
    constexpr double kFpsEpsilon{0.01};

    return a.pixelFormat() == b.pixelFormat() && a.resolution() == b.resolution() &&
           std::abs(a.maxFrameRate() - b.maxFrameRate()) < kFpsEpsilon;
}

bool isYuv420(QVideoFrameFormat::PixelFormat format)
{
    return format == QVideoFrameFormat::Format_YUV420P ||
           format == QVideoFrameFormat::Format_NV12 || format == QVideoFrameFormat::Format_NV21;
}

bool isYuv(QVideoFrameFormat::PixelFormat format)
{
    return isYuv420(format) || format == QVideoFrameFormat::Format_YUYV;
}

bool is640x480(const QSize& size)
{
    return size.width() == 640 && size.height() == 480;
}

bool is30fps(float fps)
{
    return std::abs(fps - 30.0f) < 1.0f;
}

int findBestFormatIndex(const QList<QCameraFormat>& formats)
{
    constexpr qint64 kWantedPixels{qint64{640} * 480};

    // The lower, the better: the size first, then the shape, the frame rate and the pixel
    // format.
    const auto score = [](const QCameraFormat& f)
    {
        const QSize size = f.resolution();
        const qint64 pixels = static_cast<qint64>(size.width()) * size.height();

        return std::make_tuple(std::abs(pixels - kWantedPixels),
                               size.width() * 3 != size.height() * 4, !is30fps(f.maxFrameRate()),
                               !isYuv420(f.pixelFormat()), std::abs(f.maxFrameRate() - 30.0f));
    };

    int best = -1;

    for (int i = 0; i < formats.size(); ++i)
    {
        if (isYuv(formats[i].pixelFormat()) && (best < 0 || score(formats[i]) < score(formats[best])))
            best = i;
    }

    return best;
}

QString formatToString(const QCameraFormat& format)
{
    const QSize res = format.resolution();
    const int fps = static_cast<int>(format.maxFrameRate());

    const QString pixelFormat = video_utils::pixelFormatToShortString(format.pixelFormat());

    return QString("%1 %2x%3 @%4").arg(pixelFormat).arg(res.width()).arg(res.height()).arg(fps);
}

} // namespace fluvel::camera_utils