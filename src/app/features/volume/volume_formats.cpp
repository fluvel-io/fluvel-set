// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_formats.hpp"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QStringList>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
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

/// Type of the voxels in a file: the type of the volume, and whether the file holds doubles.
struct StoredType
{
    VoxelType type{VoxelType::UInt8};
    bool asDouble{false};

    StoredType(VoxelType t, bool isDouble = false)
        : type(t)
        , asDouble(isDouble)
    {
    }
};

std::optional<StoredType> nrrdType(const QString& name)
{
    const QString t = name.simplified().toLower();

    if (t == "uchar" || t == "unsigned char" || t == "uint8" || t == "uint8_t")
        return VoxelType::UInt8;

    if (t == "signed char" || t == "int8" || t == "int8_t")
        return VoxelType::Int8;

    if (t == "uint" || t == "unsigned int" || t == "uint32" || t == "uint32_t")
        return VoxelType::UInt32;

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

    // A volume holds no 64-bit floats: they are read as 32-bit ones.
    if (t == "double")
        return StoredType{VoxelType::Float32, true};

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

/**
 * @brief How the axes of the file become the axes of the volume, and where they point.
 *
 * @c order tells for each axis of the volume (x, y, z) which axis of the file it is (0 for the
 * columns, 1 for the rows, 2 for the slices).
 */
struct AxisAssignment
{
    std::array<int, 3> order{0, 1, 2};
    VolumeOrientation orientation;
};

/**
 * @brief Finds the axes of the volume from the direction of each axis of the file.
 *
 * @p m gives, for each axis of the file (second index), its direction in the space of the
 * patient (first index: x to the right, y to the front, z to the head). Each axis of the file
 * is given the axis of the patient it follows the most, as long as it is within 45 degrees of
 * it (a scanner often tilts the slices a little): it can differ from the axis of the same rank
 * (a file of sagittal slices). Nothing is returned when two axes of the file follow the same
 * axis of the patient, or when one of them is too oblique: the volume is then shown as stored.
 */
std::optional<AxisAssignment> assignAxes(const double (&m)[3][3])
{
    std::array<int, 3> patientAxisOf{};
    std::array<bool, 3> used{};
    AxisAssignment out;

    for (int c = 0; c < 3; ++c)
    {
        const double norm = std::sqrt(m[0][c] * m[0][c] + m[1][c] * m[1][c] + m[2][c] * m[2][c]);

        int best = 0;

        for (int r = 1; r < 3; ++r)
        {
            if (std::abs(m[r][c]) > std::abs(m[best][c]))
                best = r;
        }

        // The cosine of 45 degrees is 0.707: below it the closest axis is not clear.
        if (!(norm > 0.0) || std::abs(m[best][c]) < 0.7 * norm ||
            used[static_cast<std::size_t>(best)])
            return std::nullopt;

        used[static_cast<std::size_t>(best)] = true;
        patientAxisOf[static_cast<std::size_t>(c)] = best;
        out.order[static_cast<std::size_t>(best)] = c;
    }

    const auto positive = [&](int patientAxis)
    {
        const int c = out.order[static_cast<std::size_t>(patientAxis)];
        return m[patientAxis][c] > 0.0;
    };

    out.orientation.xToRight = positive(0);
    out.orientation.yToAnterior = positive(1);
    out.orientation.zToSuperior = positive(2);
    return out;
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

/// The point "(x,y,z)" of a NRRD "space origin" field.
std::optional<std::array<double, 3>> parseNrrdPoint(const QString& text)
{
    const QString inner = text.trimmed().remove('(').remove(')').replace(',', ' ');
    return parseNumbers(inner);
}

/**
 * @brief Axes of the volume from the "space" and "space directions" fields of a NRRD header.
 *
 * Nothing is returned when the header has no space or directions, or when they do not give a
 * clear axis of the patient to each axis of the array (see assignAxes()).
 */
std::optional<AxisAssignment> nrrdOrientation(const QString& space, const QString& directions)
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

    // The directions are in the space of the file, which can be left, posterior or inferior
    // where the patient space is right, anterior and superior: signs are turned to the latter.
    const double sign[3] = {axes->xIsRight ? 1.0 : -1.0, axes->yIsAnterior ? 1.0 : -1.0,
                            axes->zIsSuperior ? 1.0 : -1.0};

    double ras[3][3] = {};

    for (int file = 0; file < 3; ++file)
        for (int space = 0; space < 3; ++space)
            ras[space][file] = m[file][space] * sign[space];

    return assignAxes(ras);
}

/**
 * @brief Axes of the volume from the "AnatomicalOrientation" of a MetaImage header ("RAI"...).
 *
 * There is one letter per axis of the file, in this order: each is the side where the axis
 * starts, so "RAI" means x goes from the right toward the left, y from the front toward the back,
 * z from the feet toward the head. The three letters can come in any order ("PIR"), but must
 * name the left-right, front-back and head-feet axes once each.
 */
std::optional<AxisAssignment> metaImageOrientation(const QString& text)
{
    const QString s = text.trimmed().toUpper();

    if (s.size() != 3)
        return std::nullopt;

    double ras[3][3] = {};

    for (int file = 0; file < 3; ++file)
    {
        // The axis starts at the letter: it goes toward the other side.
        switch (s[file].unicode())
        {
            case 'R':
                ras[0][file] = -1.0;
                break;
            case 'L':
                ras[0][file] = 1.0;
                break;
            case 'A':
                ras[1][file] = -1.0;
                break;
            case 'P':
                ras[1][file] = 1.0;
                break;
            case 'S':
                ras[2][file] = -1.0;
                break;
            case 'I':
                ras[2][file] = 1.0;
                break;
            default:
                return std::nullopt;
        }
    }

    // Each axis of the patient is named once: assignAxes() would otherwise give it twice.
    return assignAxes(ras);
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
    QString spaceOrigin;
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
        else if (key == "space origin")
            spaceOrigin = value;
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

    h.type = voxelType->type;
    h.storedAsDouble = voxelType->asDouble;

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

    if (const auto axes = nrrdOrientation(space, directions))
    {
        h.orientation = axes->orientation;
        h.axisOrder = axes->order;

        // The origin is in the space of the file: turned to right, anterior and superior.
        if (const auto point = parseNrrdPoint(spaceOrigin))
        {
            const auto named = parseNrrdSpace(space);

            h.origin = std::array<double, 3>{(*point)[0] * (named->xIsRight ? 1.0 : -1.0),
                                             (*point)[1] * (named->yIsAnterior ? 1.0 : -1.0),
                                             (*point)[2] * (named->zIsSuperior ? 1.0 : -1.0)};
        }
    }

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

std::optional<StoredType> metaType(const QString& name)
{
    const QString t = name.trimmed().toUpper();

    if (t == "MET_UCHAR")
        return VoxelType::UInt8;

    if (t == "MET_CHAR")
        return VoxelType::Int8;

    if (t == "MET_UINT")
        return VoxelType::UInt32;

    if (t == "MET_SHORT")
        return VoxelType::Int16;

    if (t == "MET_USHORT")
        return VoxelType::UInt16;

    if (t == "MET_INT")
        return VoxelType::Int32;

    if (t == "MET_FLOAT")
        return VoxelType::Float32;

    // A volume holds no 64-bit floats: they are read as 32-bit ones.
    if (t == "MET_DOUBLE")
        return StoredType{VoxelType::Float32, true};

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
    QString offset;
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
            else if (key == "offset" || key == "position" || key == "origin")
                offset = value;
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

    h.type = voxelType->type;
    h.storedAsDouble = voxelType->asDouble;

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

    if (const auto axes = metaImageOrientation(anatomicalOrientation))
    {
        h.orientation = axes->orientation;
        h.axisOrder = axes->order;

        // MetaImage positions are in the LPS space of ITK: x and y are turned to right and
        // anterior.
        if (const auto point = parseNumbers(offset))
            h.origin = std::array<double, 3>{-(*point)[0], -(*point)[1], (*point)[2]};
    }

    if (dataFile.compare(QLatin1String("LOCAL"), Qt::CaseInsensitive) != 0)
    {
        if (dataFile.startsWith("LIST", Qt::CaseInsensitive) || dataFile.contains('%'))
            return failure(unsupportedValue("ElementDataFile", dataFile));

        h.dataFile = dataFile;
    }

    h.headerLength = headerLength;
    return h;
}

namespace
{

NiftiHeader niftiFailure(const QString& message)
{
    NiftiHeader h;
    h.error = message;
    return h;
}

/// Reads the fields of a NIfTI header, in the byte order of the file.
class NiftiReader
{
public:
    NiftiReader(const QByteArray& bytes, bool bigEndian)
        : data_(reinterpret_cast<const uchar*>(bytes.constData()))
        , bigEndian_(bigEndian)
    {
    }

    qint16 int16At(int offset) const
    {
        return bigEndian_ ? qFromBigEndian<qint16>(data_ + offset)
                          : qFromLittleEndian<qint16>(data_ + offset);
    }

    qint32 int32At(int offset) const
    {
        return bigEndian_ ? qFromBigEndian<qint32>(data_ + offset)
                          : qFromLittleEndian<qint32>(data_ + offset);
    }

    double floatAt(int offset) const
    {
        const auto bits = static_cast<quint32>(int32At(offset));
        float value = 0.0F;
        std::memcpy(&value, &bits, sizeof(value));
        return static_cast<double>(value);
    }

    int byteAt(int offset) const
    {
        return data_[offset];
    }

private:
    const uchar* data_;
    bool bigEndian_;
};

constexpr int kNiftiHeaderBytes = 348;

} // namespace

NiftiHeader parseNiftiHeader(const QByteArray& bytes)
{
    if (bytes.size() < kNiftiHeaderBytes)
        return niftiFailure(QObject::tr("The file is too short to be a NIfTI file."));

    // The size of the header tells the byte order: 348 in one of them.
    const auto* raw = reinterpret_cast<const uchar*>(bytes.constData());
    const qint32 asLittle = qFromLittleEndian<qint32>(raw);
    const qint32 asBig = qFromBigEndian<qint32>(raw);

    if (asLittle == 540 || asBig == 540)
        return niftiFailure(QObject::tr("The NIfTI-2 format is not supported."));

    if (asLittle != kNiftiHeaderBytes && asBig != kNiftiHeaderBytes)
        return niftiFailure(QObject::tr("This is not a NIfTI-1 file."));

    const bool bigEndian = asLittle != kNiftiHeaderBytes;
    const NiftiReader r(bytes, bigEndian);

    if (std::memcmp(bytes.constData() + 344, "n+1\0", 4) != 0)
    {
        if (std::memcmp(bytes.constData() + 344, "ni1\0", 4) == 0)
            return niftiFailure(QObject::tr("The NIfTI files made of a pair (.hdr and .img) are "
                                            "not supported."));

        return niftiFailure(QObject::tr("This is not a NIfTI-1 file."));
    }

    NiftiHeader h;
    h.bigEndian = bigEndian;

    // dim[0] is the number of dimensions, then the size of each one.
    const int dimensions = r.int16At(40);

    if (dimensions < 2 || dimensions > 7)
        return niftiFailure(
            QObject::tr("The number of dimensions (%1) is not valid.").arg(dimensions));

    std::array<int, 3> size{1, 1, 1};

    for (int i = 1; i <= dimensions; ++i)
    {
        const int n = r.int16At(40 + 2 * i);

        if (n <= 0)
            return niftiFailure(
                QObject::tr("The size along the dimension %1 is not valid (%2).").arg(i).arg(n));

        if (i <= 3)
            size[static_cast<std::size_t>(i - 1)] = n;
        else if (n > 1)
            return niftiFailure(QObject::tr("The files of more than 3 dimensions are not "
                                            "supported."));
    }

    h.width = size[0];
    h.height = size[1];
    h.depth = size[2];

    switch (r.int16At(70))
    {
        case 2:
            h.storedType = NiftiStoredType::UInt8;
            h.type = VoxelType::UInt8;
            break;
        case 256:
            h.storedType = NiftiStoredType::Int8;
            h.type = VoxelType::Int8;
            break;
        case 512:
            h.storedType = NiftiStoredType::UInt16;
            h.type = VoxelType::UInt16;
            break;
        case 4:
            h.storedType = NiftiStoredType::Int16;
            h.type = VoxelType::Int16;
            break;
        case 768:
            h.storedType = NiftiStoredType::UInt32;
            h.type = VoxelType::UInt32;
            break;
        case 8:
            h.storedType = NiftiStoredType::Int32;
            h.type = VoxelType::Int32;
            break;
        case 16:
            h.storedType = NiftiStoredType::Float32;
            h.type = VoxelType::Float32;
            break;
        case 64:
            h.storedType = NiftiStoredType::Float64;
            h.type = VoxelType::Float32;
            h.storedAsDouble = true;
            break;
        default:
            return niftiFailure(
                QObject::tr("The voxel type (code %1) is not supported.").arg(r.int16At(70)));
    }

    // A slope of 0 means that there is no scaling.
    const double slope = r.floatAt(112);
    const double intercept = r.floatAt(116);

    if (slope != 0.0 && std::isfinite(slope) && std::isfinite(intercept))
    {
        h.slope = slope;
        h.intercept = intercept;
    }

    if (h.scaled())
        h.type = VoxelType::Float32;

    // Where the voxels start: after the header and the extensions, in the decompressed data.
    const double offset = r.floatAt(108);

    if (!(offset >= kNiftiHeaderBytes) || offset > 1.0e9)
        return niftiFailure(
            QObject::tr("The position of the voxels (%1) is not valid.").arg(offset));

    h.headerLength = static_cast<qint64>(offset);

    // The spacing is in the unit of the file: converted to millimeters.
    const int unit = r.byteAt(123) & 7;
    const double toMillimeters = unit == 1 ? 1000.0 : unit == 3 ? 0.001 : 1.0;

    const auto spacingAt = [&](int axis)
    {
        const double value = r.floatAt(76 + 4 * axis) * toMillimeters;
        return std::isfinite(value) && value > 0.0 ? value : 1.0;
    };

    h.spacing.x = spacingAt(1);
    h.spacing.y = spacingAt(2);
    h.spacing.z = spacingAt(3);

    // The orientation comes from the sform, else from the qform.
    double m[3][3] = {};
    bool known = false;

    std::array<double, 3> offsets{};

    if (r.int16At(254) > 0)
    {
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 3; ++col)
                m[row][col] = r.floatAt(280 + 16 * row + 4 * col);

            offsets[static_cast<std::size_t>(row)] = r.floatAt(280 + 16 * row + 12);
        }

        known = true;
    }
    else if (r.int16At(252) > 0)
    {
        const double b = r.floatAt(256);
        const double c = r.floatAt(260);
        const double d = r.floatAt(264);
        const double a = std::sqrt(std::max(0.0, 1.0 - (b * b + c * c + d * d)));
        const double qfac = r.floatAt(76) < 0.0 ? -1.0 : 1.0;

        const double rotation[3][3] = {
            {a * a + b * b - c * c - d * d, 2.0 * (b * c - a * d), 2.0 * (b * d + a * c)},
            {2.0 * (b * c + a * d), a * a + c * c - b * b - d * d, 2.0 * (c * d - a * b)},
            {2.0 * (b * d - a * c), 2.0 * (c * d + a * b), a * a + d * d - b * b - c * c}};

        const double scale[3] = {h.spacing.x, h.spacing.y, h.spacing.z * qfac};

        for (int axis = 0; axis < 3; ++axis)
            offsets[static_cast<std::size_t>(axis)] = r.floatAt(268 + 4 * axis);

        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col)
                m[row][col] = rotation[row][col] * scale[col];

        known = true;
    }

    if (known)
    {
        // m is indexed by [axis of the space][axis of the voxels], as assignAxes() wants.
        if (const auto axes = assignAxes(m))
        {
            h.orientation = axes->orientation;
            h.axisOrder = axes->order;

            // The offsets are in millimeters (or in the unit of the file) and already in the
            // right, anterior, superior space of NIfTI.
            if (std::isfinite(offsets[0]) && std::isfinite(offsets[1]) &&
                std::isfinite(offsets[2]))
            {
                h.origin = std::array<double, 3>{offsets[0] * toMillimeters,
                                                 offsets[1] * toMillimeters,
                                                 offsets[2] * toMillimeters};
            }
        }
    }

    return h;
}

} // namespace fluvel::volume_formats
