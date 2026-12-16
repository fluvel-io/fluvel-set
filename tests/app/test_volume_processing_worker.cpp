// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of VolumeProcessingWorker: the commands it receives from the interface (initialize, pause,
// step, restart, converge, cancel, result) and the signals it sends back, with their generation.
// The worker runs in its own thread: each test waits for the signals with QTRY_*, with long
// limits so that a slow machine does not make a test fail, and small volumes so that a run is
// short.

#include <QSignalSpy>
#include <QtTest>

#include "volume_processing_worker.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>

using namespace fluvel;

namespace
{

/// A ball of value 200 on a background of 20, in a volume of size x size x size voxels.
std::shared_ptr<const AnyVolume> ball(int size)
{
    fluvel_ip::VolumeOwner<std::uint8_t> v(size, size, size, 20);

    for (int z = 0; z < size; ++z)
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                const double dx = x - size / 2.0;
                const double dy = y - size / 2.0;
                const double dz = z - size / 2.0;

                if (dx * dx + dy * dy + dz * dz < 0.09 * size * size)
                    v.at(x, y, z) = 200;
            }

    return std::make_shared<const AnyVolume>(std::move(v));
}

/// Number of voxels of the ball of ball(): what a run must find.
std::size_t ballVoxels(int size)
{
    const auto volume = ball(size);

    std::size_t count = 0;

    for (int z = 0; z < size; ++z)
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                count += volume->valueAt(x, y, z) == 200.0 ? 1 : 0;

    return count;
}

/// A volume of noise (the same each time): the contour has no edge to stop on, so that a run
/// lasts as long as the number of iterations allowed.
std::shared_ptr<const AnyVolume> noise(int size)
{
    fluvel_ip::VolumeOwner<std::uint8_t> v(size, size, size, 0);

    std::uint32_t seed = 12345;

    for (int z = 0; z < size; ++z)
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                seed = seed * 1664525u + 1013904223u;
                v.at(x, y, z) = static_cast<std::uint8_t>(seed >> 24);
            }

    return std::make_shared<const AnyVolume>(std::move(v));
}

/// A run of many iterations.
VolumeComputeConfig longRun()
{
    VolumeComputeConfig config;
    config.contourParams.Na = 100000;

    return config;
}

/// The states the worker went through, in order.
QList<WorkerState> states(const QSignalSpy& spy)
{
    QList<WorkerState> list;

    for (const auto& arguments : spy)
        list << arguments.at(0).value<WorkerState>();

    return list;
}

bool hasState(const QSignalSpy& spy, WorkerState state)
{
    return states(spy).contains(state);
}

WorkerState lastState(const QSignalSpy& spy)
{
    return states(spy).isEmpty() ? WorkerState::Uninitialized : states(spy).last();
}

std::size_t insideCount(const VolumeInside& inside)
{
    return static_cast<std::size_t>(
        std::count(inside->voxels.begin(), inside->voxels.end(), std::uint8_t{1}));
}

VolumeInside insideOf(const QSignalSpy& spy, int index)
{
    return spy.at(index).at(0).value<VolumeInside>();
}

VolumeContour contourOf(const QSignalSpy& spy, int index)
{
    return spy.at(index).at(0).value<VolumeContour>();
}

} // namespace

class TestVolumeProcessingWorker : public QObject
{
    Q_OBJECT

private slots:
    //
    // Initialization
    //

    void initializeGivesTheVolumeThenTheInitialContour()
    {
        constexpr int size = 24;

        VolumeProcessingWorker worker;
        QSignalSpy volume(&worker, &VolumeProcessingWorker::processedVolumeReady);
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy inside(&worker, &VolumeProcessingWorker::insideUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        const quint64 generation = worker.initialize(ball(size), {});

        QTRY_VERIFY_WITH_TIMEOUT(lastState(state) == WorkerState::Ready && inside.count() == 1,
                                 20000);

        // Every signal carries the number of the request it belongs to.
        QCOMPARE(volume.count(), 1);
        QCOMPARE(volume.at(0).at(1).toULongLong(), generation);
        QCOMPARE(volume.at(0).at(0).value<ProcessedVolume>()->width(), size);

        QCOMPARE(contour.count(), 1);
        QCOMPARE(contour.at(0).at(1).toULongLong(), generation);
        QCOMPARE(inside.at(0).at(1).toULongLong(), generation);

        // The initial contour: its boundaries, not running, and its inside on the same grid.
        const VolumeContour c = contourOf(contour, 0);

        QVERIFY(!c->running);
        QVERIFY(!c->outer.empty());
        QVERIFY(!c->inner.empty());
        QCOMPARE(c->extents, (std::array<int, 3>{size, size, size}));

        const VolumeInside i = insideOf(inside, 0);

        QCOMPARE(i->extents, c->extents);
        QCOMPARE(i->voxels.size(), static_cast<std::size_t>(size) * size * size);
        QVERIFY(insideCount(i) > 0);
        QVERIFY(insideCount(i) < i->voxels.size());

        // Nothing runs until it is asked.
        QTest::qWait(200);

        QCOMPARE(contour.count(), 1);
    }

    void theGenerationGrowsWithEveryCall()
    {
        VolumeProcessingWorker worker;

        const quint64 first = worker.initialize(ball(16), {});
        const quint64 second = worker.initialize(ball(16), {});

        QCOMPARE(second, first + 1);
    }

    void onlyTheLatestOfSeveralInitializationsIsKept()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);

        // Whatever the timing, the last contour to come is the one of the latest request, and
        // the generations never go back.
        worker.initialize(ball(16), {});
        worker.initialize(ball(16), {});
        const quint64 last = worker.initialize(ball(20), {});

        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 1 &&
                                     contour.last().at(1).toULongLong() == last,
                                 20000);

        QTest::qWait(200);

        quint64 previous = 0;

        for (const auto& arguments : contour)
        {
            const quint64 generation = arguments.at(1).toULongLong();

            QVERIFY(generation >= previous);
            previous = generation;
        }

        QCOMPARE(previous, last);
        QCOMPARE(contourOf(contour, contour.count() - 1)->extents, (std::array<int, 3>{20, 20, 20}));
    }

    void aVolumeThatCannotBeSegmentedIsReported()
    {
        VolumeProcessingWorker worker;
        QSignalSpy failed(&worker, &VolumeProcessingWorker::initializationFailed);
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        // No volume.
        const quint64 empty = worker.initialize(nullptr, {});

        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);

        QCOMPARE(failed.at(0).at(0).toULongLong(), empty);
        QVERIFY(!failed.at(0).at(1).toString().isEmpty());

        // A volume that is too small to hold a contour: one voxel.
        const quint64 tiny = worker.initialize(ball(1), {});

        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 20000);

        QCOMPARE(failed.at(1).at(0).toULongLong(), tiny);

        // Neither is shown, nor ready to run.
        QCOMPARE(contour.count(), 0);
        QVERIFY(!hasState(state, WorkerState::Ready));

        // The worker is not broken: the next request is run.
        worker.initialize(ball(16), {});
        QTRY_VERIFY_WITH_TIMEOUT(hasState(state, WorkerState::Ready), 20000);
    }

    void commandsWithoutAVolumeDoNothing()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);
        QSignalSpy result(&worker, &VolumeProcessingWorker::resultReady);

        worker.togglePause();
        worker.step();
        worker.restart();
        worker.converge();
        worker.requestResult();

        // Only the request for the result is answered, with nothing.
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        QVERIFY(!result.at(0).at(0).value<VolumeInside>());
        QCOMPARE(contour.count(), 0);
        QCOMPARE(state.count(), 0);
    }

    //
    // Step by step
    //

    void eachStepIsOneIterationAndTheInsideFollowsIt()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy inside(&worker, &VolumeProcessingWorker::insideUpdated);
        QSignalSpy diagnostics(&worker, &VolumeProcessingWorker::diagnosticsUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        worker.initialize(ball(24), {});
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        for (int i = 1; i <= 3; ++i)
        {
            worker.step();
            QTRY_COMPARE_WITH_TIMEOUT(contour.count(), 1 + i, 20000);

            const auto last = diagnostics.last().at(0).value<fluvel_ip::ContourDiagnostics>();

            QCOMPARE(last.stepCount, i);
            QCOMPARE(lastState(state), WorkerState::Suspended);

            // The contour is still: its boundaries and its inside come together.
            QVERIFY(!contourOf(contour, i)->running);
            QCOMPARE(inside.count(), 1 + i);
        }

        QTest::qWait(200);

        QCOMPARE(contour.count(), 4);
    }

    //
    // Pause, resume, and the inside while it runs
    //

    void theRunGoesOnFramePerFrameAndStopsInPause()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        // The interface never acknowledges a frame: the worker waits for it at most 250 ms, so a
        // frame comes every 250 ms whatever the speed of the machine, and the run (about 60
        // iterations, 10 per frame at most) lasts longer than the test needs.
        worker.initialize(noise(64), longRun());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 3, 20000);
        QCOMPARE(lastState(state), WorkerState::Running);

        // The frames of a run are marked as such.
        QVERIFY(contourOf(contour, 1)->running);

        worker.togglePause();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Suspended, 20000);

        // The pause shows the contour where it is (not running), then nothing more comes.
        QTest::qWait(100);
        const int paused = contour.count();

        QVERIFY(!contourOf(contour, paused - 1)->running);

        QTest::qWait(400);

        QCOMPARE(contour.count(), paused);

        // Resumed, the frames come again.
        worker.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() > paused, 20000);
    }

    void theInsideIsOnlySentWhileItRunsWhenSomeoneDrawsIt()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy inside(&worker, &VolumeProcessingWorker::insideUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        // Frames come every 250 ms (see above), more than the 200 ms between two insides.
        worker.initialize(noise(64), longRun());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);
        QCOMPARE(inside.count(), 1);

        // Nobody draws it: a frame comes, the inside does not (it is a copy of the whole grid).
        worker.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 2, 20000);

        QCOMPARE(inside.count(), 1);

        // Someone does: it comes with the next frame of the run.
        worker.setInsideWhileRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(inside.count() >= 2, 20000);

        QVERIFY(contourOf(contour, contour.count() - 1)->running);

        // It comes with the pause in any case: the last one received is the contour shown.
        worker.togglePause();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Suspended, 20000);

        QTest::qWait(100);

        QCOMPARE(inside.last().at(1).toULongLong(), contour.last().at(1).toULongLong());
        QVERIFY(!contourOf(contour, contour.count() - 1)->running);
    }

    void theWorkerNeverComputesAheadOfTheInterface()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);

        // No acknowledgement: the interface is slow.
        worker.initialize(noise(64), longRun());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.togglePause();

        // The first frame is computed, then the worker waits (at most 250 ms: then it goes on,
        // so that a lost acknowledgement does not freeze it).
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 2, 20000);
        const int first = contour.count();
        QTest::qWait(120);

        QCOMPARE(contour.count(), first);

        worker.acknowledgeFrame();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() > first, 20000);
    }

    //
    // Restart
    //

    void restartGoesBackToTheInitialContourAndRunsAgain()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy diagnostics(&worker, &VolumeProcessingWorker::diagnosticsUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        worker.initialize(noise(64), longRun());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.step();
        worker.step();
        QTRY_COMPARE_WITH_TIMEOUT(contour.count(), 3, 20000);

        const int before = diagnostics.count();
        const int frames = contour.count();

        worker.restart();
        QTRY_VERIFY_WITH_TIMEOUT(diagnostics.count() > before, 20000);

        // The initial contour is published again, with no step made, and the run starts.
        const auto first = diagnostics.at(before).at(0).value<fluvel_ip::ContourDiagnostics>();

        QCOMPARE(first.stepCount, 0);

        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Running, 20000);

        // Not acknowledged: the first frame of the run comes after 250 ms.
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() > frames + 1, 20000);
    }

    //
    // Run to the end
    //

    void convergeGivesOneResultAndNoFrameOnTheWay()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy inside(&worker, &VolumeProcessingWorker::insideUpdated);
        QSignalSpy diagnostics(&worker, &VolumeProcessingWorker::diagnosticsUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);

        worker.initialize(ball(24), {});
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.converge();

        QTRY_VERIFY_WITH_TIMEOUT(hasState(state, WorkerState::Finished), 60000);
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Ready, 20000);

        // The initial contour (shown again when the run starts), then the one of the end:
        // nothing between the two, and none of the diagnostics is marked as a frame of the
        // stream.
        QCOMPARE(contour.count(), 3);
        QCOMPARE(inside.count(), 3);

        for (const auto& arguments : diagnostics)
            QVERIFY(!arguments.at(1).toBool());

        QVERIFY(!contourOf(contour, 2)->running);

        // The ball was found: the default ellipsoid is larger than it, the end is about its
        // size.
        const std::size_t found = insideCount(insideOf(inside, 2));
        const std::size_t ballSize = ballVoxels(24);

        QVERIFY(found < insideCount(insideOf(inside, 0)));
        QVERIFY(found > ballSize / 2);
        QVERIFY(found < ballSize * 2);
    }

    void theResultIsTheEndOfTheRunUntilTheNextRunStarts()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy inside(&worker, &VolumeProcessingWorker::insideUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);
        QSignalSpy result(&worker, &VolumeProcessingWorker::resultReady);

        const quint64 generation = worker.initialize(ball(24), {});
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        // Before any run: the initial contour.
        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        const VolumeInside initial = result.at(0).at(0).value<VolumeInside>();

        QCOMPARE(result.at(0).at(1).toULongLong(), generation);
        QCOMPARE(initial->voxels, insideOf(inside, 0)->voxels);

        worker.converge();
        QTRY_VERIFY_WITH_TIMEOUT(hasState(state, WorkerState::Finished), 60000);
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Ready, 20000);

        // The contour started again for the next run, but the result is the one of the end,
        // the same as the last inside sent, as often as it is asked.
        const VolumeInside end = insideOf(inside, inside.count() - 1);

        worker.requestResult();
        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 3, 20000);

        QCOMPARE(result.at(1).at(0).value<VolumeInside>()->voxels, end->voxels);
        QCOMPARE(result.at(2).at(0).value<VolumeInside>()->voxels, end->voxels);
        QVERIFY(insideCount(end) < insideCount(initial));
        QVERIFY(end->voxels != initial->voxels);

        // A new run forgets it.
        worker.restart();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Running, 20000);
        worker.togglePause();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Suspended, 20000);

        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 4, 20000);

        // It started again from the initial ellipsoid, larger than the ball: the end of the
        // previous run is forgotten.
        const VolumeInside again = result.at(3).at(0).value<VolumeInside>();

        QVERIFY(again->voxels != end->voxels);
        QVERIFY(insideCount(again) > insideCount(end));
    }

    //
    // Cancel and stop
    //

    void cancelGoesBackToNothing()
    {
        VolumeProcessingWorker worker;
        QSignalSpy contour(&worker, &VolumeProcessingWorker::contourUpdated);
        QSignalSpy state(&worker, &VolumeProcessingWorker::stateChanged);
        QSignalSpy result(&worker, &VolumeProcessingWorker::resultReady);

        worker.initialize(noise(64), longRun());
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() == 1, 20000);

        worker.togglePause();
        QTRY_VERIFY_WITH_TIMEOUT(contour.count() >= 2, 20000);

        // The run stops and the volume is released.
        worker.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Uninitialized, 20000);

        QTest::qWait(100);
        const int frames = contour.count();
        QTest::qWait(500);

        QCOMPARE(contour.count(), frames);

        worker.requestResult();
        QTRY_COMPARE_WITH_TIMEOUT(result.count(), 1, 20000);

        QVERIFY(!result.at(0).at(0).value<VolumeInside>());

        // Another volume can be given afterwards.
        worker.initialize(ball(16), {});
        QTRY_COMPARE_WITH_TIMEOUT(lastState(state), WorkerState::Ready, 20000);
    }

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
            auto worker = std::make_unique<VolumeProcessingWorker>();
            QSignalSpy contour(worker.get(), &VolumeProcessingWorker::contourUpdated);

            worker->initialize(noise(64), longRun());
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

    void theWorkerCanBeDestroyedWhileItPreparesTheVolume()
    {
        // The new request stops the one that is being prepared, and the destructor does not wait
        // for it.
        for (int i = 0; i < 5; ++i)
        {
            VolumeProcessingWorker worker;

            worker.initialize(ball(64), {});
            worker.initialize(ball(64), {});
        }
    }

    void theWorkerCanBeDestroyedWithoutAnyCommand()
    {
        for (int i = 0; i < 10; ++i)
            VolumeProcessingWorker worker;
    }
};

QTEST_GUILESS_MAIN(TestVolumeProcessingWorker)

#include "test_volume_processing_worker.moc"
