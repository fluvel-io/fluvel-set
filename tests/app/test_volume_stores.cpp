// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "per_file_store.hpp"
#include "raw_volume_store.hpp"
#include "volume_geometry_store.hpp"
#include "volume_store_fields.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

using namespace fluvel;
namespace fields = fluvel::volume_store_fields;

namespace
{

bool sameOrientation(const VolumeOrientation& a, const VolumeOrientation& b)
{
    return a.xToRight == b.xToRight && a.yToAnterior == b.yToAnterior &&
           a.zToSuperior == b.zToSuperior;
}

/// The key of a file as the stores make it (path and size), to write entries by hand.
QString fileKey(const QString& path)
{
    const QFileInfo info(path);

    return PerFileStore::keyOf(info.canonicalFilePath().toUtf8() + '|' +
                               QByteArray::number(info.size()));
}

} // namespace

class TestVolumeStores : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());
    }

    // --- Fields ---

    void orientationRoundTrip()
    {
        QVariantMap values;
        fields::writeOrientation(values, {true, false, true});

        const auto orientation = fields::readOrientation(values);

        QVERIFY(orientation.has_value());
        QVERIFY(sameOrientation(*orientation, {true, false, true}));
        QVERIFY(!fields::readOrientation({}).has_value());

        for (const QString& name : fields::orientationNames())
            QVERIFY(values.contains(name));
    }

    void spacingRoundTrip()
    {
        QVariantMap values;
        fields::writeSpacing(values, {0.5, 0.75, 2.0});

        QVERIFY(fields::hasSpacing(values));
        QVERIFY(*fields::readSpacing(values) == (fluvel_ip::VoxelSpacing{0.5, 0.75, 2.0}));
        QVERIFY(!fields::hasSpacing({}));
        QVERIFY(!fields::readSpacing({}).has_value());

        for (const QString& name : fields::spacingNames())
            QVERIFY(values.contains(name));
    }

    void spacingThatMeansNothingIsRejected_data()
    {
        QTest::addColumn<QVariant>("y");

        QTest::newRow("negative") << QVariant("-1");
        QTest::newRow("zero") << QVariant("0");
        QTest::newRow("not a number") << QVariant("abc");
        QTest::newRow("nan") << QVariant("nan");
        QTest::newRow("infinite") << QVariant("inf");
        QTest::newRow("missing") << QVariant();
    }

    void spacingThatMeansNothingIsRejected()
    {
        QFETCH(QVariant, y);

        QVariantMap values{{"spacing_x", "1"}, {"spacing_z", "1"}};

        if (y.isValid())
            values.insert("spacing_y", y);

        QVERIFY(fields::hasSpacing(values));
        QVERIFY(!fields::readSpacing(values).has_value());
    }

    // --- RawVolumeStore ---

    void rawParametersRoundTrip()
    {
        const RawVolumeStore store(ini());
        const QString raw = makeFile(QStringLiteral("head.raw"), 100);

        volume_loader::RawParameters p;
        p.width = 4;
        p.height = 5;
        p.depth = 2;
        p.headerBytes = 60;
        p.type = VoxelType::Int16;
        p.bigEndian = true;
        p.orientation = {true, true, false};
        p.spacing = {0.5, 0.5, 1.25};

        store.save(raw, p);

        const auto read = store.parametersFor(raw);

        QVERIFY(read.has_value());
        QCOMPARE(read->width, 4);
        QCOMPARE(read->height, 5);
        QCOMPARE(read->depth, 2);
        QCOMPARE(read->headerBytes, 60);
        QCOMPARE(read->type, VoxelType::Int16);
        QCOMPARE(read->bigEndian, true);
        QVERIFY(sameOrientation(read->orientation, {true, true, false}));
        QVERIFY(read->spacing == (fluvel_ip::VoxelSpacing{0.5, 0.5, 1.25}));
    }

    void rawUnknownOrChangedFile()
    {
        const RawVolumeStore store(ini());
        const QString raw = makeFile(QStringLiteral("changed.raw"), 100);

        QVERIFY(!store.parametersFor(raw).has_value());
        QVERIFY(!store.parametersFor(dir_.filePath(QStringLiteral("missing.raw"))).has_value());

        volume_loader::RawParameters p;
        p.width = p.height = p.depth = 2;
        store.save(raw, p);
        QVERIFY(store.parametersFor(raw).has_value());

        // Another size: another file for the store.
        makeFile(QStringLiteral("changed.raw"), 120);
        QVERIFY(!store.parametersFor(raw).has_value());
    }

    void rawEntryWrittenBeforeOrientationAndSpacing()
    {
        // An entry of a version that kept neither the orientation nor the spacing.
        const QString path = ini();
        const QString raw = makeFile(QStringLiteral("old.raw"), 64);
        {
            QSettings settings(path, QSettings::IniFormat);
            const QString key = fileKey(raw) + "/";
            settings.setValue(key + "width", 4);
            settings.setValue(key + "height", 4);
            settings.setValue(key + "depth", 4);
            settings.setValue(key + "header_bytes", 0);
            settings.setValue(key + "type", "uint8");
            settings.setValue(key + "big_endian", false);
            settings.setValue(key + "last_seen", 1000);
        }

        const auto read = RawVolumeStore(path).parametersFor(raw);

        QVERIFY(read.has_value());
        QVERIFY(sameOrientation(read->orientation, VolumeOrientation{}));
        QVERIFY(read->spacing == (fluvel_ip::VoxelSpacing{1.0, 1.0, 1.0}));
    }

    void rawEntryEditedByHandIsRejected_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QVariant>("value");

        QTest::newRow("width zero") << "width" << QVariant(0);
        QTest::newRow("width too large") << "width" << QVariant(70000);
        QTest::newRow("negative header") << "header_bytes" << QVariant(-1);
        QTest::newRow("unknown type") << "type" << QVariant("uint64");
        QTest::newRow("bad spacing") << "spacing_z" << QVariant("-2");
    }

    void rawEntryEditedByHandIsRejected()
    {
        QFETCH(QString, name);
        QFETCH(QVariant, value);

        const QString path = ini();
        const QString raw = makeFile(QStringLiteral("edited.raw"), 64);

        volume_loader::RawParameters p;
        p.width = p.height = p.depth = 4;
        RawVolumeStore(path).save(raw, p);

        QSettings(path, QSettings::IniFormat).setValue(fileKey(raw) + "/" + name, value);

        QVERIFY(!RawVolumeStore(path).parametersFor(raw).has_value());
    }

    // --- VolumeGeometryStore ---

    void geometryPartsAreIndependent()
    {
        const QString path = ini();
        const VolumeGeometryStore store(path);
        const QString file = makeFile(QStringLiteral("head.nrrd"), 300);

        QVERIFY(!store.entryFor(file).orientation.has_value());
        QVERIFY(!store.entryFor(file).spacing.has_value());

        store.saveOrientation(file, {true, true, true});

        QVERIFY(store.entryFor(file).orientation.has_value());
        QVERIFY(!store.entryFor(file).spacing.has_value());

        store.saveSpacing(file, {1.0, 1.0, 2.5});

        auto entry = store.entryFor(file);
        QVERIFY(sameOrientation(*entry.orientation, {true, true, true}));
        QVERIFY(*entry.spacing == (fluvel_ip::VoxelSpacing{1.0, 1.0, 2.5}));

        // Forgetting one keeps the other.
        store.forgetOrientation(file);
        entry = store.entryFor(file);
        QVERIFY(!entry.orientation.has_value());
        QVERIFY(entry.spacing.has_value());

        // Forgetting both leaves nothing in the file.
        store.forgetSpacing(file);
        QVERIFY(!store.entryFor(file).spacing.has_value());
        QVERIFY(QSettings(path, QSettings::IniFormat).childGroups().isEmpty());
    }

    void geometryOfAFolder()
    {
        const VolumeGeometryStore store(ini());
        const QString folder = dir_.filePath(QStringLiteral("series"));
        QVERIFY(QDir().mkpath(folder));

        store.saveSpacing(folder, {0.8, 0.8, 3.0});

        QVERIFY(*store.entryFor(folder).spacing == (fluvel_ip::VoxelSpacing{0.8, 0.8, 3.0}));
    }

    void geometryOfAMissingFileIsNotKept()
    {
        const QString path = ini();
        const VolumeGeometryStore store(path);
        const QString missing = dir_.filePath(QStringLiteral("missing.nrrd"));

        store.saveOrientation(missing, {true, true, true});

        QVERIFY(!store.entryFor(missing).orientation.has_value());
        QVERIFY(QSettings(path, QSettings::IniFormat).allKeys().isEmpty());
    }

private:
    /// A new INI file for each call.
    QString ini()
    {
        return dir_.filePath(QStringLiteral("store_%1.ini").arg(++count_));
    }

    /// A file of the given size in the temporary folder (replaced if it exists).
    QString makeFile(const QString& name, int size)
    {
        const QString path = dir_.filePath(name);
        QFile file(path);

        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return {};

        file.write(QByteArray(size, '\0'));

        return path;
    }

    QTemporaryDir dir_;
    int count_{0};
};

QTEST_GUILESS_MAIN(TestVolumeStores)

#include "test_volume_stores.moc"
