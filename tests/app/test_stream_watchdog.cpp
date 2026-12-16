// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of StreamWatchdog: when the detection of a lost stream is armed, and when it reports it.
// The watchdog has no clock: the times are given by the test, so nothing here waits. The limits
// are the constants of the class, so that the tests follow them when they change.

#include <QtTest>

#include "stream_watchdog.hpp"

using namespace fluvel;

namespace
{

constexpr int kFrames = StreamWatchdog::kMinStableFrames;
constexpr int64_t kStabilization = StreamWatchdog::kStabilizationNs;
constexpr int64_t kTimeout = StreamWatchdog::kStreamLossTimeoutNs;

/// Time between two frames: the stabilization is reached exactly at the last of kFrames frames.
constexpr int64_t kStep = kStabilization / (kFrames - 1);

static_assert(kFrames >= 2 && kStabilization % (kFrames - 1) == 0,
              "the tests need the stabilization to be a multiple of the frame steps");

/// @p count frames, one every @p step, from @p start.
void feed(StreamWatchdog& watchdog, int count, int64_t start = 0, int64_t step = kStep)
{
    for (int i = 0; i < count; ++i)
        watchdog.frameReceived(start + i * step);
}

/// A watchdog that is just armed: its last frame is at kStabilization.
StreamWatchdog armed()
{
    StreamWatchdog watchdog;
    feed(watchdog, kFrames);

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
        QVERIFY(!watchdog.hasTimedOut(1000 * kTimeout));
    }

    void itIsArmedWhenTheFramesAndTheDurationAreReached()
    {
        StreamWatchdog watchdog;

        feed(watchdog, kFrames - 1);
        QVERIFY(!watchdog.isArmed());

        watchdog.frameReceived(kStabilization);
        QVERIFY(watchdog.isArmed());
    }

    void itIsNotArmedByManyFramesInLessThanTheDuration()
    {
        StreamWatchdog watchdog;

        // Ten times the frames, all in less than the stabilization.
        feed(watchdog, 10 * kFrames, 0, (kStabilization - 1) / (10 * kFrames));

        QVERIFY(!watchdog.isArmed());
    }

    void itIsNotArmedByFewFramesOverALongTime()
    {
        StreamWatchdog watchdog;

        feed(watchdog, kFrames - 1, 0, 10 * kStabilization);
        QVERIFY(!watchdog.isArmed());

        // The last frame was what was missing.
        watchdog.frameReceived(100 * kStabilization);
        QVERIFY(watchdog.isArmed());
    }

    void theDurationIsReachedExactlyAndOneNanosecondLessIsNotEnough()
    {
        StreamWatchdog justShort;
        feed(justShort, kFrames - 1);
        justShort.frameReceived(kStabilization - 1);
        QVERIFY(!justShort.isArmed());

        StreamWatchdog exact;
        feed(exact, kFrames - 1);
        exact.frameReceived(kStabilization);
        QVERIFY(exact.isArmed());
    }

    void theFirstFrameCountsAndStartsTheStabilization()
    {
        // The frames are counted from the first one, and so is the duration, wherever it is.
        const int64_t start = 1000 * kStabilization;

        StreamWatchdog watchdog;

        feed(watchdog, kFrames - 1, start);
        QVERIFY(!watchdog.isArmed()); // not enough time yet

        watchdog.frameReceived(start + kStabilization);
        QVERIFY(watchdog.isArmed());
    }

    void itTimesOutOnlyAfterTheTimeoutWithoutFrame()
    {
        const StreamWatchdog watchdog = armed();
        const int64_t last = kStabilization;

        QVERIFY(!watchdog.hasTimedOut(last));
        QVERIFY(!watchdog.hasTimedOut(last + kTimeout - 1));
        QVERIFY(!watchdog.hasTimedOut(last + kTimeout)); // exactly the timeout: not yet
        QVERIFY(watchdog.hasTimedOut(last + kTimeout + 1));
        QVERIFY(watchdog.hasTimedOut(last + 100 * kTimeout));
    }

    void aFrameMovesTheTimeoutAway()
    {
        StreamWatchdog watchdog = armed();
        const int64_t late = kStabilization + kTimeout + 1;

        QVERIFY(watchdog.hasTimedOut(late));

        watchdog.frameReceived(late);

        QVERIFY(!watchdog.hasTimedOut(late));
        QVERIFY(!watchdog.hasTimedOut(late + kTimeout));
        QVERIFY(watchdog.hasTimedOut(late + kTimeout + 1));
        QVERIFY(watchdog.isArmed());
    }

    void aStreamThatStopsWhileStabilizingIsNotReported()
    {
        StreamWatchdog watchdog;

        feed(watchdog, kFrames - 2);

        QVERIFY(!watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(1000 * kTimeout));
    }

    void theAgeIsTheTimeSinceTheLastFrame()
    {
        StreamWatchdog watchdog;

        watchdog.frameReceived(100);
        QCOMPARE(watchdog.frameAgeNs(350), int64_t{250});

        // Also when armed.
        watchdog = armed();
        QCOMPARE(watchdog.frameAgeNs(kStabilization), int64_t{0});
        QCOMPARE(watchdog.frameAgeNs(kStabilization + 1200), int64_t{1200});

        watchdog.frameReceived(kStabilization + 1200);
        QCOMPARE(watchdog.frameAgeNs(kStabilization + 1300), int64_t{100});
    }

    void resetGoesBackToTheStartAndTheStabilizationIsDoneAgain()
    {
        StreamWatchdog watchdog = armed();

        watchdog.reset();

        QVERIFY(!watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(1000 * kTimeout));

        // The old frames do not count: all the frames and the duration are needed again.
        const int64_t start = 10 * kTimeout;

        feed(watchdog, kFrames - 1, start);
        QVERIFY(!watchdog.isArmed());

        watchdog.frameReceived(start + kStabilization);
        QVERIFY(watchdog.isArmed());
    }

    void resetDuringTheStabilizationForgetsTheFramesAlreadyCounted()
    {
        StreamWatchdog watchdog;

        feed(watchdog, kFrames - 1);
        watchdog.reset();

        // With the old frames, this one (long after) would arm it.
        watchdog.frameReceived(10 * kStabilization);
        QVERIFY(!watchdog.isArmed());
    }

    void onceArmedTheFramesOnlyMoveTheLastTime()
    {
        StreamWatchdog watchdog = armed();
        const int64_t last = 100 * kTimeout;

        feed(watchdog, 50, last - 49 * kStep);

        QVERIFY(watchdog.isArmed());
        QVERIFY(!watchdog.hasTimedOut(last + kTimeout));
        QVERIFY(watchdog.hasTimedOut(last + kTimeout + 1));
    }
};

QTEST_GUILESS_MAIN(TestStreamWatchdog)

#include "test_stream_watchdog.moc"
