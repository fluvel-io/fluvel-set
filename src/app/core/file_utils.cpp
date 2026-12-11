// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "file_utils.hpp"

#ifdef FLUVEL_ENABLE_DICOM
#include "dicom_file.hpp"
#endif

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QImageWriter>
#include <QObject>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QStringList>

#include <algorithm>

namespace fluvel::file_utils
{

QString buildImageFilter()
{
    return QObject::tr("Image Files (%1)").arg(supportedImageExtensions(true));
}

QString supportedImageExtensions(bool includeDicom)
{
    QStringList patterns;

    const auto formats = QImageReader::supportedImageFormats();

    for (const QByteArray& format : formats)
    {
        patterns << "*." + QString::fromLatin1(format);
    }

#ifdef FLUVEL_ENABLE_DICOM
    if (includeDicom)
        patterns << "*.dcm" << "*.dicom";
#else
    Q_UNUSED(includeDicom);
#endif

    patterns.sort();

    return patterns.join(' ');
}

QString normalizeImageFormat(QString format)
{
    format = format.toLower();

    if (format == "jpeg")
        return "jpg";

    if (format == "tiff")
        return "tif";

    return format;
}

QString buildWritableImageFilter()
{
    QStringList filters;

    const QList<QByteArray> formats = writableImageFormats();

    for (const QByteArray& format : formats)
    {
        const QString ext = QString::fromLatin1(format).toLower();

        filters << QString("%1 (*.%2)").arg(ext.toUpper(), ext);
    }

    return filters.join(";;");
}

QString defaultExtensionFromFilter(const QString& selectedFilter)
{
    static const QRegularExpression kExtensionRegex(R"(\*\.(\w+))");

    QRegularExpressionMatch match = kExtensionRegex.match(selectedFilter);

    if (match.hasMatch())
        return match.captured(1);

    return {};
}

bool isSupportedImage(const QString& path)
{
    QImageReader reader(path);

    if (reader.canRead())
        return true;

#ifdef FLUVEL_ENABLE_DICOM
    return dicom_file::isDicomFile(path);
#else
    return false;
#endif
}

QString readableFileError(const QString& path)
{
    const QFileInfo info(path);

    if (!info.exists())
        return QObject::tr("File not found: %1").arg(QDir::toNativeSeparators(path));

    if (!info.isFile())
        return QObject::tr("%1 is not a file.").arg(QDir::toNativeSeparators(path));

    if (!info.isReadable())
        return QObject::tr("Cannot read %1: permission denied.")
            .arg(QDir::toNativeSeparators(path));

    return {};
}

QString strippedName(const QString& fullFilename)
{
    return QFileInfo(fullFilename).fileName();
}

QString makeUniqueFileName(const QString& filePath)
{
    QFileInfo fi(filePath);
    QString base = fi.completeBaseName();
    QString ext = fi.suffix();
    QDir dir = fi.dir();

    QString candidate = filePath;
    int index = 1;

    while (QFile::exists(candidate))
    {
        candidate = dir.filePath(QString("%1 (%2).%3").arg(base).arg(index++).arg(ext));
    }

    return candidate;
}

QList<QByteArray> writableImageFormats()
{
    auto formats = QImageWriter::supportedImageFormats();

    std::sort(formats.begin(), formats.end());

    return formats;
}

QString buildOutputFileName(const QString& directory, const QString& baseName,
                            const QString& extension, bool appendTimestamp)
{
    QString name = baseName;

    if (appendTimestamp)
        name += QDateTime::currentDateTime().toString("_yyyy-MM-dd_HH-mm-ss");

    if (!extension.isEmpty())
        name += "." + extension;

    return makeUniqueFileName(QDir(directory).filePath(name));
}

QString thirdPartyLicensesFolder()
{
    const QDir bin(QCoreApplication::applicationDirPath());

    const QStringList candidates = {
        // Windows
        bin.filePath(QStringLiteral("licenses")),
        // macOS: Contents/MacOS -> Contents/Resources
        bin.filePath(QStringLiteral("../Resources/licenses")),
        // Flatpak: /app/bin -> /app/share/licenses/<application id>
        bin.filePath(QStringLiteral("../share/licenses/") + QGuiApplication::desktopFileName()),
        // AppImage: usr/bin -> usr/share/licenses
        bin.filePath(QStringLiteral("../share/licenses")),
    };

    // The README tells the folder of the packages from a share/licenses of the system.
    for (const QString& candidate : candidates)
    {
        if (QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("README.txt"))))
            return QDir::cleanPath(candidate);
    }

    return {};
}

} // namespace fluvel::file_utils
