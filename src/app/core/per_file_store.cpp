// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "per_file_store.hpp"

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

/// When an entry was last written (seconds since the epoch), to drop the oldest ones.
constexpr auto kLastSeenKey = "last_seen";

/// Drops the oldest entries so that at most @p maxEntries remain.
void prune(QSettings& settings, int maxEntries)
{
    const QStringList groups = settings.childGroups();

    if (groups.size() <= maxEntries)
        return;

    std::vector<std::pair<qint64, QString>> entries;
    entries.reserve(static_cast<std::size_t>(groups.size()));

    for (const QString& group : groups)
        entries.emplace_back(settings.value(group + "/" + kLastSeenKey, 0).toLongLong(), group);

    std::ranges::sort(entries);

    const std::size_t excess = entries.size() - static_cast<std::size_t>(std::max(maxEntries, 0));

    for (std::size_t i = 0; i < excess; ++i)
        settings.remove(entries[i].second);
}

} // namespace

PerFileStore::PerFileStore(QString filePath, int maxEntries)
    : filePath_(std::move(filePath))
    , maxEntries_(maxEntries)
{
}

QString PerFileStore::pathInSettingsDirectory(const QString& fileName)
{
    // Same directory as the other settings files (see ApplicationSettings).
    const QSettings base;

    return QFileInfo(base.fileName()).dir().absolutePath() + "/" + fileName;
}

QString PerFileStore::keyOf(const QByteArray& identity)
{
    if (identity.isEmpty())
        return {};

    return QString::fromLatin1(
        QCryptographicHash::hash(identity, QCryptographicHash::Sha1).toHex());
}

QVariantMap PerFileStore::read(const QString& key) const
{
    QVariantMap values;

    if (key.isEmpty())
        return values;

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.beginGroup(key);

    const QStringList names = settings.childKeys();

    for (const QString& name : names)
    {
        if (name != QLatin1String(kLastSeenKey))
            values.insert(name, settings.value(name));
    }

    return values;
}

void PerFileStore::write(const QString& key, const QVariantMap& values) const
{
    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.beginGroup(key);

    for (auto it = values.cbegin(); it != values.cend(); ++it)
        settings.setValue(it.key(), it.value());

    settings.setValue(kLastSeenKey, QDateTime::currentSecsSinceEpoch());
    settings.endGroup();

    prune(settings, maxEntries_);
}

void PerFileStore::remove(const QString& key, const QStringList& names) const
{
    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.beginGroup(key);

    for (const QString& name : names)
        settings.remove(name);

    // Only the date is left (or nothing): there is nothing to keep.
    QStringList left = settings.childKeys();
    left.removeAll(QLatin1String(kLastSeenKey));
    settings.endGroup();

    if (left.isEmpty())
        settings.remove(key);
}

void PerFileStore::removeEntry(const QString& key) const
{
    if (key.isEmpty())
        return;

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.remove(key);
}

} // namespace fluvel
