// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_exporter.hpp"
#include "frame_pipeline.hpp"

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

#include "ffmpeg_remux.hpp"
#include "ffmpeg_video_exporter.hpp"

#endif

#include <memory>

namespace fluvel
{

VideoExporter::VideoExporter()
{
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    exporter_ = std::make_unique<FFmpegVideoExporter>();
#endif
}

VideoExporter::~VideoExporter() = default;

VideoExporter::VideoExporter(VideoExporter&&) noexcept = default;

VideoExporter& VideoExporter::operator=(VideoExporter&&) noexcept = default;

bool VideoExporter::open(const VideoExportSettings& settings)
{
    return exporter_ && exporter_->open(settings);
}

bool VideoExporter::addFrame(const VideoFrame& frame)
{
    return exporter_ && exporter_->addFrame(frame);
}

bool VideoExporter::close()
{
    return exporter_ && exporter_->close();
}

bool VideoExporter::isRecording() const
{
    return exporter_ && exporter_->isRecording();
}

QList<VideoCodec> VideoExporter::availableCodecs() const
{
    return exporter_ ? exporter_->availableCodecs() : QList<VideoCodec>{};
}

bool VideoExporter::convertToStandardMp4(const QString& path)
{
#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    return ffmpeg_utils::remuxToStandardMp4(path);
#else
    static_cast<void>(path);
    return false;
#endif
}

} // namespace fluvel