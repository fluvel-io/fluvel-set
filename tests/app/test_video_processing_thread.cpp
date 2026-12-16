// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of VideoProcessingThread, the thread that processes the frames of the video session: the
// frames that it receives, what it sends back, the frames that it drops when it is slower than the
// source, the answer to requestResult(), and its stop. The frames are made here (a bright disc on a
// dark background, in a QVideoFrame in memory): no camera and no media file.

#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QtTest>

#include "video_processing_thread.hpp"

#include <memory>

using namespace fluvel;

namespace
{

/// A dark image with a bright disc in the middle.
QImage scene(int width = 64, int height = 48)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(30, 30, 30));

    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(220, 220, 220));
    painter.drawEllipse(QPointF(width / 2.0, height / 2.0), height * 0.3, height * 0.3);
    painter.end();

    return image;
}

/// The image in a video frame in memory (as the sources of the video session give them).
QVideoFrame videoFrame(const QImage& source)
{
    const QImage image = source.convertToFormat(QImage::Format_RGB32);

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

ReceivedFrame received(const QImage& image, int64_t timestampNs, uint32_t streamId = 1)
{
    ReceivedFrame f;
    f.frame = videoFrame(image);
    f.receiveTimestampNs = timestampNs;
    f.streamId = streamId;

    return f;
}

/// The thread, started, and stopped when it goes out of scope.
class Running
{
public:
    Running()
        : thread(nullptr)
    {
        thread.start();
    }

    ~Running()
    {
        thread.stop();
        thread.wait();
    }

    VideoProcessingThread thread;
};

int whitePixels(const QImage& mask)
{
    int count = 0;

    for (int y = 0; y < mask.height(); ++y)
        for (int x = 0; x < mask.width(); ++x)
            count += qGray(mask.pixel(x, y)) == 255 ? 1 : 0;

    return count;
}

ProcessedFrame processedAt(const QSignalSpy& spy, int index)
{
    return spy.at(index).at(0).value<ProcessedFrame>();
}

} // namespace

class TestVideoProcessingThread : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<ProcessedFrame>("fluvel::ProcessedFrame");
        qRegisterMetaType<fluvel_ip::Contour>("fluvel_ip::Contour");
    }

    //
    // A frame, processed
    //

    void aFrameComesBackProcessedWithItsTimestampAndItsStream()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);
        QSignalSpy count(&running.thread, &VideoProcessingThread::frameProcessed);

        running.thread.submitFrame(received(scene(), 123456, 7));

        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        const ProcessedFrame frame = processedAt(processed, 0);

        // What identifies the frame is given back, and the time of the end of its processing.
        QCOMPARE(frame.receiveTimestampNs, int64_t{123456});
        QCOMPARE(frame.streamId, uint32_t{7});
        QVERIFY(frame.processTimestampNs > 0);

        // The image and the contours are those of the frame.
        QCOMPARE(frame.image.size(), QSize(64, 48));
        QVERIFY(!frame.outerContour.empty());

        // The diagnostics are told the size of the contours.
        QCOMPARE(count.count(), 1);
        QCOMPARE(count.at(0).at(0).toULongLong(),
                 static_cast<quint64>(frame.outerContour.size() + frame.innerContour.size()));
    }

    void everyFrameOfTheStreamIsProcessedInOrderWhenTheThreadKeepsUp()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);

        for (int i = 1; i <= 5; ++i)
        {
            running.thread.submitFrame(received(scene(), i));

            // The thread is given the time to take each frame: none is dropped.
            QTRY_COMPARE_WITH_TIMEOUT(processed.count(), i, 20000);
        }

        for (int i = 0; i < 5; ++i)
            QCOMPARE(processedAt(processed, i).receiveTimestampNs, int64_t{i + 1});
    }

    void onlyTheLatestFrameIsKeptWhenTheThreadIsSlowerThanTheSource()
    {
        VideoProcessingThread thread(nullptr);
        QSignalSpy processed(&thread, &VideoProcessingThread::processedFrameReady);

        // Frames arrive while the thread is not taking any: the older ones are replaced.
        for (int i = 1; i <= 5; ++i)
            thread.submitFrame(received(scene(), i));

        thread.start();

        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        // No other frame comes: the four first ones were dropped.
        QTest::qWait(300);

        QCOMPARE(processed.count(), 1);
        QCOMPARE(processedAt(processed, 0).receiveTimestampNs, int64_t{5});

        thread.stop();
        thread.wait();
    }

    void aFrameThatCannotBeReadComesBackEmpty()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);
        QSignalSpy count(&running.thread, &VideoProcessingThread::frameProcessed);

        ReceivedFrame invalid;
        invalid.receiveTimestampNs = 99;
        invalid.streamId = 3;

        running.thread.submitFrame(invalid);

        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        // Nothing to show, nothing in the contours, and the thread goes on.
        const ProcessedFrame frame = processedAt(processed, 0);

        QVERIFY(frame.image.isNull());
        QVERIFY(frame.outerContour.empty());
        QCOMPARE(frame.receiveTimestampNs, int64_t{99});
        QCOMPARE(count.at(0).at(0).toULongLong(), quint64{0});

        running.thread.submitFrame(received(scene(), 100));

        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 2, 20000);

        QCOMPARE(processedAt(processed, 1).image.size(), QSize(64, 48));
    }

    //
    // The image that is shown
    //

    void theBackgroundIsThePreprocessedImageOrTheSource()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);

        // No filter: the preprocessed image is the source, smaller when it is downscaled.
        VideoComputeConfig config;
        config.spatialFilteringEnabled = false;
        config.temporalFilteringEnabled = false;
        config.downscale.downscaleEnabled = true;
        config.downscale.downscaleFactor = 2;

        running.thread.setAlgoConfig(config);
        running.thread.setBackground(BackgroundImage::Preprocessed);
        running.thread.submitFrame(received(scene(), 1));

        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        QCOMPARE(processedAt(processed, 0).image.size(), QSize(32, 24));

        // The source is shown at its own size, whatever the downscale.
        running.thread.setBackground(BackgroundImage::Source);
        running.thread.submitFrame(received(scene(), 2));

        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 2, 20000);

        QCOMPARE(processedAt(processed, 1).image.size(), QSize(64, 48));
    }

    void theFiltersKeepTheSizeOfTheImage()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);

        VideoComputeConfig config;
        config.spatialFilteringEnabled = true;
        config.temporalFilteringEnabled = true;

        running.thread.setAlgoConfig(config);

        for (int i = 1; i <= 3; ++i)
        {
            running.thread.submitFrame(received(scene(), i));
            QTRY_COMPARE_WITH_TIMEOUT(processed.count(), i, 20000);

            QCOMPARE(processedAt(processed, i - 1).image.size(), QSize(64, 48));
        }
    }

    //
    // The result of the segmentation
    //

    void theResultIsNothingBeforeTheFirstFrame()
    {
        Running running;
        QSignalSpy result(&running.thread, &VideoProcessingThread::resultReady);

        running.thread.requestResult();

        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        QVERIFY(result.at(0).at(0).value<QImage>().isNull());
        QVERIFY(result.at(0).at(1).value<fluvel_ip::Contour>().empty());
    }

    void theResultIsAnsweredWithoutAnyNewFrame()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);
        QSignalSpy result(&running.thread, &VideoProcessingThread::resultReady);

        running.thread.submitFrame(received(scene(), 1));
        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        // The video is paused: no frame arrives, the answer comes all the same.
        running.thread.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        const QImage mask = result.at(0).at(0).value<QImage>();

        QCOMPARE(mask.size(), QSize(64, 48));
        QVERIFY(whitePixels(mask) > 0);
        QVERIFY(whitePixels(mask) < 64 * 48);
        QVERIFY(!result.at(0).at(1).value<fluvel_ip::Contour>().empty());

        // As often as it is asked, the same state.
        running.thread.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 2, 20000);

        QCOMPARE(result.at(1).at(0).value<QImage>(), mask);
        QCOMPARE(processed.count(), 1);
    }

    void theMaskIsAtTheSizeOfTheDownscaledFrame()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);
        QSignalSpy result(&running.thread, &VideoProcessingThread::resultReady);

        VideoComputeConfig config;
        config.downscale.downscaleEnabled = true;
        config.downscale.downscaleFactor = 2;

        running.thread.setAlgoConfig(config);
        running.thread.submitFrame(received(scene(), 1));
        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        running.thread.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        QCOMPARE(result.at(0).at(0).value<QImage>().size(), QSize(32, 24));
    }

    void aNewSizeOfFrameStartsTheSegmentationAgain()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);
        QSignalSpy result(&running.thread, &VideoProcessingThread::resultReady);

        running.thread.submitFrame(received(scene(64, 48), 1));
        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        // The source changes (another camera, another file): the contour follows the new size.
        running.thread.submitFrame(received(scene(96, 72), 2));
        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 2, 20000);

        QCOMPARE(processedAt(processed, 1).image.size(), QSize(96, 72));

        running.thread.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        QCOMPARE(result.at(0).at(0).value<QImage>().size(), QSize(96, 72));
    }

    void theConfigurationCanChangeWhileFramesComeIn()
    {
        Running running;
        QSignalSpy processed(&running.thread, &VideoProcessingThread::processedFrameReady);

        VideoComputeConfig config;

        for (int i = 1; i <= 6; ++i)
        {
            // The filters and the downscale change at each frame, from another thread.
            config.spatialFilteringEnabled = (i % 2 == 0);
            config.temporalFilteringEnabled = (i % 3 == 0);
            config.downscale.downscaleEnabled = (i % 2 == 1);

            running.thread.setAlgoConfig(config);
            running.thread.setBackground(i % 2 ? BackgroundImage::Source
                                               : BackgroundImage::Preprocessed);
            running.thread.submitFrame(received(scene(), i));

            QTRY_COMPARE_WITH_TIMEOUT(processed.count(), i, 20000);

            QVERIFY(!processedAt(processed, i - 1).image.isNull());
        }
    }

    //
    // Stop
    //

    void stopEndsTheThreadWhileItWaitsForFrames()
    {
        VideoProcessingThread thread(nullptr);

        thread.start();
        QTest::qWait(50);

        thread.stop();

        QVERIFY(thread.wait(20000));
    }

    void stopBeforeTheStartLetsTheThreadEndAtOnce()
    {
        VideoProcessingThread thread(nullptr);
        QSignalSpy processed(&thread, &VideoProcessingThread::processedFrameReady);

        thread.submitFrame(received(scene(), 1));
        thread.stop();
        thread.start();

        QVERIFY(thread.wait(20000));

        // The frame that was waiting is not processed.
        QCOMPARE(processed.count(), 0);
    }

    void aStoppedThreadDoesNotProcessAnyMoreFrame()
    {
        VideoProcessingThread thread(nullptr);
        QSignalSpy processed(&thread, &VideoProcessingThread::processedFrameReady);

        thread.start();

        thread.submitFrame(received(scene(), 1));
        QTRY_COMPARE_WITH_TIMEOUT(processed.count(), 1, 20000);

        thread.stop();
        QVERIFY(thread.wait(20000));

        thread.submitFrame(received(scene(), 2));
        thread.requestResult();
        QTest::qWait(200);

        QCOMPARE(processed.count(), 1);
    }

    void theThreadCanBeStoppedWhileFramesAndRequestsKeepComing()
    {
        for (int i = 0; i < 5; ++i)
        {
            VideoProcessingThread thread(nullptr);

            thread.start();

            for (int n = 0; n < 20; ++n)
            {
                thread.submitFrame(received(scene(), n));
                thread.requestResult();
            }

            QTest::qWait(10 * i);

            // The stop does not wait for the frames that remain, and does not crash.
            thread.stop();

            QVERIFY(thread.wait(20000));
        }
    }
};

QTEST_GUILESS_MAIN(TestVideoProcessingThread)

#include "test_video_processing_thread.moc"
