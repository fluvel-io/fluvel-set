// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of RecordingController: what it asks of the recorder from the preferences it was given,
// the frames it lets through, the signals it relays, the end of a recording when the stream goes
// away and the automatic recordings. The recorder and its session are the real ones of the
// application; only the encoding is replaced by a fake (fake_video_exporter.hpp). The recorder
// has its own tests (test_video_recorder_worker).

#include <QDir>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "fake_video_exporter.hpp"
#include "frame_pipeline.hpp"
#include "recording_controller.hpp"

using namespace fluvel;
using fluvel_test::fake;

namespace
{

constexpr int kMaxWaitMs = 20000;

/// A frame is a square image whose color tells its number.
constexpr int kFrameSide = 16;
constexpr int kBytesPerPixel = 4;
constexpr int kFramesInMemory = 5;
constexpr int kFramesSent = 30;
constexpr qint64 kFrameStepNs = 33'000'000;
constexpr int kStatsFrames = 14;
constexpr int kStatsStepMs = 100;

const QString kBaseName = QStringLiteral("clip");

VideoFrame frame(int number)
{
    VideoFrame f;
    f.image = QImage(kFrameSide, kFrameSide, QImage::Format_RGB32);
    f.image.fill(qRgb(number % 256, 0, 0));
    f.presentationTimestampNs = static_cast<qint64>(number) * kFrameStepNs;

    return f;
}

int framesEncoded()
{
    QMutexLocker lock(&fake().mutex);

    return static_cast<int>(fake().frames.size());
}

QStringList openedPaths()
{
    QMutexLocker lock(&fake().mutex);

    return fake().openedPaths;
}

QList<RecorderState> states(const QSignalSpy& spy)
{
    QList<RecorderState> list;

    for (const auto& arguments : spy)
        list << arguments.at(0).value<RecorderState>();

    return list;
}

/// Holds the encoder, and lets it go when the test ends, even if it fails: the controller waits for
/// the end of the encoding when it is destroyed.
struct HeldEncoder
{
    HeldEncoder()
    {
        fake().hold = true;
    }

    ~HeldEncoder()
    {
        fake().release();
    }
};

void waitForStop(const RecordingController& controller)
{
    QTRY_COMPARE_WITH_TIMEOUT(controller.recordingState(), RecorderState::Stopped, kMaxWaitMs);
}

} // namespace

class TestRecordingController : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    VideoRecordingPreferences preferences() const
    {
        VideoRecordingPreferences p;
        p.directory = dir_.path();
        p.baseName = kBaseName;
        p.preferredCodec = VideoCodec::FFV1;
        p.appendTimestamp = false;
        p.recordingMode = RecordingMode::SingleFile;

        return p;
    }

    QString path(const QString& extension) const
    {
        return dir_.filePath(kBaseName + "." + extension);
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
    // The initial state
    //

    void theControllerStartsIdle()
    {
        RecordingController controller;

        QVERIFY(!controller.isStreaming());
        QVERIFY(!controller.isRecording());
        QVERIFY(!controller.isAcceptingFrames());
        QVERIFY(!controller.autoRecord());
        QCOMPARE(controller.recordingState(), RecorderState::Stopped);
    }

    //
    // The recording
    //

    void aRecordingStartsUnderTheNameOfThePreferences()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        QSignalSpy started(&controller, &RecordingController::recordingStarted);
        QSignalSpy state(&controller, &RecordingController::recordingStateChanged);

        controller.startRecording();

        QVERIFY(controller.isRecording());
        QVERIFY(controller.isAcceptingFrames());
        QCOMPARE(controller.recordingState(), RecorderState::Recording);

        QCOMPARE(started.count(), 1);
        QCOMPARE(started.at(0).at(0).toString(), path("mkv"));
        QCOMPARE(openedPaths(), QStringList{path("mkv")});
        QCOMPARE(states(state), QList<RecorderState>{RecorderState::Recording});

        controller.stopRecording();
        waitForStop(controller);
    }

    void theExtensionIsTheOneOfTheContainerOfTheCodec_data()
    {
        QTest::addColumn<VideoCodec>("codec");
        QTest::addColumn<QString>("extension");

        QTest::newRow("FFV1") << VideoCodec::FFV1 << "mkv";
        QTest::newRow("H264") << VideoCodec::H264 << "mp4";
        QTest::newRow("VP9") << VideoCodec::VP9 << "webm";
    }

    void theExtensionIsTheOneOfTheContainerOfTheCodec()
    {
        QFETCH(VideoCodec, codec);
        QFETCH(QString, extension);

        RecordingController controller;

        VideoRecordingPreferences p = preferences();
        p.preferredCodec = codec;
        controller.setVideoRecordingPreferences(p);

        controller.startRecording();

        QCOMPARE(openedPaths(), QStringList{path(extension)});

        controller.stopRecording();
        waitForStop(controller);
    }

    void theTimestampIsAddedToTheNameWhenAsked()
    {
        RecordingController controller;

        VideoRecordingPreferences p = preferences();
        p.appendTimestamp = true;
        controller.setVideoRecordingPreferences(p);

        QSignalSpy started(&controller, &RecordingController::recordingStarted);

        controller.startRecording();

        QCOMPARE(started.count(), 1);

        const QString name = QFileInfo(started.at(0).at(0).toString()).fileName();

        QVERIFY2(QRegularExpression(
                     QStringLiteral(R"(^%1_\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.mkv$)").arg(kBaseName))
                     .match(name)
                     .hasMatch(),
                 qPrintable(name));

        controller.stopRecording();
        waitForStop(controller);
    }

    void theCircularModeRecordsInAFolderWithoutExtension()
    {
        RecordingController controller;

        VideoRecordingPreferences p = preferences();
        p.recordingMode = RecordingMode::Circular;
        controller.setVideoRecordingPreferences(p);

        QSignalSpy started(&controller, &RecordingController::recordingStarted);

        controller.startRecording();

        QCOMPARE(started.count(), 1);
        QCOMPARE(started.at(0).at(0).toString(), dir_.filePath(kBaseName));

        controller.stopRecording();
        waitForStop(controller);
    }

    void theFramesAreEncodedInOrderThenTheRecordingIsFinalized()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        QSignalSpy state(&controller, &RecordingController::recordingStateChanged);
        QSignalSpy finalized(&controller, &RecordingController::recordingFinalized);
        QSignalSpy errors(&controller, &RecordingController::recordingError);

        constexpr int kFrames = 20;

        controller.startRecording();

        for (int i = 0; i < kFrames; ++i)
            controller.submitFrame(frame(i));

        controller.stopRecording();

        QVERIFY(controller.isRecording());
        QVERIFY(!controller.isAcceptingFrames());

        waitForStop(controller);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, kMaxWaitMs);

        QCOMPARE(states(state), (QList<RecorderState>{RecorderState::Recording,
                                                      RecorderState::Draining,
                                                      RecorderState::Stopped}));
        QCOMPARE(finalized.at(0).at(0).toString(), path("mkv"));
        QCOMPARE(errors.count(), 0);
        QCOMPARE(framesEncoded(), kFrames);
    }

    void framesAreOnlyAcceptedWhileRecording()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        QSignalSpy finalized(&controller, &RecordingController::recordingFinalized);

        // Before the recording.
        controller.submitFrame(frame(0));

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.stopRecording();

        // While it drains, and after it.
        controller.submitFrame(frame(2));

        waitForStop(controller);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, kMaxWaitMs);

        controller.submitFrame(frame(3));

        QCOMPARE(framesEncoded(), 1);
    }

    void startingTwiceDoesNotOpenASecondFile()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        controller.startRecording();
        controller.startRecording();

        QCOMPARE(openedPaths().size(), 1);

        controller.stopRecording();
        waitForStop(controller);
    }

    //
    // The preferences reach the recorder
    //

    void theConversionToStandardMp4OfThePreferencesIsDone()
    {
        RecordingController controller;

        VideoRecordingPreferences p = preferences();
        p.preferredCodec = VideoCodec::H264;
        p.convertToStandardMp4 = true;
        controller.setVideoRecordingPreferences(p);

        QSignalSpy converting(&controller, &RecordingController::recordingConversionStarted);
        QSignalSpy finalized(&controller, &RecordingController::recordingFinalized);

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.stopRecording();

        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, kMaxWaitMs);

        QCOMPARE(converting.count(), 1);
        QCOMPARE(fake().convertedPaths, QStringList{path("mp4")});
    }

    void noConversionIsDoneWhenThePreferencesDoNotAskForIt()
    {
        RecordingController controller;

        VideoRecordingPreferences p = preferences();
        p.preferredCodec = VideoCodec::H264;
        p.convertToStandardMp4 = false;
        controller.setVideoRecordingPreferences(p);

        QSignalSpy converting(&controller, &RecordingController::recordingConversionStarted);
        QSignalSpy finalized(&controller, &RecordingController::recordingFinalized);

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.stopRecording();

        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, kMaxWaitMs);

        QCOMPARE(converting.count(), 0);
        QVERIFY(fake().convertedPaths.isEmpty());
    }

    void newPreferencesApplyToTheNextRecording()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        controller.startRecording();
        controller.stopRecording();
        waitForStop(controller);

        VideoRecordingPreferences other = preferences();
        other.baseName = QStringLiteral("other");
        controller.setVideoRecordingPreferences(other);

        controller.startRecording();
        controller.stopRecording();
        waitForStop(controller);

        QCOMPARE(openedPaths(), (QStringList{path("mkv"), dir_.filePath("other.mkv")}));
    }

    void theBufferSettingsAreGivenToTheRecorder()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        // Room for a few frames in memory and almost none on disk, and an encoder that is stuck:
        // the buffer fills up and the recording stops with an error. With the default settings
        // (1 GiB) it would not.
        RecordingBufferSettings buffer;
        buffer.maxRamUsage =
            static_cast<std::uint64_t>(kFramesInMemory) * kFrameSide * kFrameSide * kBytesPerPixel;
        buffer.maxDiskUsage = 1;
        buffer.overflowPolicy = BufferOverflowPolicy::StopRecording;
        controller.setRecordingBufferSettings(buffer);

        const HeldEncoder held;

        QSignalSpy errors(&controller, &RecordingController::recordingError);

        controller.startRecording();

        for (int i = 0; i < kFramesSent; ++i)
            controller.submitFrame(frame(i));

        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, kMaxWaitMs);
        QVERIFY(!controller.isAcceptingFrames());

        fake().release();
        waitForStop(controller);
    }

    //
    // What is relayed
    //

    void aFileThatCannotBeOpenedIsReported()
    {
        fake().failOpenCall = 1;

        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        QSignalSpy errors(&controller, &RecordingController::recordingError);
        QSignalSpy started(&controller, &RecordingController::recordingStarted);

        controller.startRecording();

        QCOMPARE(errors.count(), 1);
        QVERIFY(!errors.at(0).at(0).toString().isEmpty());
        QCOMPARE(started.count(), 0);
        QVERIFY(!controller.isRecording());
    }

    void aConversionThatFailsIsReportedAsAWarning()
    {
        fake().failConversion = true;

        RecordingController controller;

        VideoRecordingPreferences p = preferences();
        p.preferredCodec = VideoCodec::H264;
        p.convertToStandardMp4 = true;
        controller.setVideoRecordingPreferences(p);

        QSignalSpy warnings(&controller, &RecordingController::recordingWarning);
        QSignalSpy errors(&controller, &RecordingController::recordingError);
        QSignalSpy finalized(&controller, &RecordingController::recordingFinalized);

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.stopRecording();

        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, kMaxWaitMs);

        QCOMPARE(warnings.count(), 1);
        QCOMPARE(errors.count(), 0);
    }

    void theStatisticsOfTheRecorderAreRelayed()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        QSignalSpy stats(&controller, &RecordingController::recordingStatsChanged);

        controller.startRecording();

        for (int i = 0; i < kStatsFrames; ++i)
        {
            controller.submitFrame(frame(i));
            QTest::qWait(kStatsStepMs);
        }

        QTRY_VERIFY_WITH_TIMEOUT(stats.count() >= 1, kMaxWaitMs);

        QVERIFY(stats.at(0).at(0).value<RecorderStats>().submittedFrames > 0);

        controller.stopRecording();
        waitForStop(controller);
    }

    //
    // The stream
    //

    void theStateOfTheStreamIsKeptAndAnnouncedWhenItChanges()
    {
        RecordingController controller;
        QSignalSpy changed(&controller, &RecordingController::streamingChanged);

        controller.setStreaming(true);

        QVERIFY(controller.isStreaming());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.at(0).at(0).toBool(), true);

        // The same state is not announced again.
        controller.setStreaming(true);
        QCOMPARE(changed.count(), 1);

        controller.setStreaming(false);

        QVERIFY(!controller.isStreaming());
        QCOMPARE(changed.count(), 2);
        QCOMPARE(changed.at(1).at(0).toBool(), false);
    }

    void aRecordingEndsWhenTheStreamIsGone()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        QSignalSpy finalized(&controller, &RecordingController::recordingFinalized);

        controller.setStreaming(true);
        controller.startRecording();
        controller.submitFrame(frame(1));

        controller.setStreaming(false);

        QVERIFY(!controller.isAcceptingFrames());

        waitForStop(controller);
        QTRY_COMPARE_WITH_TIMEOUT(finalized.count(), 1, kMaxWaitMs);

        QCOMPARE(framesEncoded(), 1);
    }

    void aStreamThatEndsWithoutRecordingChangesNothingForTheRecorder()
    {
        RecordingController controller;
        QSignalSpy state(&controller, &RecordingController::recordingStateChanged);

        controller.setStreaming(true);
        controller.setStreaming(false);

        QCOMPARE(state.count(), 0);
        QCOMPARE(controller.recordingState(), RecorderState::Stopped);
    }

    //
    // The automatic recordings
    //

    void nothingStartsWhenTheAutomaticRecordingIsOff()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());

        controller.setStreaming(true);
        controller.requestAutoRecording();

        QVERIFY(!controller.isRecording());
        QVERIFY(openedPaths().isEmpty());
    }

    void aNewStreamStartsARecordingWhenTheAutomaticRecordingIsOn()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);

        QVERIFY(controller.autoRecord());

        controller.setStreaming(true);

        QVERIFY(controller.isRecording());
        QCOMPARE(openedPaths(), QStringList{path("mkv")});

        controller.setStreaming(false);
        waitForStop(controller);
    }

    void aNewStreamStartsNothingWhenTheRecordingOnStreamIsOff()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);
        controller.setAutoRecordOnStream(false);

        controller.setStreaming(true);

        QVERIFY(!controller.isRecording());

        // The window asks for it itself (a new run of the algorithm, for instance).
        controller.requestAutoRecording();

        QVERIFY(controller.isRecording());

        controller.setStreaming(false);
        waitForStop(controller);
    }

    void aRequestWhileRecordingWaitsForTheEndOfTheRecording()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);
        controller.setAutoRecordOnStream(false);
        controller.setStreaming(true);

        // The previous recording is still draining when the next one is requested.
        const HeldEncoder held;

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.stopRecording();

        controller.requestAutoRecording();

        QCOMPARE(openedPaths().size(), 1);

        fake().release();

        QTRY_COMPARE_WITH_TIMEOUT(openedPaths().size(), 2, kMaxWaitMs);
        QVERIFY(controller.isRecording());

        controller.setStreaming(false);
        waitForStop(controller);
    }

    void aRequestIsCancelledWhenTheAutomaticRecordingIsCancelled()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);
        controller.setAutoRecordOnStream(false);
        controller.setStreaming(true);

        controller.startRecording();
        controller.requestAutoRecording();
        controller.cancelAutoRecording();
        controller.stopRecording();

        waitForStop(controller);

        QCOMPARE(openedPaths().size(), 1);
        QVERIFY(!controller.isRecording());
    }

    void aRequestIsCancelledWhenTheAutomaticRecordingIsTurnedOff()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);
        controller.setAutoRecordOnStream(false);
        controller.setStreaming(true);

        // The recording is still draining when the option is turned off, then on again: the
        // request made before does not come back.
        const HeldEncoder held;

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.stopRecording();

        controller.requestAutoRecording();
        controller.setAutoRecord(false);
        controller.setAutoRecord(true);

        fake().release();
        waitForStop(controller);

        QCOMPARE(openedPaths().size(), 1);
        QVERIFY(!controller.isRecording());

        controller.setStreaming(false);
    }

    void aRequestIsCancelledWhenTheStreamIsGone()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);
        controller.setAutoRecordOnStream(false);
        controller.setStreaming(true);

        // The recording is still draining when the stream goes away and comes back: the request
        // made before belongs to the previous stream.
        const HeldEncoder held;

        controller.startRecording();
        controller.submitFrame(frame(1));
        controller.requestAutoRecording();

        controller.setStreaming(false);
        controller.setStreaming(true);

        fake().release();
        waitForStop(controller);

        QCOMPARE(openedPaths().size(), 1);
        QVERIFY(!controller.isRecording());

        controller.setStreaming(false);
    }

    void aRequestIsNotFollowedWhenTheStreamIsGoneAndAutoRecordIsOffMeanwhile()
    {
        RecordingController controller;
        controller.setVideoRecordingPreferences(preferences());
        controller.setAutoRecord(true);
        controller.setAutoRecordOnStream(false);
        controller.setStreaming(true);

        controller.startRecording();
        controller.requestAutoRecording();
        controller.setAutoRecord(false);
        controller.setStreaming(false);

        waitForStop(controller);

        QCOMPARE(openedPaths().size(), 1);
    }
};

QTEST_MAIN(TestRecordingController)
#include "test_recording_controller.moc"
