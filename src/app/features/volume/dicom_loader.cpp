// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "dicom_loader.hpp"

#include "any_volume.hpp"
#include "image_adapters.hpp"
#include "volume_axes.hpp"
#include "volume_drawing.hpp"
#include "volume_formats.hpp"

#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#ifdef FLUVEL_ENABLE_DICOM
#include <gdcmAttribute.h>
#include <gdcmDirectory.h>
#include <gdcmImage.h>
#include <gdcmImageReader.h>
#include <gdcmItem.h>
#include <gdcmPhotometricInterpretation.h>
#include <gdcmPixelFormat.h>
#include <gdcmScanner.h>
#include <gdcmSequenceOfItems.h>
#include <gdcmTrace.h>
#endif

namespace fluvel::dicom_loader
{

namespace
{

volume_loader::Result failure(const QString& message)
{
    volume_loader::Result r;
    r.error = message;
    return r;
}

} // namespace

bool hasDicomPreamble(const QString& path)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QByteArray start = file.read(132);

    return start.size() == 132 && start.mid(128, 4) == QByteArrayView("DICM");
}

bool isDicomFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();

    return suffix == QLatin1String("dcm") || suffix == QLatin1String("dicom") ||
           hasDicomPreamble(path);
}

bool folderHoldsDicom(const QString& folder)
{
    // A folder of a few thousands of images must not be read file by file to be refused.
    constexpr int kMaxFilesLooked = 200;

    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);

    for (int looked = 0; it.hasNext() && looked < kMaxFilesLooked; ++looked)
    {
        if (hasDicomPreamble(it.next()))
            return true;
    }

    return false;
}

#ifndef FLUVEL_ENABLE_DICOM

Scan scanFolder(const QString& folder)
{
    Scan scan;

    if (folderHoldsDicom(folder))
        scan.error = QObject::tr("This version was built without DICOM support (GDCM).");

    return scan;
}

volume_loader::Result loadSeries(const Series&, const volume_loader::ProgressCallback&)
{
    return failure(QObject::tr("This version was built without DICOM support (GDCM)."));
}

volume_loader::Result loadFile(const QString&, const volume_loader::ProgressCallback&)
{
    return failure(QObject::tr("This version was built without DICOM support (GDCM)."));
}

#else // FLUVEL_ENABLE_DICOM

namespace
{

using Vec3 = std::array<double, 3>;

// ---------------------------------------------------------------------------------------------
// Tags
// ---------------------------------------------------------------------------------------------

// A gdcm::Tag is built from two numbers and nothing else, in this file only: no order of
// initialization can matter, so the constants stay plain variables.
// clazy:excludeall=non-pod-global-static

const gdcm::Tag kSeriesUid(0x0020, 0x000e);
const gdcm::Tag kModality(0x0008, 0x0060);
const gdcm::Tag kSeriesDescription(0x0008, 0x103e);
const gdcm::Tag kSeriesNumber(0x0020, 0x0011);
const gdcm::Tag kInstanceNumber(0x0020, 0x0013);
const gdcm::Tag kPosition(0x0020, 0x0032);
const gdcm::Tag kOrientation(0x0020, 0x0037);
const gdcm::Tag kSliceThickness(0x0018, 0x0050);
const gdcm::Tag kSpacingBetweenSlices(0x0018, 0x0088);
const gdcm::Tag kSamplesPerPixel(0x0028, 0x0002);
const gdcm::Tag kPhotometric(0x0028, 0x0004);
const gdcm::Tag kFrames(0x0028, 0x0008);
const gdcm::Tag kRows(0x0028, 0x0010);
const gdcm::Tag kColumns(0x0028, 0x0011);
const gdcm::Tag kPixelSpacing(0x0028, 0x0030);
const gdcm::Tag kBitsAllocated(0x0028, 0x0100);
const gdcm::Tag kBitsStored(0x0028, 0x0101);
const gdcm::Tag kPixelRepresentation(0x0028, 0x0103);
const gdcm::Tag kRescaleIntercept(0x0028, 0x1052);
const gdcm::Tag kRescaleSlope(0x0028, 0x1053);

// The positions of the frames of a multi-frame file (functional groups).
const gdcm::Tag kPerFrameGroups(0x5200, 0x9230);
const gdcm::Tag kPlanePositionGroup(0x0020, 0x9113);

/// GDCM writes a warning for many files that are valid enough: they are not for the user.
void quietGdcm()
{
    static const bool done = []
    {
        gdcm::Trace::WarningOff();
        gdcm::Trace::DebugOff();
        return true;
    }();

    (void)done;
}

std::string nativePath(const QString& path)
{
    return path.toUtf8().toStdString();
}

// ---------------------------------------------------------------------------------------------
// Values of the header
// ---------------------------------------------------------------------------------------------

/// Text of a header value: UTF-8 when it is valid (a series description), else Latin-1.
QString textOf(const char* value)
{
    if (value == nullptr)
        return {};

    const QByteArray bytes(value);
    QString text = QString::fromUtf8(bytes);

    if (text.contains(QChar::ReplacementCharacter))
        text = QString::fromLatin1(bytes);

    return text.trimmed();
}

QString valueOf(const gdcm::Scanner& scanner, const std::string& file, const gdcm::Tag& tag)
{
    return textOf(scanner.GetValue(file.c_str(), tag));
}

/// Numbers of a value with several of them ("0.5\0.5").
std::vector<double> numbersOf(const QString& text)
{
    std::vector<double> values;

    const QStringList parts = text.split(QLatin1Char('\\'), Qt::SkipEmptyParts);

    for (const QString& part : parts)
    {
        bool ok = false;
        const double value = part.trimmed().toDouble(&ok);

        if (!ok || !std::isfinite(value))
            return {};

        values.push_back(value);
    }

    return values;
}

double numberOr(const QString& text, double fallback)
{
    const auto values = numbersOf(text);
    return values.empty() ? fallback : values.front();
}

// ---------------------------------------------------------------------------------------------
// What a series says about its pixels
// ---------------------------------------------------------------------------------------------

/// How the pixels are stored in the images.
enum class Stored
{
    UInt8,
    Int8,
    UInt16,
    Int16,
    UInt32,
    Int32
};

VoxelType voxelTypeOf(Stored stored)
{
    switch (stored)
    {
        case Stored::UInt8:
            return VoxelType::UInt8;
        case Stored::Int8:
            return VoxelType::Int8;
        case Stored::UInt16:
            return VoxelType::UInt16;
        case Stored::Int16:
            return VoxelType::Int16;
        case Stored::UInt32:
            return VoxelType::UInt32;
        case Stored::Int32:
            return VoxelType::Int32;
    }

    return VoxelType::UInt16;
}

std::optional<Stored> storedOf(int bitsAllocated, bool isSigned)
{
    switch (bitsAllocated)
    {
        case 8:
            return isSigned ? Stored::Int8 : Stored::UInt8;
        case 16:
            return isSigned ? Stored::Int16 : Stored::UInt16;
        case 32:
            return isSigned ? Stored::Int32 : Stored::UInt32;
        default:
            return std::nullopt;
    }
}

bool isGrayscale(const QString& photometric, int samplesPerPixel)
{
    return samplesPerPixel == 1 && (photometric == QLatin1String("MONOCHROME1") ||
                                    photometric == QLatin1String("MONOCHROME2"));
}

QString notGrayscaleMessage()
{
    return QObject::tr("The DICOM images are not grayscale: only grayscale images are supported.");
}

QString unsupportedFormatMessage()
{
    return QObject::tr("The images of this series are in a format that is not supported.");
}

// ---------------------------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------------------------

Vec3 cross(const Vec3& a, const Vec3& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double dot(const Vec3& a, const Vec3& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

std::optional<Vec3> normalized(const Vec3& v)
{
    const double norm = std::sqrt(dot(v, v));

    if (!(norm > 1e-9))
        return std::nullopt;

    return Vec3{v[0] / norm, v[1] / norm, v[2] / norm};
}

/// What the positions and the orientation of the images say about the volume.
struct Geometry
{
    /// For each slice of the volume, the image it comes from.
    std::vector<int> order;

    /// Distance between two slices, in millimeters.
    double sliceSpacing{1.0};

    volume_formats::AxisAssignment axes;

    /// True when the orientation of the images gave the axes (else they are the default ones).
    bool axesGiven{false};

    /// Position of the first voxel (x right, y anterior, z superior).
    std::optional<Vec3> origin;

    QString note;
    QString problem;
};

/**
 * @brief Puts the images in the order of the patient and finds the axes of the volume.
 *
 * @param positions Position of each image in the patient space of DICOM (x left, y posterior,
 *        z superior), when it is known.
 * @param instanceNumbers Number of each image, used to order them when they have no position.
 * @param orientation The directions of the rows and of the columns of the images, when known.
 * @param fallbackSpacing Distance between the slices when the positions do not tell it.
 */
Geometry computeGeometry(const std::vector<std::optional<Vec3>>& positions,
                         const std::vector<int>& instanceNumbers,
                         const std::optional<std::array<double, 6>>& orientation,
                         double fallbackSpacing)
{
    Geometry g;
    const int count = static_cast<int>(positions.size());

    g.order.resize(static_cast<std::size_t>(count));
    std::iota(g.order.begin(), g.order.end(), 0);

    std::optional<Vec3> rowDirection;
    std::optional<Vec3> columnDirection;
    std::optional<Vec3> normal;

    if (orientation.has_value())
    {
        rowDirection = normalized({(*orientation)[0], (*orientation)[1], (*orientation)[2]});
        columnDirection = normalized({(*orientation)[3], (*orientation)[4], (*orientation)[5]});

        if (rowDirection && columnDirection)
            normal = normalized(cross(*rowDirection, *columnDirection));
    }

    const bool allPositions = std::all_of(positions.begin(), positions.end(),
                                          [](const auto& p)
                                          {
                                              return p.has_value();
                                          });

    g.sliceSpacing = fallbackSpacing;

    if (allPositions && normal.has_value())
    {
        std::vector<double> key(static_cast<std::size_t>(count));

        for (int i = 0; i < count; ++i)
        {
            // Every position is given (allPositions).
            if (const auto& position = positions[static_cast<std::size_t>(i)])
                key[static_cast<std::size_t>(i)] = dot(*position, *normal);
        }

        std::stable_sort(g.order.begin(), g.order.end(),
                         [&key](int a, int b)
                         {
                             return key[static_cast<std::size_t>(a)] <
                                    key[static_cast<std::size_t>(b)];
                         });

        if (count > 1)
        {
            const auto at = [&](int k)
            {
                return key[static_cast<std::size_t>(g.order[static_cast<std::size_t>(k)])];
            };

            double smallest = std::numeric_limits<double>::max();
            double largest = 0.0;

            for (int k = 1; k < count; ++k)
            {
                const double step = at(k) - at(k - 1);
                smallest = std::min(smallest, step);
                largest = std::max(largest, step);
            }

            if (smallest < 1e-3)
            {
                g.problem = QObject::tr(
                    "Several images of this series are at the same position (a series with "
                    "several volumes cannot be opened).");
                return g;
            }

            g.sliceSpacing = (at(count - 1) - at(0)) / (count - 1);

            // A scanner gives positions that are equal to about a thousandth: a bigger
            // difference means that slices are missing.
            if ((largest - smallest) > 0.05 * g.sliceSpacing)
            {
                g.note = QObject::tr("The slices are not evenly spaced (missing slices?): the "
                                     "mean spacing is used.");
            }
        }
    }
    else
    {
        std::stable_sort(g.order.begin(), g.order.end(),
                         [&instanceNumbers](int a, int b)
                         {
                             return instanceNumbers[static_cast<std::size_t>(a)] <
                                    instanceNumbers[static_cast<std::size_t>(b)];
                         });

        if (count > 1)
        {
            g.note = QObject::tr("The images have no position in space: the slices are in the "
                                 "order of their numbers.");
        }
    }

    // The axes of the volume: the directions of the columns, of the rows and of the slices of
    // the images, given to the way the axes of the patient run (x right, y anterior, z superior:
    // the x and y of DICOM are the other way round).
    if (rowDirection && columnDirection && normal)
    {
        const std::array<Vec3, 3> directions{*rowDirection, *columnDirection, *normal};
        double m[3][3] = {};

        for (int axis = 0; axis < 3; ++axis)
        {
            const Vec3& d = directions[static_cast<std::size_t>(axis)];
            m[0][axis] = -d[0];
            m[1][axis] = -d[1];
            m[2][axis] = d[2];
        }

        if (const auto axes = volume_formats::assignAxes(m))
        {
            g.axes = *axes;
            g.axesGiven = true;
        }
    }

    const auto first = positions[static_cast<std::size_t>(g.order.front())];

    if (first.has_value())
        g.origin = Vec3{-(*first)[0], -(*first)[1], (*first)[2]};

    return g;
}

// ---------------------------------------------------------------------------------------------
// The volume
// ---------------------------------------------------------------------------------------------

/// Everything needed to make the volume, before the pixels are read.
struct Plan
{
    int width{0};
    int height{0};
    int depth{0};

    Stored stored{Stored::UInt16};
    int bitsStored{16};

    /// Type of the volume, which can differ from the stored one (rescale slope and intercept).
    VoxelType target{VoxelType::UInt16};
    bool scaled{false};

    /// For each slice of the volume (in order), the rescale slope and intercept of its image.
    std::vector<double> slope;
    std::vector<double> intercept;

    Geometry geometry;
    fluvel_ip::VoxelSpacing spacing; ///< Of the axes of the images (columns, rows, slices).

    /// True when the images give the spacing of their pixels (else it is 1).
    bool spacingGiven{false};

    QString note;
};

/// Fills @p raw with the stored pixels of the image @p index (width x height, row by row).
using SliceSource = std::function<bool(int index, std::vector<char>& raw, QString& error)>;

bool isIntegral(double value)
{
    return std::abs(value - std::round(value)) < 1e-9;
}

/**
 * @brief Chooses the type of the volume from the stored type and the rescale of the slices.
 *
 * The stored values are kept when there is no rescale. A rescale that only shifts the values by
 * a whole number (the Hounsfield units of a CT: intercept -1024) gives the smallest integer type
 * that holds them, and any other one gives 32-bit floats.
 */
void chooseTarget(Plan& plan)
{
    const bool unitSlope = std::all_of(plan.slope.begin(), plan.slope.end(),
                                       [](double s)
                                       {
                                           return s == 1.0;
                                       });
    const double intercept = plan.intercept.front();
    const bool sameIntercept = std::all_of(plan.intercept.begin(), plan.intercept.end(),
                                           [intercept](double v)
                                           {
                                               // Copies of one value of the files: exact on
                                               // purpose.
                                               // NOLINTNEXTLINE(clang-diagnostic-float-equal)
                                               return v == intercept;
                                           });

    plan.target = voxelTypeOf(plan.stored);
    plan.scaled = !(unitSlope && sameIntercept && intercept == 0.0);

    if (!plan.scaled)
        return;

    if (unitSlope && sameIntercept && isIntegral(intercept))
    {
        const bool isSigned = plan.stored == Stored::Int8 || plan.stored == Stored::Int16 ||
                              plan.stored == Stored::Int32;
        const int bits = std::clamp(plan.bitsStored, 1, 32);

        const double low = isSigned ? -std::ldexp(1.0, bits - 1) : 0.0;
        const double high =
            isSigned ? std::ldexp(1.0, bits - 1) - 1.0 : std::ldexp(1.0, bits) - 1.0;

        const double from = low + intercept;
        const double to = high + intercept;

        if (from >= -32768.0 && to <= 32767.0)
        {
            plan.target = VoxelType::Int16;
            return;
        }

        if (from >= 0.0 && to <= 65535.0)
        {
            plan.target = VoxelType::UInt16;
            return;
        }

        if (from >= -2147483648.0 && to <= 2147483647.0)
        {
            plan.target = VoxelType::Int32;
            return;
        }
    }

    plan.target = VoxelType::Float32;
    plan.note = QObject::tr("The values were scaled (rescale slope and intercept): the volume is "
                            "made of 32-bit floats.");
}

/// Converts a slice of stored pixels to the type of the volume, with the rescale of the slice.
template <typename Src, typename Dst>
void convertSlice(const char* raw, std::size_t count, std::uint32_t mask, bool scaled, double slope,
                  double intercept, Dst* out)
{
    const auto* in = reinterpret_cast<const Src*>(raw);

    for (std::size_t i = 0; i < count; ++i)
    {
        Src value = in[i];

        // The unused high bits of the pixels of 12 bits (for example) are not always zero.
        if constexpr (std::is_unsigned_v<Src>)
            value = static_cast<Src>(value & mask);

        // The sign of the 8-bit voxels is the one that is wanted.
        if (!scaled)
            // NOLINTNEXTLINE(bugprone-signed-char-misuse)
            out[i] = static_cast<Dst>(value);
        else
            out[i] = static_cast<Dst>(static_cast<double>(value) * slope + intercept);
    }
}

template <typename Dst>
void convertStored(Stored stored, const char* raw, std::size_t count, int bitsStored, bool scaled,
                   double slope, double intercept, Dst* out)
{
    const auto maskOf = [bitsStored](int bitsAllocated)
    {
        return bitsStored >= bitsAllocated
                   ? std::numeric_limits<std::uint32_t>::max()
                   : static_cast<std::uint32_t>((std::uint64_t{1} << bitsStored) - 1);
    };

    switch (stored)
    {
        case Stored::UInt8:
            convertSlice<std::uint8_t>(raw, count, maskOf(8), scaled, slope, intercept, out);
            break;
        case Stored::Int8:
            convertSlice<std::int8_t>(raw, count, 0, scaled, slope, intercept, out);
            break;
        case Stored::UInt16:
            convertSlice<std::uint16_t>(raw, count, maskOf(16), scaled, slope, intercept, out);
            break;
        case Stored::Int16:
            convertSlice<std::int16_t>(raw, count, 0, scaled, slope, intercept, out);
            break;
        case Stored::UInt32:
            convertSlice<std::uint32_t>(raw, count, maskOf(32), scaled, slope, intercept, out);
            break;
        case Stored::Int32:
            convertSlice<std::int32_t>(raw, count, 0, scaled, slope, intercept, out);
            break;
    }
}

/// Makes the volume of type @p Dst, reading the slices from @p source.
template <fluvel_ip::Voxel Dst>
volume_loader::Result buildVolume(const Plan& plan, const SliceSource& source,
                                  const volume_loader::ProgressCallback& progress)
{
    const auto& order = plan.geometry.axes.order;
    const bool inPlace = volume_axes::isIdentity(order);
    const auto sizes = volume_axes::volumeSizes(plan.width, plan.height, plan.depth, order);

    fluvel_ip::VolumeOwner<Dst> volume(sizes[0], sizes[1], sizes[2], Dst{},
                                       volume_axes::volumeSpacing(plan.spacing, order));

    const std::size_t sliceVoxels =
        static_cast<std::size_t>(plan.width) * static_cast<std::size_t>(plan.height);

    std::vector<char> raw;
    std::vector<Dst> slice(inPlace ? 0 : sliceVoxels);

    for (int k = 0; k < plan.depth; ++k)
    {
        QString error;

        if (!source(plan.geometry.order[static_cast<std::size_t>(k)], raw, error))
            return failure(error);

        Dst* dst = inPlace ? volume.sliceData(k) : slice.data();

        convertStored(plan.stored, raw.data(), sliceVoxels, plan.bitsStored, plan.scaled,
                      plan.slope[static_cast<std::size_t>(k)],
                      plan.intercept[static_cast<std::size_t>(k)], dst);

        if (!inPlace)
            volume_axes::placeSlice(volume, order, plan.width, plan.height, k, dst);

        if (progress && !progress(k + 1, plan.depth))
        {
            volume_loader::Result r;
            r.cancelled = true;
            return r;
        }
    }

    volume_loader::Result r;
    r.volume = std::make_shared<const AnyVolume>(std::move(volume));
    r.geometry.orientation = plan.geometry.axes.orientation;
    // What the images give (a secondary capture may give neither).
    r.orientationGiven = plan.geometry.axesGiven;
    r.spacingGiven = plan.spacingGiven;
    r.geometry.origin = plan.geometry.origin;
    r.note = plan.note;
    return r;
}

/// Calls buildVolume() with the type of the volume that is made.
volume_loader::Result buildVolumeOfTarget(const Plan& plan, const SliceSource& source,
                                          const volume_loader::ProgressCallback& progress)
{
    switch (plan.target)
    {
        case VoxelType::UInt8:
            return buildVolume<std::uint8_t>(plan, source, progress);
        case VoxelType::Int8:
            return buildVolume<std::int8_t>(plan, source, progress);
        case VoxelType::UInt16:
            return buildVolume<std::uint16_t>(plan, source, progress);
        case VoxelType::Int16:
            return buildVolume<std::int16_t>(plan, source, progress);
        case VoxelType::UInt32:
            return buildVolume<std::uint32_t>(plan, source, progress);
        case VoxelType::Int32:
            return buildVolume<std::int32_t>(plan, source, progress);
        case VoxelType::Float32:
            return buildVolume<float>(plan, source, progress);
    }

    return {};
}

/// Adds the notes of the plan, then makes the volume (refusing one that is too big).
volume_loader::Result finishPlan(Plan& plan, const SliceSource& source,
                                 const volume_loader::ProgressCallback& progress, bool monochrome1)
{
    if (!plan.geometry.problem.isEmpty())
        return failure(plan.geometry.problem);

    chooseTarget(plan);

    const qint64 voxels =
        static_cast<qint64>(plan.width) * plan.height * static_cast<qint64>(plan.depth);

    if (voxels * bytesPerVoxel(plan.target) > volume_loader::kMaxVolumeBytes)
    {
        return failure(QObject::tr("The volume is too large (%1 x %2 x %3 voxels).")
                           .arg(plan.width)
                           .arg(plan.height)
                           .arg(plan.depth));
    }

    QStringList notes;

    for (const QString& note : {plan.geometry.note, plan.note})
    {
        if (!note.isEmpty())
            notes << note;
    }

    if (monochrome1)
    {
        notes << QObject::tr("The images are MONOCHROME1 (a high value is dark): they are "
                             "shown as stored.");
    }

    plan.note = notes.join(QLatin1Char(' '));

    return buildVolumeOfTarget(plan, source, progress);
}

// ---------------------------------------------------------------------------------------------
// Headers of the files of a series
// ---------------------------------------------------------------------------------------------

struct Headers
{
    gdcm::Scanner scanner;
    std::vector<std::string> files;
};

void scanHeaders(Headers& headers, const QStringList& files)
{
    for (const QString& file : files)
        headers.files.push_back(nativePath(file));

    for (const gdcm::Tag* tag : {&kSeriesUid,
                                 &kModality,
                                 &kSeriesDescription,
                                 &kSeriesNumber,
                                 &kInstanceNumber,
                                 &kPosition,
                                 &kOrientation,
                                 &kSliceThickness,
                                 &kSpacingBetweenSlices,
                                 &kSamplesPerPixel,
                                 &kPhotometric,
                                 &kFrames,
                                 &kRows,
                                 &kColumns,
                                 &kPixelSpacing,
                                 &kBitsAllocated,
                                 &kBitsStored,
                                 &kPixelRepresentation,
                                 &kRescaleIntercept,
                                 &kRescaleSlope})
    {
        headers.scanner.AddTag(*tag);
    }

    headers.scanner.Scan(headers.files);
}

std::optional<Vec3> positionOf(const QString& text)
{
    const auto values = numbersOf(text);

    if (values.size() != 3)
        return std::nullopt;

    return Vec3{values[0], values[1], values[2]};
}

std::optional<std::array<double, 6>> orientationOf(const QString& text)
{
    const auto values = numbersOf(text);

    if (values.size() != 6)
        return std::nullopt;

    return std::array<double, 6>{values[0], values[1], values[2], values[3], values[4], values[5]};
}

/**
 * @brief Tells whether a file stops before the end of its pixels (a copy that was cut).
 *
 * GDCM pads the pixels that are missing and only warns, so the size of the file is checked. It
 * cannot tell for the compressed pixels, whose size is not known: the decoding fails instead.
 */
bool pixelsAreCut(const QString& path, const gdcm::Image& image, qint64 pixelBytes)
{
    return !image.GetTransferSyntax().IsEncapsulated() && QFileInfo(path).size() < pixelBytes;
}

/// Pixel data of one image of a series (one frame), checked against the first image.
bool readImagePixels(const std::string& path, const QString& displayName, int width, int height,
                     int bitsAllocated, std::vector<char>& raw, QString& error)
{
    gdcm::ImageReader reader;
    reader.SetFileName(path.c_str());

    if (!reader.Read())
    {
        error = QObject::tr("Cannot read %1: %2").arg(displayName, QStringLiteral("GDCM"));
        return false;
    }

    const gdcm::Image& image = reader.GetImage();

    if (static_cast<int>(image.GetDimension(0)) != width ||
        static_cast<int>(image.GetDimension(1)) != height || image.GetNumberOfDimensions() > 2)
    {
        if (image.GetNumberOfDimensions() > 2 && image.GetDimension(2) > 1)
        {
            error = unsupportedFormatMessage();
        }
        else
        {
            error = QObject::tr("%1 is %2 x %3 but the first image is %4 x %5. "
                                "All the images must have the same size.")
                        .arg(displayName)
                        .arg(image.GetDimension(0))
                        .arg(image.GetDimension(1))
                        .arg(width)
                        .arg(height);
        }

        return false;
    }

    const std::size_t expected = static_cast<std::size_t>(width) *
                                 static_cast<std::size_t>(height) *
                                 static_cast<std::size_t>(bitsAllocated / 8);

    if (pixelsAreCut(QString::fromUtf8(path.c_str()), image, static_cast<qint64>(expected)) ||
        image.GetBufferLength() != expected)
    {
        error = QObject::tr("%1 is shorter than expected.").arg(displayName);
        return false;
    }

    raw.resize(expected);

    if (!image.GetBuffer(raw.data()))
    {
        error = QObject::tr("Cannot read %1: %2").arg(displayName, QStringLiteral("GDCM"));
        return false;
    }

    return true;
}

} // namespace

Scan scanFolder(const QString& folder)
{
    quietGdcm();

    gdcm::Directory directory;
    directory.Load(nativePath(folder), true);

    QStringList names;

    for (const std::string& file : directory.GetFilenames())
        names << QString::fromUtf8(file.c_str());

    Headers headers;
    scanHeaders(headers, names);

    std::map<QString, Series> bySeries;
    std::map<QString, int> framesInFirstFile;

    for (const std::string& file : headers.scanner.GetKeys())
    {
        const int rows = valueOf(headers.scanner, file, kRows).toInt();
        const int columns = valueOf(headers.scanner, file, kColumns).toInt();

        // The files that hold no image (a DICOMDIR, a report) have no size.
        if (rows <= 0 || columns <= 0)
            continue;

        const QString path = QString::fromUtf8(file.c_str());
        const int frames = std::max(1, valueOf(headers.scanner, file, kFrames).toInt());

        QString uid = valueOf(headers.scanner, file, kSeriesUid);

        // Images without series: the ones of a folder are taken as one series.
        if (uid.isEmpty())
            uid = QStringLiteral("folder:") + QFileInfo(path).absolutePath();

        const auto [it, isNew] = bySeries.try_emplace(uid);
        Series& series = it->second;

        if (isNew)
        {
            series.uid = uid;
            series.modality = valueOf(headers.scanner, file, kModality);
            series.description = valueOf(headers.scanner, file, kSeriesDescription);
            series.number = valueOf(headers.scanner, file, kSeriesNumber).toInt();
            series.width = columns;
            series.height = rows;

            const QString photometric = valueOf(headers.scanner, file, kPhotometric);
            const int samples = valueOf(headers.scanner, file, kSamplesPerPixel).toInt();
            const int bitsAllocated = valueOf(headers.scanner, file, kBitsAllocated).toInt();

            if (!isGrayscale(photometric, samples))
                series.problem = notGrayscaleMessage();
            else if (bitsAllocated != 8 && bitsAllocated != 16 && bitsAllocated != 32)
                series.problem = unsupportedFormatMessage();
        }
        else if (series.problem.isEmpty() && (series.width != columns || series.height != rows))
        {
            series.problem =
                QObject::tr("The images of this series do not all have the same size.");
        }

        // Several files with several frames each would be several volumes.
        if (series.problem.isEmpty() && (frames > 1 || framesInFirstFile[uid] > 1) &&
            !series.files.isEmpty())
        {
            series.problem = unsupportedFormatMessage();
        }

        framesInFirstFile[uid] = std::max(framesInFirstFile[uid], frames);
        series.imageCount += frames;
        series.files << path;
    }

    Scan scan;

    for (auto& entry : bySeries)
    {
        entry.second.files = volume_loader::sortedNaturally(entry.second.files);
        scan.series.push_back(std::move(entry.second));
    }

    // The series that can be opened first, then the longest ones.
    std::stable_sort(scan.series.begin(), scan.series.end(),
                     [](const Series& a, const Series& b)
                     {
                         if (a.canOpen() != b.canOpen())
                             return a.canOpen();

                         return a.imageCount > b.imageCount;
                     });

    return scan;
}

volume_loader::Result loadSeries(const Series& series,
                                 const volume_loader::ProgressCallback& progress)
{
    quietGdcm();

    if (!series.canOpen())
        return failure(series.problem);

    // One file holding all the slices.
    if (series.files.size() == 1)
        return loadFile(series.files.front(), progress);

    Headers headers;
    scanHeaders(headers, series.files);

    const std::string& first = headers.files.front();

    const bool isSigned = valueOf(headers.scanner, first, kPixelRepresentation).toInt() == 1;
    const int bitsAllocated = valueOf(headers.scanner, first, kBitsAllocated).toInt();
    const auto stored = storedOf(bitsAllocated, isSigned);

    if (!stored.has_value())
        return failure(unsupportedFormatMessage());

    Plan plan;
    plan.width = series.width;
    plan.height = series.height;
    plan.depth = static_cast<int>(series.files.size());
    plan.stored = *stored;
    plan.bitsStored = std::max(1, valueOf(headers.scanner, first, kBitsStored).toInt());

    std::vector<std::optional<Vec3>> positions;
    std::vector<int> numbers;
    std::vector<double> slopes;
    std::vector<double> intercepts;

    for (const std::string& file : headers.files)
    {
        positions.push_back(positionOf(valueOf(headers.scanner, file, kPosition)));
        numbers.push_back(valueOf(headers.scanner, file, kInstanceNumber).toInt());
        slopes.push_back(numberOr(valueOf(headers.scanner, file, kRescaleSlope), 1.0));
        intercepts.push_back(numberOr(valueOf(headers.scanner, file, kRescaleIntercept), 0.0));
    }

    const auto pixelSpacing = numbersOf(valueOf(headers.scanner, first, kPixelSpacing));

    // PixelSpacing is the distance between the rows then between the columns.
    plan.spacing.x = pixelSpacing.size() == 2 && pixelSpacing[1] > 0.0 ? pixelSpacing[1] : 1.0;
    plan.spacing.y = pixelSpacing.size() == 2 && pixelSpacing[0] > 0.0 ? pixelSpacing[0] : 1.0;
    plan.spacingGiven = pixelSpacing.size() == 2 && pixelSpacing[0] > 0.0 && pixelSpacing[1] > 0.0;

    double fallback = numberOr(valueOf(headers.scanner, first, kSpacingBetweenSlices), 0.0);

    if (!(fallback > 0.0))
        fallback = numberOr(valueOf(headers.scanner, first, kSliceThickness), 1.0);

    plan.geometry = computeGeometry(positions, numbers,
                                    orientationOf(valueOf(headers.scanner, first, kOrientation)),
                                    fallback > 0.0 ? fallback : 1.0);
    plan.spacing.z = plan.geometry.sliceSpacing;

    // The rescale of each slice, in the order of the slices of the volume.
    for (const int index : plan.geometry.order)
    {
        plan.slope.push_back(slopes[static_cast<std::size_t>(index)]);
        plan.intercept.push_back(intercepts[static_cast<std::size_t>(index)]);
    }

    const bool monochrome1 =
        valueOf(headers.scanner, first, kPhotometric) == QLatin1String("MONOCHROME1");

    const SliceSource source = [&](int index, std::vector<char>& raw, QString& error)
    {
        return readImagePixels(headers.files[static_cast<std::size_t>(index)],
                               QFileInfo(series.files[index]).fileName(), plan.width, plan.height,
                               bitsAllocated, raw, error);
    };

    return finishPlan(plan, source, progress, monochrome1);
}

namespace
{

/// The position of each frame of a multi-frame file, from its functional groups.
std::vector<std::optional<Vec3>> framePositions(const gdcm::DataSet& dataSet, int frames)
{
    std::vector<std::optional<Vec3>> positions;

    if (!dataSet.FindDataElement(kPerFrameGroups))
        return positions;

    const auto groups = dataSet.GetDataElement(kPerFrameGroups).GetValueAsSQ();

    if (!groups || static_cast<int>(groups->GetNumberOfItems()) != frames)
        return positions;

    for (int frame = 1; frame <= frames; ++frame)
    {
        const gdcm::DataSet& group =
            groups->GetItem(static_cast<std::size_t>(frame)).GetNestedDataSet();

        if (!group.FindDataElement(kPlanePositionGroup))
            return {};

        const auto plane = group.GetDataElement(kPlanePositionGroup).GetValueAsSQ();

        if (!plane || plane->GetNumberOfItems() < 1)
            return {};

        const gdcm::DataSet& inner = plane->GetItem(1).GetNestedDataSet();

        if (!inner.FindDataElement(kPosition))
            return {};

        gdcm::Attribute<0x0020, 0x0032> position{};
        position.SetFromDataElement(inner.GetDataElement(kPosition));

        positions.push_back(Vec3{position.GetValue(0), position.GetValue(1), position.GetValue(2)});
    }

    return positions;
}

} // namespace

volume_loader::Result loadFile(const QString& path, const volume_loader::ProgressCallback& progress)
{
    quietGdcm();

    const QString name = QFileInfo(path).fileName();

    gdcm::ImageReader reader;
    const std::string native = nativePath(path);
    reader.SetFileName(native.c_str());

    if (!reader.Read())
        return failure(QObject::tr("Cannot read %1: %2").arg(name, QStringLiteral("GDCM")));

    const gdcm::Image& image = reader.GetImage();
    const gdcm::PixelFormat& format = image.GetPixelFormat();

    // The value of a code string is padded with a space to an even length.
    const QString photometric =
        QString::fromLatin1(image.GetPhotometricInterpretation().GetString()).trimmed();

    if (!isGrayscale(photometric, format.GetSamplesPerPixel()))
        return failure(notGrayscaleMessage());

    const int bitsAllocated = format.GetBitsAllocated();
    const auto stored = storedOf(bitsAllocated, format.GetPixelRepresentation() == 1);

    if (!stored.has_value() || image.GetNumberOfDimensions() < 2)
        return failure(unsupportedFormatMessage());

    Plan plan;
    plan.width = static_cast<int>(image.GetDimension(0));
    plan.height = static_cast<int>(image.GetDimension(1));
    plan.depth = image.GetNumberOfDimensions() > 2 ? static_cast<int>(image.GetDimension(2)) : 1;
    plan.stored = *stored;
    plan.bitsStored = format.GetBitsStored();

    // A volume as big as the pixels read here is made next to them.
    const qint64 rawBytes =
        static_cast<qint64>(plan.width) * plan.height * plan.depth * (bitsAllocated / 8);

    if (rawBytes > volume_loader::kMaxVolumeBytes)
    {
        return failure(QObject::tr("The volume is too large (%1 x %2 x %3 voxels).")
                           .arg(plan.width)
                           .arg(plan.height)
                           .arg(plan.depth));
    }

    // GDCM puts the spacing between the columns first.
    plan.spacing.x = image.GetSpacing(0) > 0.0 ? image.GetSpacing(0) : 1.0;
    plan.spacing.y = image.GetSpacing(1) > 0.0 ? image.GetSpacing(1) : 1.0;
    plan.spacingGiven = image.GetSpacing(0) > 0.0 && image.GetSpacing(1) > 0.0;

    const double* cosines = image.GetDirectionCosines();
    const std::array<double, 6> orientation{cosines[0], cosines[1], cosines[2],
                                            cosines[3], cosines[4], cosines[5]};

    std::vector<std::optional<Vec3>> positions =
        framePositions(reader.GetFile().GetDataSet(), plan.depth);

    double fallback =
        plan.depth > 1 && image.GetNumberOfDimensions() > 2 ? image.GetSpacing(2) : 1.0;

    if (!(fallback > 0.0))
        fallback = 1.0;

    // The frames without a position of their own follow the first one, one slice after the other.
    if (positions.empty())
    {
        const Vec3 rowDirection{orientation[0], orientation[1], orientation[2]};
        const Vec3 columnDirection{orientation[3], orientation[4], orientation[5]};
        const auto normal = normalized(cross(rowDirection, columnDirection));
        const double* origin = image.GetOrigin();

        for (int k = 0; k < plan.depth; ++k)
        {
            Vec3 p{origin[0], origin[1], origin[2]};

            if (normal.has_value())
            {
                for (int axis = 0; axis < 3; ++axis)
                    p[static_cast<std::size_t>(axis)] +=
                        k * fallback * (*normal)[static_cast<std::size_t>(axis)];
            }

            positions.push_back(p);
        }
    }

    std::vector<int> numbers(static_cast<std::size_t>(plan.depth));
    std::iota(numbers.begin(), numbers.end(), 0);

    plan.geometry = computeGeometry(positions, numbers, orientation, fallback);
    plan.spacing.z = plan.geometry.sliceSpacing;

    // One rescale for all the frames.
    plan.slope.assign(static_cast<std::size_t>(plan.depth), image.GetSlope());
    plan.intercept.assign(static_cast<std::size_t>(plan.depth), image.GetIntercept());

    std::vector<char> pixels(static_cast<std::size_t>(image.GetBufferLength()));

    if (pixels.size() != static_cast<std::size_t>(rawBytes) || pixelsAreCut(path, image, rawBytes))
        return failure(QObject::tr("%1 is shorter than expected.").arg(name));

    if (!image.GetBuffer(pixels.data()))
        return failure(QObject::tr("Cannot read %1: %2").arg(name, QStringLiteral("GDCM")));

    const std::size_t frameBytes = static_cast<std::size_t>(plan.width) *
                                   static_cast<std::size_t>(plan.height) *
                                   static_cast<std::size_t>(bitsAllocated / 8);

    const SliceSource source = [&](int index, std::vector<char>& raw, QString&)
    {
        raw.assign(pixels.begin() + static_cast<std::ptrdiff_t>(index * frameBytes),
                   pixels.begin() + static_cast<std::ptrdiff_t>((index + 1) * frameBytes));
        return true;
    };

    return finishPlan(plan, source, progress, photometric == QLatin1String("MONOCHROME1"));
}

#endif // FLUVEL_ENABLE_DICOM

ImageResult loadImage(const QString& path)
{
    ImageResult out;

    const auto loaded = loadFile(path);

    if (!loaded.ok() || loaded.volume->isEmpty())
    {
        out.error = loaded.error;
        return out;
    }

    const AnyVolume& volume = *loaded.volume;

    // The image is the plane of the slices: the axis along which there are the fewest of them
    // (one for a single image).
    auto axis = fluvel_ip::VolumeAxis::Axial;

    for (const auto candidate : {fluvel_ip::VolumeAxis::Coronal, fluvel_ip::VolumeAxis::Sagittal})
    {
        if (volume.sliceCount(candidate) < volume.sliceCount(axis))
            axis = candidate;
    }

    out.image = toQImageCopy(volume_drawing::sliceToGray8(volume, loaded.geometry.orientation, axis,
                                                          0, volume.defaultWindow()));
    out.firstFrameOnly = volume.sliceCount(axis) > 1;
    out.reducedTo8Bits = volume.type() != VoxelType::UInt8;

    return out;
}

} // namespace fluvel::dicom_loader
