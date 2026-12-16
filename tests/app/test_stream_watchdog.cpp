// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of StreamWatchdog: when the detection of a lost stream is armed, and when it reports it.
// The watchdog has no clock: the times are given by the test, so nothing here waits. The values
// of the class (5 frames, 500 ms of stabilization, 2 s of timeout) are written in the tests.

#include <QtTest>

#include "stream_watchdog.hpp"

using namespace fluvel;

namespace
{

constexpr int64_t kMs = 1'000'000;

/// Frames at the given times (in ms).
void feed(StreamWatchdog& watchdog, std::initializer_list<int> timesMs)
{
    for (const int t : timesMs)
        watchdog.frameReceived(t * kMs);
}

/// A watchdog that is armed, the last frame being at 500 ms.
StreamWatchdog armed()
{
    StreamWatchdog watchdog;
    feed(watchdog, {0, 125, 250, 375, 500});

    return watchdog;
}

} // namespace

class TestStreamWatchdog : public QObject
{
    Q_OBJECT

private slots:
    void aNewWatchdogIsNotArmedAndNeverTimesOut()
    {
        const StreamWatchdog watchdog;

        QVERIFY(!watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(0));
        QVERIFY(!watchdog.hasTimedOut(1'000'000 * kMs));
    }

    void itIsArmedAfterFiveFramesAndHalfASecond()
    {
        StreamWatchdog watchdog;

        feed(watchdog, {0, 125, 250, 375});
        QVERIFY(!watchdog.isArmed());

        feed(watchdog, {500});
        QVERIFY(watchdog.isArmed());
    }

    void itIsNotArmedByManyFramesInLessThanHalfASecond()
    {
        StreamWatchdog watchdog;

        for (int t = 0; t < 100; ++t)
            watchdog.frameReceived(t * kMs); // 100 frames in 99 ms

        QVERIFY(!watchdog.isArmed());
    }

    void itIsNotArmedByFewFramesOverALongTime()
    {
        StreamWatchdog watchdog;

        feed(watchdog, {0, 400, 800, 1200});

        QVERIFY(!watchdog.isArmed());

        // The fifth frame is what was missing.
        feed(watchdog, {1600});
        QVERIFY(watchdog.isArmed());
    }

    void halfASecondExactlyIsEnoughAndLessIsNot()
    {
        StreamWatchdog justShort;
        feed(justShort, {0, 100, 200, 300, 499});
        QVERIFY(!justShort.isArmed());

        StreamWatchdog exact;
        feed(exact, {0, 100, 200, 300, 500});
        QVERIFY(exact.isArmed());
    }

    void theFirstFrameCountsAndStartsTheStabilization()
    {
        // Five frames in all, the first one included, and the 500 ms are counted from it.
        StreamWatchdog watchdog;

        feed(watchdog, {10'000, 10'100, 10'200, 10'300, 10'400});
        QVERIFY(!watchdog.isArmed()); // 400 ms only

        feed(watchdog, {10'500});
        QVERIFY(watchdog.isArmed());
    }

    void itTimesOutOnlyAfterTwoSecondsWithoutFrame()
    {
        const StreamWatchdog watchdog = armed(); // last frame at 500 ms

        QVERIFY(!watchdog.hasTimedOut(500 * kMs));
        QVERIFY(!watchdog.hasTimedOut(2'499 * kMs));
        QVERIFY(!watchdog.hasTimedOut(2'500 * kMs)); // exactly 2 s: not yet
        QVERIFY(watchdog.hasTimedOut(2'501 * kMs));
        QVERIFY(watchdog.hasTimedOut(60'000 * kMs));
    }

    void aFrameMovesTheTimeoutAway()
    {
        StreamWatchdog watchdog = armed();

        QVERIFY(watchdog.hasTimedOut(3'000 * kMs));

        watchdog.frameReceived(2'900 * kMs);

        QVERIFY(!watchdog.hasTimedOut(3'000 * kMs));
        QVERIFY(!watchdog.hasTimedOut(4'900 * kMs));
        QVERIFY(watchdog.hasTimedOut(4'901 * kMs));
        QVERIFY(watchdog.isArmed());
    }

    void aStreamThatStopsWhileStabilizingIsNotReported()
    {
        StreamWatchdog watchdog;

        feed(watchdog, {0, 100, 200});

        QVERIFY(!watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(100'000 * kMs));
    }

    void theAgeIsTheTimeSinceTheLastFrame()
    {
        StreamWatchdog watchdog;

        feed(watchdog, {100});
        QCOMPARE(watchdog.frameAgeNs(350 * kMs), 250 * kMs);

        // Also when armed.
        watchdog = armed();
        QCOMPARE(watchdog.frameAgeNs(500 * kMs), int64_t{0});
        QCOMPARE(watchdog.frameAgeNs(1'700 * kMs), 1'200 * kMs);

        watchdog.frameReceived(1'700 * kMs);
        QCOMPARE(watchdog.frameAgeNs(1'800 * kMs), 100 * kMs);
    }

    void resetGoesBackToTheStartAndTheStabilizationIsDoneAgain()
    {
        StreamWatchdog watchdog = armed();

        watchdog.reset();

        QVERIFY(!watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(100'000 * kMs));

        // The old frames do not count: five new frames and 500 ms are needed.
        feed(watchdog, {10'000, 10'100, 10'200, 10'300});
        QVERIFY(!watchdog.isArmed());

        feed(watchdog, {10'500});
        QVERIFY(watchdog.isArmed());
    }

    void resetDuringTheStabilizationForgetsTheFramesAlreadyCounted()
    {
        StreamWatchdog watchdog;

        feed(watchdog, {0, 100, 200, 300});
        watchdog.reset();

        // With the four old frames, this fifth one (after 500 ms) would arm it.
        feed(watchdog, {600});
        QVERIFY(!watchdog.isArmed());
    }

    void onceArmedTheFramesOnlyMoveTheLastTime()
    {
        StreamWatchdog watchdog = armed();

        for (int t = 600; t < 5'000; t += 100)
            watchdog.frameReceived(t * kMs);

        QVERIFY(watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(6'000 * kMs));
        QVERIFY(watchdog.hasTimedOut(7'000 * kMs));
    }
};

QTEST_GUILESS_MAIN(TestStreamWatchdog)

#include "test_stream_watchdog.moc"
