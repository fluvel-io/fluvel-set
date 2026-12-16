// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of the recorder of the video session: VideoRecorderWorker, its frame buffer and its
// recording session (single file and circular modes), with the real classes of the application.
// Only the encoding is replaced: the exporter is a fake (fake_video_exporter.hpp) that records
// what it receives and fails when it is asked to, so that the tests do not need FFmpeg and do
// not test it. What they check is the part that is Fluvel's: the order and the states, the
// buffer, the errors, the segments of the circular mode, the conversion, the stop.

#include <QDir>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "fake_video_exporter.hpp"
#include "frame_pipeline.hpp"
#include "video_recorder_worker.hpp"

#include <memory>

using namespace fluvel;
using fluvel_test::fake;

namespace
{

constexpr qint64 kSecondNs = 1'000'000'000;

/// A frame of size x size pixels whose color tells its number, with its timestamp (in seconds).
VideoFrame frame(int number, int size = 16, std::optional<double> seconds = std::nullopt)
{
    VideoFrame f;
    f.image = QImage(size, size, QImage::Format_RGB32);
    f.image.fill(qRgb(number % 256, (number / 256) % 256, 7));

    if (seconds)
        f.presentationTimestampNs = static_cast<qint64>(*seconds * kSecondNs);
    else
        f.presentationTimestampNs = static_cast<qint64>(number) * (kSecondNs / 30);

    return f;
}

/// The number of a frame that the fake received.
int numberOf(const fluvel_test::EncodedFrame& encoded)
{
    return qRed(encoded.firstPixel) + 256 * qGreen(encoded.firstPixel);
}

QList<RecorderState> states(const QSignalSpy& spy)
{
    QList<RecorderState> list;

    for (const auto& arguments : spy)
        list << arguments.at(0).value<RecorderState>();

    return list;
}

int framesEncoded()
{
    QMutexLocker lock(&fake().mutex);

    return static_cast<int>(fake().frames.size());
}

QList<fluvel_test::EncodedFrame> encoded()
{
    QMutexLocker lock(&fake().mutex);

    return fake().frames;
}

} // namespace

class TestVideoRecorderWorker : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    VideoExportSettings settings() const
    {
        VideoExportSettings s;
        s.outputPath = dir_.filePath("video.mkv");

        return s;
    }

    /// Records the frames already sent, and waits for the end.
    static void waitForStop(const VideoRecorderWorker& worker)
    {
        QTRY_COMPARE_WITH_TIMEOUT(worker.state(), RecorderState::Stopped, 20000);
    }

private slots:
    void initTestCase()
    {
        qRegisterMetaType<RecorderState>("fluvel::RecorderState");
        qRegisterMetaType<RecorderStats>("fluvel::RecorderStats");

        QVERIFY(dir_.isValid());
    }

    void init()
    {
        fake().reset();

        // An empty folder for each test.
        QDir(dir_.path()).removeRecursively();
        QDir().mkpath(dir_.path());
    }

    //
    // The nominal recording
    //

    void everyFrameIsEncodedInOrderThenTheRecordingIsFinalized()
    {
        VideoRecorderWorker worker;
        QSignalSpy state(&worker, &VideoRecorderWorker::stateChanged);
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        QVERIFY(!worker.isRecording());
        QVERIFY(!worker.isAcceptingFrames());

        worker.start(settings());

        QCOMPARE(worker.state(), RecorderState::Recording);
        QVERIFY(worker.isRecording());
        QVERIFY(worker.isAcceptingFrames());

        for (int i = 0; i < 50; ++i)
            worker.addFrame(frame(i));

        worker.stop();

        // Stopping is a drain: the frames that are waiting are encoded, no more come in.
        QVERIFY(worker.isRecording());
        QVERIFY(!worker.isAcceptingFrames());

        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);

        QCOMPARE((states(state)),
                 (QList<RecorderState>{RecorderState::Recording, RecorderState::Draining,
                                       RecorderState::Stopped}));
        QCOMPARE(errors.count(), 0);

        // The file was opened once at the given path, closed once, and holds all the frames in
        // the order they were given, with their timestamps.
        QCOMPARE(fake().openedPaths, QStringList{dir_.filePath("video.mkv")});
        QCOMPARE(fake().closeCalls, 1);

        const auto frames = encoded();

        QCOMPARE(frames.size(), 50);

        for (int i = 0; i < 50; ++i)
        {
            QCOMPARE(numberOf(frames[i]), i);
            QCOMPARE(frames[i].presentationTimestampNs, frame(i).presentationTimestampNs);
            QCOMPARE(frames[i].size, QSize(16, 16));
        }
    }

    void framesAfterStopAreRefused()
    {
        VideoRecorderWorker worker;
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);

        worker.start(settings());
        worker.addFrame(frame(1));
        worker.stop();

        worker.addFrame(frame(2));
        worker.addFrame(frame(3));

        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);

        // Frames without a recording are refused too.
        worker.addFrame(frame(4));

        QCOMPARE(framesEncoded(), 1);
    }

    void startingTwiceDoesNothingAndAnotherRecordingCanFollow()
    {
        VideoRecorderWorker worker;
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);

        worker.start(settings());
        worker.start(settings());

        QCOMPARE(fake().openedPaths.size(), 1);

        worker.addFrame(frame(1));
        worker.stop();
        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);

        // A new recording, with its own file.
        worker.start(settings());
        QCOMPARE(worker.state(), RecorderState::Recording);

        worker.addFrame(frame(2));
        worker.addFrame(frame(3));
        worker.stop();
        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 2, 20000);

        QCOMPARE(fake().openedPaths.size(), 2);
        QCOMPARE(fake().closeCalls, 2);
        QCOMPARE(framesEncoded(), 3);
    }

    void stoppingWithoutRecordingDoesNothing()
    {
        VideoRecorderWorker worker;
        QSignalSpy state(&worker, &VideoRecorderWorker::stateChanged);

        worker.stop();

        QCOMPARE(state.count(), 0);
        QCOMPARE(worker.state(), RecorderState::Stopped);
    }

    //
    // Errors
    //

    void aFileThatCannotBeOpenedIsReported()
    {
        fake().failOpenCall = 1;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);
        QSignalSpy state(&worker, &VideoRecorderWorker::stateChanged);

        worker.start(settings());

        QCOMPARE(errors.count(), 1);
        QVERIFY(!errors.at(0).at(0).toString().isEmpty());
        QCOMPARE(worker.state(), RecorderState::Stopped);
        QCOMPARE(state.count(), 0);

        // Nothing is accepted, and the worker is not broken.
        worker.addFrame(frame(1));

        QCOMPARE(framesEncoded(), 0);

        worker.start(settings());
        QCOMPARE(worker.state(), RecorderState::Recording);

        worker.stop();
        waitForStop(worker);
    }

    void aFrameThatCannotBeEncodedStopsTheRecordingAndKeepsTheFile()
    {
        fake().failFrameCall = 3;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);
        QSignalSpy state(&worker, &VideoRecorderWorker::stateChanged);
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);

        worker.start(settings());

        for (int i = 0; i < 10; ++i)
            worker.addFrame(frame(i));

        // The recording stops by itself, and the file is closed properly.
        waitForStop(worker);

        QCOMPARE(errors.count(), 1);
        QCOMPARE(framesEncoded(), 2);
        QCOMPARE(fake().closeCalls, 1);
        QCOMPARE(states(state).last(), RecorderState::Stopped);
        QVERIFY(states(state).contains(RecorderState::Draining));

        // What was encoded is finalized: the file holds the frames until the failure.
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);
    }

    void aFileThatCannotBeClosedIsReportedAndNotFinalized()
    {
        fake().failClose = true;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);

        worker.start(settings());
        worker.addFrame(frame(1));
        worker.stop();
        waitForStop(worker);

        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 20000);

        QCOMPARE(finalized.count(), 0);
        QCOMPARE(fake().closeCalls, 1);
    }

    void anInvalidFrameStopsTheRecording()
    {
        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(settings());

        worker.addFrame(frame(1));
        worker.addFrame(VideoFrame{});
        worker.addFrame(frame(3));

        waitForStop(worker);

        QCOMPARE(errors.count(), 1);

        // Only the frame before the invalid one reached the encoder.
        QCOMPARE(framesEncoded(), 1);
    }

    void aChangeOfSizeStopsASingleFileRecording()
    {
        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(settings());

        worker.addFrame(frame(1, 16));
        worker.addFrame(frame(2, 16));
        worker.addFrame(frame(3, 24));
        worker.addFrame(frame(4, 24));

        waitForStop(worker);

        // The size is fixed for the whole file: the video is saved up to this point.
        QCOMPARE(errors.count(), 1);
        QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("size")));
        QCOMPARE(framesEncoded(), 2);
        QCOMPARE(fake().closeCalls, 1);
    }

    //
    // The buffer between the cameras and the encoder
    //

    void aFullBufferStopsTheRecordingAndWhatWasKeptIsEncoded()
    {
        VideoExportSettings s = settings();

        // Room for 5 frames in memory (16 x 16 x 4 bytes each) and almost none on disk (the buffer
        // does not accept a limit of 0).
        s.bufferSettings.maxRamUsage = 5 * 16 * 16 * 4;
        s.bufferSettings.maxDiskUsage = 1;
        s.bufferSettings.overflowPolicy = BufferOverflowPolicy::StopRecording;

        // The encoder is stuck: nothing leaves the buffer.
        fake().hold = true;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);
        QSignalSpy state(&worker, &VideoRecorderWorker::stateChanged);

        worker.start(s);

        for (int i = 0; i < 30; ++i)
            worker.addFrame(frame(i));

        // The recording stops with an error, once, and no more frame is accepted.
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 20000);

        QCOMPARE(worker.state(), RecorderState::Draining);
        QVERIFY(!worker.isAcceptingFrames());

        // The encoder is back: what was in the buffer is encoded, in order, with no gap.
        fake().release();
        waitForStop(worker);

        const auto frames = encoded();

        QVERIFY(frames.size() >= 5);
        QVERIFY(frames.size() < 30);

        for (int i = 0; i < frames.size(); ++i)
            QCOMPARE(numberOf(frames[i]), i);

        QCOMPARE(errors.count(), 1);
    }

    void theOldestFramesAreDiscardedWhenThePolicyIsToKeepTheNewest()
    {
        VideoExportSettings s = settings();

        s.bufferSettings.maxRamUsage = 5 * 16 * 16 * 4;
        s.bufferSettings.maxDiskUsage = 1;
        s.bufferSettings.overflowPolicy = BufferOverflowPolicy::DiscardOldest;

        fake().hold = true;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);

        for (int i = 0; i < 30; ++i)
            worker.addFrame(frame(i));

        // No error: the recording goes on, the oldest frames are lost.
        QCOMPARE(worker.state(), RecorderState::Recording);

        worker.stop();
        fake().release();
        waitForStop(worker);

        const auto frames = encoded();

        QCOMPARE(errors.count(), 0);
        QVERIFY(frames.size() < 30);

        // The last frame is there, and what came out is in increasing order.
        QCOMPARE(numberOf(frames.last()), 29);

        for (int i = 1; i < frames.size(); ++i)
            QVERIFY(numberOf(frames[i]) > numberOf(frames[i - 1]));
    }

    void framesWaitOnDiskWhenMemoryIsFullAndComeBackIntact()
    {
        VideoExportSettings s = settings();

        // Room for 3 frames in memory, the others wait in a temporary file.
        s.bufferSettings.maxRamUsage = 3 * 16 * 16 * 4;
        s.bufferSettings.maxDiskUsage = 100ull * 1024 * 1024;

        fake().hold = true;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);

        for (int i = 0; i < 20; ++i)
            worker.addFrame(frame(i, 16, i * 0.5));

        QCOMPARE(worker.state(), RecorderState::Recording);

        worker.stop();
        fake().release();
        waitForStop(worker);

        // All the frames are there, in order, with their image and timestamp.
        const auto frames = encoded();

        QCOMPARE(errors.count(), 0);
        QCOMPARE(frames.size(), 20);

        for (int i = 0; i < 20; ++i)
        {
            QCOMPARE(numberOf(frames[i]), i);
            QCOMPARE(frames[i].presentationTimestampNs, frame(i, 16, i * 0.5).presentationTimestampNs);
            QCOMPARE(frames[i].size, QSize(16, 16));
        }
    }

    void theStatisticsAreSentOncePerSecondWhileRecording()
    {
        VideoRecorderWorker worker;
        QSignalSpy stats(&worker, &VideoRecorderWorker::statsChanged);

        worker.start(settings());

        // Frames for a bit more than a second, 10 per second.
        for (int i = 0; i < 14; ++i)
        {
            worker.addFrame(frame(i, 16, i * 0.1));
            QTest::qWait(100);
        }

        QTRY_VERIFY_WITH_TIMEOUT(stats.count() >= 1, 20000);

        const auto first = stats.at(0).at(0).value<RecorderStats>();

        QVERIFY(first.inputFps > 0.0);
        QVERIFY(first.encodingFps > 0.0);
        QVERIFY(first.submittedFrames > 0);
        QVERIFY(first.recordedDuration.count() > 0);

        worker.stop();
        waitForStop(worker);
    }

    //
    // Circular mode: segments
    //

    void theCircularModeCutsSegmentsAndKeepsTheLastOnes()
    {
        VideoExportSettings s = settings();
        s.recordingMode = RecordingMode::Circular;
        s.retentionTimeMinutes = 1;
        s.segmentCount = 2;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);

        // A segment lasts 30 seconds (1 minute for 2 segments): one frame every 20 seconds.
        for (int i = 0; i < 10; ++i)
            worker.addFrame(frame(i, 16, i * 20.0));

        worker.stop();
        waitForStop(worker);

        QCOMPARE(errors.count(), 0);
        QCOMPARE(framesEncoded(), 10);

        // Five segments of two frames, in a folder named after the file.
        const QString folder = dir_.filePath("video");

        QCOMPARE(fake().openedPaths.size(), 5);
        QCOMPARE(fake().openedPaths.first(), folder + "/video.mkv_000001.mkv");
        QCOMPARE(fake().openedPaths.last(), folder + "/video.mkv_000005.mkv");
        QCOMPARE(fake().closeCalls, 5);

        // Only the last two remain.
        const QStringList files = QDir(folder).entryList({"*.mkv"}, QDir::Files, QDir::Name);

        QCOMPARE(files,
                 (QStringList{"video.mkv_000004.mkv", "video.mkv_000005.mkv"}));
    }

    void theCircularModeStartsANewSegmentWhenTheSizeChanges()
    {
        VideoExportSettings s = settings();
        s.recordingMode = RecordingMode::Circular;
        s.retentionTimeMinutes = 10;
        s.segmentCount = 5;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);

        worker.addFrame(frame(1, 16, 0.0));
        worker.addFrame(frame(2, 16, 0.1));
        worker.addFrame(frame(3, 24, 0.2));
        worker.addFrame(frame(4, 24, 0.3));

        worker.stop();
        waitForStop(worker);

        // No error, unlike a single file: the new size is a new file.
        QCOMPARE(errors.count(), 0);
        QCOMPARE(framesEncoded(), 4);
        QCOMPARE(fake().openedPaths.size(), 2);
    }

    void aSegmentThatCannotBeOpenedStopsTheRecording()
    {
        VideoExportSettings s = settings();
        s.recordingMode = RecordingMode::Circular;
        s.retentionTimeMinutes = 1;
        s.segmentCount = 2;

        // The first segment opens, the second does not.
        fake().failOpenCall = 2;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);

        for (int i = 0; i < 6; ++i)
            worker.addFrame(frame(i, 16, i * 20.0));

        waitForStop(worker);

        QCOMPARE(errors.count(), 1);
        QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("segment")));

        // What was recorded before the failure was encoded.
        QCOMPARE(framesEncoded(), 2);
    }

    //
    // Conversion to standard MP4
    //

    void theFilesAreConvertedOnceAtTheEnd()
    {
        VideoExportSettings s = settings();
        s.outputPath = dir_.filePath("video.mp4");
        s.container = VideoContainer::Mp4;
        s.convertToStandardMp4 = true;

        VideoRecorderWorker worker;
        QSignalSpy converting(&worker, &VideoRecorderWorker::conversionStarted);
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);
        QSignalSpy warnings(&worker, &VideoRecorderWorker::warningOccurred);

        worker.start(s);
        worker.addFrame(frame(1));
        worker.stop();
        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);

        QCOMPARE(converting.count(), 1);
        QCOMPARE(fake().convertedPaths, QStringList{dir_.filePath("video.mp4")});
        QCOMPARE(warnings.count(), 0);
    }

    void aFileThatCannotBeConvertedIsKeptAndTheUserIsWarned()
    {
        fake().failConversion = true;

        VideoExportSettings s = settings();
        s.outputPath = dir_.filePath("video.mp4");
        s.container = VideoContainer::Mp4;
        s.convertToStandardMp4 = true;

        VideoRecorderWorker worker;
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);
        QSignalSpy warnings(&worker, &VideoRecorderWorker::warningOccurred);
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);
        worker.addFrame(frame(1));
        worker.stop();
        waitForStop(worker);

        // The recording is finalized all the same: only a warning.
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);

        QCOMPARE(warnings.count(), 1);
        QCOMPARE(errors.count(), 0);
    }

    void nothingIsConvertedWhenItIsNotAsked()
    {
        VideoExportSettings s = settings();
        s.container = VideoContainer::Mp4;
        s.convertToStandardMp4 = false;

        VideoRecorderWorker worker;
        QSignalSpy converting(&worker, &VideoRecorderWorker::conversionStarted);
        QSignalSpy finalized(&worker, &VideoRecorderWorker::recordingFinalized);

        worker.start(s);
        worker.addFrame(frame(1));
        worker.stop();
        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, 20000);

        QCOMPARE(converting.count(), 0);
        QVERIFY(fake().convertedPaths.isEmpty());
    }

    void aFailedRecordingIsNotConverted()
    {
        fake().failClose = true;

        VideoExportSettings s = settings();
        s.container = VideoContainer::Mp4;
        s.convertToStandardMp4 = true;

        VideoRecorderWorker worker;
        QSignalSpy errors(&worker, &VideoRecorderWorker::errorOccurred);

        worker.start(s);
        worker.addFrame(frame(1));
        worker.stop();
        waitForStop(worker);
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 20000);

        QVERIFY(fake().convertedPaths.isEmpty());
    }

    //
    // Stop
    //

    void theWorkerCanBeDestroyedWhileItRecords()
    {
        for (int i = 0; i < 5; ++i)
        {
            fake().reset();
            fake().frameDelayMs = 2;

            auto worker = std::make_unique<VideoRecorderWorker>();

            worker->start(settings());

            // The encoder is slower than the frames: some are still waiting.
            for (int n = 0; n < 40; ++n)
                worker->addFrame(frame(n));

            QTest::qWait(10 * i);

            // The destructor stops the recording, encodes what waits and closes the file.
            worker.reset();

            QCOMPARE(fake().closeCalls, 1);
            QCOMPARE(framesEncoded(), 40);
        }
    }

    void theWorkerCanBeDestroyedWithoutRecording()
    {
        for (int i = 0; i < 10; ++i)
            VideoRecorderWorker worker;
    }
};

QTEST_GUILESS_MAIN(TestVideoRecorderWorker)

#include "test_video_recorder_worker.moc"
