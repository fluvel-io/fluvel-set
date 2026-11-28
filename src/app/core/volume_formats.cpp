// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_formats.hpp"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QStringList>

#include <array>
#include <cmath>
#include <optional>

namespace fluvel::volume_formats
{

namespace
{

Header failure(const QString& message)
{
    Header h;
    h.error = message;
    return h;
}

QString missingField(const QString& name)
{
    return QObject::tr("The header has no \"%1\" field.").arg(name);
}

QString unsupportedValue(const QString& name, const QString& value)
{
    return QObject::tr("The value \"%2\" of the field \"%1\" is not supported.").arg(name, value);
}

/// Reads "a b c" as 3 positive integers.
std::optional<std::array<int, 3>> parseSizes(const QString& text)
{
    const QStringList parts = text.simplified().split(' ', Qt::SkipEmptyParts);

    if (parts.size() != 3)
        return std::nullopt;

    std::array<int, 3> sizes{};

    for (int i = 0; i < 3; ++i)
    {
        bool ok = false;
        const int value = parts[i].toInt(&ok);

        if (!ok || value <= 0)
            return std::nullopt;

        sizes[static_cast<std::size_t>(i)] = value;
    }

    return sizes;
}

/// A spacing must be a finite positive number, otherwise 1 is used.
double validSpacing(double value)
{
    return std::isfinite(value) && value > 0.0 ? value : 1.0;
}

/// Reads "a b c" as 3 numbers.
std::optional<std::array<double, 3>> parseNumbers(const QString& text)
{
    const QStringList parts = text.simplified().split(' ', Qt::SkipEmptyParts);

    if (parts.size() != 3)
        return std::nullopt;

    std::array<double, 3> numbers{};

    for (int i = 0; i < 3; ++i)
    {
        bool ok = false;
        const double value = parts[i].toDouble(&ok);

        if (!ok)
            return std::nullopt;

        numbers[static_cast<std::size_t>(i)] = value;
    }

    return numbers;
}

/// Reads the lines of a header: splits the bytes at the line ends (LF or CRLF).
QStringList splitLines(const QByteArray& bytes, int from, int to)
{
    QStringList lines;
    int start = from;

    while (start < to)
    {
        int end = bytes.indexOf('\n', start);

        if (end < 0 || end > to)
            end = to;

        QByteArray line = bytes.mid(start, end - start);

        if (line.endsWith('\r'))
            line.chop(1);

        lines << QString::fromUtf8(line);
        start = end + 1;
    }

    return lines;
}

bool isTrue(const QString& value)
{
    const QString v = value.trimmed().toLower();
    return v == QLatin1String("true") || v == QLatin1String("1") || v == QLatin1String("yes");
}

// ------------------------------------------------------------------------------- NRRD

std::optional<VoxelType> nrrdType(const QString& name)
{
    const QString t = name.simplified().toLower();

    if (t == "uchar" || t == "unsigned char" || t == "uint8" || t == "uint8_t")
        return VoxelType::UInt8;

    if (t == "short" || t == "short int" || t == "signed short" || t == "signed short int" ||
        t == "int16" || t == "int16_t")
        return VoxelType::Int16;

    if (t == "ushort" || t == "unsigned short" || t == "unsigned short int" || t == "uint16" ||
        t == "uint16_t")
        return VoxelType::UInt16;

    if (t == "int" || t == "signed int" || t == "int32" || t == "int32_t")
        return VoxelType::Int32;

    if (t == "float")
        return VoxelType::Float32;

    return std::nullopt;
}

/// Length of the 3 vectors "(x,y,z) (x,y,z) (x,y,z)" of "space directions".
std::optional<std::array<double, 3>> nrrdDirectionLengths(const QString& text)
{
    static const QRegularExpression vectorRe(QStringLiteral("\\(([^)]*)\\)"));

    std::array<double, 3> lengths{};
    int count = 0;

    auto it = vectorRe.globalMatch(text);

    while (it.hasNext())
    {
        const auto match = it.next();
        const QStringList parts = match.captured(1).split(',', Qt::SkipEmptyParts);

        double sum = 0.0;

        for (const QString& part : parts)
        {
            bool ok = false;
            const double v = part.trimmed().toDouble(&ok);

            if (!ok)
                return std::nullopt;

            sum += v * v;
        }

        if (count >= 3)
            return std::nullopt;

        lengths[static_cast<std::size_t>(count++)] = std::sqrt(sum);
    }

    if (count != 3)
        return std::nullopt;

    return lengths;
}

/// Directions of the 3 axes named by a NRRD "space" ("RAS", "left-posterior-superior"...).
struct SpaceAxes
{
    bool xIsRight{false};
    bool yIsAnterior{false};
    bool zIsSuperior{false};
};

std::optional<SpaceAxes> parseNrrdSpace(const QString& text)
{
    QString s = text.trimmed().toLower();

    static const QHash<QString, QString> longNames = {
        {"right-anterior-superior", "ras"}, {"left-anterior-superior", "las"},
        {"left-posterior-superior", "lps"}, {"right-posterior-superior", "rps"},
        {"right-anterior-inferior", "rai"}, {"left-anterior-inferior", "lai"},
        {"left-posterior-inferior", "lpi"}, {"right-posterior-inferior", "rpi"}};

    if (const auto it = longNames.constFind(s); it != longNames.constEnd())
        s = it.value();

    if (s.size() != 3 || (s[0] != 'r' && s[0] != 'l') || (s[1] != 'a' && s[1] != 'p') ||
        (s[2] != 's' && s[2] != 'i'))
        return std::nullopt;

    return SpaceAxes{s[0] == 'r', s[1] == 'a', s[2] == 's'};
}

/**
 * @brief Orientation from the "space" and "space directions" fields of a NRRD header.
 *
 * Each array axis must run along its own axis of the space (the directions form a diagonal
 * matrix, the sign tells the way). Otherwise nothing is known and nothing is returned.
 */
std::optional<VolumeOrientation> nrrdOrientation(const QString& space, const QString& directions)
{
    const auto axes = parseNrrdSpace(space);

    if (!axes)
        return std::nullopt;

    static const QRegularExpression vectorRe(QStringLiteral("\\(([^)]*)\\)"));

    double m[3][3] = {};
    int count = 0;

    auto it = vectorRe.globalMatch(directions);

    while (it.hasNext())
    {
        const QStringList parts = it.next().captured(1).split(',', Qt::SkipEmptyParts);

        if (count >= 3 || parts.size() != 3)
            return std::nullopt;

        for (int j = 0; j < 3; ++j)
        {
            bool ok = false;
            m[count][j] = parts[j].trimmed().toDouble(&ok);

            if (!ok)
                return std::nullopt;
        }

        ++count;
    }

    if (count != 3)
        return std::nullopt;

    for (int i = 0; i < 3; ++i)
    {
        const double length = std::abs(m[i][0]) + std::abs(m[i][1]) + std::abs(m[i][2]);

        // A small tolerance for the tiny off-axis terms some scanners write.
        if (!(length > 0.0) || std::abs(m[i][i]) < 0.99 * length)
            return std::nullopt;
    }

    VolumeOrientation o;
    o.xToRight = axes->xIsRight == (m[0][0] > 0.0);
    o.yToAnterior = axes->yIsAnterior == (m[1][1] > 0.0);
    o.zToSuperior = axes->zIsSuperior == (m[2][2] > 0.0);
    return o;
}

/**
 * @brief Orientation from the "AnatomicalOrientation" of a MetaImage header ("RAI"...).
 *
 * Each letter is the side where the axis starts: "RAI" means x goes from the right toward the
 * left, y from the front toward the back, z from the feet toward the head.
 */
std::optional<VolumeOrientation> metaImageOrientation(const QString& text)
{
    const QString s = text.trimmed().toUpper();

    if (s.size() != 3 || (s[0] != 'R' && s[0] != 'L') || (s[1] != 'A' && s[1] != 'P') ||
        (s[2] != 'S' && s[2] != 'I'))
        return std::nullopt;

    VolumeOrientation o;
    o.xToRight = s[0] == 'L';
    o.yToAnterior = s[1] == 'P';
    o.zToSuperior = s[2] == 'I';
    return o;
}

} // namespace

Header parseNrrdHeader(const QByteArray& bytes)
{
    if (!bytes.startsWith("NRRD"))
        return failure(QObject::tr("This is not a NRRD file."));

    // The header ends at the first empty line (the data follows), or at the end of the bytes.
    int end = bytes.size();
    int dataStart = bytes.size();
    bool blankLineFound = false;

    for (int pos = 0; pos < bytes.size();)
    {
        int eol = bytes.indexOf('\n', pos);

        if (eol < 0)
            break;

        const int lineLength = eol - pos;
        const bool blank = lineLength == 0 || (lineLength == 1 && bytes[pos] == '\r');

        if (blank)
        {
            end = pos;
            dataStart = eol + 1;
            blankLineFound = true;
            break;
        }

        pos = eol + 1;
    }

    const QStringList lines = splitLines(bytes, 0, end);

    QString type;
    QString dimension;
    QString sizes;
    QString encoding;
    QString endian;
    QString directions;
    QString space;
    QString spacings;
    QString byteSkipText;
    QString lineSkipText;
    QString dataFile;

    for (int i = 1; i < lines.size(); ++i)
    {
        const QString& line = lines[i];

        if (line.isEmpty() || line.startsWith('#'))
            continue;

        const int colon = line.indexOf(':');

        // "key:=value" is a free key/value pair, not a field.
        if (colon <= 0 || (colon + 1 < line.size() && line[colon + 1] == '='))
            continue;

        const QString key = line.left(colon).trimmed().toLower();
        const QString value = line.mid(colon + 1).trimmed();

        if (key == "type")
            type = value;
        else if (key == "dimension")
            dimension = value;
        else if (key == "sizes")
            sizes = value;
        else if (key == "encoding")
            encoding = value;
        else if (key == "endian")
            endian = value;
        else if (key == "space directions")
            directions = value;
        else if (key == "space")
            space = value;
        else if (key == "spacings")
            spacings = value;
        else if (key == "byte skip")
            byteSkipText = value;
        else if (key == "line skip")
            lineSkipText = value;
        else if (key == "data file" || key == "datafile")
            dataFile = value;
    }

    const std::pair<const char*, const QString*> required[] = {
        {"type", &type}, {"dimension", &dimension}, {"sizes", &sizes}, {"encoding", &encoding}};

    for (const auto& [name, value] : required)
    {
        if (value->isEmpty())
            return failure(missingField(QString::fromLatin1(name)));
    }

    if (dimension.toInt() != 3)
        return failure(
            QObject::tr("The volume must have 3 dimensions, this one has %1.").arg(dimension));

    Header h;

    const auto sizeValues = parseSizes(sizes);

    if (!sizeValues)
        return failure(unsupportedValue("sizes", sizes));

    h.width = (*sizeValues)[0];
    h.height = (*sizeValues)[1];
    h.depth = (*sizeValues)[2];

    const auto voxelType = nrrdType(type);

    if (!voxelType)
        return failure(unsupportedValue("type", type));

    h.type = *voxelType;

    const QString enc = encoding.toLower();

    if (enc == "raw")
        h.compression = Compression::None;
    else if (enc == "gzip" || enc == "gz")
        h.compression = Compression::Deflate;
    else
        return failure(unsupportedValue("encoding", encoding));

    if (bytesPerVoxel(h.type) > 1)
    {
        const QString e = endian.toLower();

        if (e == "little")
            h.bigEndian = false;
        else if (e == "big")
            h.bigEndian = true;
        else if (e.isEmpty())
            return failure(missingField("endian"));
        else
            return failure(unsupportedValue("endian", endian));
    }

    if (!lineSkipText.isEmpty() && lineSkipText.toInt() != 0)
        return failure(unsupportedValue("line skip", lineSkipText));

    if (!byteSkipText.isEmpty())
    {
        bool ok = false;
        h.byteSkip = byteSkipText.toLongLong(&ok);

        if (!ok || h.byteSkip < -1 || (h.byteSkip == -1 && h.compression != Compression::None))
            return failure(unsupportedValue("byte skip", byteSkipText));
    }

    // The voxel spacing: lengths of the "space directions", else "spacings", else 1.
    if (const auto lengths = nrrdDirectionLengths(directions))
    {
        h.spacing = {validSpacing((*lengths)[0]), validSpacing((*lengths)[1]),
                     validSpacing((*lengths)[2])};
    }
    else if (const auto numbers = parseNumbers(spacings))
    {
        h.spacing = {validSpacing((*numbers)[0]), validSpacing((*numbers)[1]),
                     validSpacing((*numbers)[2])};
    }

    if (const auto orientation = nrrdOrientation(space, directions))
        h.orientation = *orientation;

    if (!dataFile.isEmpty())
    {
        // Lists of files and numbered files ("slice%03d.raw 1 100 1") are not supported.
        if (dataFile.startsWith("LIST", Qt::CaseInsensitive) || dataFile.contains('%'))
            return failure(unsupportedValue("data file", dataFile));

        h.dataFile = dataFile;
    }
    else if (!blankLineFound && dataStart >= bytes.size())
    {
        return failure(QObject::tr("The end of the header was not found."));
    }

    h.headerLength = dataStart;
    return h;
}

// ------------------------------------------------------------------------- MetaImage

namespace
{

std::optional<VoxelType> metaType(const QString& name)
{
    const QString t = name.trimmed().toUpper();

    if (t == "MET_UCHAR")
        return VoxelType::UInt8;

    if (t == "MET_SHORT")
        return VoxelType::Int16;

    if (t == "MET_USHORT")
        return VoxelType::UInt16;

    if (t == "MET_INT")
        return VoxelType::Int32;

    if (t == "MET_FLOAT")
        return VoxelType::Float32;

    return std::nullopt;
}

} // namespace

Header parseMetaImageHeader(const QByteArray& bytes)
{
    QString ndims;
    QString dimSize;
    QString elementType;
    QString spacing;
    QString elementSize;
    QString anatomicalOrientation;
    QString byteOrderMsb;
    QString binaryData;
    QString compressed;
    QString headerSize;
    QString channels;
    QString dataFile;

    bool dataFileFound = false;
    int headerLength = bytes.size();

    for (int pos = 0; pos < bytes.size();)
    {
        int eol = bytes.indexOf('\n', pos);
        const bool lastLine = eol < 0;

        if (lastLine)
            eol = bytes.size();

        QByteArray raw = bytes.mid(pos, eol - pos);

        if (raw.endsWith('\r'))
            raw.chop(1);

        const QString line = QString::fromUtf8(raw);
        const int equal = line.indexOf('=');

        if (equal > 0)
        {
            const QString key = line.left(equal).trimmed().toLower();
            const QString value = line.mid(equal + 1).trimmed();

            if (key == "ndims")
                ndims = value;
            else if (key == "dimsize")
                dimSize = value;
            else if (key == "elementtype")
                elementType = value;
            else if (key == "elementspacing")
                spacing = value;
            else if (key == "elementsize")
                elementSize = value;
            else if (key == "anatomicalorientation")
                anatomicalOrientation = value;
            else if (key == "elementbyteordermsb" || key == "binarydatabyteordermsb")
                byteOrderMsb = value;
            else if (key == "binarydata")
                binaryData = value;
            else if (key == "compresseddata")
                compressed = value;
            else if (key == "headersize")
                headerSize = value;
            else if (key == "elementnumberofchannels")
                channels = value;
            else if (key == "elementdatafile")
            {
                dataFile = value;
                dataFileFound = true;
                headerLength = lastLine ? bytes.size() : eol + 1;
                break;
            }
        }

        if (lastLine)
            break;

        pos = eol + 1;
    }

    if (!dataFileFound)
        return failure(missingField("ElementDataFile"));

    const std::pair<const char*, const QString*> required[] = {
        {"NDims", &ndims}, {"DimSize", &dimSize}, {"ElementType", &elementType}};

    for (const auto& [name, value] : required)
    {
        if (value->isEmpty())
            return failure(missingField(QString::fromLatin1(name)));
    }

    if (ndims.toInt() != 3)
        return failure(
            QObject::tr("The volume must have 3 dimensions, this one has %1.").arg(ndims));

    Header h;

    const auto sizes = parseSizes(dimSize);

    if (!sizes)
        return failure(unsupportedValue("DimSize", dimSize));

    h.width = (*sizes)[0];
    h.height = (*sizes)[1];
    h.depth = (*sizes)[2];

    const auto voxelType = metaType(elementType);

    if (!voxelType)
        return failure(unsupportedValue("ElementType", elementType));

    h.type = *voxelType;

    if (!channels.isEmpty() && channels.toInt() > 1)
        return failure(unsupportedValue("ElementNumberOfChannels", channels));

    if (!binaryData.isEmpty() && !isTrue(binaryData))
        return failure(unsupportedValue("BinaryData", binaryData));

    h.bigEndian = isTrue(byteOrderMsb);
    h.compression = isTrue(compressed) ? Compression::Deflate : Compression::None;

    if (!headerSize.isEmpty())
    {
        bool ok = false;
        h.byteSkip = headerSize.toLongLong(&ok);

        if (!ok || h.byteSkip < -1 || (h.byteSkip == -1 && h.compression != Compression::None))
            return failure(unsupportedValue("HeaderSize", headerSize));
    }

    // The spacing: ElementSpacing, else ElementSize, else 1.
    if (const auto numbers = parseNumbers(spacing.isEmpty() ? elementSize : spacing))
    {
        h.spacing = {validSpacing((*numbers)[0]), validSpacing((*numbers)[1]),
                     validSpacing((*numbers)[2])};
    }

    if (const auto orientation = metaImageOrientation(anatomicalOrientation))
        h.orientation = *orientation;

    if (dataFile.compare(QLatin1String("LOCAL"), Qt::CaseInsensitive) != 0)
    {
        if (dataFile.startsWith("LIST", Qt::CaseInsensitive) || dataFile.contains('%'))
            return failure(unsupportedValue("ElementDataFile", dataFile));

        h.dataFile = dataFile;
    }

    h.headerLength = headerLength;
    return h;
}

} // namespace fluvel::volume_formats
