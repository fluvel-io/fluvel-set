// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "dicom_file.hpp"

#include <QByteArray>
#include <QByteArrayView>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

namespace fluvel::dicom_file
{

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

} // namespace fluvel::dicom_file
