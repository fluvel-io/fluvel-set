// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "raw_volume_store.hpp"

#include "volume_store_fields.hpp"

#include <QFileInfo>

#include <array>
#include <utility>

namespace fluvel
{

namespace
{

constexpr auto kWidthKey = "width";
constexpr auto kHeightKey = "height";
constexpr auto kDepthKey = "depth";
constexpr auto kHeaderKey = "header_bytes";
constexpr auto kTypeKey = "type";
constexpr auto kBigEndianKey = "big_endian";

/// Largest size of an axis, as in RawVolumeDialog.
constexpr int kMaxSize = 65535;

constexpr std::array kVoxelTypes{VoxelType::UInt8,  VoxelType::Int8,   VoxelType::UInt16,
                                 VoxelType::Int16,  VoxelType::UInt32, VoxelType::Int32,
                                 VoxelType::Float32};

/// Voxel type from its name ("uint16"...). The name is stored rather than the enum value, so
/// that reordering the enum does not change the meaning of the stored entries.
std::optional<VoxelType> voxelTypeFromName(const QString& name)
{
    for (const VoxelType type : kVoxelTypes)
    {
        if (name == QLatin1String(voxelTypeName(type)))
            return type;
    }

    return std::nullopt;
}

} // namespace

RawVolumeStore::RawVolumeStore(QString filePath)
    : store_(std::move(filePath), kMaxEntries)
{
}

QString RawVolumeStore::defaultFilePath()
{
    return PerFileStore::pathInSettingsDirectory(QStringLiteral("raw_volumes.ini"));
}

QString RawVolumeStore::keyFor(const QString& path)
{
    const QFileInfo info(path);

    if (!info.exists())
        return {};

    return PerFileStore::keyOf(info.canonicalFilePath().toUtf8() + '|' +
                               QByteArray::number(info.size()));
}

std::optional<volume_loader::RawParameters> RawVolumeStore::parametersFor(const QString& path) const
{
    namespace fields = volume_store_fields;

    const QVariantMap values = store_.read(keyFor(path));

    if (!values.contains(kWidthKey))
        return std::nullopt;

    const auto type = voxelTypeFromName(values.value(kTypeKey).toString());

    if (!type.has_value())
        return std::nullopt;

    volume_loader::RawParameters p;
    p.width = values.value(kWidthKey).toInt();
    p.height = values.value(kHeightKey).toInt();
    p.depth = values.value(kDepthKey).toInt();
    p.headerBytes = values.value(kHeaderKey).toLongLong();
    p.type = *type;
    p.bigEndian = values.value(kBigEndianKey).toBool();

    // An entry written before the orientation was kept has none: as stored.
    p.orientation = fields::readOrientation(values).value_or(VolumeOrientation{});

    // An entry written before the spacing was kept has none: 1 along each axis. One edited by
    // hand into a spacing that means nothing is not valid.
    if (fields::hasSpacing(values))
    {
        const auto spacing = fields::readSpacing(values);

        if (!spacing.has_value())
            return std::nullopt;

        p.spacing = *spacing;
    }
    else
        p.spacing = {1.0, 1.0, 1.0};

    // An entry edited by hand could hold values the dialog cannot show.
    const auto validSize = [](int size)
    {
        return size >= 1 && size <= kMaxSize;
    };

    if (!validSize(p.width) || !validSize(p.height) || !validSize(p.depth) || p.headerBytes < 0)
        return std::nullopt;

    return p;
}

void RawVolumeStore::save(const QString& path, const volume_loader::RawParameters& p) const
{
    namespace fields = volume_store_fields;

    QVariantMap values;
    values.insert(kWidthKey, p.width);
    values.insert(kHeightKey, p.height);
    values.insert(kDepthKey, p.depth);
    values.insert(kHeaderKey, p.headerBytes);
    values.insert(kTypeKey, QString::fromLatin1(voxelTypeName(p.type)));
    values.insert(kBigEndianKey, p.bigEndian);
    fields::writeOrientation(values, p.orientation);
    fields::writeSpacing(values, p.spacing);

    store_.write(keyFor(path), values);
}

} // namespace fluvel
