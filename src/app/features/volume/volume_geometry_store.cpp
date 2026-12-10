// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_geometry_store.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace fluvel
{

namespace
{

constexpr auto kXToRightKey = "x_to_right";
constexpr auto kYToAnteriorKey = "y_to_anterior";
constexpr auto kZToSuperiorKey = "z_to_superior";
constexpr auto kSpacingXKey = "spacing_x";
constexpr auto kSpacingYKey = "spacing_y";
constexpr auto kSpacingZKey = "spacing_z";
constexpr auto kLastSeenKey = "last_seen";

/// Drops the oldest entries so that at most kMaxEntries remain.
void prune(QSettings& settings)
{
    const QStringList groups = settings.childGroups();

    if (groups.size() <= VolumeGeometryStore::kMaxEntries)
        return;

    std::vector<std::pair<qint64, QString>> entries;
    entries.reserve(static_cast<size_t>(groups.size()));

    for (const QString& group : groups)
        entries.emplace_back(settings.value(group + "/" + kLastSeenKey, 0).toLongLong(), group);

    std::ranges::sort(entries);

    const size_t excess = entries.size() - VolumeGeometryStore::kMaxEntries;

    for (size_t i = 0; i < excess; ++i)
        settings.remove(entries[i].second);
}

} // namespace

VolumeGeometryStore::VolumeGeometryStore(QString filePath)
    : filePath_(std::move(filePath))
{
}

QString VolumeGeometryStore::defaultFilePath()
{
    // Same directory as the other settings files (see ApplicationSettings).
    const QSettings base;

    return QFileInfo(base.fileName()).dir().absolutePath() + "/volume_geometry.ini";
}

QString VolumeGeometryStore::keyFor(const QString& path)
{
    const QFileInfo info(path);

    if (!info.exists())
        return {};

    // The size of a folder means nothing: its path alone identifies it.
    const QByteArray identity =
        info.canonicalFilePath().toUtf8() + '|' +
        (info.isDir() ? QByteArrayLiteral("folder") : QByteArray::number(info.size()));

    return QString::fromLatin1(
        QCryptographicHash::hash(identity, QCryptographicHash::Sha1).toHex());
}

VolumeGeometryStore::Entry VolumeGeometryStore::entryFor(const QString& path) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return {};

    const QSettings settings(filePath_, QSettings::IniFormat);
    const QString prefix = key + "/";

    Entry entry;

    if (settings.contains(prefix + kXToRightKey))
    {
        entry.orientation = VolumeOrientation{settings.value(prefix + kXToRightKey).toBool(),
                                              settings.value(prefix + kYToAnteriorKey).toBool(),
                                              settings.value(prefix + kZToSuperiorKey).toBool()};
    }

    if (settings.contains(prefix + kSpacingXKey))
    {
        const fluvel_ip::VoxelSpacing spacing{settings.value(prefix + kSpacingXKey).toDouble(),
                                              settings.value(prefix + kSpacingYKey).toDouble(),
                                              settings.value(prefix + kSpacingZKey).toDouble()};

        // An entry edited by hand could hold a spacing that means nothing.
        const auto valid = [](double s)
        {
            return std::isfinite(s) && s > 0.0;
        };

        if (valid(spacing.x) && valid(spacing.y) && valid(spacing.z))
            entry.spacing = spacing;
    }

    return entry;
}

void VolumeGeometryStore::saveOrientation(const QString& path,
                                          const VolumeOrientation& orientation) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    const QString prefix = key + "/";

    settings.setValue(prefix + kXToRightKey, orientation.xToRight);
    settings.setValue(prefix + kYToAnteriorKey, orientation.yToAnterior);
    settings.setValue(prefix + kZToSuperiorKey, orientation.zToSuperior);
    settings.setValue(prefix + kLastSeenKey, QDateTime::currentSecsSinceEpoch());

    prune(settings);
}

void VolumeGeometryStore::forgetOrientation(const QString& path) const
{
    forget(path, {kXToRightKey, kYToAnteriorKey, kZToSuperiorKey});
}

void VolumeGeometryStore::saveSpacing(const QString& path,
                                      const fluvel_ip::VoxelSpacing& spacing) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    const QString prefix = key + "/";

    settings.setValue(prefix + kSpacingXKey, spacing.x);
    settings.setValue(prefix + kSpacingYKey, spacing.y);
    settings.setValue(prefix + kSpacingZKey, spacing.z);
    settings.setValue(prefix + kLastSeenKey, QDateTime::currentSecsSinceEpoch());

    prune(settings);
}

void VolumeGeometryStore::forgetSpacing(const QString& path) const
{
    forget(path, {kSpacingXKey, kSpacingYKey, kSpacingZKey});
}

void VolumeGeometryStore::forget(const QString& path, const QStringList& names) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.beginGroup(key);

    for (const QString& name : names)
        settings.remove(name);

    // Only the date is left: the file opens with its own geometry, nothing to keep.
    const bool empty = settings.childKeys() == QStringList{kLastSeenKey};
    settings.endGroup();

    if (empty)
        settings.remove(key);
}

} // namespace fluvel
