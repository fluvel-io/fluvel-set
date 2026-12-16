// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of ImageProcessingWorker: the commands it receives from the interface (initialize, pause,
// step, restart, converge, result) and the signals it sends back. The worker runs in its own
// thread: each test waits for the signals with QTRY_*, with long limits so that a slow machine
// does not make a test fail, and small images so that a run is short.

#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QtTest>

#include "image_processing_worker.hpp"

#include <memory>

using namespace fluvel;

namespace
{

constexpr int kSize = 64;

/// A dark image with a bright disc in the middle.
QImage scene(int size = kSize)
{
    QImage image(size, size, QImage::Format_Grayscale8);
    image.fill(QColor(30, 30, 30));

    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(220, 220, 220));
    painter.drawEllipse(QPointF(size / 2.0, size / 2.0), size * 0.3, size * 0.3);
    painter.end();

    return image;
}

/// The initial contour: a small white disc inside the bright one (white = inside).
QImage smallDisc(int size = kSize)
{
    QImage phi(size, size, QImage::Format_Grayscale8);
    phi.fill(Qt::black);

    QPainter painter(&phi);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPointF(size / 2.0, size / 2.0), size * 0.12, size * 0.12);
    painter.end();

    return phi;
}

ImageComputeConfig config(int size = kSize)
{
    ImageComputeConfig c;
    c.initialPhi = smallDisc(size);

    return c;
}

/// The states the worker went through, in order.
QList<WorkerState> states(const QSignalSpy& spy)
{
    QList<WorkerState> list;

    for (const auto& arguments : spy)
        list << arguments.at(0).value<WorkerState>();

    return list;
}

int whitePixels(const QImage& mask)
{
    int count = 0;

    for (int y = 0; y < mask.height(); ++y)
        for (int x = 0; x < mask.width(); ++x)
            count += qGray(mask.pixel(x, y)) == 255 ? 1 : 0;

    return count;
}

} // namespace

class TestImageProcessingWorker : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<WorkerState>("fluvel::WorkerState");
    }

    //
    // Initialization
    //

    void initializeGivesTheProcessedImageAndTheInitialContour()
    {
        ImageProcessingWorker worker;
        QSignalSpy processed(&worker, &ImageProcessingWorker::processedImageReady);
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);

        const quint64 generation = worker.initialize(scene(), config());

        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 1 && !states(state).isEmpty() &&
                                     states(state).last() == WorkerState::Ready,
                                 20000);

        // The image comes back with the number of the call it belongs to.
        QCOMPARE(processed.count(), 1);
        QCOMPARE(processed.at(0).at(1).toULongLong(), generation);
        QCOMPARE(processed.at(0).at(0).value<QImage>().size(), QSize(kSize, kSize));

        // The initial contour is shown at once, and nothing runs until it is asked.
        QVERIFY(!contour.at(0).at(0).value<fluvel_ip::Contour>().empty());
        QCOMPARE(states(state).first(), WorkerState::Initializing);

        const int frames = contour.count();
        QTest::qWait(200);

        QCOMPARE(contour.count(), frames);
    }

    void theGenerationGrowsWithEveryCall()
    {
        ImageProcessingWorker worker;

        const quint64 first = worker.initialize(scene(), config());
        const quint64 second = worker.initialize(scene(), config());

        QCOMPARE(second, first + 1);
    }

    void onlyTheLatestOfSeveralInitializationsIsKept()
    {
        ImageProcessingWorker worker;
        QSignalSpy processed(&worker, &ImageProcessingWorker::processedImageReady);

        // The requests arrive faster than they are run: the ones that are not run yet are
        // replaced by the latest. Whatever the timing, the last image to come is the latest
        // one, and the generations never go back.
        worker.initialize(scene(), config());
        worker.initialize(scene(), config());
        const quint64 last = worker.initialize(scene(), config());

        QTRY_VERIFY_WITH_TIMEOUT(processed.count() >= 1 &&
                                     processed.last().at(1).toULongLong() == last,
                                 20000);

        QTest::qWait(200);

        quint64 previous = 0;

        for (const auto& arguments : processed)
        {
            const quint64 generation = arguments.at(1).toULongLong();

            QVERIFY(generation > previous);
            previous = generation;
        }

        QCOMPARE(previous, last);
    }

    void aDifferentSizeOfImageIsAccepted()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);

        worker.initialize(scene(), config());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 1, 20000);

        // A second image, of another size, with its own initial contour.
        worker.initialize(scene(96), config(96));
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 2, 20000);

        QSignalSpy result(&worker, &ImageProcessingWorker::resultReady);
        worker.requestResult();
        QTRY_VERIFY_WITH_TIMEOUT(result.count() == 1, 20000);

        QCOMPARE(result.at(0).at(0).value<QImage>().size(), QSize(96, 96));
    }

    //
    // Commands before any image
    //

    void commandsWithoutAnImageDoNothing()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);
        QSignalSpy result(&worker, &ImageProcessingWorker::resultReady);

        worker.togglePause();
        worker.step();
        worker.restart();
        worker.converge();
        worker.requestResult();

        // Only the request for the result is answered, with nothing.
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        QVERIFY(result.at(0).at(0).value<QImage>().isNull());
        QCOMPARE(contour.count(), 0);
        QCOMPARE(state.count(), 0);
    }

    //
    // Step by step
    //

    void eachStepIsOneIterationAndTheWorkerWaitsForTheNext()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy diagnostics(&worker, &ImageProcessingWorker::diagnosticsUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);

        worker.initialize(scene(), config());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        for (int i = 1; i <= 3; ++i)
        {
            worker.step();
            QTRY_COMPARE_WITH_TIMEOUT(contour.count(), 1 + i, 20000);

            const auto last = diagnostics.last().at(0).value<fluvel_ip::ContourDiagnostics>();

            QCOMPARE(last.stepCount, i);
            QCOMPARE(states(state).last(), WorkerState::Suspended);
        }

        // Nothing goes on by itself.
        QTest::qWait(200);

        QCOMPARE(contour.count(), 4);
    }

    //
    // Pause and resume
    //

    void theRunGoesOnFramePerFrameAndStopsInPause()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);

        // The interface says that it has shown each frame.
        connect(&worker, &ImageProcessingWorker::contourUpdated, this,
                [&worker] { worker.acknowledgeFrame(); });

        // A long run (a large number of iterations), so that it is still going on.
        ImageComputeConfig c = config(256);
        worker.initialize(scene(256), c);
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 4, 20000);
        QCOMPARE(states(state).last(), WorkerState::Running);

        worker.togglePause();
        QTRY_COMPARE_WITH_TIMEOUT(states(state).last(), WorkerState::Suspended, 20000);

        // The pause shows the contour where it is, then nothing more comes.
        QTest::qWait(100);
        const int paused = contour.count();
        QTest::qWait(300);

        QCOMPARE(contour.count(), paused);

        // Resumed, the frames come again.
        worker.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() > paused, 20000);
    }

    void theWorkerNeverComputesAheadOfTheInterface()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);

        // No acknowledgement: the interface is slow.
        worker.initialize(scene(256), config(256));
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.togglePause();

        // The first frame is computed, then the worker waits (at most 250 ms: then it goes on,
        // so that a lost acknowledgement does not freeze it).
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 2, 20000);
        const int first = contour.count();
        QTest::qWait(120);

        QCOMPARE(contour.count(), first);

        // The acknowledgement lets the next frame come at once.
        worker.acknowledgeFrame();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() > first, 20000);
    }

    //
    // Restart
    //

    void restartGoesBackToTheInitialContourAndRunsAgain()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy diagnostics(&worker, &ImageProcessingWorker::diagnosticsUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);

        connect(&worker, &ImageProcessingWorker::contourUpdated, this,
                [&worker] { worker.acknowledgeFrame(); });

        worker.initialize(scene(256), config(256));
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.step();
        worker.step();
        QTRY_COMPARE_WITH_TIMEOUT(contour.count(), 3, 20000);

        // The initial contour is published again, with no step made, and the run starts.
        const int before = diagnostics.count();

        worker.restart();
        QTRY_VERIFY_WITH_TIMEOUT(diagnostics.count() > before, 20000);

        const auto first = diagnostics.at(before).at(0).value<fluvel_ip::ContourDiagnostics>();

        QCOMPARE(first.stepCount, 0);

        QTRY_COMPARE_WITH_TIMEOUT(states(state).last(), WorkerState::Running, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() > 5, 20000);
    }

    //
    // Run to the end
    //

    void convergeGivesOneResultAndNoFrameOnTheWay()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy diagnostics(&worker, &ImageProcessingWorker::diagnosticsUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);

        worker.initialize(scene(), config());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.converge();

        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Finished), 60000);

        // The initial contour (shown again when the run starts), then the one of the end:
        // nothing between the two, and none of the diagnostics is marked as a frame of the
        // stream.
        QCOMPARE(contour.count(), 3);

        for (const auto& arguments : diagnostics)
            QVERIFY(!arguments.at(1).toBool());

        // Ready for the next run.
        QTRY_COMPARE_WITH_TIMEOUT(states(state).last(), WorkerState::Ready, 20000);
    }

    void theResultIsTheEndOfTheRunUntilTheNextRunStarts()
    {
        ImageProcessingWorker worker;
        QSignalSpy contour(&worker, &ImageProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &ImageProcessingWorker::stateChanged);
        QSignalSpy result(&worker, &ImageProcessingWorker::resultReady);

        worker.initialize(scene(), config());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        // The initial contour is the small disc.
        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        const QImage initial = result.at(0).at(0).value<QImage>();

        QCOMPARE(initial.size(), QSize(kSize, kSize));
        QVERIFY(whitePixels(initial) > 0);

        worker.converge();
        QTRY_VERIFY_WITH_TIMEOUT(states(state).contains(WorkerState::Finished), 60000);

        // The mask of the end covers the bright disc: more than the small one, not the image.
        // The active contour was started again for the next run: the result is still the one
        // of the end.
        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 2, 20000);

        const QImage end = result.at(1).at(0).value<QImage>();
        const int inside = whitePixels(end);

        QVERIFY(inside > whitePixels(initial));
        QVERIFY(inside < kSize * kSize / 2);
        QVERIFY(!result.at(1).at(1).value<fluvel_ip::Contour>().empty());

        // The same answer as often as it is asked.
        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 3, 20000);

        QCOMPARE(result.at(2).at(0).value<QImage>(), end);

        // A new run forgets it: back to the initial contour.
        worker.restart();
        QTRY_COMPARE_WITH_TIMEOUT(states(state).last(), WorkerState::Running, 20000);
        worker.togglePause();
        QTRY_COMPARE_WITH_TIMEOUT(states(state).last(), WorkerState::Suspended, 20000);

        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 4, 20000);

        QVERIFY(whitePixels(result.at(3).at(0).value<QImage>()) < inside);
    }

    //
    // Stop
    //

    void theWorkerCanBeDestroyedWhileItRuns_data()
    {
        QTest::addColumn<bool>("converge");

        QTest::newRow("interactive") << false;
        QTest::newRow("converge") << true;
    }

    void theWorkerCanBeDestroyedWhileItRuns()
    {
        QFETCH(bool, converge);

        for (int i = 0; i < 5; ++i)
        {
            auto worker = std::make_unique<ImageProcessingWorker>();
            QSignalSpy contour(worker.get(), &ImageProcessingWorker::contourUpdated);

            worker->initialize(scene(256), config(256));
            QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 1, 20000);

            if (converge)
                worker->converge();
            else
                worker->togglePause();

            // The run is going on, and commands are still on their way.
            QTest::qWait(30 * i);
            worker->restart();
            worker->requestResult();

            // The destructor does not wait for the end of the run, and does not crash.
            worker.reset();
        }
    }

    void theWorkerCanBeDestroyedWithoutAnyCommand()
    {
        for (int i = 0; i < 10; ++i)
            ImageProcessingWorker worker;
    }
};

QTEST_GUILESS_MAIN(TestImageProcessingWorker)

#include "test_image_processing_worker.moc"
