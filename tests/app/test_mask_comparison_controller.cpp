// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_controller.hpp"

#include <QSignalSpy>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <cmath>
#include <memory>

using namespace fluvel;

namespace
{

/// A mask of w x h x d voxels, inside on the box [x0, x1) x [y0, y1) x all z.
ComparableMask box(const QString& name, int w, int h, int d, int x0, int x1, int y0, int y1)
{
    ComparableMask mask;
    mask.name = name;
    mask.width = w;
    mask.height = h;
    mask.depth = d;
    mask.spacing = {1.0, 1.0, 1.0};

    auto voxels = std::make_shared<std::vector<std::uint8_t>>(static_cast<std::size_t>(w) * h * d);

    for (int z = 0; z < d; ++z)
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
            {
                (*voxels)[(static_cast<std::size_t>(z) * h + y) * w + x] = 1;
                ++mask.inside;
            }

    mask.voxels = voxels;
    return mask;
}

/// Counts the readings that are still running, to check that a cancelled one stops.
std::atomic<int> runningSlowReads{0};

/**
 * @brief A reader of masks kept in memory: "a" and "b" overlap, "same" is "a" again, "small"
 *        has another size, "spaced" another spacing, "bigA", "bigB" and "bigC" are large enough
 *        for a computation that lasts, "error" cannot be read and "slow" takes
 *        two seconds unless it is cancelled.
 */
MaskReadResult readMemory(const QString& path, const MaskReadProgress& progress)
{
    MaskReadResult result;

    if (path == "a" || path == "same")
        result.mask = box(path, 20, 10, 4, 0, 10, 0, 10);
    else if (path == "b")
        result.mask = box(path, 20, 10, 4, 5, 15, 0, 10);
    else if (path == "small")
        result.mask = box(path, 10, 10, 4, 0, 5, 0, 5);
    else if (path == "bigA" || path == "bigC")
        result.mask = box(path, 200, 200, 120, 20, 150, 30, 160);
    else if (path == "bigB")
        result.mask = box(path, 200, 200, 120, 40, 170, 20, 150);
    else if (path == "spaced")
    {
        result.mask = box(path, 20, 10, 4, 0, 10, 0, 10);
        result.mask->spacing = {1.0, 1.0, 2.0};
    }
    else if (path == "slow")
    {
        ++runningSlowReads;

        for (int step = 0; step < 100; ++step)
        {
            if (!progress(step + 1, 100))
            {
                --runningSlowReads;
                result.cancelled = true;
                return result;
            }

            QThread::msleep(20);
        }

        --runningSlowReads;
        result.mask = box(path, 20, 10, 4, 0, 10, 0, 10);
    }
    else
        result.error = QStringLiteral("cannot read %1").arg(path);

    return result;
}

} // namespace

class TestMaskComparisonController : public QObject
{
    Q_OBJECT

private slots:
    // --- mismatchOf ---

    void mismatchReasons()
    {
        const ComparableMask a = box("a", 20, 10, 4, 0, 10, 0, 10);

        QCOMPARE(mismatchOf(a, a), MaskMismatch::None);
        QCOMPARE(mismatchOf(a, box("s", 10, 10, 4, 0, 5, 0, 5)), MaskMismatch::Size);

        ComparableMask other = a;
        other.spacing.z = 2.0;
        QCOMPARE(mismatchOf(a, other), MaskMismatch::Spacing);

        // A thousandth is the same spacing.
        other.spacing.z = 1.0005;
        QCOMPARE(mismatchOf(a, other), MaskMismatch::None);

        other = a;
        other.orientation = {true, false, false};
        QCOMPARE(mismatchOf(a, other), MaskMismatch::Orientation);

        // Origins: compared only when both files give one, within half a voxel.
        ComparableMask first = a;
        first.origin = std::array<double, 3>{0.0, 0.0, 0.0};
        other = a;
        QCOMPARE(mismatchOf(first, other), MaskMismatch::None);
        other.origin = std::array<double, 3>{0.4, 0.0, 0.0};
        QCOMPARE(mismatchOf(first, other), MaskMismatch::None);
        other.origin = std::array<double, 3>{0.0, 0.0, 3.0};
        QCOMPARE(mismatchOf(first, other), MaskMismatch::Origin);
    }

    // --- Reading ---

    void loadTwoMasks()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy started(&c, &MaskComparisonController::loadingStarted);
        QSignalSpy finished(&c, &MaskComparisonController::loadingFinished);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);

        QVERIFY(!c.canCompare());

        c.loadMask(0, "a");
        QVERIFY(c.isLoading());
        QVERIFY(loaded.wait());

        QCOMPARE(started.count(), 1);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(loaded.at(0).at(0).toInt(), 0);
        QCOMPARE(loaded.at(0).at(1).toString(), QStringLiteral("a"));
        QVERIFY(!c.isLoading());
        QVERIFY(c.mask(0) && !c.mask(1));
        QVERIFY(!c.canCompare());

        c.loadMask(1, "b");
        QVERIFY(loaded.wait());

        QCOMPARE(c.mask(1)->name, QStringLiteral("b"));
        QVERIFY(c.canCompare());
    }

    void readingErrorKeepsTheSlots()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);
        QSignalSpy failed(&c, &MaskComparisonController::loadFailed);

        c.loadMask(0, "a");
        QVERIFY(loaded.wait());

        c.loadMask(0, "error");
        QVERIFY(failed.wait());

        QCOMPARE(failed.at(0).at(0).toString(), QStringLiteral("cannot read error"));
        QCOMPARE(c.mask(0)->name, QStringLiteral("a"));
    }

    void mismatchKeepsTheOtherMask()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);
        QSignalSpy mismatch(&c, &MaskComparisonController::masksMismatch);

        c.loadMask(0, "a");
        QVERIFY(loaded.wait());

        c.loadMask(1, "small");
        QVERIFY(mismatch.wait());

        // The first mask is the one of slot 0, the second the one read for slot 1.
        const auto args = mismatch.at(0);
        QCOMPARE(args.at(0).value<ComparableMask>().name, QStringLiteral("a"));
        QCOMPARE(args.at(1).value<ComparableMask>().name, QStringLiteral("small"));
        QCOMPARE(args.at(2).toInt(), 1);
        QCOMPARE(args.at(3).value<MaskMismatch>(), MaskMismatch::Size);
        QVERIFY(!c.mask(1));

        // Read for slot 0, against slot 1.
        c.loadMask(1, "b");
        QVERIFY(loaded.wait());
        c.loadMask(0, "spaced");
        QVERIFY(mismatch.wait());

        QCOMPARE(mismatch.at(1).at(0).value<ComparableMask>().name, QStringLiteral("spaced"));
        QCOMPARE(mismatch.at(1).at(3).value<MaskMismatch>(), MaskMismatch::Spacing);
        QCOMPARE(c.mask(0)->name, QStringLiteral("a"));
    }

    void oneReadingAtATime()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy started(&c, &MaskComparisonController::loadingStarted);
        QSignalSpy finished(&c, &MaskComparisonController::loadingFinished);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);

        c.loadMask(0, "slow");
        c.loadMask(1, "a");

        QVERIFY(finished.wait(5000));
        QCOMPARE(started.count(), 1);
        QCOMPARE(loaded.count(), 1);
        QVERIFY(!c.mask(1));
    }

    void cancelStopsTheReading()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy progress(&c, &MaskComparisonController::loadingProgress);
        QSignalSpy finished(&c, &MaskComparisonController::loadingFinished);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);

        c.loadMask(0, "slow");
        QVERIFY(progress.wait());

        QElapsedTimer timer;
        timer.start();
        c.cancelLoading();

        QVERIFY(finished.wait());
        QVERIFY(timer.elapsed() < 500);
        QCOMPARE(loaded.count(), 0);
        QVERIFY(!c.mask(0));
        QTRY_COMPARE(runningSlowReads.load(), 0);
    }

    void destroyedDuringAReading()
    {
        {
            MaskComparisonController c(readMemory);
            c.loadMask(0, "slow");
            QTRY_COMPARE(runningSlowReads.load(), 1);
        }

        // The reading stops by itself, without the controller.
        QTRY_COMPARE_WITH_TIMEOUT(runningSlowReads.load(), 0, 1000);
    }

    // --- Measures ---

    void measuresOfTwoBoxes()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);
        QSignalSpy comparing(&c, &MaskComparisonController::comparingChanged);
        QSignalSpy ready(&c, &MaskComparisonController::measuresReady);

        c.loadMask(0, "a");
        QVERIFY(loaded.wait());
        c.loadMask(1, "b");
        QVERIFY(loaded.wait());

        c.compare();
        QVERIFY(c.isComparing());
        QVERIFY(!c.canCompare());

        QVERIFY(ready.wait());
        QTRY_COMPARE(comparing.count(), 2);
        QCOMPARE(comparing.at(0).at(0).toBool(), true);
        QCOMPARE(comparing.at(1).at(0).toBool(), false);

        // Two boxes of 10 x 10 x 4 that share half of their voxels.
        const auto m = ready.at(0).at(0).value<fluvel_ip::MaskComparison>();
        QCOMPARE(m.voxelsA, std::size_t(400));
        QCOMPARE(m.voxelsB, std::size_t(400));
        QVERIFY(std::abs(m.dice - 0.5) < 1e-9);
        QVERIFY(std::abs(m.jaccard - 1.0 / 3.0) < 1e-9);
        QVERIFY(c.canCompare());
    }

    void identicalMasks()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);
        QSignalSpy ready(&c, &MaskComparisonController::measuresReady);

        c.loadMask(0, "a");
        QVERIFY(loaded.wait());
        c.loadMask(1, "same");
        QVERIFY(loaded.wait());

        c.compare();
        QVERIFY(ready.wait());

        const auto m = ready.at(0).at(0).value<fluvel_ip::MaskComparison>();
        QCOMPARE(m.dice, 1.0);
        QCOMPARE(m.hausdorff, 0.0);
    }

    void aMaskReplacedDuringTheComputationDropsItsResult()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy loaded(&c, &MaskComparisonController::maskLoaded);
        QSignalSpy comparing(&c, &MaskComparisonController::comparingChanged);
        QSignalSpy ready(&c, &MaskComparisonController::measuresReady);

        c.loadMask(0, "bigA");
        QVERIFY(loaded.wait());
        c.loadMask(1, "bigB");
        QVERIFY(loaded.wait());

        // The computation runs while another mask replaces the second one.
        c.compare();
        c.loadMask(1, "bigC");

        QTRY_COMPARE(comparing.count(), 2);
        QTRY_COMPARE(loaded.count(), 3);
        QCOMPARE(ready.count(), 0);
    }

    void compareNeedsTwoMasks()
    {
        MaskComparisonController c(readMemory);
        QSignalSpy comparing(&c, &MaskComparisonController::comparingChanged);

        c.compare();

        QVERIFY(!c.isComparing());
        QCOMPARE(comparing.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TestMaskComparisonController)

#include "test_mask_comparison_controller.moc"
