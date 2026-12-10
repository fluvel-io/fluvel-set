// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "per_file_store.hpp"

#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

using fluvel::PerFileStore;

class TestPerFileStore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("fluvel-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("test_per_file_store"));
        QVERIFY(dir_.isValid());
    }

    void keyIsAHashOfTheIdentity()
    {
        const QString key = PerFileStore::keyOf("/data/head.raw|1234");

        QCOMPARE(key.size(), 40);
        QCOMPARE(PerFileStore::keyOf("/data/head.raw|1234"), key);
        QVERIFY(PerFileStore::keyOf("/data/head.raw|1235") != key);
        QVERIFY(!key.contains(QLatin1String("head")));
        QVERIFY(PerFileStore::keyOf({}).isEmpty());
    }

    void pathIsNextToTheSettings()
    {
        const QString path = PerFileStore::pathInSettingsDirectory(QStringLiteral("some.ini"));

        QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("some.ini"));
        QCOMPARE(QFileInfo(path).absolutePath(), QFileInfo(QSettings().fileName()).absolutePath());
    }

    void writtenValuesAreReadBack()
    {
        const QString path = file();
        const PerFileStore store(path, 10);
        const QString key = PerFileStore::keyOf("a");

        store.write(key, {{"width", 12}, {"name", "x"}});

        const QVariantMap values = store.read(key);

        QCOMPARE(values.size(), 2);
        QCOMPARE(values.value("width").toInt(), 12);
        QCOMPARE(values.value("name").toString(), QStringLiteral("x"));

        // The date of the write is kept, but is not a value of the entry.
        QVERIFY(!values.contains("last_seen"));
        QVERIFY(QSettings(path, QSettings::IniFormat).contains(key + "/last_seen"));
    }

    void writeKeepsTheOtherValues()
    {
        const PerFileStore store(file(), 10);
        const QString key = PerFileStore::keyOf("a");

        store.write(key, {{"width", 12}, {"name", "x"}});
        store.write(key, {{"width", 20}, {"window_low", 3.5}});

        const QVariantMap values = store.read(key);

        QCOMPARE(values.value("width").toInt(), 20);
        QCOMPARE(values.value("name").toString(), QStringLiteral("x"));
        QCOMPARE(values.value("window_low").toDouble(), 3.5);
    }

    void unknownEntryIsEmpty()
    {
        const PerFileStore store(file(), 10);

        QVERIFY(store.read(PerFileStore::keyOf("unknown")).isEmpty());
    }

    void emptyKeyDoesNothing()
    {
        const QString path = file();
        const PerFileStore store(path, 10);

        store.write({}, {{"width", 12}});
        store.remove({}, {"width"});
        store.removeEntry({});

        QVERIFY(store.read({}).isEmpty());
        QVERIFY(QSettings(path, QSettings::IniFormat).allKeys().isEmpty());
    }

    void removingTheLastValuesRemovesTheEntry()
    {
        const QString path = file();
        const PerFileStore store(path, 10);
        const QString key = PerFileStore::keyOf("a");

        store.write(key, {{"x", 1}, {"y", 2}, {"z", 3}});
        store.remove(key, {"x", "y"});

        QCOMPARE(store.read(key), (QVariantMap{{"z", 3}}));

        store.remove(key, {"z"});

        QVERIFY(store.read(key).isEmpty());
        QVERIFY(QSettings(path, QSettings::IniFormat).childGroups().isEmpty());
    }

    void removeEntry()
    {
        const PerFileStore store(file(), 10);
        const QString a = PerFileStore::keyOf("a");
        const QString b = PerFileStore::keyOf("b");

        store.write(a, {{"x", 1}});
        store.write(b, {{"x", 2}});
        store.removeEntry(a);

        QVERIFY(store.read(a).isEmpty());
        QCOMPARE(store.read(b).value("x").toInt(), 2);
    }

    void oldestEntriesAreDropped()
    {
        const QString path = file();

        // Three entries written at known dates.
        {
            QSettings settings(path, QSettings::IniFormat);
            settings.setValue("old/x", 1);
            settings.setValue("old/last_seen", 100);
            settings.setValue("middle/x", 2);
            settings.setValue("middle/last_seen", 200);
            settings.setValue("recent/x", 3);
            settings.setValue("recent/last_seen", 300);
        }

        const PerFileStore store(path, 3);
        store.write(QStringLiteral("new"), {{"x", 4}});

        QStringList groups = QSettings(path, QSettings::IniFormat).childGroups();
        groups.sort();

        QCOMPARE(groups, (QStringList{"middle", "new", "recent"}));
    }

private:
    /// A new INI file for each test.
    QString file()
    {
        return dir_.filePath(QStringLiteral("store_%1.ini").arg(++count_));
    }

    QTemporaryDir dir_;
    int count_{0};
};

QTEST_GUILESS_MAIN(TestPerFileStore)

#include "test_per_file_store.moc"
