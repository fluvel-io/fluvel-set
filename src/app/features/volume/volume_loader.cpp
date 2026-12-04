// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_loader.hpp"

#include "file_utils.hpp"
#include "volume_formats.hpp"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#ifdef FLUVEL_HAS_ZLIB
#include <zlib.h>
#endif

namespace fluvel::volume_loader
{

namespace
{

Result failure(const QString& message)
{
    Result r;
    r.error = message;
    return r;
}

/// Reads the page @p page of the file as a grayscale image (null image on error).
QImage readGray(QImageReader& reader, QString& error)
{
    QImage image = reader.read();

    if (image.isNull())
    {
        error = reader.errorString();
        return {};
    }

    if (image.format() != QImage::Format_Grayscale8)
        image = image.convertToFormat(QImage::Format_Grayscale8);

    return image;
}

/// Copies a grayscale image into a tightly packed slice.
void copySlice(const QImage& image, std::uint8_t* dst)
{
    const int w = image.width();

    for (int y = 0; y < image.height(); ++y)
        std::memcpy(dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(w),
                    image.constScanLine(y), static_cast<std::size_t>(w));
}

/**
 * @brief Compares two strings, comparing runs of digits by value.
 *
 * Implemented here instead of QCollator because the numeric mode of QCollator is not
 * available on every platform. Letters are compared without case.
 *
 * @return <0, 0 or >0.
 */
int naturalCompare(const QString& a, const QString& b)
{
    qsizetype i = 0;
    qsizetype j = 0;

    while (i < a.size() && j < b.size())
    {
        if (a[i].isDigit() && b[j].isDigit())
        {
            // Skip leading zeros, then the longer run of digits is the larger number.
            qsizetype ei = i;
            qsizetype ej = j;

            while (ei < a.size() && a[ei].isDigit())
                ++ei;
            while (ej < b.size() && b[ej].isDigit())
                ++ej;

            qsizetype si = i;
            qsizetype sj = j;

            while (si < ei - 1 && a[si] == QLatin1Char('0'))
                ++si;
            while (sj < ej - 1 && b[sj] == QLatin1Char('0'))
                ++sj;

            const qsizetype lenA = ei - si;
            const qsizetype lenB = ej - sj;

            if (lenA != lenB)
                return lenA < lenB ? -1 : 1;

            const int cmp = QStringView(a).mid(si, lenA).compare(QStringView(b).mid(sj, lenB));

            if (cmp != 0)
                return cmp;

            i = ei;
            j = ej;
        }
        else
        {
            const QChar ca = a[i].toCaseFolded();
            const QChar cb = b[j].toCaseFolded();

            if (ca != cb)
                return ca < cb ? -1 : 1;

            ++i;
            ++j;
        }
    }

    // The shorter string comes first.
    return static_cast<int>((a.size() - i) - (b.size() - j));
}

} // namespace

QStringList sortedNaturally(QStringList files)
{
    std::sort(files.begin(), files.end(),
              [](const QString& a, const QString& b)
              {
                  return naturalCompare(a, b) < 0;
              });

    return files;
}

QStringList imageFilesInFolder(const QString& folder)
{
    const QDir dir(folder);

    const QStringList patterns =
        file_utils::supportedImageExtensions().split(' ', Qt::SkipEmptyParts);

    QStringList files;

    for (const QFileInfo& info : dir.entryInfoList(patterns, QDir::Files | QDir::Readable))
        files << info.absoluteFilePath();

    return sortedNaturally(files);
}

std::optional<RawParameters> guessRawParameters(const QString& fileName)
{
    static const QRegularExpression re(QStringLiteral("(\\d+)x(\\d+)x(\\d+)"),
                                       QRegularExpression::CaseInsensitiveOption);

    const QString name = QFileInfo(fileName).fileName();
    const auto match = re.match(name);

    if (!match.hasMatch())
        return std::nullopt;

    bool okW = false;
    bool okH = false;
    bool okD = false;

    const int w = match.captured(1).toInt(&okW);
    const int h = match.captured(2).toInt(&okH);
    const int d = match.captured(3).toInt(&okD);

    if (!okW || !okH || !okD || w <= 0 || h <= 0 || d <= 0)
        return std::nullopt;

    RawParameters p;
    p.width = w;
    p.height = h;
    p.depth = d;

    // "uint16" must be tested before "int16", which it contains, and so on for the others. A name
    // with "uint64" is not supported, so it never reaches the tests of the smaller types.
    if (!nameSuggestsUnsupportedVoxelType(name))
    {
        const auto has = [&name](const char* word)
        {
            return name.contains(QLatin1String(word), Qt::CaseInsensitive);
        };

        if (has("uint8"))
            p.type = VoxelType::UInt8;
        else if (has("int8"))
            p.type = VoxelType::Int8;
        else if (has("uint16"))
            p.type = VoxelType::UInt16;
        else if (has("int16"))
            p.type = VoxelType::Int16;
        else if (has("uint32"))
            p.type = VoxelType::UInt32;
        else if (has("int32"))
            p.type = VoxelType::Int32;
        else if (has("float"))
            p.type = VoxelType::Float32;
    }

    return p;
}

bool nameSuggestsUnsupportedVoxelType(const QString& fileName)
{
    static const QRegularExpression re(QStringLiteral("uint64|int64|double|float64"),
                                       QRegularExpression::CaseInsensitiveOption);

    return re.match(QFileInfo(fileName).fileName()).hasMatch();
}

namespace
{

/// Reverses the bytes of each element.
template <fluvel_ip::Voxel T>
void swapBytes(T* data, std::size_t count)
{
    if constexpr (sizeof(T) > 1)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            if constexpr (std::is_same_v<T, float>)
            {
                // A float is swapped through an integer of the same size.
                std::uint32_t bits = 0;
                std::memcpy(&bits, &data[i], sizeof(bits));
                bits = std::byteswap(bits);
                std::memcpy(&data[i], &bits, sizeof(bits));
            }
            else
            {
                data[i] = std::byteswap(data[i]);
            }
        }
    }
}

/// Where the bytes of the voxels come from: the file as it is, or the file decompressed.
class ByteSource
{
public:
    virtual ~ByteSource() = default;

    /// Reads exactly @p count bytes. On failure returns false and error() tells why.
    virtual bool read(char* dst, qint64 count) = 0;

    const QString& error() const
    {
        return error_;
    }

protected:
    QString error_;
};

QString shorterThanExpected(const QString& path)
{
    return QObject::tr("%1 is shorter than expected.").arg(QFileInfo(path).fileName());
}

/// The bytes of an open file.
class FileSource final : public ByteSource
{
public:
    FileSource(QFile& file, QString path)
        : file_(file)
        , path_(std::move(path))
    {
    }

    bool read(char* dst, qint64 count) override
    {
        if (file_.read(dst, count) == count)
            return true;

        error_ = file_.atEnd() ? shorterThanExpected(path_)
                               : QObject::tr("Cannot read %1: %2").arg(path_, file_.errorString());
        return false;
    }

private:
    QFile& file_;
    QString path_;
};

#ifdef FLUVEL_HAS_ZLIB

/// The bytes of a gzip or zlib stream stored in an open file, decompressed on the fly.
class InflateSource final : public ByteSource
{
public:
    InflateSource(QFile& file, QString path)
        : file_(file)
        , path_(std::move(path))
        , input_(1 << 16, '\0')
    {
        std::memset(&stream_, 0, sizeof(stream_));

        // 15 + 32: window of 32 KiB, and the header (gzip or zlib) is detected automatically.
        ready_ = inflateInit2(&stream_, 15 + 32) == Z_OK;
    }

    ~InflateSource() override
    {
        if (ready_)
            inflateEnd(&stream_);
    }

    InflateSource(const InflateSource&) = delete;
    InflateSource& operator=(const InflateSource&) = delete;

    bool read(char* dst, qint64 count) override
    {
        if (!ready_)
            return fail(QObject::tr("Cannot read %1: %2").arg(path_, QStringLiteral("zlib")));

        while (count > 0)
        {
            // z_stream counts the bytes in unsigned int: very large requests are cut.
            const qint64 chunk = std::min<qint64>(count, 1LL << 28);

            stream_.next_out = reinterpret_cast<Bytef*>(dst);
            stream_.avail_out = static_cast<uInt>(chunk);

            while (stream_.avail_out > 0)
            {
                if (ended_)
                    return fail(shorterThanExpected(path_));

                if (stream_.avail_in == 0)
                {
                    const qint64 n = file_.read(input_.data(), input_.size());

                    if (n <= 0)
                        return fail(shorterThanExpected(path_));

                    stream_.next_in = reinterpret_cast<Bytef*>(input_.data());
                    stream_.avail_in = static_cast<uInt>(n);
                }

                const int result = inflate(&stream_, Z_NO_FLUSH);

                if (result == Z_STREAM_END)
                    ended_ = true;
                else if (result != Z_OK && result != Z_BUF_ERROR)
                    return fail(QObject::tr("The compressed data of %1 is damaged.")
                                    .arg(QFileInfo(path_).fileName()));
            }

            dst += chunk;
            count -= chunk;
        }

        return true;
    }

private:
    bool fail(const QString& message)
    {
        error_ = message;
        return false;
    }

    QFile& file_;
    QString path_;
    QByteArray input_;
    z_stream stream_;
    bool ready_{false};
    bool ended_{false};
};

#endif // FLUVEL_HAS_ZLIB

/// Size of the volume made from a file whose axes are put in @p order (see Header::axisOrder).
std::array<int, 3> volumeSizes(int width, int height, int depth, const std::array<int, 3>& order)
{
    const std::array<int, 3> file{width, height, depth};
    return {file[static_cast<std::size_t>(order[0])], file[static_cast<std::size_t>(order[1])],
            file[static_cast<std::size_t>(order[2])]};
}

/// Spacing of the volume made from a file whose axes are put in @p order.
fluvel_ip::VoxelSpacing volumeSpacing(const fluvel_ip::VoxelSpacing& spacing,
                                      const std::array<int, 3>& order)
{
    const std::array<double, 3> file{spacing.x, spacing.y, spacing.z};
    return {file[static_cast<std::size_t>(order[0])], file[static_cast<std::size_t>(order[1])],
            file[static_cast<std::size_t>(order[2])]};
}

bool isIdentity(const std::array<int, 3>& order)
{
    return order[0] == 0 && order[1] == 1 && order[2] == 2;
}

/// Puts slice @p slice of a file (@p width x @p height voxels) in a volume whose axes are the
/// ones of the file put in @p order.
template <fluvel_ip::Voxel T>
void placeSlice(fluvel_ip::VolumeOwner<T>& volume, const std::array<int, 3>& order, int width,
                int height, int slice, const T* voxels)
{
    for (int j = 0; j < height; ++j)
    {
        for (int i = 0; i < width; ++i)
        {
            const std::array<int, 3> file{i, j, slice};
            volume.at(file[static_cast<std::size_t>(order[0])],
                      file[static_cast<std::size_t>(order[1])],
                      file[static_cast<std::size_t>(order[2])]) =
                voxels[static_cast<std::size_t>(j) * static_cast<std::size_t>(width) +
                       static_cast<std::size_t>(i)];
        }
    }
}

/// Reads the voxels, slice by slice, from a source positioned on the first voxel.
template <fluvel_ip::Voxel T>
Result readVoxels(ByteSource& source, int width, int height, int depth, bool bigEndian,
                  const fluvel_ip::VoxelSpacing& spacing, const VolumeOrientation& orientation,
                  const ProgressCallback& progress, const std::array<int, 3>& axisOrder)
{
    const bool inPlace = isIdentity(axisOrder);
    const auto sizes = volumeSizes(width, height, depth, axisOrder);

    fluvel_ip::VolumeOwner<T> volume(sizes[0], sizes[1], sizes[2], T{},
                                     volumeSpacing(spacing, axisOrder));

    const std::size_t sliceVoxels =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const qint64 sliceBytes = static_cast<qint64>(sliceVoxels * sizeof(T));

    // The data is read as it is, then swapped when its byte order is not the one of the machine.
    const bool machineIsBigEndian = std::endian::native == std::endian::big;
    const bool mustSwap = bigEndian != machineIsBigEndian;

    // A slice of the file is not a slice of the volume when the axes are put in another order.
    std::vector<T> slice(inPlace ? 0 : sliceVoxels);

    for (int z = 0; z < depth; ++z)
    {
        T* dst = inPlace ? volume.sliceData(z) : slice.data();

        if (!source.read(reinterpret_cast<char*>(dst), sliceBytes))
            return failure(source.error());

        if (mustSwap)
            swapBytes(dst, sliceVoxels);

        if (!inPlace)
            placeSlice(volume, axisOrder, width, height, z, dst);

        if (progress && !progress(z + 1, depth))
        {
            Result r;
            r.cancelled = true;
            return r;
        }
    }

    Result r;
    r.volume = std::make_shared<const AnyVolume>(std::move(volume), orientation);
    return r;
}

/// Calls readVoxels() with the C++ type of @p type.
Result readVoxelsOfType(ByteSource& source, VoxelType type, int width, int height, int depth,
                        bool bigEndian, const fluvel_ip::VoxelSpacing& spacing,
                        const VolumeOrientation& orientation, const ProgressCallback& progress,
                        const std::array<int, 3>& axisOrder = {0, 1, 2})
{
    switch (type)
    {
        case VoxelType::UInt8:
            return readVoxels<std::uint8_t>(source, width, height, depth, bigEndian, spacing,
                                            orientation, progress, axisOrder);
        case VoxelType::UInt16:
            return readVoxels<std::uint16_t>(source, width, height, depth, bigEndian, spacing,
                                             orientation, progress, axisOrder);
        case VoxelType::Int16:
            return readVoxels<std::int16_t>(source, width, height, depth, bigEndian, spacing,
                                            orientation, progress, axisOrder);
        case VoxelType::Int8:
            return readVoxels<std::int8_t>(source, width, height, depth, bigEndian, spacing,
                                           orientation, progress, axisOrder);
        case VoxelType::UInt32:
            return readVoxels<std::uint32_t>(source, width, height, depth, bigEndian, spacing,
                                             orientation, progress, axisOrder);
        case VoxelType::Int32:
            return readVoxels<std::int32_t>(source, width, height, depth, bigEndian, spacing,
                                            orientation, progress, axisOrder);
        case VoxelType::Float32:
            return readVoxels<float>(source, width, height, depth, bigEndian, spacing, orientation,
                                     progress, axisOrder);
    }

    return {};
}

/**
 * @brief Reads voxels stored as @p Src into a volume of @p Dst, converting them.
 *
 * Used when the file holds a type that a volume cannot hold (64-bit floats), and for the NIfTI
 * files that scale their values (slope and intercept).
 */
template <typename Src, fluvel_ip::Voxel Dst>
Result readConvertedVoxels(ByteSource& source, const volume_formats::Header& header,
                       const ProgressCallback& progress)
{
    const bool inPlace = isIdentity(header.axisOrder);
    const auto sizes = volumeSizes(header.width, header.height, header.depth, header.axisOrder);

    fluvel_ip::VolumeOwner<Dst> volume(sizes[0], sizes[1], sizes[2], Dst{},
                                       volumeSpacing(header.spacing, header.axisOrder));

    const std::size_t sliceVoxels =
        static_cast<std::size_t>(header.width) * static_cast<std::size_t>(header.height);

    const bool machineIsBigEndian = std::endian::native == std::endian::big;
    const bool mustSwap = header.bigEndian != machineIsBigEndian && sizeof(Src) > 1;

    std::vector<Src> stored(sliceVoxels);
    std::vector<Dst> converted(inPlace ? 0 : sliceVoxels);

    for (int z = 0; z < header.depth; ++z)
    {
        if (!source.read(reinterpret_cast<char*>(stored.data()),
                         static_cast<qint64>(sliceVoxels * sizeof(Src))))
            return failure(source.error());

        if (mustSwap)
        {
            auto* bytes = reinterpret_cast<unsigned char*>(stored.data());

            for (std::size_t i = 0; i < sliceVoxels; ++i)
                std::reverse(bytes + i * sizeof(Src), bytes + (i + 1) * sizeof(Src));
        }

        Dst* dst = inPlace ? volume.sliceData(z) : converted.data();

        for (std::size_t i = 0; i < sliceVoxels; ++i)
        {
            if constexpr (std::is_floating_point_v<Dst>)
            {
                // The only case with a scaling: the volume is made of floats.
                double value = static_cast<double>(stored[i]);

                if (header.scaled())
                    value = value * header.slope + header.intercept;

                dst[i] = static_cast<Dst>(value);
            }
            else
            {
                dst[i] = static_cast<Dst>(stored[i]);
            }
        }

        if (!inPlace)
            placeSlice(volume, header.axisOrder, header.width, header.height, z, dst);

        if (progress && !progress(z + 1, header.depth))
        {
            Result r;
            r.cancelled = true;
            return r;
        }
    }

    Result r;
    r.volume = std::make_shared<const AnyVolume>(std::move(volume), header.orientation);

    if constexpr (std::is_same_v<Src, double>)
        r.note = QObject::tr("The 64-bit floats of the file were converted to 32-bit floats.");

    return r;
}

/// Calls readConvertedVoxels() with the type of the volume that is made.
template <typename Src>
Result readConvertedAs(ByteSource& source, const volume_formats::Header& header,
                   const ProgressCallback& progress)
{
    switch (header.type)
    {
        case VoxelType::UInt8:
            return readConvertedVoxels<Src, std::uint8_t>(source, header, progress);
        case VoxelType::Int8:
            return readConvertedVoxels<Src, std::int8_t>(source, header, progress);
        case VoxelType::UInt32:
            return readConvertedVoxels<Src, std::uint32_t>(source, header, progress);
        case VoxelType::UInt16:
            return readConvertedVoxels<Src, std::uint16_t>(source, header, progress);
        case VoxelType::Int16:
            return readConvertedVoxels<Src, std::int16_t>(source, header, progress);
        case VoxelType::Int32:
            return readConvertedVoxels<Src, std::int32_t>(source, header, progress);
        case VoxelType::Float32:
            return readConvertedVoxels<Src, float>(source, header, progress);
    }

    return {};
}

/// Calls readConvertedAs() with the type in which the voxels are stored.
Result readNiftiVoxelsOfType(ByteSource& source, const volume_formats::NiftiHeader& header,
                             const ProgressCallback& progress)
{
    using volume_formats::NiftiStoredType;

    switch (header.storedType)
    {
        case NiftiStoredType::UInt8:
            return readConvertedAs<std::uint8_t>(source, header, progress);
        case NiftiStoredType::Int8:
            return readConvertedAs<std::int8_t>(source, header, progress);
        case NiftiStoredType::UInt16:
            return readConvertedAs<std::uint16_t>(source, header, progress);
        case NiftiStoredType::Int16:
            return readConvertedAs<std::int16_t>(source, header, progress);
        case NiftiStoredType::UInt32:
            return readConvertedAs<std::uint32_t>(source, header, progress);
        case NiftiStoredType::Int32:
            return readConvertedAs<std::int32_t>(source, header, progress);
        case NiftiStoredType::Float32:
            return readConvertedAs<float>(source, header, progress);
        case NiftiStoredType::Float64:
            return readConvertedAs<double>(source, header, progress);
    }

    return {};
}

/// Reads the first bytes of a header file (a header is far smaller than this).
QByteArray readHeaderBytes(QFile& file)
{
    constexpr qint64 kMaxHeaderBytes = 1 << 20;
    return file.read(kMaxHeaderBytes);
}

/// Reads the voxels described by a header (converting the 64-bit floats, which a volume cannot hold).
Result readHeaderVoxels(ByteSource& source, const volume_formats::Header& header,
                        const ProgressCallback& progress)
{
    Result r = header.storedAsDouble
                   ? readConvertedAs<double>(source, header, progress)
                   : readVoxelsOfType(source, header.type, header.width, header.height,
                                      header.depth, header.bigEndian, header.spacing,
                                      header.orientation, progress, header.axisOrder);

    r.origin = header.origin;
    return r;
}

/// Loads the voxels described by a header, from the header file itself or a data file.
Result loadWithHeader(const QString& headerPath, const volume_formats::Header& header,
                      const ProgressCallback& progress)
{
    const qint64 voxels = static_cast<qint64>(header.width) * header.height * header.depth;
    const qint64 expected = voxels * (header.storedAsDouble ? 8 : bytesPerVoxel(header.type));

    // The limit is the one of the volume in memory (the voxels converted from doubles are smaller).
    if (voxels * bytesPerVoxel(header.type) > kMaxVolumeBytes)
        return failure(QObject::tr("The volume is too large (%1 x %2 x %3 voxels).")
                           .arg(header.width)
                           .arg(header.height)
                           .arg(header.depth));

    // A relative data file is next to the header.
    const bool attached = header.dataFile.isEmpty();
    const QString dataPath =
        attached ? headerPath
                 : QFileInfo(headerPath).absoluteDir().absoluteFilePath(header.dataFile);

    QFile file(dataPath);

    if (!file.open(QIODevice::ReadOnly))
        return failure(QObject::tr("Cannot open %1: %2").arg(dataPath, file.errorString()));

    const qint64 dataStart = attached ? header.headerLength : 0;
    qint64 offset = dataStart;

    if (header.byteSkip >= 0)
        offset += header.byteSkip;
    else
        offset = file.size() - expected; // The voxels are the last bytes of the file.

    if (offset < dataStart || (header.compression == volume_formats::Compression::None &&
                               file.size() - offset < expected))
        return failure(shorterThanExpected(dataPath));

    if (!file.seek(offset))
        return failure(QObject::tr("Cannot read %1: %2").arg(dataPath, file.errorString()));

    if (header.compression == volume_formats::Compression::None)
    {
        FileSource source(file, dataPath);
        return readHeaderVoxels(source, header, progress);
    }

#ifdef FLUVEL_HAS_ZLIB
    InflateSource source(file, dataPath);
    return readHeaderVoxels(source, header, progress);
#else
    return failure(QObject::tr("The data of %1 is compressed, which this version cannot read.")
                       .arg(QFileInfo(dataPath).fileName()));
#endif
}

} // namespace

Result loadRaw(const QString& path, const RawParameters& p, const ProgressCallback& progress)
{
    if (p.width <= 0 || p.height <= 0 || p.depth <= 0 || p.headerBytes < 0)
        return failure(QObject::tr("The sizes of the volume must be strictly positive."));

    const qint64 voxels = static_cast<qint64>(p.width) * p.height * p.depth;
    const int bytes = bytesPerVoxel(p.type);

    if (voxels * bytes > kMaxVolumeBytes)
        return failure(QObject::tr("The volume is too large (%1 x %2 x %3 voxels).")
                           .arg(p.width)
                           .arg(p.height)
                           .arg(p.depth));

    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return failure(QObject::tr("Cannot open %1: %2").arg(path, file.errorString()));

    const qint64 actual = file.size();
    const qint64 expected = p.expectedFileSize();

    if (actual != expected)
    {
        QString message = QObject::tr("The file has %1 bytes but %2 are expected for %3 x %4 x %5 "
                                      "voxels of %6 bits.")
                              .arg(actual)
                              .arg(expected)
                              .arg(p.width)
                              .arg(p.height)
                              .arg(p.depth)
                              .arg(8 * bytes);

        // Another voxel size would fit: this is the most frequent mistake.
        const qint64 payload = actual - p.headerBytes;

        for (const int other : {1, 2, 4})
        {
            if (other != bytes && payload == voxels * other)
            {
                message += QLatin1Char('\n') + QObject::tr("The size of the file matches voxels of "
                                                           "%1 bits.")
                                                   .arg(8 * other);
                break;
            }
        }

        return failure(message);
    }

    if (!file.seek(p.headerBytes))
        return failure(QObject::tr("Cannot read %1: %2").arg(path, file.errorString()));

    FileSource source(file, path);
    return readVoxelsOfType(source, p.type, p.width, p.height, p.depth, p.bigEndian, {}, {},
                            progress);
}

Result loadNrrd(const QString& path, const ProgressCallback& progress)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return failure(QObject::tr("Cannot open %1: %2").arg(path, file.errorString()));

    const auto header = volume_formats::parseNrrdHeader(readHeaderBytes(file));
    file.close();

    if (!header.ok())
        return failure(QObject::tr("Cannot read %1: %2").arg(path, header.error));

    return loadWithHeader(path, header, progress);
}

Result loadMetaImage(const QString& path, const ProgressCallback& progress)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return failure(QObject::tr("Cannot open %1: %2").arg(path, file.errorString()));

    const auto header = volume_formats::parseMetaImageHeader(readHeaderBytes(file));
    file.close();

    if (!header.ok())
        return failure(QObject::tr("Cannot read %1: %2").arg(path, header.error));

    return loadWithHeader(path, header, progress);
}

Result loadNifti(const QString& path, const ProgressCallback& progress)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return failure(QObject::tr("Cannot open %1: %2").arg(path, file.errorString()));

    // A file is compressed when it starts with the gzip signature, whatever its name.
    const QByteArray signature = file.peek(2);
    const bool compressed = signature.size() == 2 &&
                            static_cast<unsigned char>(signature[0]) == 0x1f &&
                            static_cast<unsigned char>(signature[1]) == 0x8b;

    std::unique_ptr<ByteSource> source;

    if (compressed)
    {
#ifdef FLUVEL_HAS_ZLIB
        source = std::make_unique<InflateSource>(file, path);
#else
        return failure(QObject::tr("The data of %1 is compressed, which this version cannot read.")
                           .arg(QFileInfo(path).fileName()));
#endif
    }
    else
    {
        source = std::make_unique<FileSource>(file, path);
    }

    // The header of 348 bytes, then the extensions up to the first voxel.
    constexpr qint64 kHeaderBytes = 348;

    QByteArray headerBytes(kHeaderBytes, '\0');

    if (!source->read(headerBytes.data(), kHeaderBytes))
        return failure(QObject::tr("Cannot read %1: %2").arg(path, source->error()));

    const auto header = volume_formats::parseNiftiHeader(headerBytes);

    if (!header.ok())
        return failure(QObject::tr("Cannot read %1: %2").arg(path, header.error));

    const qint64 voxels = static_cast<qint64>(header.width) * header.height * header.depth;

    if (voxels * bytesPerVoxel(header.type) > kMaxVolumeBytes)
        return failure(QObject::tr("The volume is too large (%1 x %2 x %3 voxels).")
                           .arg(header.width)
                           .arg(header.height)
                           .arg(header.depth));

    QByteArray skipped(1 << 16, '\0');

    for (qint64 left = header.headerLength - kHeaderBytes; left > 0;)
    {
        const qint64 n = std::min<qint64>(left, skipped.size());

        if (!source->read(skipped.data(), n))
            return failure(source->error());

        left -= n;
    }

    return readNiftiVoxelsOfType(*source, header, progress);
}

Result loadVolumeFile(const QString& path, const ProgressCallback& progress)
{
    const QString suffix = QFileInfo(path).suffix().toLower();

    if (suffix == QLatin1String("nrrd") || suffix == QLatin1String("nhdr"))
        return loadNrrd(path, progress);

    if (suffix == QLatin1String("mha") || suffix == QLatin1String("mhd"))
        return loadMetaImage(path, progress);

    // "nii.gz" has two suffixes.
    const QString name = QFileInfo(path).fileName().toLower();

    if (name.endsWith(QLatin1String(".nii")) || name.endsWith(QLatin1String(".nii.gz")))
        return loadNifti(path, progress);

    return failure(QObject::tr("Unsupported volume format: %1").arg(QFileInfo(path).fileName()));
}

Result loadImageSeries(const QStringList& files, const ProgressCallback& progress)
{
    if (files.isEmpty())
        return failure(QObject::tr("No image to load."));

    // A single multi-page file gives one slice per page.
    const bool multiPage = files.size() == 1;

    int total = files.size();

    if (multiPage)
    {
        QImageReader probe(files.first());
        total = std::max(probe.imageCount(), 1);
    }

    QSize size;
    std::shared_ptr<fluvel_ip::VolumeOwner<std::uint8_t>> volume;

    // For a multi-page file the same reader is kept: each read() gives the next page.
    QImageReader pageReader(files.first());

    for (int i = 0; i < total; ++i)
    {
        QImageReader fileReader(multiPage ? QString() : files[i]);
        QImageReader& reader = multiPage ? pageReader : fileReader;

        QString error;
        const QImage image = readGray(reader, error);

        if (image.isNull())
            return failure(QObject::tr("Cannot read %1: %2").arg(files[multiPage ? 0 : i], error));

        if (!volume)
        {
            size = image.size();

            const qint64 voxels = static_cast<qint64>(size.width()) * size.height() * total;

            if (voxels > kMaxVolumeBytes)
                return failure(QObject::tr("The volume is too large (%1 x %2 x %3 voxels).")
                                   .arg(size.width())
                                   .arg(size.height())
                                   .arg(total));

            volume = std::make_shared<fluvel_ip::VolumeOwner<std::uint8_t>>(size.width(),
                                                                            size.height(), total);
        }
        else if (image.size() != size)
        {
            return failure(QObject::tr("%1 is %2 x %3 but the first image is %4 x %5. "
                                       "All the images must have the same size.")
                               .arg(QFileInfo(files[multiPage ? 0 : i]).fileName())
                               .arg(image.width())
                               .arg(image.height())
                               .arg(size.width())
                               .arg(size.height()));
        }

        copySlice(image, volume->sliceData(i));

        if (progress && !progress(i + 1, total))
        {
            Result r;
            r.cancelled = true;
            return r;
        }
    }

    Result r;
    r.volume = std::make_shared<const AnyVolume>(std::move(*volume));
    return r;
}

} // namespace fluvel::volume_loader
