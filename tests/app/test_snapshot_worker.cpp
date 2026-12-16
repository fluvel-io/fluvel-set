// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

// Tests of SnapshotWorker: the thread that writes the snapshots of the image and video sessions.
// What is tested is Fluvel's part: the name of the files, the mask that goes with the image, the
// order, the limit of the queue, the errors that are reported and the end of the worker with
// requests waiting. Writing a PNG or a JPEG is Qt's job and is not tested.

#include <QDir>
#include <QImage>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "snapshot_worker.hpp"

#include <memory>

using namespace fluvel;

namespace
{

/// An image whose pixels are all different (a gradient), so that a file can be told from another.
QImage picture(int width = 40, int height = 30, int seed = 0)
{
    QImage image(width, height, QImage::Format_RGB32);

    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            image.setPixel(x, y, qRgb((x * 5 + seed) % 256, (y * 7) % 256, (x + y + seed) % 256));

    return image;
}

/// A black and white mask.
QImage maskImage(int width = 40, int height = 30)
{
    QImage mask(width, height, QImage::Format_Grayscale8);
    mask.fill(0);

    for (int y = 10; y < 20; ++y)
        for (int x = 10; x < 30; ++x)
            mask.setPixel(x, y, qRgb(255, 255, 255));

    return mask;
}

} // namespace

class TestSnapshotWorker : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    SnapshotPreferences preferences(const QString& baseName = QStringLiteral("image")) const
    {
        SnapshotPreferences p;
        p.directory = dir_.path();
        p.baseName = baseName;
        p.preferredFormat = "png";
        p.appendTimestamp = false;

        return p;
    }

    QStringList files(const QString& filter = QStringLiteral("*")) const
    {
        return QDir(dir_.path()).entryList({filter}, QDir::Files, QDir::Name);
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
    // The file
    //

    void theImageIsSavedUnderTheNameOfThePreferences()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);
        QSignalSpy errors(&worker, &SnapshotWorker::snapshotError);

        const QImage image = picture();

        QVERIFY(worker.enqueue(image, preferences()));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 20000);

        const QString path = dir_.filePath("image.png");

        QCOMPARE(saved.at(0).at(0).toString(), path);
        QCOMPARE(errors.count(), 0);

        // PNG is lossless: the file holds the image.
        QCOMPARE(QImage(path).convertToFormat(QImage::Format_RGB32), image);
        QCOMPARE(files(), QStringList{"image.png"});
    }

    void theTimestampIsAddedToTheNameWhenAsked()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        SnapshotPreferences p = preferences(QStringLiteral("shot"));
        p.appendTimestamp = true;

        QVERIFY(worker.enqueue(picture(), p));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 20000);

        const QString name = QFileInfo(saved.at(0).at(0).toString()).fileName();

        QVERIFY2(QRegularExpression(R"(^shot_\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.png$)")
                     .match(name)
                     .hasMatch(),
                 qPrintable(name));
    }

    void theFormatOfThePreferencesIsTheOneOfTheFile_data()
    {
        QTest::addColumn<QByteArray>("format");
        QTest::addColumn<bool>("lossless");

        QTest::newRow("png") << QByteArray("png") << true;
        QTest::newRow("bmp") << QByteArray("bmp") << true;
        QTest::newRow("jpg") << QByteArray("jpg") << false;
    }

    void theFormatOfThePreferencesIsTheOneOfTheFile()
    {
        QFETCH(QByteArray, format);
        QFETCH(bool, lossless);

        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        SnapshotPreferences p = preferences();
        p.preferredFormat = format;

        const QImage image = picture();

        QVERIFY(worker.enqueue(image, p));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 20000);

        const QString path = saved.at(0).at(0).toString();

        QVERIFY(path.endsWith("." + QString::fromLatin1(format)));

        QImage read(path);

        QVERIFY(!read.isNull());
        QCOMPARE(read.size(), image.size());

        if (lossless)
            QCOMPARE(read.convertToFormat(QImage::Format_RGB32), image);
    }

    void anExistingFileIsNeverOverwritten()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        const QImage first = picture(40, 30, 0);
        const QImage second = picture(40, 30, 50);

        QVERIFY(worker.enqueue(first, preferences()));
        QVERIFY(worker.enqueue(second, preferences()));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 2, 20000);

        // The second one has another name, and each file holds its own image.
        QCOMPARE(files(), (QStringList{"image (1).png", "image.png"}));
        QCOMPARE(QImage(dir_.filePath("image.png")).convertToFormat(QImage::Format_RGB32), first);
        QCOMPARE(QImage(dir_.filePath("image (1).png")).convertToFormat(QImage::Format_RGB32),
                 second);
    }

    //
    // The mask
    //

    void theMaskIsSavedNextToTheImageAsALosslessPng()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        // The image is a JPEG: the mask stays a PNG, so that its edges are not blurred.
        SnapshotPreferences p = preferences();
        p.preferredFormat = "jpg";

        const QImage mask = maskImage();

        QVERIFY(worker.enqueue(picture(), p, mask));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 20000);

        QCOMPARE(files(), (QStringList{"image.jpg", "image_mask.png"}));
        QCOMPARE(QImage(dir_.filePath("image_mask.png")).convertToFormat(QImage::Format_Grayscale8),
                 mask);

        // What is told to the user is the image.
        QCOMPARE(saved.at(0).at(0).toString(), dir_.filePath("image.jpg"));
    }

    void noMaskIsSavedWhenThereIsNone()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        QVERIFY(worker.enqueue(picture(), preferences()));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 20000);

        QCOMPARE(files(), QStringList{"image.png"});
    }

    void theMaskOfASecondSnapshotDoesNotOverwriteTheFirstOne()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        QVERIFY(worker.enqueue(picture(), preferences(), maskImage()));
        QVERIFY(worker.enqueue(picture(), preferences(), maskImage()));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 2, 20000);

        QCOMPARE(files(), (QStringList{"image (1).png", "image (1)_mask.png", "image.png",
                                       "image_mask.png"}));
    }

    //
    // Errors
    //

    void aFolderThatDoesNotExistIsReported()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);
        QSignalSpy errors(&worker, &SnapshotWorker::snapshotError);

        SnapshotPreferences p = preferences();
        p.directory = dir_.filePath("missing/folder");

        QVERIFY(worker.enqueue(picture(), p));
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 20000);

        // The message tells which file, and nothing is announced as saved.
        QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("image.png")));
        QCOMPARE(saved.count(), 0);

        // The worker is not broken: the next snapshot is saved.
        QVERIFY(worker.enqueue(picture(), preferences()));
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 20000);
    }

    void aFormatThatCannotBeWrittenIsReported()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);
        QSignalSpy errors(&worker, &SnapshotWorker::snapshotError);

        SnapshotPreferences p = preferences();
        p.preferredFormat = "nosuchformat";

        QVERIFY(worker.enqueue(picture(), p));
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 20000);

        QCOMPARE(saved.count(), 0);
        QVERIFY(files().isEmpty());
    }

    //
    // The queue
    //

    void theSnapshotsAreSavedInTheOrderOfTheRequests()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        for (int i = 0; i < 6; ++i)
            QVERIFY(worker.enqueue(picture(40, 30, i), preferences(QString("shot%1").arg(i))));

        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 6, 20000);

        for (int i = 0; i < 6; ++i)
            QCOMPARE(saved.at(i).at(0).toString(), dir_.filePath(QString("shot%1.png").arg(i)));
    }

    void theQueueHasALimitAndWhatWasAcceptedIsSaved()
    {
        SnapshotWorker worker;
        QSignalSpy saved(&worker, &SnapshotWorker::snapshotSaved);

        // Large images, so that writing one takes longer than queuing all the others.
        const QImage large = picture(1500, 1500);

        int accepted = 0;
        int refused = 0;

        for (int i = 0; i < 40; ++i)
        {
            if (worker.enqueue(large, preferences(QString("big%1").arg(i))))
                ++accepted;
            else
                ++refused;
        }

        // The first requests are accepted (the queue holds SnapshotWorker::kMaxPendingSnapshots
        // of them, and the worker has already taken one), the others are refused at once.
        QVERIFY(accepted >= static_cast<int>(SnapshotWorker::kMaxPendingSnapshots));
        QVERIFY(refused > 0);

        // Every accepted request is saved.
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), accepted, 60000);
        QCOMPARE(files().size(), accepted);
    }

    void theWorkerSavesWhatWaitsBeforeItEnds()
    {
        const QImage large = picture(800, 800);

        {
            SnapshotWorker worker;

            for (int i = 0; i < 5; ++i)
                QVERIFY(worker.enqueue(large, preferences(QString("late%1").arg(i))));

            // The destructor does not drop the requests: it saves them, then ends.
        }

        QCOMPARE(files().size(), 5);
    }

    void theWorkerCanBeDestroyedWithoutAnyRequest()
    {
        for (int i = 0; i < 10; ++i)
            SnapshotWorker worker;
    }
};

QTEST_GUILESS_MAIN(TestSnapshotWorker)

#include "test_snapshot_worker.moc"
