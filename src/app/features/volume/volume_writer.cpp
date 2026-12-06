// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_writer.hpp"

#include <QByteArray>
#include <QObject>
#include <QSaveFile>

#include <algorithm>
#include <cstring>

#ifdef FLUVEL_HAS_ZLIB
#include <zlib.h>
#endif

namespace fluvel::volume_formats
{

namespace
{

constexpr int kNiftiHeaderBytes = 348;
constexpr int kNiftiVoxelOffset = 352; // The header and the 4 bytes of the (empty) extension.

#ifdef FLUVEL_HAS_ZLIB

/// The bytes of a gzip stream that holds @p header then @p voxels. Empty on failure.
QByteArray gzip(const QByteArray& header, std::span<const std::uint8_t> voxels)
{
    z_stream stream{};

    // 15 + 16: window of 32 KiB, and a gzip header and trailer.
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) !=
        Z_OK)
        return {};

    QByteArray out;
    std::array<char, 1 << 16> chunk{};

    const auto run = [&](const unsigned char* data, std::size_t size, int flush)
    {
        // A stream takes at most 4 GiB - 1 at once: the input is given in parts.
        std::size_t done = 0;

        do
        {
            const std::size_t part = std::min<std::size_t>(size - done, 1u << 30);
            stream.next_in = const_cast<Bytef*>(data + done);
            stream.avail_in = static_cast<uInt>(part);

            const int partFlush = done + part == size ? flush : Z_NO_FLUSH;

            do
            {
                stream.next_out = reinterpret_cast<Bytef*>(chunk.data());
                stream.avail_out = static_cast<uInt>(chunk.size());

                if (deflate(&stream, partFlush) == Z_STREAM_ERROR)
                    return false;

                out.append(chunk.data(), static_cast<qsizetype>(chunk.size() - stream.avail_out));
            } while (stream.avail_out == 0);

            done += part;
        } while (done < size);

        return true;
    };

    const bool ok = run(reinterpret_cast<const unsigned char*>(header.constData()),
                        static_cast<std::size_t>(header.size()), Z_NO_FLUSH) &&
                    run(voxels.data(), voxels.size(), Z_FINISH);

    deflateEnd(&stream);
    return ok ? out : QByteArray{};
}

#endif // FLUVEL_HAS_ZLIB

void putInt16(QByteArray& b, int offset, std::int16_t v)
{
    std::memcpy(b.data() + offset, &v, sizeof v); // Little endian: the machines are.
}

void putInt32(QByteArray& b, int offset, std::int32_t v)
{
    std::memcpy(b.data() + offset, &v, sizeof v);
}

void putFloat(QByteArray& b, int offset, float v)
{
    std::memcpy(b.data() + offset, &v, sizeof v);
}

/// Sign of the axis of the patient (x right, y anterior, z superior) each axis of the volume
/// follows.
std::array<double, 3> signsOf(const VolumeOrientation& o)
{
    return {o.xToRight ? 1.0 : -1.0, o.yToAnterior ? 1.0 : -1.0, o.zToSuperior ? 1.0 : -1.0};
}

QByteArray niftiHeader(const MaskGeometry& g)
{
    QByteArray h(kNiftiVoxelOffset, '\0');

    const std::array<double, 3> spacing{g.spacing.x, g.spacing.y, g.spacing.z};
    const auto sign = signsOf(g.orientation);
    const std::array<double, 3> origin = g.origin.value_or(std::array<double, 3>{0.0, 0.0, 0.0});

    putInt32(h, 0, kNiftiHeaderBytes);

    putInt16(h, 40, 3); // dim[0]
    putInt16(h, 42, static_cast<std::int16_t>(g.width));
    putInt16(h, 44, static_cast<std::int16_t>(g.height));
    putInt16(h, 46, static_cast<std::int16_t>(g.depth));

    for (int i = 4; i < 8; ++i)
        putInt16(h, 40 + 2 * i, 1);

    putInt16(h, 70, 2); // datatype: uint8
    putInt16(h, 72, 8); // bitpix

    putFloat(h, 76, 1.0f); // pixdim[0]: qfac
    putFloat(h, 80, static_cast<float>(spacing[0]));
    putFloat(h, 84, static_cast<float>(spacing[1]));
    putFloat(h, 88, static_cast<float>(spacing[2]));

    putFloat(h, 108, static_cast<float>(kNiftiVoxelOffset));
    putFloat(h, 112, 1.0f); // scl_slope
    h[123] = 2;             // xyzt_units: millimeters

    // The sform tells where the voxels are: the axes of the volume follow those of the patient.
    putInt16(h, 254, 1); // sform_code: scanner anatomical coordinates

    for (int row = 0; row < 3; ++row)
    {
        const int base = 280 + 16 * row;

        for (int col = 0; col < 3; ++col)
        {
            const double value = row == col ? sign[static_cast<std::size_t>(row)] *
                                                  spacing[static_cast<std::size_t>(row)]
                                            : 0.0;
            putFloat(h, base + 4 * col, static_cast<float>(value));
        }

        putFloat(h, base + 12, static_cast<float>(origin[static_cast<std::size_t>(row)]));
    }

    std::memcpy(h.data() + 344, "n+1", 4); // magic, with its end of string

    return h;
}

QByteArray nrrdHeader(const MaskGeometry& g, bool compressed)
{
    const std::array<double, 3> spacing{g.spacing.x, g.spacing.y, g.spacing.z};
    const auto sign = signsOf(g.orientation);

    const auto vector = [&](int axis)
    {
        std::array<double, 3> v{};
        v[static_cast<std::size_t>(axis)] =
            sign[static_cast<std::size_t>(axis)] * spacing[static_cast<std::size_t>(axis)];

        return QStringLiteral("(%1,%2,%3)")
            .arg(QString::number(v[0], 'g', 9), QString::number(v[1], 'g', 9),
                 QString::number(v[2], 'g', 9));
    };

    QString text = QStringLiteral("NRRD0004\n"
                                  "type: uchar\n"
                                  "dimension: 3\n"
                                  "space: right-anterior-superior\n"
                                  "sizes: %1 %2 %3\n"
                                  "space directions: %4 %5 %6\n"
                                  "kinds: domain domain domain\n"
                                  "endian: little\n"
                                  "encoding: %7\n")
                       .arg(g.width)
                       .arg(g.height)
                       .arg(g.depth)
                       .arg(vector(0), vector(1), vector(2))
                       .arg(compressed ? QStringLiteral("gzip") : QStringLiteral("raw"));

    if (g.origin)
        text += QStringLiteral("space origin: (%1,%2,%3)\n")
                    .arg((*g.origin)[0], 0, 'g', 9)
                    .arg((*g.origin)[1], 0, 'g', 9)
                    .arg((*g.origin)[2], 0, 'g', 9);

    text += QLatin1Char('\n'); // The blank line ends the header.
    return text.toLatin1();
}

/// Writes @p head then @p body (the voxels as they are, or compressed) to @p path.
QString writeAll(const QString& path, const QByteArray& head, const QByteArray& body)
{
    QSaveFile file(path);

    if (!file.open(QIODevice::WriteOnly))
        return QObject::tr("Cannot write %1: %2").arg(path, file.errorString());

    const bool ok = file.write(head) == head.size() && file.write(body) == body.size();

    if (!ok || !file.commit())
        return QObject::tr("Cannot write %1: %2").arg(path, file.errorString());

    return {};
}

/// The voxels as bytes, compressed (gzip, with @p head in front of them in the stream) or not.
QByteArray payload(const QByteArray& head, std::span<const std::uint8_t> voxels, bool compress,
                   QString& error)
{
    if (!compress)
        return QByteArray(reinterpret_cast<const char*>(voxels.data()),
                          static_cast<qsizetype>(voxels.size()));

#ifdef FLUVEL_HAS_ZLIB
    QByteArray bytes = gzip(head, voxels);

    if (bytes.isEmpty())
        error = QObject::tr("The data could not be compressed.");

    return bytes;
#else
    Q_UNUSED(head)
    error = QObject::tr("This version cannot write compressed files.");
    return {};
#endif
}

} // namespace

bool compressionAvailable() noexcept
{
#ifdef FLUVEL_HAS_ZLIB
    return true;
#else
    return false;
#endif
}

std::optional<FileFormat> formatOfPath(const QString& path)
{
    const QString lower = path.toLower();

    if (lower.endsWith(QLatin1String(".nrrd")))
        return FileFormat::Nrrd;

    if (lower.endsWith(QLatin1String(".nii")) || lower.endsWith(QLatin1String(".nii.gz")))
        return FileFormat::Nifti;

    return std::nullopt;
}

QString writeMask(const QString& path, FileFormat format, const MaskGeometry& g,
                  std::span<const std::uint8_t> voxels)
{
    const std::size_t expected = static_cast<std::size_t>(std::max(g.width, 0)) *
                                 static_cast<std::size_t>(std::max(g.height, 0)) *
                                 static_cast<std::size_t>(std::max(g.depth, 0));

    if (expected == 0 || voxels.size() != expected)
        return QObject::tr("The mask does not have the size of the volume.");

    QString error;

    if (format == FileFormat::Nifti)
    {
        // The sizes of the NIfTI-1 header are 16-bit.
        if (g.width > 32767 || g.height > 32767 || g.depth > 32767)
            return QObject::tr("The volume is too large for this format.");

        const QByteArray head = niftiHeader(g);

        // In a ".nii.gz" file the header is compressed with the voxels.
        if (path.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive))
        {
            const QByteArray body = payload(head, voxels, true, error);
            return error.isEmpty() ? writeAll(path, {}, body) : error;
        }

        return writeAll(path, head, payload(head, voxels, false, error));
    }

    // In a NRRD file only the voxels are compressed: the header stays readable.
    const bool compress = compressionAvailable();
    const QByteArray body = payload({}, voxels, compress, error);

    return error.isEmpty() ? writeAll(path, nrrdHeader(g, compress), body) : error;
}

} // namespace fluvel::volume_formats
