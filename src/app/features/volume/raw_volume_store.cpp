// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "raw_volume_store.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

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
constexpr auto kXToRightKey = "x_to_right";
constexpr auto kYToAnteriorKey = "y_to_anterior";
constexpr auto kZToSuperiorKey = "z_to_superior";
constexpr auto kSpacingXKey = "spacing_x";
constexpr auto kSpacingYKey = "spacing_y";
constexpr auto kSpacingZKey = "spacing_z";
constexpr auto kLastSeenKey = "last_seen";

/// Largest size of an axis, as in RawVolumeDialog.
constexpr int kMaxSize = 65535;

constexpr std::array kVoxelTypes{VoxelType::UInt8,  VoxelType::Int8,  VoxelType::UInt16,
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

/// Drops the oldest entries so that at most kMaxEntries remain.
void prune(QSettings& settings)
{
    const QStringList groups = settings.childGroups();

    if (groups.size() <= RawVolumeStore::kMaxEntries)
        return;

    std::vector<std::pair<qint64, QString>> entries;
    entries.reserve(static_cast<size_t>(groups.size()));

    for (const QString& group : groups)
        entries.emplace_back(settings.value(group + "/" + kLastSeenKey, 0).toLongLong(), group);

    std::ranges::sort(entries);

    const size_t excess = entries.size() - RawVolumeStore::kMaxEntries;

    for (size_t i = 0; i < excess; ++i)
        settings.remove(entries[i].second);
}

} // namespace

RawVolumeStore::RawVolumeStore(QString filePath)
    : filePath_(std::move(filePath))
{
}

QString RawVolumeStore::defaultFilePath()
{
    // Same directory as the other settings files (see ApplicationSettings).
    const QSettings base;

    return QFileInfo(base.fileName()).dir().absolutePath() + "/raw_volumes.ini";
}

QString RawVolumeStore::keyFor(const QString& path)
{
    const QFileInfo info(path);

    if (!info.exists())
        return {};

    const QByteArray identity =
        info.canonicalFilePath().toUtf8() + '|' + QByteArray::number(info.size());

    return QString::fromLatin1(QCryptographicHash::hash(identity, QCryptographicHash::Sha1).toHex());
}

std::optional<volume_loader::RawParameters> RawVolumeStore::parametersFor(const QString& path) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return std::nullopt;

    const QSettings settings(filePath_, QSettings::IniFormat);
    const QString prefix = key + "/";

    if (!settings.contains(prefix + kWidthKey))
        return std::nullopt;

    const auto type = voxelTypeFromName(settings.value(prefix + kTypeKey).toString());

    if (!type.has_value())
        return std::nullopt;

    volume_loader::RawParameters p;
    p.width = settings.value(prefix + kWidthKey).toInt();
    p.height = settings.value(prefix + kHeightKey).toInt();
    p.depth = settings.value(prefix + kDepthKey).toInt();
    p.headerBytes = settings.value(prefix + kHeaderKey).toLongLong();
    p.type = *type;
    p.bigEndian = settings.value(prefix + kBigEndianKey).toBool();
    p.orientation.xToRight = settings.value(prefix + kXToRightKey).toBool();
    p.orientation.yToAnterior = settings.value(prefix + kYToAnteriorKey).toBool();
    p.orientation.zToSuperior = settings.value(prefix + kZToSuperiorKey).toBool();

    // An entry written before the spacing was kept has none: 1 along each axis.
    p.spacing = {settings.value(prefix + kSpacingXKey, 1.0).toDouble(),
                 settings.value(prefix + kSpacingYKey, 1.0).toDouble(),
                 settings.value(prefix + kSpacingZKey, 1.0).toDouble()};

    // An entry edited by hand could hold values the dialog cannot show.
    const auto validSize = [](int size) { return size >= 1 && size <= kMaxSize; };

    const auto validSpacing = [](double s)
    {
        return std::isfinite(s) && s > 0.0;
    };

    if (!validSize(p.width) || !validSize(p.height) || !validSize(p.depth) || p.headerBytes < 0 ||
        !validSpacing(p.spacing.x) || !validSpacing(p.spacing.y) || !validSpacing(p.spacing.z))
        return std::nullopt;

    return p;
}

void RawVolumeStore::save(const QString& path, const volume_loader::RawParameters& p) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    const QString prefix = key + "/";

    settings.setValue(prefix + kWidthKey, p.width);
    settings.setValue(prefix + kHeightKey, p.height);
    settings.setValue(prefix + kDepthKey, p.depth);
    settings.setValue(prefix + kHeaderKey, p.headerBytes);
    settings.setValue(prefix + kTypeKey, QString::fromLatin1(voxelTypeName(p.type)));
    settings.setValue(prefix + kBigEndianKey, p.bigEndian);
    settings.setValue(prefix + kXToRightKey, p.orientation.xToRight);
    settings.setValue(prefix + kYToAnteriorKey, p.orientation.yToAnterior);
    settings.setValue(prefix + kZToSuperiorKey, p.orientation.zToSuperior);
    settings.setValue(prefix + kSpacingXKey, p.spacing.x);
    settings.setValue(prefix + kSpacingYKey, p.spacing.y);
    settings.setValue(prefix + kSpacingZKey, p.spacing.z);
    settings.setValue(prefix + kLastSeenKey, QDateTime::currentSecsSinceEpoch());

    prune(settings);
}

} // namespace fluvel
