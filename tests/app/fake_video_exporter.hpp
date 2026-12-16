// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// A video exporter that encodes nothing, for the tests of the recorder.
//
// The test is built with fake_video_exporter.cpp in place of video_exporter.cpp: VideoExporter
// then drives this fake instead of FFmpeg. The recorder and its session are the ones of the
// application, unchanged; only the encoding is replaced, so that the tests do not need FFmpeg.
//
// The fake keeps what it was asked to do, and can be told to fail or to be slow. The recorder
// calls it from its own thread: everything is behind a mutex.

#pragma once

#include <QImage>
#include <QList>
#include <QMutex>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWaitCondition>

#include <cstdint>
#include <optional>

namespace fluvel_test
{

/// What the fake received for one frame.
struct EncodedFrame
{
    std::optional<std::int64_t> presentationTimestampNs;
    QSize size;
    QImage::Format format{QImage::Format_Invalid};

    /// First pixel of the image: tells which frame it is.
    QRgb firstPixel{0};
};

class FakeExporterState
{
public:
    /// Back to the initial state (nothing recorded, nothing fails). Call it at the start of each
    /// test, when no recorder is alive.
    void reset();

    //
    // What the test asks of the fake.
    //

    /// The number (from 1) of the call to open() that fails; 0: none fails. Counted from reset().
    int failOpenCall{0};

    /// The number (from 1) of the call to addFrame() that fails; 0: none fails.
    int failFrameCall{0};

    bool failClose{false};

    /// The conversion to standard MP4 fails.
    bool failConversion{false};

    /// addFrame() waits until release(): a recorder with an encoder that cannot keep up.
    bool hold{false};

    /// Time spent in each call to addFrame(), in milliseconds.
    int frameDelayMs{0};

    //
    // What the fake saw. Read them with the lock, or when the recorder is stopped.
    //

    QStringList openedPaths;
    int closeCalls{0};
    int frameCalls{0};
    QList<EncodedFrame> frames;
    QStringList convertedPaths;

    /// Lets the frames go on after hold was set.
    void release();

    mutable QMutex mutex;
    QWaitCondition condition;
};

/// The one fake of the process.
FakeExporterState& fake();

} // namespace fluvel_test
