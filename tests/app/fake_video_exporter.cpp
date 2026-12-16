// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// The VideoExporter of the tests of the recorder: see fake_video_exporter.hpp.

#include "fake_video_exporter.hpp"

#include "frame_pipeline.hpp"
#include "video_exporter.hpp"

#include <QFile>
#include <QMutexLocker>
#include <QThread>

#include <chrono>
#include <memory>

namespace fluvel_test
{

FakeExporterState& fake()
{
    static FakeExporterState state;

    return state;
}

void FakeExporterState::reset()
{
    QMutexLocker lock(&mutex);

    failOpenCall = 0;
    failFrameCall = 0;
    failClose = false;
    failConversion = false;
    hold = false;
    frameDelayMs = 0;

    openedPaths.clear();
    closeCalls = 0;
    frameCalls = 0;
    frames.clear();
    convertedPaths.clear();
}

void FakeExporterState::release()
{
    QMutexLocker lock(&mutex);

    hold = false;
    condition.wakeAll();
}

} // namespace fluvel_test

namespace fluvel
{

namespace
{

class FakeBackend final : public IVideoExporter
{
public:
    bool open(const VideoExportSettings& settings) override
    {
        auto& state = fluvel_test::fake();
        QMutexLocker lock(&state.mutex);

        state.openedPaths << settings.outputPath;

        if (state.failOpenCall != 0 && state.openedPaths.size() == state.failOpenCall)
            return false;

        // A file, so that what the session removes or keeps can be seen.
        if (!settings.outputPath.isEmpty())
        {
            QFile file(settings.outputPath);

            if (!file.open(QIODevice::WriteOnly))
                return false;
        }

        recording_ = true;

        return true;
    }

    bool addFrame(const VideoFrame& frame) override
    {
        auto& state = fluvel_test::fake();

        int delay = 0;

        {
            QMutexLocker lock(&state.mutex);

            // A long wait only so that a test that forgets to release does not hang for ever.
            for (int i = 0; state.hold && i < 600; ++i)
                state.condition.wait(&state.mutex, 100);

            ++state.frameCalls;

            if (state.failFrameCall != 0 && state.frameCalls == state.failFrameCall)
                return false;

            fluvel_test::EncodedFrame encoded;
            encoded.presentationTimestampNs = frame.presentationTimestampNs;
            encoded.size = frame.image.size();
            encoded.format = frame.image.format();
            encoded.firstPixel = frame.image.pixel(0, 0);

            state.frames << encoded;

            delay = state.frameDelayMs;
        }

        if (delay > 0)
            QThread::msleep(static_cast<unsigned long>(delay));

        return true;
    }

    bool close() override
    {
        auto& state = fluvel_test::fake();
        QMutexLocker lock(&state.mutex);

        ++state.closeCalls;
        recording_ = false;

        return !state.failClose;
    }

    bool isRecording() const override
    {
        return recording_;
    }

    QList<VideoCodec> availableCodecs() const override
    {
        return {VideoCodec::FFV1};
    }

private:
    bool recording_{false};
};

} // namespace

VideoExporter::VideoExporter()
    : exporter_(std::make_unique<FakeBackend>())
{
}

VideoExporter::~VideoExporter() = default;
VideoExporter::VideoExporter(VideoExporter&&) noexcept = default;
VideoExporter& VideoExporter::operator=(VideoExporter&&) noexcept = default;

bool VideoExporter::open(const VideoExportSettings& settings)
{
    return exporter_->open(settings);
}

bool VideoExporter::addFrame(const VideoFrame& frame)
{
    return exporter_->addFrame(frame);
}

bool VideoExporter::close()
{
    return exporter_->close();
}

bool VideoExporter::isRecording() const
{
    return exporter_->isRecording();
}

QList<VideoCodec> VideoExporter::availableCodecs() const
{
    return exporter_->availableCodecs();
}

bool VideoExporter::convertToStandardMp4(const QString& path)
{
    auto& state = fluvel_test::fake();
    QMutexLocker lock(&state.mutex);

    state.convertedPaths << path;

    return !state.failConversion;
}

} // namespace fluvel
