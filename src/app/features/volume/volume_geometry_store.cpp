// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_geometry_store.hpp"

#include "volume_store_fields.hpp"

#include <QFileInfo>

#include <utility>

namespace fluvel
{

namespace fields = volume_store_fields;

VolumeGeometryStore::VolumeGeometryStore(QString filePath)
    : store_(std::move(filePath), kMaxEntries)
{
}

QString VolumeGeometryStore::defaultFilePath()
{
    return PerFileStore::pathInSettingsDirectory(QStringLiteral("volume_geometry.ini"));
}

QString VolumeGeometryStore::keyFor(const QString& path)
{
    const QFileInfo info(path);

    if (!info.exists())
        return {};

    // The size of a folder means nothing: its path alone identifies it.
    return PerFileStore::keyOf(
        info.canonicalFilePath().toUtf8() + '|' +
        (info.isDir() ? QByteArrayLiteral("folder") : QByteArray::number(info.size())));
}

VolumeGeometryStore::Entry VolumeGeometryStore::entryFor(const QString& path) const
{
    const QVariantMap values = store_.read(keyFor(path));

    // A spacing edited by hand into something that means nothing is ignored.
    return {fields::readOrientation(values), fields::readSpacing(values)};
}

void VolumeGeometryStore::saveOrientation(const QString& path,
                                          const VolumeOrientation& orientation) const
{
    QVariantMap values;
    fields::writeOrientation(values, orientation);

    store_.write(keyFor(path), values);
}

void VolumeGeometryStore::forgetOrientation(const QString& path) const
{
    store_.remove(keyFor(path), fields::orientationNames());
}

void VolumeGeometryStore::saveSpacing(const QString& path,
                                      const fluvel_ip::VoxelSpacing& spacing) const
{
    QVariantMap values;
    fields::writeSpacing(values, spacing);

    store_.write(keyFor(path), values);
}

void VolumeGeometryStore::forgetSpacing(const QString& path) const
{
    store_.remove(keyFor(path), fields::spacingNames());
}

} // namespace fluvel
