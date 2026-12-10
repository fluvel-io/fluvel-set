// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_controller.hpp"
#include "volume_loader.hpp"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace fluvel;

namespace
{

/// A ball of value 200 on a background of 20, in a volume of w x h x d voxels.
std::shared_ptr<const AnyVolume> ball(int w, int h, int d)
{
    fluvel_ip::VolumeOwner<std::uint8_t> v(w, h, d, 20);

    for (int z = 0; z < d; ++z)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const double dx = x - w / 2.0;
                const double dy = y - h / 2.0;
                const double dz = z - d / 2.0;

                if (dx * dx + dy * dy + dz * dz < 0.09 * w * w)
                    v.at(x, y, z) = 200;
            }

    return std::make_shared<const AnyVolume>(std::move(v));
}

/// Writes a NRRD of uint8 voxels (value x + y + z), with or without an orientation and a spacing.
void writeNrrd(const QString& path, int w, int h, int d, bool withGeometry)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));

    QByteArray header = "NRRD0004\ntype: uint8\ndimension: 3\nsizes: " + QByteArray::number(w) +
                        " " + QByteArray::number(h) + " " + QByteArray::number(d) +
                        "\nencoding: raw\n";

    if (withGeometry)
        header += "space: left-posterior-superior\n"
                  "space directions: (0.5,0,0) (0,0.5,0) (0,0,2)\n"
                  "space origin: (1,2,3)\n";

    file.write(header + "\n");

    QByteArray voxels;
    for (int z = 0; z < d; ++z)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                voxels.append(static_cast<char>((x + y + z) & 0xFF));

    file.write(voxels);
}

bool sameOrientation(const VolumeOrientation& a, const VolumeOrientation& b)
{
    return a.xToRight == b.xToRight && a.yToAnterior == b.yToAnterior &&
           a.zToSuperior == b.zToSuperior;
}

} // namespace

class TestVolumeController : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());

        // The stores of the controller write next to the settings: here, in the temporary folder.
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_.filePath("settings"));
        QCoreApplication::setOrganizationName(QStringLiteral("fluvel-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("test_volume_controller"));
    }

    // --- Loading ---

    void loadAFile()
    {
        const QString path = dir_.filePath("geometry.nrrd");
        writeNrrd(path, 12, 10, 8, true);

        VolumeController c({});
        QStringList events;
        connect(&c, &VolumeController::loadingStarted, this,
                [&]
                {
                    events << "started";
                });
        connect(&c, &VolumeController::volumeOpened, this,
                [&]
                {
                    events << "opened";
                });
        connect(&c, &VolumeController::loadingFinished, this,
                [&](bool ok)
                {
                    events << (ok ? "finished ok" : "finished no");
                });
        connect(&c, &VolumeController::errorOccurred, this,
                [&]
                {
                    events << "error";
                });

        c.loadVolumeFile(path);
        QVERIFY(c.isLoading());
        QTRY_VERIFY(!c.isLoading());

        QCOMPARE(events, (QStringList{"started", "opened", "finished ok"}));
        QCOMPARE(c.volume()->width(), 12);
        QCOMPARE(c.volume()->depth(), 8);
        QCOMPARE(c.sourceName(), QStringLiteral("geometry.nrrd"));

        // The file gives its orientation and its spacing.
        QVERIFY(c.fileOrientation().has_value());
        QVERIFY(c.fileSpacing().has_value());
        QCOMPARE(c.volume()->spacing().z, 2.0);
        QVERIFY(c.geometry().origin.has_value());
    }

    void errorComesAfterTheEnd()
    {
        VolumeController c({});
        QStringList events;
        connect(&c, &VolumeController::loadingStarted, this,
                [&]
                {
                    events << "started";
                });
        connect(&c, &VolumeController::loadingFinished, this,
                [&](bool ok)
                {
                    events << (ok ? "finished ok" : "finished no");
                });
        connect(&c, &VolumeController::errorOccurred, this,
                [&]
                {
                    events << "error";
                });

        const auto before = c.volume();
        c.loadVolumeFile(dir_.filePath("missing.nrrd"));

        QTRY_VERIFY(!c.isLoading());
        QCOMPARE(events, (QStringList{"started", "finished no", "error"}));
        QCOMPARE(c.volume(), before);
    }

    void cancelKeepsTheVolume()
    {
        const QString path = dir_.filePath("cancel.nrrd");
        writeNrrd(path, 64, 64, 64, false);

        VolumeController c({});
        c.setVolume(ball(16, 16, 16), {}, QStringLiteral("ball"));
        const auto before = c.volume();

        QSignalSpy finished(&c, &VolumeController::loadingFinished);
        QSignalSpy errors(&c, &VolumeController::errorOccurred);

        // Cancelled at once: the reading stops at its first slice.
        c.loadVolumeFile(path);
        c.cancelLoading();

        QVERIFY(finished.wait());
        QCOMPARE(finished.at(0).at(0).toBool(), false);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(c.volume(), before);
    }

    void oneLoadingAtATime()
    {
        const QString path = dir_.filePath("once.nrrd");
        writeNrrd(path, 12, 10, 8, false);

        VolumeController c({});
        QSignalSpy started(&c, &VolumeController::loadingStarted);

        c.loadVolumeFile(path);
        c.loadVolumeFile(path);

        QTRY_VERIFY(!c.isLoading());
        QCOMPARE(started.count(), 1);
    }

    void folderOfImages()
    {
        const QString folder = dir_.filePath("images");
        QVERIFY(QDir().mkpath(folder));

        for (int i = 0; i < 5; ++i)
        {
            QImage image(16, 12, QImage::Format_Grayscale8);
            image.fill(i * 40);
            QVERIFY(image.save(QStringLiteral("%1/slice%2.png").arg(folder).arg(i)));
        }

        VolumeController c({});
        QSignalSpy finished(&c, &VolumeController::loadingFinished);

        c.loadFolder(folder, {});

        QVERIFY(finished.wait());
        QCOMPARE(finished.at(0).at(0).toBool(), true);
        QCOMPARE(c.volume()->width(), 16);
        QCOMPARE(c.volume()->depth(), 5);
    }

    void rawParametersAreRemembered()
    {
        const QString path = dir_.filePath("voxels.raw");
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArray(8 * 6 * 4, '\x10'));
        }

        volume_loader::RawParameters p;
        p.width = 8;
        p.height = 6;
        p.depth = 4;
        p.type = VoxelType::UInt8;
        p.spacing = {0.5, 0.5, 3.0};

        VolumeController c({});
        QSignalSpy finished(&c, &VolumeController::loadingFinished);

        QVERIFY(!c.previousRawParameters(path).has_value());

        c.loadRawVolume(path, p);
        QVERIFY(finished.wait());

        const auto kept = c.previousRawParameters(path);
        QVERIFY(kept.has_value());
        QCOMPARE(kept->depth, 4);
        QCOMPARE(kept->spacing.z, 3.0);
        QCOMPARE(c.volume()->spacing().z, 3.0);
    }

    // --- Orientation and spacing chosen by the user ---

    void choiceIsRememberedForAFile()
    {
        const QString path = dir_.filePath("chosen.nrrd");
        writeNrrd(path, 12, 10, 8, false);

        VolumeController c({});
        QSignalSpy finished(&c, &VolumeController::loadingFinished);

        c.loadVolumeFile(path);
        QVERIFY(finished.wait());

        // A file: what is chosen for it will be remembered.
        QVERIFY(c.orientationRemembered());

        const VolumeOrientation chosen{true, true, true};
        c.setOrientation(chosen);
        c.setSpacing({0.7, 0.7, 1.5});

        // Opened again: with what was chosen, not what the file gives.
        VolumeController again({});
        QSignalSpy finishedAgain(&again, &VolumeController::loadingFinished);

        again.loadVolumeFile(path);
        QVERIFY(finishedAgain.wait());

        QVERIFY(sameOrientation(again.geometry().orientation, chosen));
        QCOMPARE(again.volume()->spacing().z, 1.5);
    }

    void dicomChoiceIsNeverRemembered()
    {
#ifndef FLUVEL_ENABLE_DICOM
        QSKIP("Built without DICOM.");
#else
        const QString folder = QStringLiteral(FLUVEL_TEST_DICOM_DIR "/mr_sagittal_explicit_int16");

        VolumeController c({});
        QSignalSpy finished(&c, &VolumeController::loadingFinished);

        c.loadFolder(folder, {});
        QVERIFY(finished.wait(20000));
        QCOMPARE(finished.at(0).at(0).toBool(), true);

        const VolumeOrientation fromFile = c.geometry().orientation;
        VolumeOrientation chosen = fromFile;
        chosen.xToRight = !chosen.xToRight;

        // Applied to the session...
        c.setOrientation(chosen);
        QVERIFY(sameOrientation(c.geometry().orientation, chosen));

        // ...but the series opens with its own orientation again.
        VolumeController again({});
        QSignalSpy finishedAgain(&again, &VolumeController::loadingFinished);

        again.loadFolder(folder, {});
        QVERIFY(finishedAgain.wait(20000));
        QVERIFY(sameOrientation(again.geometry().orientation, fromFile));
        QVERIFY(!again.orientationRemembered());
#endif
    }

    // --- Export ---

    void exportAtTheEndOfARun()
    {
        VolumeController c({});
        c.setVolume(ball(32, 28, 24), {}, QStringLiteral("ball"));

        // The boundaries and the inside of the initial contour come one after the other.
        QTRY_VERIFY_WITH_TIMEOUT(c.hasSegmentation() && c.inside(), 20000);

        const VolumeInside initial = c.inside();

        // Run to the end: the worker starts again from the initial contour, the export is the
        // one of the end.
        c.converge();
        QTRY_VERIFY_WITH_TIMEOUT(c.inside() != initial, 60000);
        const VolumeInside atEnd = c.inside();

        QSignalSpy exported(&c, &VolumeController::maskExported);
        const QString path = dir_.filePath("end.nrrd");

        c.exportMask(path, volume_formats::FileFormat::Nrrd);
        QVERIFY(c.isExporting());
        QVERIFY(exported.wait(20000));
        QCOMPARE(exported.at(0).at(1).toString(), QString());
        QVERIFY(!c.isExporting());

        const auto read = volume_loader::loadNrrd(path);
        QVERIFY(read.ok());

        std::vector<std::uint8_t> voxels;
        read.volume->visit(
            [&](const auto& view)
            {
                for (int z = 0; z < view.depth(); ++z)
                    for (int y = 0; y < view.height(); ++y)
                        for (int x = 0; x < view.width(); ++x)
                            voxels.push_back(view.at(x, y, z) ? 1 : 0);
            });

        QCOMPARE(voxels, atEnd->voxels);
    }

    void exportOfAReplacedVolumeIsRefused()
    {
        VolumeController c({});
        c.setVolume(ball(32, 28, 24), {}, QStringLiteral("ball"));
        QTRY_VERIFY_WITH_TIMEOUT(c.hasSegmentation(), 20000);

        QSignalSpy exported(&c, &VolumeController::maskExported);
        const QString path = dir_.filePath("stale.nrrd");

        c.exportMask(path, volume_formats::FileFormat::Nrrd);
        c.setVolume(ball(20, 20, 20), {}, QStringLiteral("other"));

        QVERIFY(exported.wait(20000));
        QVERIFY(!exported.at(0).at(1).toString().isEmpty());
        QVERIFY(!QFile::exists(path));
    }

private:
    QTemporaryDir dir_;
};

QTEST_GUILESS_MAIN(TestVolumeController)

#include "test_volume_controller.moc"
