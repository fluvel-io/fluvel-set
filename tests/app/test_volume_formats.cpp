// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "dicom_loader.hpp"
#include "volume_loader.hpp"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

#ifdef FLUVEL_HAS_ZLIB
#include <zlib.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace fluvel;

namespace
{

/// The sample volume, in each format that has no DICOM: 130 x 256 x 256 voxels of 1.3 x 1 x 1 mm.
constexpr int kWidth = 130;
constexpr int kHeight = 256;
constexpr int kDepth = 256;

QString formatFile(const char* name)
{
    return QStringLiteral(FLUVEL_TEST_FORMATS_DIR "/") + QLatin1String(name);
}

QString dicomPath(const char* name)
{
    return QStringLiteral(FLUVEL_TEST_DICOM_DIR "/") + QLatin1String(name);
}

constexpr bool kHasZlib =
#ifdef FLUVEL_HAS_ZLIB
    true;
#else
    false;
#endif

/// The first voxel where two volumes of the same size differ (-1 when they are the same), seen
/// through @p expected: the value that a voxel of @p reference must have in @p other.
template <typename Expected>
QString firstDifference(const AnyVolume& reference, const AnyVolume& other, Expected expected)
{
    for (int z = 0; z < reference.depth(); ++z)
        for (int y = 0; y < reference.height(); ++y)
            for (int x = 0; x < reference.width(); ++x)
            {
                const double want = expected(reference.valueAt(x, y, z));
                const double got = other.valueAt(x, y, z);

                if (want != got)
                {
                    return QStringLiteral("(%1, %2, %3): %4 instead of %5")
                        .arg(x)
                        .arg(y)
                        .arg(z)
                        .arg(got)
                        .arg(want);
                }
            }

    return {};
}

QString firstDifference(const AnyVolume& reference, const AnyVolume& other)
{
    return firstDifference(reference, other,
                           [](double v)
                           {
                               return v;
                           });
}

bool sameSize(const AnyVolume& a, const AnyVolume& b)
{
    return a.width() == b.width() && a.height() == b.height() && a.depth() == b.depth();
}

/// Writes a file, and returns its path.
QString writeFile(const QDir& dir, const QString& name, const QByteArray& bytes)
{
    const QString path = dir.filePath(name);

    QFile file(path);

    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        qFatal("Cannot write %s", qPrintable(path));

    return path;
}

//
// NIfTI-1 files, written here: the repository has no sample file of this format.
//

template <typename T>
void put(QByteArray& bytes, int offset, T value)
{
    qToLittleEndian(value, bytes.data() + offset);
}

struct NiftiSpec
{
    int width{4};
    int height{3};
    int depth{2};

    qint16 datatype{4}; ///< 2: uint8, 4: int16, 16: float32, 64: float64.
    qint16 bitpix{16};

    float pixdim[3]{1.5F, 2.0F, 3.0F}; ///< Millimeters.

    float slope{0.0F}; ///< 0: no scaling.
    float intercept{0.0F};

    /// The three rows of the sform (0 = no sform); nothing is written when empty.
    std::array<std::array<float, 4>, 3> sform{};
    bool hasSform{false};
};

/// A NIfTI-1 file made of the header, the 4 bytes of "no extension" and the voxels.
QByteArray niftiFile(const NiftiSpec& spec, const QByteArray& voxels)
{
    QByteArray bytes(352, '\0');

    put<qint32>(bytes, 0, 348); // sizeof_hdr

    put<qint16>(bytes, 40, 3); // dim[0]: three dimensions
    put<qint16>(bytes, 42, static_cast<qint16>(spec.width));
    put<qint16>(bytes, 44, static_cast<qint16>(spec.height));
    put<qint16>(bytes, 46, static_cast<qint16>(spec.depth));
    put<qint16>(bytes, 48, 1);
    put<qint16>(bytes, 50, 1);
    put<qint16>(bytes, 52, 1);
    put<qint16>(bytes, 54, 1);

    put<qint16>(bytes, 70, spec.datatype);
    put<qint16>(bytes, 72, spec.bitpix);

    // pixdim[0] is the sign of the qform, pixdim[1..3] the spacing.
    put<float>(bytes, 76, 1.0F);
    put<float>(bytes, 80, spec.pixdim[0]);
    put<float>(bytes, 84, spec.pixdim[1]);
    put<float>(bytes, 88, spec.pixdim[2]);

    put<float>(bytes, 108, 352.0F); // vox_offset
    put<float>(bytes, 112, spec.slope);
    put<float>(bytes, 116, spec.intercept);

    bytes[123] = 2; // xyzt_units: millimeters

    if (spec.hasSform)
    {
        put<qint16>(bytes, 254, 1); // sform_code: scanner anatomical

        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 4; ++column)
                put<float>(bytes, 280 + 16 * row + 4 * column,
                           spec.sform[static_cast<std::size_t>(row)]
                                     [static_cast<std::size_t>(column)]);
    }

    std::memcpy(bytes.data() + 344, "n+1", 4);

    return bytes + voxels;
}

/// Voxels of the value x + 10 y + 100 z, in the type of the file.
template <typename T>
QByteArray ramp(int width, int height, int depth)
{
    QByteArray bytes;

    for (int z = 0; z < depth; ++z)
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                QByteArray one(static_cast<int>(sizeof(T)), '\0');

                put<T>(one, 0, static_cast<T>(x + 10 * y + 100 * z));

                bytes += one;
            }

    return bytes;
}

/// Loads the first series of a folder of the DICOM sample data.
volume_loader::Result loadSeriesOf(const char* folder)
{
    const auto scan = dicom_loader::scanFolder(dicomPath(folder));

    if (scan.series.empty())
    {
        volume_loader::Result none;
        none.error = QStringLiteral("No series in %1: %2").arg(QLatin1String(folder), scan.error);

        return none;
    }

    return dicom_loader::loadSeries(scan.series.front());
}

/// The files of a folder of the DICOM sample data, by name.
QStringList filesOf(const char* folder)
{
    QDir dir(dicomPath(folder));

    QStringList files;

    for (const QString& name : dir.entryList(QDir::Files, QDir::Name))
        files << dir.filePath(name);

    return files;
}

#ifdef FLUVEL_HAS_ZLIB
/// The bytes as a gzip file.
QByteArray gzip(const QDir& dir, const QByteArray& bytes)
{
    const QString path = dir.filePath(QStringLiteral("tmp.gz"));

    gzFile file = gzopen(qPrintable(path), "wb");

    if (file == nullptr || gzwrite(file, bytes.constData(), static_cast<unsigned>(bytes.size())) <= 0)
        qFatal("Cannot write a gzip file");

    gzclose(file);

    QFile read(path);

    if (!read.open(QIODevice::ReadOnly))
        qFatal("Cannot read the gzip file back");

    return read.readAll();
}
#endif

} // namespace

class TestVolumeFormats : public QObject
{
    Q_OBJECT

private slots:
    //
    // The sample volume, in each format
    //

    void theReferenceIsTheSampleVolume()
    {
        const auto r = volume_loader::loadVolumeFile(formatFile("MRHead.mha"));

        QVERIFY2(r.ok(), qPrintable(r.error));

        QCOMPARE(r.volume->width(), kWidth);
        QCOMPARE(r.volume->height(), kHeight);
        QCOMPARE(r.volume->depth(), kDepth);
        QCOMPARE(r.volume->type(), VoxelType::Int16);

        // 1.3 mm along x, as the header of the file writes it (1.299995422).
        QVERIFY(std::abs(r.volume->spacing().x - 1.3) < 1e-4);
        QCOMPARE(r.volume->spacing().y, 1.0);
        QCOMPARE(r.volume->spacing().z, 1.0);

        QVERIFY(r.spacingGiven);
        QVERIFY(r.orientationGiven);

        // The origin of the file, in millimeters (x right, y anterior, z superior).
        QVERIFY(r.geometry.origin.has_value());
        QCOMPARE((*r.geometry.origin)[0], -86.64);
        QCOMPARE((*r.geometry.origin)[1], -121.07);
        QCOMPARE((*r.geometry.origin)[2], -138.21);
    }

    void everyFormatGivesTheSameVolume_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<bool>("needsZlib");
        QTest::addColumn<VoxelType>("type");

        // The 8-bit file has the values of the sample, clipped at 255.
        QTest::newRow("MetaImage, data file next to the header")
            << "MRHead.mhd" << false << VoxelType::Int16;
        QTest::newRow("NRRD, detached header") << "MRHead_detached.nhdr" << false << VoxelType::Int16;
        QTest::newRow("MetaImage, compressed") << "MRHead_compressed.mha" << true << VoxelType::Int16;
        QTest::newRow("NRRD, 32-bit floats") << "MRHead_float.nrrd" << true << VoxelType::Float32;
        QTest::newRow("NRRD, 8 bits") << "MRHead_uint8.nrrd" << true << VoxelType::UInt8;
    }

    void everyFormatGivesTheSameVolume()
    {
        QFETCH(QString, file);
        QFETCH(bool, needsZlib);
        QFETCH(VoxelType, type);

        if (needsZlib && !kHasZlib)
            QSKIP("Built without zlib.");

        const auto reference = volume_loader::loadVolumeFile(formatFile("MRHead.mha"));
        QVERIFY(reference.ok());

        const auto r = volume_loader::loadVolumeFile(formatFile(qPrintable(file)));

        QVERIFY2(r.ok(), qPrintable(r.error));
        QVERIFY(r.error.isEmpty());

        QVERIFY(sameSize(*reference.volume, *r.volume));
        QCOMPARE(r.volume->type(), type);

        // The same geometry, whichever way the file gives it (the MetaImage files give the
        // origin in the LPS space, the NRRD files in RAS: it is the same point).
        QCOMPARE(r.volume->spacing(), reference.volume->spacing());
        QVERIFY(r.spacingGiven);
        QVERIFY(r.orientationGiven);
        QCOMPARE(r.geometry.orientation, reference.geometry.orientation);

        QVERIFY(r.geometry.origin.has_value());

        for (std::size_t axis = 0; axis < 3; ++axis)
            QVERIFY(std::abs((*r.geometry.origin)[axis] - (*reference.geometry.origin)[axis]) < 1e-6);

        QString difference;

        if (type == VoxelType::UInt8)
        {
            difference = firstDifference(*reference.volume, *r.volume,
                                         [](double v)
                                         {
                                             return std::min(v, 255.0);
                                         });
        }
        else
        {
            difference = firstDifference(*reference.volume, *r.volume);
        }

        QVERIFY2(difference.isEmpty(), qPrintable(difference));
    }

    void aCompressedFileCannotBeReadWithoutZlib()
    {
        if (kHasZlib)
            QSKIP("Built with zlib.");

        const auto r = volume_loader::loadVolumeFile(formatFile("MRHead_compressed.mha"));

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }

    //
    // Files that must be refused
    //

    void aMissingFileIsRefused()
    {
        const auto r = volume_loader::loadVolumeFile(formatFile("nothing.nrrd"));

        QVERIFY(!r.ok());
        QVERIFY(!r.cancelled);
        QVERIFY(!r.error.isEmpty());
    }

    void anUnknownExtensionIsRefused()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString path = writeFile(QDir(dir.path()), "volume.xyz", QByteArray(100, 'x'));

        const auto r = volume_loader::loadVolumeFile(path);

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }

    void aHeaderWithoutItsDataFileIsRefused()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // The header names MRHead.raw, which is not copied.
        QFile header(formatFile("MRHead.mhd"));
        QVERIFY(header.open(QIODevice::ReadOnly));

        const auto copy = writeFile(QDir(dir.path()), "MRHead.mhd", header.readAll());

        const auto r = volume_loader::loadVolumeFile(copy);

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }

    void truncatedVoxelsAreRefused()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // The header of the file is in its first bytes: keep them, and a part of the voxels.
        QFile source(formatFile("MRHead.mha"));
        QVERIFY(source.open(QIODevice::ReadOnly));

        const auto copy = writeFile(QDir(dir.path()), "truncated.mha", source.read(100'000));

        const auto r = volume_loader::loadVolumeFile(copy);

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }

    //
    // NIfTI: no sample file, the files are written here
    //

    void niftiVoxelsAndSpacing_data()
    {
        QTest::addColumn<qint16>("datatype");
        QTest::addColumn<qint16>("bitpix");
        QTest::addColumn<VoxelType>("type");

        QTest::newRow("uint8") << qint16(2) << qint16(8) << VoxelType::UInt8;
        QTest::newRow("int16") << qint16(4) << qint16(16) << VoxelType::Int16;
        QTest::newRow("float32") << qint16(16) << qint16(32) << VoxelType::Float32;
    }

    void niftiVoxelsAndSpacing()
    {
        QFETCH(qint16, datatype);
        QFETCH(qint16, bitpix);
        QFETCH(VoxelType, type);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        NiftiSpec spec;
        spec.datatype = datatype;
        spec.bitpix = bitpix;

        QByteArray voxels;

        if (type == VoxelType::UInt8)
            voxels = ramp<quint8>(spec.width, spec.height, spec.depth);
        else if (type == VoxelType::Int16)
            voxels = ramp<qint16>(spec.width, spec.height, spec.depth);
        else
            voxels = ramp<float>(spec.width, spec.height, spec.depth);

        const QString path = writeFile(QDir(dir.path()), "ramp.nii", niftiFile(spec, voxels));

        const auto r = volume_loader::loadVolumeFile(path);

        QVERIFY2(r.ok(), qPrintable(r.error));

        QCOMPARE(r.volume->type(), type);
        QCOMPARE(r.volume->width(), spec.width);
        QCOMPARE(r.volume->height(), spec.height);
        QCOMPARE(r.volume->depth(), spec.depth);

        // The spacing is in millimeters, the file has no orientation.
        QVERIFY(r.spacingGiven);
        QVERIFY(!r.orientationGiven);
        QCOMPARE(r.volume->spacing().x, 1.5);
        QCOMPARE(r.volume->spacing().y, 2.0);
        QCOMPARE(r.volume->spacing().z, 3.0);

        for (int z = 0; z < spec.depth; ++z)
            for (int y = 0; y < spec.height; ++y)
                for (int x = 0; x < spec.width; ++x)
                    QCOMPARE(r.volume->valueAt(x, y, z), double(x + 10 * y + 100 * z));
    }

    void niftiScalingMakesFloats()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        NiftiSpec spec;
        spec.slope = 0.5F;
        spec.intercept = 10.0F;

        const QString path = writeFile(
            QDir(dir.path()), "scaled.nii",
            niftiFile(spec, ramp<qint16>(spec.width, spec.height, spec.depth)));

        const auto r = volume_loader::loadVolumeFile(path);

        QVERIFY2(r.ok(), qPrintable(r.error));

        // The values are those of the file once scaled, so the volume holds floats.
        QCOMPARE(r.volume->type(), VoxelType::Float32);

        QCOMPARE(r.volume->valueAt(0, 0, 0), 10.0);
        QCOMPARE(r.volume->valueAt(3, 2, 1), 0.5 * (3 + 20 + 100) + 10.0);
    }

    void niftiDoublesBecomeFloats()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        NiftiSpec spec;
        spec.datatype = 64;
        spec.bitpix = 64;

        const QString path = writeFile(
            QDir(dir.path()), "double.nii",
            niftiFile(spec, ramp<double>(spec.width, spec.height, spec.depth)));

        const auto r = volume_loader::loadVolumeFile(path);

        QVERIFY2(r.ok(), qPrintable(r.error));

        QCOMPARE(r.volume->type(), VoxelType::Float32);
        QCOMPARE(r.volume->valueAt(3, 2, 1), 123.0);

        // The conversion is told to the user.
        QVERIFY(!r.note.isEmpty());
    }

    void niftiOrientationComesFromTheSform_data()
    {
        QTest::addColumn<float>("xSign");
        QTest::addColumn<float>("ySign");
        QTest::addColumn<float>("zSign");
        QTest::addColumn<bool>("xToRight");
        QTest::addColumn<bool>("yToAnterior");
        QTest::addColumn<bool>("zToSuperior");

        // NIfTI is RAS: a positive axis goes to the right, to the front, to the head.
        QTest::newRow("RAS") << 1.0F << 1.0F << 1.0F << true << true << true;
        QTest::newRow("LPS") << -1.0F << -1.0F << 1.0F << false << false << true;
        QTest::newRow("LAI") << -1.0F << 1.0F << -1.0F << false << true << false;
    }

    void niftiOrientationComesFromTheSform()
    {
        QFETCH(float, xSign);
        QFETCH(float, ySign);
        QFETCH(float, zSign);
        QFETCH(bool, xToRight);
        QFETCH(bool, yToAnterior);
        QFETCH(bool, zToSuperior);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        NiftiSpec spec;
        spec.hasSform = true;
        spec.sform = {{{xSign * 1.5F, 0.0F, 0.0F, 10.0F},
                       {0.0F, ySign * 2.0F, 0.0F, 20.0F},
                       {0.0F, 0.0F, zSign * 3.0F, 30.0F}}};

        const QString path = writeFile(
            QDir(dir.path()), "oriented.nii",
            niftiFile(spec, ramp<qint16>(spec.width, spec.height, spec.depth)));

        const auto r = volume_loader::loadVolumeFile(path);

        QVERIFY2(r.ok(), qPrintable(r.error));
        QVERIFY(r.orientationGiven);

        QCOMPARE(r.geometry.orientation.xToRight, xToRight);
        QCOMPARE(r.geometry.orientation.yToAnterior, yToAnterior);
        QCOMPARE(r.geometry.orientation.zToSuperior, zToSuperior);

        // The spacing does not depend on the direction of the axes.
        QCOMPARE(r.volume->spacing().x, 1.5);
        QCOMPARE(r.volume->spacing().y, 2.0);
        QCOMPARE(r.volume->spacing().z, 3.0);
    }

    void aGzipNiftiGivesTheSameVolume()
    {
#ifdef FLUVEL_HAS_ZLIB
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const NiftiSpec spec;
        const QByteArray file = niftiFile(spec, ramp<qint16>(spec.width, spec.height, spec.depth));

        const auto plain = volume_loader::loadVolumeFile(writeFile(QDir(dir.path()), "a.nii", file));
        const auto zipped = volume_loader::loadVolumeFile(
            writeFile(QDir(dir.path()), "b.nii.gz", gzip(QDir(dir.path()), file)));

        QVERIFY2(plain.ok(), qPrintable(plain.error));
        QVERIFY2(zipped.ok(), qPrintable(zipped.error));

        QVERIFY(sameSize(*plain.volume, *zipped.volume));
        QVERIFY(firstDifference(*plain.volume, *zipped.volume).isEmpty());
#else
        QSKIP("Built without zlib.");
#endif
    }

    void aTruncatedNiftiIsRefused()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const NiftiSpec spec;
        QByteArray voxels = ramp<qint16>(spec.width, spec.height, spec.depth);
        voxels.chop(10);

        const auto r = volume_loader::loadVolumeFile(
            writeFile(QDir(dir.path()), "short.nii", niftiFile(spec, voxels)));

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }

    //
    // DICOM: the sample series of tests/dicom. The three sagittal series, the two multi-frame
    // files and the series made from slices of them hold the same voxels, so each is compared
    // with the first one.
    //

    void aSeriesIsFoundInItsFolder_data()
    {
        QTest::addColumn<QString>("folder");
        QTest::addColumn<int>("images");
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");

        QTest::newRow("sagittal MR") << "mr_sagittal_explicit_int16" << 65 << 128 << 128;
        QTest::newRow("sagittal MR, JPEG 2000")
            << "mr_sagittal_jpeg2000_lossless" << 65 << 128 << 128;
        QTest::newRow("sagittal MR, lossless JPEG")
            << "mr_sagittal_jpeg_lossless" << 65 << 128 << 128;
        // The axial slices of the CT are 128 x 65 pixels.
        QTest::newRow("axial CT, files in a random order")
            << "ct_axial_uint12_hu_shuffled" << 128 << 128 << 65;
        QTest::newRow("rescale slope") << "mr_rescale_slope_uint16" << 20 << 128 << 128;
        QTest::newRow("8 bits") << "sc_uint8" << 20 << 128 << 128;
        QTest::newRow("no position") << "mr_no_position" << 10 << 128 << 128;
    }

    void aSeriesIsFoundInItsFolder()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        QFETCH(QString, folder);
        QFETCH(int, images);
        QFETCH(int, width);
        QFETCH(int, height);

        const auto scan = dicom_loader::scanFolder(dicomPath(qPrintable(folder)));

        QVERIFY2(scan.error.isEmpty(), qPrintable(scan.error));
        QCOMPARE(scan.series.size(), std::size_t{1});

        const auto& series = scan.series.front();

        QVERIFY2(series.canOpen(), qPrintable(series.problem));
        QCOMPARE(series.imageCount, images);
        QCOMPARE(series.files.size(), images);
        QCOMPARE(series.width, width);
        QCOMPARE(series.height, height);
    }

    void theSagittalSeriesAreTheSameVolumeWhateverTheCompression_data()
    {
        QTest::addColumn<QString>("folder");

        QTest::newRow("JPEG 2000") << "mr_sagittal_jpeg2000_lossless";
        QTest::newRow("lossless JPEG") << "mr_sagittal_jpeg_lossless";
    }

    void theSagittalSeriesAreTheSameVolumeWhateverTheCompression()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        QFETCH(QString, folder);

        const auto reference = loadSeriesOf("mr_sagittal_explicit_int16");
        QVERIFY2(reference.ok(), qPrintable(reference.error));

        // The slices are sagittal: they follow x, whose spacing is the distance between them.
        QCOMPARE(reference.volume->width(), 65);
        QCOMPARE(reference.volume->height(), 128);
        QCOMPARE(reference.volume->depth(), 128);
        QCOMPARE(reference.volume->type(), VoxelType::Int16);
        QCOMPARE(reference.volume->spacing().x, 2.6);
        QCOMPARE(reference.volume->spacing().y, 2.0);
        QCOMPARE(reference.volume->spacing().z, 2.0);
        QVERIFY(reference.orientationGiven);
        QVERIFY(reference.spacingGiven);

        const auto r = loadSeriesOf(qPrintable(folder));

        QVERIFY2(r.ok(), qPrintable(r.error));
        QVERIFY(sameSize(*reference.volume, *r.volume));
        QCOMPARE(r.volume->type(), reference.volume->type());
        QCOMPARE(r.volume->spacing(), reference.volume->spacing());
        QCOMPARE(r.geometry, reference.geometry);

        const QString difference = firstDifference(*reference.volume, *r.volume);

        QVERIFY2(difference.isEmpty(), qPrintable(difference));
    }

    void aMultiFrameFileIsTheSameVolumeAsTheSeries()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const auto reference = loadSeriesOf("mr_sagittal_explicit_int16");
        QVERIFY2(reference.ok(), qPrintable(reference.error));

        // One series for each file: its frames are the slices.
        const auto scan = dicom_loader::scanFolder(dicomPath("mr_multiframe_enhanced"));

        QCOMPARE(scan.series.size(), std::size_t{2});

        for (const auto& series : scan.series)
        {
            QCOMPARE(series.imageCount, 65);
            QCOMPARE(series.files.size(), 1);
        }

        const QStringList files = filesOf("mr_multiframe_enhanced");
        QCOMPARE(files.size(), 2);

        for (const QString& file : files)
        {
            const auto r = dicom_loader::loadFile(file);

            QVERIFY2(r.ok(), qPrintable(file + ": " + r.error));
            QVERIFY(sameSize(*reference.volume, *r.volume));
            QCOMPARE(r.volume->spacing(), reference.volume->spacing());

            const QString difference = firstDifference(*reference.volume, *r.volume);

            QVERIFY2(difference.isEmpty(), qPrintable(file + " " + difference));
        }
    }

    void theRescaleSlopeAndInterceptAreApplied()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const auto reference = loadSeriesOf("mr_sagittal_explicit_int16");
        const auto r = loadSeriesOf("mr_rescale_slope_uint16");

        QVERIFY2(reference.ok(), qPrintable(reference.error));
        QVERIFY2(r.ok(), qPrintable(r.error));

        // The values are those of the stored ones once rescaled (slope 0.25, intercept -500),
        // so the volume holds floats, and the user is told.
        QCOMPARE(r.volume->type(), VoxelType::Float32);
        QVERIFY(!r.note.isEmpty());

        // The 20 slices are the slices 20 to 39 of the sagittal series, 500 lower.
        QCOMPARE(r.volume->width(), 20);
        QCOMPARE(r.volume->height(), reference.volume->height());
        QCOMPARE(r.volume->depth(), reference.volume->depth());

        for (int z = 0; z < r.volume->depth(); ++z)
            for (int y = 0; y < r.volume->height(); ++y)
                for (int x = 0; x < r.volume->width(); ++x)
                    QCOMPARE(r.volume->valueAt(x, y, z), reference.volume->valueAt(x + 20, y, z) - 500.0);
    }

    void aSeriesInAnyOrderOfFilesIsPutInOrderOfPosition()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const auto reference = loadSeriesOf("mr_sagittal_explicit_int16");
        const auto r = loadSeriesOf("ct_axial_uint12_hu_shuffled");

        QVERIFY2(reference.ok(), qPrintable(reference.error));
        QVERIFY2(r.ok(), qPrintable(r.error));

        // 12 bits stored without sign and an intercept of -1024: the values of a CT.
        QCOMPARE(r.volume->type(), VoxelType::Int16);
        QVERIFY(r.volume->valueRange().first >= -1024.0);

        // The files and the instance numbers are in two unrelated orders: only the position of
        // the slices gives the volume, which is the one of the MR series, seen from the other
        // end of z, 1024 lower.
        QVERIFY(sameSize(*reference.volume, *r.volume));
        QCOMPARE(r.volume->spacing(), reference.volume->spacing());

        const int last = reference.volume->depth() - 1;

        for (int z = 0; z < r.volume->depth(); ++z)
            for (int y = 0; y < r.volume->height(); ++y)
                for (int x = 0; x < r.volume->width(); ++x)
                    QCOMPARE(r.volume->valueAt(x, y, z), reference.volume->valueAt(x, y, last - z) - 1024.0);
    }

    void slicesWithoutPositionFollowTheirNumbers()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const auto reference = loadSeriesOf("mr_sagittal_explicit_int16");
        const auto r = loadSeriesOf("mr_no_position");

        QVERIFY2(reference.ok(), qPrintable(reference.error));
        QVERIFY2(r.ok(), qPrintable(r.error));

        // Nothing tells where the slices are: the volume is shown as stored, the slices are
        // along z in the order of their numbers, and the user is told.
        QVERIFY(!r.orientationGiven);
        QVERIFY(!r.note.isEmpty());

        QCOMPARE(r.volume->width(), 128);
        QCOMPARE(r.volume->height(), 128);
        QCOMPARE(r.volume->depth(), 10);

        // The spacing between the slices is their thickness.
        QCOMPARE(r.volume->spacing().x, 2.0);
        QCOMPARE(r.volume->spacing().y, 2.0);
        QCOMPARE(r.volume->spacing().z, 2.6);

        // They are the slices 20 to 29 of the sagittal series.
        for (int z = 0; z < r.volume->depth(); ++z)
            for (int y = 0; y < r.volume->height(); ++y)
                for (int x = 0; x < r.volume->width(); ++x)
                    QCOMPARE(r.volume->valueAt(x, y, z), reference.volume->valueAt(z + 20, x, y));
    }

    void anEightBitSeriesStaysEightBits()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const auto r = loadSeriesOf("sc_uint8");

        QVERIFY2(r.ok(), qPrintable(r.error));

        QCOMPARE(r.volume->type(), VoxelType::UInt8);
        QCOMPARE(r.volume->width(), 20);
        QCOMPARE(r.volume->height(), 128);
        QCOMPARE(r.volume->depth(), 128);
    }

    void aFolderWithTwoSeriesListsThemBiggestFirst()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const auto scan = dicom_loader::scanFolder(dicomPath("two_series_folder"));

        QVERIFY2(scan.error.isEmpty(), qPrintable(scan.error));
        QCOMPARE(scan.series.size(), std::size_t{2});

        QCOMPARE(scan.series[0].imageCount, 30);
        QCOMPARE(scan.series[1].imageCount, 3);

        // The two series are told apart, and each is a volume of its own.
        QVERIFY(scan.series[0].uid != scan.series[1].uid);
        QVERIFY(scan.series[0].canOpen());
        QVERIFY(scan.series[1].canOpen());

        const auto main = dicom_loader::loadSeries(scan.series[0]);
        const auto localizer = dicom_loader::loadSeries(scan.series[1]);

        QVERIFY2(main.ok(), qPrintable(main.error));
        QVERIFY2(localizer.ok(), qPrintable(localizer.error));

        QCOMPARE(main.volume->width(), 30);
        QCOMPARE(main.volume->height(), 128);
        QCOMPARE(localizer.volume->width(), 3);
        QCOMPARE(localizer.volume->height(), 64);
    }

    void singleImagesAreVolumesOfOneSlice()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        const QStringList files = filesOf("single_images_2d");
        QCOMPARE(files.size(), 2);

        const auto first = dicom_loader::loadFile(files[0]);
        const auto second = dicom_loader::loadFile(files[1]);

        QVERIFY2(first.ok(), qPrintable(first.error));
        QVERIFY2(second.ok(), qPrintable(second.error));

        QCOMPARE(first.volume->width(), 128);
        QCOMPARE(first.volume->height(), 128);
        QCOMPARE(first.volume->depth(), 1);

        // Uncompressed and JPEG 2000 lossless: the same image, in Hounsfield units.
        QVERIFY(sameSize(*first.volume, *second.volume));
        QVERIFY(first.volume->valueRange().first >= -1024.0);

        const QString difference = firstDifference(*first.volume, *second.volume);

        QVERIFY2(difference.isEmpty(), qPrintable(difference));
    }

    void aDicomImageOpensAsAnEightBitImage()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        // The image session reads one image, reduced to 8 bits.
        const QStringList singles = filesOf("single_images_2d");
        QCOMPARE(singles.size(), 2);

        const auto image = dicom_loader::loadImage(singles[0]);

        QVERIFY2(image.ok(), qPrintable(image.error));
        QCOMPARE(image.image.width(), 128);
        QCOMPARE(image.image.height(), 128);
        QCOMPARE(image.image.format(), QImage::Format_Grayscale8);
        QVERIFY(image.reducedTo8Bits);
        QVERIFY(!image.firstFrameOnly);

        // A file of several frames gives its first one, and says so.
        QStringList multi = filesOf("mr_multiframe_enhanced");
        QCOMPARE(multi.size(), 2);

        const auto frame = dicom_loader::loadImage(multi[0]);

        QVERIFY2(frame.ok(), qPrintable(frame.error));
        QVERIFY(frame.firstFrameOnly);

        // An image that has 8 bits is kept as it is.
        const QStringList eightBits = filesOf("sc_uint8");
        QVERIFY(!eightBits.isEmpty());

        const auto kept = dicom_loader::loadImage(eightBits.front());

        QVERIFY2(kept.ok(), qPrintable(kept.error));
        QVERIFY(!kept.reducedTo8Bits);
    }

    void colorImagesAreRefused()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        // The series is found, and says why it cannot be opened.
        const auto scan = dicom_loader::scanFolder(dicomPath("rgb_series_unsupported"));

        QCOMPARE(scan.series.size(), std::size_t{1});
        QVERIFY(!scan.series.front().canOpen());
        QVERIFY(!scan.series.front().problem.isEmpty());

        const QStringList files = filesOf("rgb_series_unsupported");
        QVERIFY(!files.isEmpty());

        const auto r = dicom_loader::loadFile(files.front());

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }

    void damagedFilesAreRefused()
    {
        if (!dicom_loader::isAvailable())
            QSKIP("Built without DICOM (GDCM).");

        // A file that is not DICOM is not part of a series; a truncated one is, since its header
        // is read, but it cannot be loaded: GDCM reads it with a warning only, so the size of the
        // pixel data is checked.
        const auto scan = dicom_loader::scanFolder(dicomPath("invalid"));

        QCOMPARE(scan.series.size(), std::size_t{1});
        QCOMPARE(scan.series.front().files.size(), 1);

        const auto truncated = dicom_loader::loadSeries(scan.series.front());

        QVERIFY(!truncated.ok());
        QVERIFY(!truncated.cancelled);
        QVERIFY(!truncated.error.isEmpty());

        const auto text = dicom_loader::loadFile(dicomPath("invalid/not_dicom.dcm"));

        QVERIFY(!text.ok());
        QVERIFY(!text.error.isEmpty());
    }

    void withoutDicomTheFilesAreRefusedWithAnExplanation()
    {
        if (dicom_loader::isAvailable())
            QSKIP("Built with DICOM (GDCM).");

        const auto scan = dicom_loader::scanFolder(dicomPath("mr_sagittal_explicit_int16"));

        QVERIFY(scan.series.empty());
        QVERIFY(!scan.error.isEmpty());

        const auto r = dicom_loader::loadFile(filesOf("single_images_2d").front());

        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestVolumeFormats)
#include "test_volume_formats.moc"
