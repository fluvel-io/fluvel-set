// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of VideoController, the controller of the video session, with a source made here: the test
// decides when a frame comes and when the source reports an error, an end, a pause or a resume. It
// is tested that the stream goes from the start to the established stream, to its loss, its stop
// or the timeout of its startup; what the controller sends to the interface (frames, layers,
// segmentation, statistics) and what it does of the settings. The delays are the real ones of the
// controller (the stream is established after the frames of half a second, a lost stream is
// detected after two seconds): the tests that wait for them take a few seconds each.

#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QThread>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoSink>
#include <QtTest>

#include "contour_layers.hpp"
#include "video_controller.hpp"

#include <cstring>

using namespace fluvel;

namespace
{

constexpr int kWidth = 64;
constexpr int kHeight = 48;

/// Margin on the delays of the controller, for a slow machine.
constexpr int kMarginMs = 5000;

/// Frames of a stream that is established: more than needed, and the time between two of them such
/// that the stabilization of the watchdog is reached with them.
constexpr int kStreamFrames = StreamWatchdog::kMinStableFrames + 2;
constexpr int kFrameIntervalMs =
    static_cast<int>(StreamWatchdog::kStabilizationNs / 1'000'000) / (kStreamFrames - 2) + 1;

/// Delay after which a lost stream is detected, with the period of the check.
constexpr int kLossMs =
    static_cast<int>(StreamWatchdog::kStreamLossTimeoutNs / 1'000'000) + 2 * VideoController::kWatchdogPeriodMs;

/// Time for a late frame to be processed and shown, if it was not ignored.
constexpr int kLateFrameMs = 300;

/// Time that a pause is long (more than the delay of the loss).
constexpr int kLongPauseMs = kLossMs + 500;

/// A dark image with a bright disc in the middle.
QImage scene()
{
    QImage image(kWidth, kHeight, QImage::Format_RGB32);
    image.fill(QColor(30, 30, 30));

    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(220, 220, 220));
    painter.drawEllipse(QPointF(kWidth / 2.0, kHeight / 2.0), kHeight * 0.3, kHeight * 0.3);
    painter.end();

    return image;
}

QVideoFrame videoFrame()
{
    const QImage image = scene();

    const QVideoFrameFormat format(image.size(),
                                   QVideoFrameFormat::pixelFormatFromImageFormat(image.format()));

    QVideoFrame frame(format);

    if (!frame.map(QVideoFrame::WriteOnly))
        return {};

    for (int y = 0; y < image.height(); ++y)
        std::memcpy(frame.bits(0) + y * frame.bytesPerLine(0), image.constScanLine(y),
                    static_cast<std::size_t>(image.width()) * 4);

    frame.unmap();

    return frame;
}

/// The source of the tests: it does nothing by itself.
class FakeSource : public VideoSource
{
public:
    explicit FakeSource(QObject* parent = nullptr)
        : VideoSource(parent)
    {
    }

    SourceType type() const override
    {
        return SourceType::Media;
    }

    bool start(const SourceConfig& config) override
    {
        ++starts;
        lastConfig = config;

        if (!accepts)
            return false;

        active_ = true;

        return true;
    }

    void stop() override
    {
        if (!active_)
            return;

        active_ = false;
        ++stops;
    }

    bool isActive() const noexcept override
    {
        return active_;
    }

    SourceInfo info() const override
    {
        SourceInfo info;

        if (active_)
            info.type = SourceType::Media;

        return info;
    }

    void setVideoSink(QVideoSink* sink) override
    {
        sink_ = sink;
    }

    void onStreamingStarted() override
    {
        ++streamingStartedCalls;
    }

    QString startFailureMessage() const override
    {
        return failureMessage;
    }

    /// A frame of the source.
    void sendFrame()
    {
        sink_->setVideoFrame(videoFrame());
    }

    /// A frame sent from the thread of a camera: it waits in the queue of the sink.
    void queueFrame()
    {
        QMetaObject::invokeMethod(
            sink_,
            [sink = sink_]
            {
                sink->setVideoFrame(videoFrame());
            },
            Qt::QueuedConnection);
    }

    bool accepts{true};
    QString failureMessage;

    int starts{0};
    int stops{0};
    int streamingStartedCalls{0};
    SourceConfig lastConfig;

private:
    QVideoSink* sink_{nullptr};
    bool active_{false};
};

SourceConfig mediaConfig()
{
    SourceConfig config;
    config.type = SourceType::Media;
    config.media.sourceUrl = QUrl("file:///a/video.mp4");

    return config;
}

/// A controller with its source.
struct Fixture
{
    explicit Fixture(const VideoSessionSettings& session = {})
        : controller(session)
    {
        controller.addSource(&source);
    }

    ~Fixture()
    {
        // The source belongs to the controller, which deletes it: it is a member only for the
        // test to reach it, so the controller must not delete it again.
        source.setParent(nullptr);
    }

    /// Sends frames until the stream is established.
    bool establish()
    {
        controller.start(mediaConfig());

        QSignalSpy started(&controller, &VideoController::streamingStarted);

        for (int i = 0; i < 4 * kStreamFrames && started.isEmpty(); ++i)
        {
            source.sendFrame();
            QTest::qWait(kFrameIntervalMs);
        }

        return !started.isEmpty() && controller.isStreaming();
    }

    FakeSource source;
    VideoController controller;
};

} // namespace

class TestVideoController : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<StreamingInfo>("fluvel::StreamingInfo");
        qRegisterMetaType<SourceInfo>("fluvel::SourceInfo");
        qRegisterMetaType<SourceErrorInfo>("fluvel::SourceErrorInfo");
        qRegisterMetaType<DisplayFrame>("fluvel::DisplayFrame");
        qRegisterMetaType<DownscaleParams>("fluvel::DownscaleParams");
    }

    //
    // Start and stop
    //

    void startMovesToStartingAndStartsTheSource()
    {
        Fixture f;
        QSignalSpy starting(&f.controller, &VideoController::streamingStarting);

        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);

        f.controller.start(mediaConfig());

        QCOMPARE(starting.count(), 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Starting);
        QVERIFY(!f.controller.isStreaming());
        QCOMPARE(f.source.starts, 1);
        QCOMPARE(f.source.lastConfig.media.sourceUrl, mediaConfig().media.sourceUrl);
    }

    void aSourceThatIsNotBuiltIsRefused()
    {
        Fixture f;
        QSignalSpy starting(&f.controller, &VideoController::streamingStarting);

        SourceConfig config;
        config.type = SourceType::Camera; // not built in the test

        f.controller.start(config);

        QCOMPARE(starting.count(), 0);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
        QCOMPARE(f.source.starts, 0);
        QVERIFY(f.controller.sourceFor(SourceType::Camera) == nullptr);
        QVERIFY(f.controller.sourceFor(SourceType::Media) == &f.source);
    }

    void aSecondStartWhileOneIsRunningIsIgnored()
    {
        Fixture f;
        QSignalSpy starting(&f.controller, &VideoController::streamingStarting);

        f.controller.start(mediaConfig());
        f.controller.start(mediaConfig());

        QCOMPARE(starting.count(), 1);
        QCOMPARE(f.source.starts, 1);
    }

    void aSourceThatCannotStartIsReportedWithItsMessage()
    {
        Fixture f;
        QSignalSpy errors(&f.controller, &VideoController::sourceError);
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        f.source.accepts = false;
        f.source.failureMessage = "no such device";

        f.controller.start(mediaConfig());

        QCOMPARE(errors.count(), 1);

        const auto error = errors.at(0).at(0).value<SourceErrorInfo>();

        QCOMPARE(error.errorString, QString("no such device"));
        QCOMPARE(error.sourceInfo.type, SourceType::Media);
        QCOMPARE(error.state, StreamingState::Starting);

        QCOMPARE(stopped.count(), 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
    }

    void aSourceThatCannotStartWithoutAMessageIsOnlyStopped()
    {
        Fixture f;
        QSignalSpy errors(&f.controller, &VideoController::sourceError);
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        f.source.accepts = false;

        f.controller.start(mediaConfig());

        QCOMPARE(errors.count(), 0);
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);

        // It can be started again.
        f.source.accepts = true;
        f.controller.start(mediaConfig());

        QCOMPARE(f.controller.streamingState(), StreamingState::Starting);
    }

    void aFrameQueuedByThePreviousStreamIsNotTakenForANewOne()
    {
        Fixture f;
        QVERIFY(f.establish());

        // Sent while the camera is being closed, which blocks this thread.
        f.source.queueFrame();
        f.controller.stop();
        f.controller.start(mediaConfig());

        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);

        QTest::qWait(kLateFrameMs);
        QCOMPARE(displayed.count(), 0);

        // The frames of the new stream are shown.
        f.source.sendFrame();
        QTRY_COMPARE_WITH_TIMEOUT(displayed.count(), 1, kMarginMs);
    }

    void aFrameInTheProcessingWhenTheStreamStopsIsNotShown()
    {
        Fixture f;
        QVERIFY(f.establish());

        // Processed in the other thread, but not delivered yet to this one, which is blocked.
        f.source.sendFrame();
        QThread::msleep(kLateFrameMs);
        f.controller.stop();

        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);

        QTest::qWait(kLateFrameMs);
        QCOMPARE(displayed.count(), 0);
    }

    void stopStopsTheSourceOnceAndAllowsAnotherStart()
    {
        Fixture f;
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        f.controller.start(mediaConfig());
        f.controller.stop();

        QCOMPARE(stopped.count(), 1);
        QCOMPARE(f.source.stops, 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);

        // Stopped already: nothing more.
        f.controller.stop();

        QCOMPARE(stopped.count(), 1);

        f.controller.start(mediaConfig());

        QCOMPARE(f.controller.streamingState(), StreamingState::Starting);
    }

    //
    // The stream is established
    //

    void theStreamIsEstablishedAfterTheFramesAndTheDurationOfTheWatchdog()
    {
        Fixture f;
        QSignalSpy started(&f.controller, &VideoController::streamingStarted);

        f.controller.start(mediaConfig());

        // A few frames are not enough, nor the first ones.
        for (int i = 0; i < StreamWatchdog::kMinStableFrames - 1; ++i)
        {
            f.source.sendFrame();
            QTest::qWait(kFrameIntervalMs);
        }

        QCOMPARE(started.count(), 0);
        QCOMPARE(f.controller.streamingState(), StreamingState::Starting);

        QVERIFY(f.establish());

        QCOMPARE(started.count(), 1);

        const auto info = started.at(0).at(0).value<StreamingInfo>();

        QCOMPARE(info.frameSize, QSize(kWidth, kHeight));
        QCOMPARE(info.source.type, SourceType::Media);
        QCOMPARE(f.controller.activeSource().type, SourceType::Media);
        QCOMPARE(f.source.streamingStartedCalls, 1);
    }

    void manyFramesInLessThanTheDurationDoNotEstablishTheStream()
    {
        Fixture f;
        QSignalSpy started(&f.controller, &VideoController::streamingStarted);

        f.controller.start(mediaConfig());

        for (int i = 0; i < 10 * StreamWatchdog::kMinStableFrames; ++i)
            f.source.sendFrame();

        QTest::qWait(kFrameIntervalMs);

        QCOMPARE(started.count(), 0);
        QCOMPARE(f.controller.streamingState(), StreamingState::Starting);
    }

    void aFrameWhichIsNotValidIsIgnored()
    {
        Fixture f;
        QSignalSpy started(&f.controller, &VideoController::streamingStarted);

        f.controller.start(mediaConfig());

        // Invalid frames do not count: not for the watchdog, not for the stream.
        QVideoSink sink;
        for (int i = 0; i < 2 * kStreamFrames; ++i)
        {
            f.source.findChild<QVideoSink*>()->setVideoFrame(QVideoFrame());
            QTest::qWait(kFrameIntervalMs);
        }

        QCOMPARE(started.count(), 0);
        QCOMPARE(f.controller.streamingState(), StreamingState::Starting);
    }

    void nothingIsReceivedAfterTheStop()
    {
        Fixture f;
        QSignalSpy starting(&f.controller, &VideoController::streamingStarting);
        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);

        f.controller.start(mediaConfig());
        f.controller.stop();

        for (int i = 0; i < kStreamFrames; ++i)
        {
            f.source.sendFrame();
            QTest::qWait(kFrameIntervalMs);
        }

        QCOMPARE(displayed.count(), 0);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
    }

    //
    // The loss of the stream and the timeout
    //

    void aStreamThatStopsIsReportedAsLostAndStopped()
    {
        Fixture f;
        QSignalSpy lost(&f.controller, &VideoController::streamingLost);
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        QVERIFY(f.establish());

        QTRY_COMPARE_WITH_TIMEOUT(lost.count(), 1, kLossMs + kMarginMs);

        const double timeoutSec = static_cast<double>(StreamWatchdog::kStreamLossTimeoutNs) / 1e9;

        QVERIFY(lost.at(0).at(1).toDouble() > timeoutSec);
        QCOMPARE(lost.at(0).at(0).value<StreamingInfo>().frameSize, QSize(kWidth, kHeight));
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
        QCOMPARE(f.source.stops, 1);
    }

    void aPausedStreamIsNotALostStream()
    {
        Fixture f;
        QSignalSpy lost(&f.controller, &VideoController::streamingLost);

        QVERIFY(f.establish());

        f.source.frameFlowInterrupted();

        QTest::qWait(kLongPauseMs);

        QCOMPARE(lost.count(), 0);
        QVERIFY(f.controller.isStreaming());
    }

    void aStreamThatDoesNotComeBackAfterAPauseTimesOutAtStartup()
    {
        Fixture f;
        QSignalSpy lost(&f.controller, &VideoController::streamingLost);
        QSignalSpy timeouts(&f.controller, &VideoController::startupTimeout);

        QVERIFY(f.establish());

        f.source.frameFlowInterrupted();
        f.source.frameFlowResumed();

        // No frame comes: the delay of the startup applies again.
        QTRY_COMPARE_WITH_TIMEOUT(timeouts.count(), 1,
                                  VideoController::kStartupTimeoutMs + kMarginMs);

        QCOMPARE(timeouts.at(0).at(1).toDouble(), VideoController::kStartupTimeoutMs / 1000.0);
        QCOMPARE(lost.count(), 0);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
    }

    void aStreamThatComesBackAfterAPauseIsWatchedAgain()
    {
        Fixture f;
        QSignalSpy lost(&f.controller, &VideoController::streamingLost);
        QSignalSpy timeouts(&f.controller, &VideoController::startupTimeout);

        QVERIFY(f.establish());

        f.source.frameFlowInterrupted();
        f.source.frameFlowResumed();

        for (int i = 0; i < kStreamFrames; ++i)
        {
            f.source.sendFrame();
            QTest::qWait(kFrameIntervalMs);
        }

        // Stable again, then it stops: lost, and not a timeout of the startup.
        QTRY_COMPARE_WITH_TIMEOUT(lost.count(), 1, kLossMs + kMarginMs);
        QCOMPARE(timeouts.count(), 0);
    }

    void aSourceThatPausesBeforeTheStreamIsEstablishedHasStarted()
    {
        Fixture f;
        QSignalSpy started(&f.controller, &VideoController::streamingStarted);

        f.controller.start(mediaConfig());

        QCoreApplication::processEvents(); // the start is over
        f.source.sendFrame();
        QTest::qWait(kFrameIntervalMs);
        f.source.frameFlowInterrupted();

        // Frames did come: the stream is established without waiting for the watchdog.
        QCOMPARE(started.count(), 1);
        QVERIFY(f.controller.isStreaming());
    }

    void theStartupTimesOutWhenNoFrameComes()
    {
        Fixture f;
        QSignalSpy timeouts(&f.controller, &VideoController::startupTimeout);
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        f.controller.start(mediaConfig());

        QTRY_COMPARE_WITH_TIMEOUT(timeouts.count(), 1, VideoController::kStartupTimeoutMs + kMarginMs);

        QCOMPARE(timeouts.at(0).at(0).value<SourceInfo>().type, SourceType::Media);
        QCOMPARE(timeouts.at(0).at(1).toDouble(), VideoController::kStartupTimeoutMs / 1000.0);
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
    }

    //
    // Errors and end of the source
    //

    void anErrorWhileStartingIsReportedAndStopsTheSource()
    {
        Fixture f;
        QSignalSpy errors(&f.controller, &VideoController::sourceError);
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        f.controller.start(mediaConfig());
        f.source.errorOccurred("backend error");

        QCOMPARE(errors.count(), 1);

        const auto error = errors.at(0).at(0).value<SourceErrorInfo>();

        QCOMPARE(error.errorString, QString("backend error"));
        QCOMPARE(error.state, StreamingState::Starting);
        QCOMPARE(error.sourceInfo.type, SourceType::Media);

        // Stopped a little later, not inside the call of the backend.
        QTRY_COMPARE_WITH_TIMEOUT(stopped.count(), 1, kMarginMs);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
    }

    void anErrorWhileStreamingIsReportedAndTheStreamGoesOn()
    {
        Fixture f;
        QSignalSpy errors(&f.controller, &VideoController::sourceError);

        QVERIFY(f.establish());

        f.source.errorOccurred("a glitch");

        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.at(0).at(0).value<SourceErrorInfo>().state, StreamingState::Streaming);

        QTest::qWait(kFrameIntervalMs);

        QVERIFY(f.controller.isStreaming());
    }

    void theEndOfTheSourceStopsTheStream()
    {
        Fixture f;
        QSignalSpy stopped(&f.controller, &VideoController::streamingStopped);

        QVERIFY(f.establish());

        f.source.ended();

        QCOMPARE(stopped.count(), 1);
        QCOMPARE(f.controller.streamingState(), StreamingState::Stopped);
        QCOMPARE(f.controller.activeSource().type, SourceType::None);
    }

    //
    // What goes to the interface
    //

    void theFramesComeBackProcessedWithTheirContour()
    {
        Fixture f;
        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);

        QVERIFY(f.establish());

        QTRY_VERIFY_WITH_TIMEOUT(displayed.count() >= 1, kMarginMs);

        const auto frame = displayed.last().at(0).value<DisplayFrame>();

        QCOMPARE(frame.image.size(), QSize(kWidth, kHeight));
        QVERIFY(!frame.layers.isEmpty());
        QVERIFY(!frame.layers.at(contour_layers::kOuter).points.isEmpty());
        QVERIFY(frame.processTimestampNs >= frame.receiveTimestampNs);
    }

    void theStatisticsAreSentWhileStreamingOnly()
    {
        Fixture f;
        QSignalSpy stats(&f.controller, &VideoController::textStatsUpdated);

        f.controller.start(mediaConfig());
        QTest::qWait(2 * VideoController::kDiagnosticsPeriodMs);

        QCOMPARE(stats.count(), 0);

        QVERIFY(f.establish());

        QTRY_VERIFY_WITH_TIMEOUT(stats.count() >= 1, 2 * VideoController::kDiagnosticsPeriodMs + kMarginMs);

        // Then they stop with the stream.
        f.controller.stop();
        const int sent = stats.count();

        QTest::qWait(2 * VideoController::kDiagnosticsPeriodMs);

        QCOMPARE(stats.count(), sent);
    }

    void theSegmentationIsAtTheSizeOfTheProcessedFrameAndTheStyleOfTheDisplay_data()
    {
        QTest::addColumn<int>("factor");
        QTest::addColumn<bool>("source");

        QTest::newRow("no downscale") << 1 << false;
        QTest::newRow("downscale x2, preprocessed") << 2 << false;
        QTest::newRow("downscale x2, source") << 2 << true;
    }

    void theSegmentationIsAtTheSizeOfTheProcessedFrameAndTheStyleOfTheDisplay()
    {
        QFETCH(int, factor);
        QFETCH(bool, source);

        VideoSessionSettings session;
        session.compute.downscale.downscaleEnabled = factor > 1;
        session.compute.downscale.downscaleFactor = factor;
        session.display.background = source ? BackgroundImage::Source : BackgroundImage::Preprocessed;

        Fixture f(session);
        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);
        QSignalSpy result(&f.controller, &VideoController::segmentationReady);

        QVERIFY(f.establish());
        QTRY_VERIFY_WITH_TIMEOUT(displayed.count() >= 1, kMarginMs);

        f.controller.requestSegmentation();

        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, kMarginMs);

        const QImage mask = result.at(0).at(0).value<QImage>();

        QCOMPARE(mask.size(), QSize(kWidth / factor, kHeight / factor));

        const auto layers = result.at(0).at(1).value<QVector<PointLayer>>();

        QVERIFY(!layers.isEmpty());
        QCOMPARE(layers.at(contour_layers::kOuter).scale, source ? static_cast<qreal>(factor) : 1.0);
    }

    void theSegmentationIsGivenWithoutAnyFrame()
    {
        Fixture f;
        QSignalSpy result(&f.controller, &VideoController::segmentationReady);

        f.controller.requestSegmentation();

        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, kMarginMs);
        QVERIFY(result.at(0).at(0).value<QImage>().isNull());
    }

    void theLayersOfTheLastFrameAreRestyledWhenTheDisplayChanges()
    {
        Fixture f;
        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);
        QSignalSpy layers(&f.controller, &VideoController::layersUpdated);

        // No frame yet: nothing to restyle.
        DisplayConfig display;
        display.contour.outerColor = {1, 2, 3};
        f.controller.onVideoDisplaySettingsChanged(display);

        QCOMPARE(layers.count(), 0);

        QVERIFY(f.establish());
        QTRY_VERIFY_WITH_TIMEOUT(displayed.count() >= 1, kMarginMs);

        // The stream is paused: no frame comes, and the contour follows the settings all the same.
        f.source.frameFlowInterrupted();
        QTest::qWait(kFrameIntervalMs);

        display.contour.outerColor = {10, 20, 30};
        display.contour.innerVisible = false;

        const int before = layers.count();
        f.controller.onVideoDisplaySettingsChanged(display);

        QCOMPARE(layers.count(), before + 1);

        const auto restyled = layers.last().at(0).value<QVector<PointLayer>>();

        QCOMPARE(restyled.at(contour_layers::kOuter).color, QColor(10, 20, 30));
        QVERIFY(!restyled.at(contour_layers::kInner).visible);
    }

    void aNewDownscaleIsAnnouncedAndRescalesTheLayers()
    {
        VideoSessionSettings session;
        session.display.background = BackgroundImage::Source;

        Fixture f(session);
        QSignalSpy displayed(&f.controller, &VideoController::displayFrameReady);
        QSignalSpy downscale(&f.controller, &VideoController::downscaleChanged);
        QSignalSpy layers(&f.controller, &VideoController::layersUpdated);

        QVERIFY(f.establish());
        QTRY_VERIFY_WITH_TIMEOUT(displayed.count() >= 1, kMarginMs);

        f.source.frameFlowInterrupted();

        const int announced = downscale.count();
        const int before = layers.count();

        VideoSessionSettings changed = session;
        changed.compute.downscale.downscaleEnabled = true;
        changed.compute.downscale.downscaleFactor = 2;

        f.controller.onVideoSettingsChanged(changed);

        QCOMPARE(downscale.count(), announced + 1);
        QVERIFY(downscale.last().at(0).value<DownscaleParams>().downscaleEnabled);
        QCOMPARE(downscale.last().at(0).value<DownscaleParams>().downscaleFactor, 2);

        // The source image is shown: the layers follow the new scale.
        QCOMPARE(layers.count(), before + 1);
        QCOMPARE(layers.last().at(0).value<QVector<PointLayer>>().at(contour_layers::kOuter).scale,
                 2.0);
    }

    void theControllerCanBeDestroyedWhileStreaming()
    {
        for (int i = 0; i < 3; ++i)
        {
            Fixture f;

            f.controller.start(mediaConfig());

            for (int frame = 0; frame < 3; ++frame)
            {
                f.source.sendFrame();
                QTest::qWait(kFrameIntervalMs);
            }
        }
    }
};

QTEST_MAIN(TestVideoController)

#include "test_video_controller.moc"
