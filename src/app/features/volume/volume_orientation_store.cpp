// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_orientation_store.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

#include <algorithm>
#include <utility>
#include <vector>

namespace fluvel
{

namespace
{

constexpr auto kXToRightKey = "x_to_right";
constexpr auto kYToAnteriorKey = "y_to_anterior";
constexpr auto kZToSuperiorKey = "z_to_superior";
constexpr auto kLastSeenKey = "last_seen";

/// Drops the oldest entries so that at most kMaxEntries remain.
void prune(QSettings& settings)
{
    const QStringList groups = settings.childGroups();

    if (groups.size() <= VolumeOrientationStore::kMaxEntries)
        return;

    std::vector<std::pair<qint64, QString>> entries;
    entries.reserve(static_cast<size_t>(groups.size()));

    for (const QString& group : groups)
        entries.emplace_back(settings.value(group + "/" + kLastSeenKey, 0).toLongLong(), group);

    std::ranges::sort(entries);

    const size_t excess = entries.size() - VolumeOrientationStore::kMaxEntries;

    for (size_t i = 0; i < excess; ++i)
        settings.remove(entries[i].second);
}

} // namespace

VolumeOrientationStore::VolumeOrientationStore(QString filePath)
    : filePath_(std::move(filePath))
{
}

QString VolumeOrientationStore::defaultFilePath()
{
    // Same directory as the other settings files (see ApplicationSettings).
    const QSettings base;

    return QFileInfo(base.fileName()).dir().absolutePath() + "/volume_orientations.ini";
}

QString VolumeOrientationStore::keyFor(const QString& path)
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

std::optional<VolumeOrientation> VolumeOrientationStore::orientationFor(const QString& path) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return std::nullopt;

    const QSettings settings(filePath_, QSettings::IniFormat);
    const QString prefix = key + "/";

    if (!settings.contains(prefix + kXToRightKey))
        return std::nullopt;

    return VolumeOrientation{settings.value(prefix + kXToRightKey).toBool(),
                             settings.value(prefix + kYToAnteriorKey).toBool(),
                             settings.value(prefix + kZToSuperiorKey).toBool()};
}

void VolumeOrientationStore::save(const QString& path, const VolumeOrientation& orientation) const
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

void VolumeOrientationStore::remove(const QString& path) const
{
    const QString key = keyFor(path);

    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.remove(key);
}

} // namespace fluvel
