// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of SnapshotController: what it does with the requests of the windows and with the
// preferences it was given. The writing itself is the job of SnapshotWorker (tested on its own)
// and of Qt: here the files are only looked at to see which preferences were used.

#include <QDir>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "snapshot_controller.hpp"

using namespace fluvel;

namespace
{

constexpr int kImageWidth = 40;
constexpr int kImageHeight = 30;
constexpr int kMaxWaitMs = 20000;

/// Side of the images that take time to encode, and how many times what the queue can hold is sent.
constexpr int kBigSide = 1500;
constexpr int kBurstFactor = 3;

/// A name that the tests use for the files.
const QString kBaseName = QStringLiteral("shot");
const QByteArray kPng = QByteArrayLiteral("png");
const QByteArray kBmp = QByteArrayLiteral("bmp");

/// An image whose pixels are all different, so that it can be told from another.
QImage picture(int seed = 0)
{
    QImage image(kImageWidth, kImageHeight, QImage::Format_RGB32);

    for (int y = 0; y < kImageHeight; ++y)
        for (int x = 0; x < kImageWidth; ++x)
            image.setPixel(x, y, qRgb((x * 5 + seed) % 256, (y * 7) % 256, (x + y + seed) % 256));

    return image;
}

QImage bigPicture()
{
    QImage image(kBigSide, kBigSide, QImage::Format_RGB32);

    for (int y = 0; y < kBigSide; ++y)
        for (int x = 0; x < kBigSide; ++x)
            image.setPixel(x, y, qRgb(x % 256, y % 256, (x * y) % 256));

    return image;
}

QImage maskImage()
{
    QImage mask(kImageWidth, kImageHeight, QImage::Format_Grayscale8);
    mask.fill(0);
    mask.setPixel(1, 1, qRgb(255, 255, 255));

    return mask;
}

} // namespace

class TestSnapshotController : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    SnapshotPreferences preferences() const
    {
        SnapshotPreferences p;
        p.directory = dir_.path();
        p.baseName = kBaseName;
        p.preferredFormat = kPng;
        p.appendTimestamp = false;

        return p;
    }

    QStringList files() const
    {
        return QDir(dir_.path()).entryList({"*"}, QDir::Files, QDir::Name);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());
    }

    void init()
    {
        // An empty folder for each test.
        QDir(dir_.path()).removeRecursively();
        QDir().mkpath(dir_.path());
    }

    //
    // The state of the stream
    //

    void theControllerStartsWithoutStream()
    {
        SnapshotController controller;

        QVERIFY(!controller.isStreaming());
        QVERIFY(!controller.saveMaskWithSnapshot());
    }

    void theStateOfTheStreamIsKeptAndAnnouncedWhenItChanges()
    {
        SnapshotController controller;
        QSignalSpy changed(&controller, &SnapshotController::streamingChanged);

        controller.setStreaming(true);

        QVERIFY(controller.isStreaming());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.at(0).at(0).toBool(), true);

        controller.setStreaming(false);

        QVERIFY(!controller.isStreaming());
        QCOMPARE(changed.count(), 2);
        QCOMPARE(changed.at(1).at(0).toBool(), false);
    }

    void theSameStateOfTheStreamIsNotAnnouncedAgain()
    {
        SnapshotController controller;
        QSignalSpy changed(&controller, &SnapshotController::streamingChanged);

        controller.setStreaming(false);
        QCOMPARE(changed.count(), 0);

        controller.setStreaming(true);
        controller.setStreaming(true);
        QCOMPARE(changed.count(), 1);
    }

    //
    // The request
    //

    void aRequestIsPassedToTheWindowThatShowsTheImage()
    {
        SnapshotController controller;
        QSignalSpy requested(&controller, &SnapshotController::snapshotRequested);

        controller.requestSnapshot();
        controller.requestSnapshot();

        QCOMPARE(requested.count(), 2);
    }

    void aRequestSavesNothingByItself()
    {
        SnapshotController controller;
        controller.setSnapshotPreferences(preferences());

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);

        controller.requestSnapshot();

        QTest::qWait(50);

        QCOMPARE(saved.count(), 0);
        QVERIFY(files().isEmpty());
    }

    //
    // The file
    //

    void theImageIsSavedUnderTheNameOfThePreferences()
    {
        SnapshotController controller;
        controller.setSnapshotPreferences(preferences());

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);
        QSignalSpy errors(&controller, &SnapshotController::snapshotError);

        const QImage image = picture();

        controller.saveSnapshot(image);
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, kMaxWaitMs);

        const QString path = dir_.filePath(kBaseName + ".png");

        QCOMPARE(saved.at(0).at(0).toString(), path);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(QImage(path).convertToFormat(QImage::Format_RGB32), image);
        QCOMPARE(files(), QStringList{kBaseName + ".png"});
    }

    void theFormatOfThePreferencesIsUsed()
    {
        SnapshotController controller;

        SnapshotPreferences p = preferences();
        p.preferredFormat = kBmp;
        controller.setSnapshotPreferences(p);

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);

        controller.saveSnapshot(picture());
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, kMaxWaitMs);

        QCOMPARE(files(), QStringList{kBaseName + ".bmp"});
    }

    void newPreferencesApplyToTheNextSnapshots()
    {
        SnapshotController controller;
        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);

        controller.setSnapshotPreferences(preferences());
        controller.saveSnapshot(picture());
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, kMaxWaitMs);

        SnapshotPreferences other = preferences();
        other.baseName = QStringLiteral("other");
        controller.setSnapshotPreferences(other);

        controller.saveSnapshot(picture());
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 2, kMaxWaitMs);

        QCOMPARE(files(), (QStringList{"other.png", kBaseName + ".png"}));
    }

    void thePreferencesAreCopiedWhenTheSnapshotIsQueued()
    {
        SnapshotController controller;
        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);

        controller.setSnapshotPreferences(preferences());
        controller.saveSnapshot(picture());

        // A change just after the request does not move the file that was asked for.
        SnapshotPreferences other = preferences();
        other.baseName = QStringLiteral("other");
        controller.setSnapshotPreferences(other);

        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, kMaxWaitMs);

        QCOMPARE(files(), QStringList{kBaseName + ".png"});
    }

    //
    // The mask
    //

    void theMaskIsSavedNextToTheImage()
    {
        SnapshotController controller;
        controller.setSnapshotPreferences(preferences());

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);

        controller.saveSnapshot(picture(), maskImage());
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, kMaxWaitMs);

        QCOMPARE(files(), (QStringList{kBaseName + ".png", kBaseName + "_mask.png"}));
    }

    void anImageAloneHasNoMask()
    {
        SnapshotController controller;
        controller.setSnapshotPreferences(preferences());

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);

        controller.saveSnapshot(picture());
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, kMaxWaitMs);

        QCOMPARE(files(), QStringList{kBaseName + ".png"});
    }

    void theControllerTellsWhetherTheMaskIsWanted()
    {
        SnapshotController controller;

        SnapshotPreferences p = preferences();
        p.saveMask = true;
        controller.setSnapshotPreferences(p);

        QVERIFY(controller.saveMaskWithSnapshot());

        p.saveMask = false;
        controller.setSnapshotPreferences(p);

        QVERIFY(!controller.saveMaskWithSnapshot());
    }

    //
    // The errors
    //

    void anImageThatIsNullIsReportedAndNothingIsWritten()
    {
        SnapshotController controller;
        controller.setSnapshotPreferences(preferences());

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);
        QSignalSpy errors(&controller, &SnapshotController::snapshotError);

        controller.saveSnapshot(QImage());

        QCOMPARE(errors.count(), 1);
        QVERIFY(!errors.at(0).at(0).toString().isEmpty());

        controller.saveSnapshot(QImage(), maskImage());

        QCOMPARE(errors.count(), 2);

        QTest::qWait(50);

        QCOMPARE(saved.count(), 0);
        QVERIFY(files().isEmpty());
    }

    void aFolderThatCannotBeWrittenIsReportedByTheWorker()
    {
        SnapshotController controller;

        SnapshotPreferences p = preferences();
        p.directory = dir_.filePath("missing/folder");
        controller.setSnapshotPreferences(p);

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);
        QSignalSpy errors(&controller, &SnapshotController::snapshotError);

        controller.saveSnapshot(picture());
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, kMaxWaitMs);

        QCOMPARE(saved.count(), 0);
    }

    void aFullQueueIsReportedWithoutBlocking()
    {
        SnapshotController controller;
        controller.setSnapshotPreferences(preferences());

        QSignalSpy saved(&controller, &SnapshotController::snapshotSaved);
        QSignalSpy errors(&controller, &SnapshotController::snapshotError);

        // Images that take time to encode, sent faster than the worker writes them: the queue
        // fills up. Every request then ends as a file or as an error.
        const QImage image = bigPicture();
        const int requests = static_cast<int>(SnapshotWorker::kMaxPendingSnapshots) * kBurstFactor;

        for (int i = 0; i < requests; ++i)
            controller.saveSnapshot(image);

        QTRY_COMPARE_WITH_TIMEOUT(saved.count() + errors.count(), requests, kMaxWaitMs);

        QVERIFY(errors.count() > 0);
        QVERIFY(saved.count() > 0);
    }
};

QTEST_MAIN(TestSnapshotController)
#include "test_snapshot_controller.moc"
