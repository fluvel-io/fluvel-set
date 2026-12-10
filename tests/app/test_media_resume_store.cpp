// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "media_resume_store.hpp"

#include <QDateTime>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using fluvel::MediaResumeStore;

class TestMediaResumeStore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());
    }

    void worthResuming()
    {
        QVERIFY(!MediaResumeStore::isWorthResuming(1'000, 60'000));  // near the start
        QVERIFY(MediaResumeStore::isWorthResuming(30'000, 60'000));  // in the middle
        QVERIFY(!MediaResumeStore::isWorthResuming(58'000, 60'000)); // near the end
        QVERIFY(!MediaResumeStore::isWorthResuming(30'000, 0));      // no duration
    }

    void positionIsResumedSlightlyBefore()
    {
        const MediaResumeStore store(ini());
        const QUrl url = QUrl::fromLocalFile(makeFile(QStringLiteral("clip.mp4")));

        store.save(url, 30'000, 60'000);

        QCOMPARE(store.positionFor(url, 60'000), qint64(30'000 - MediaResumeStore::kRewindMs));
    }

    void anotherDurationIsAnotherMedia()
    {
        const MediaResumeStore store(ini());
        const QUrl url = QUrl::fromLocalFile(makeFile(QStringLiteral("clip.mp4")));

        store.save(url, 30'000, 60'000);

        QVERIFY(store.positionFor(url, 60'500).has_value());
        QVERIFY(!store.positionFor(url, 90'000).has_value());
    }

    void modifiedFileIsNotResumed()
    {
        const MediaResumeStore store(ini());
        const QString path = makeFile(QStringLiteral("modified.mp4"));
        const QUrl url = QUrl::fromLocalFile(path);

        store.save(url, 30'000, 60'000);

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-3600),
                                 QFileDevice::FileModificationTime));
        file.close();

        QVERIFY(!store.positionFor(url, 60'000).has_value());
    }

    void positionNearTheEndForgetsTheMedia()
    {
        const MediaResumeStore store(ini());
        const QUrl url = QUrl::fromLocalFile(makeFile(QStringLiteral("end.mp4")));

        store.save(url, 30'000, 60'000);
        store.save(url, 59'000, 60'000);

        QVERIFY(!store.positionFor(url, 60'000).has_value());
    }

    void forget()
    {
        const MediaResumeStore store(ini());
        const QUrl url = QUrl::fromLocalFile(makeFile(QStringLiteral("forget.mp4")));

        store.save(url, 30'000, 60'000);
        store.forget(url);

        QVERIFY(!store.positionFor(url, 60'000).has_value());
    }

    void credentialsAreNotPartOfAStream()
    {
        const MediaResumeStore store(ini());

        store.save(QUrl(QStringLiteral("https://user:secret@example.org/video.mp4")), 30'000,
                   60'000);

        QVERIFY(store.positionFor(QUrl(QStringLiteral("https://example.org/video.mp4")), 60'000)
                    .has_value());
    }

private:
    QString ini()
    {
        return dir_.filePath(QStringLiteral("store_%1.ini").arg(++count_));
    }

    QString makeFile(const QString& name)
    {
        const QString path = dir_.filePath(name);
        QFile file(path);

        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write(QByteArray(1000, '\0'));

        return path;
    }

    QTemporaryDir dir_;
    int count_{0};
};

QTEST_GUILESS_MAIN(TestMediaResumeStore)

#include "test_media_resume_store.moc"
