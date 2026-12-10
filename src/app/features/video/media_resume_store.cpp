// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "media_resume_store.hpp"

#include <QDateTime>
#include <QFileInfo>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace fluvel
{

namespace
{

constexpr auto kPositionKey = "position_ms";
constexpr auto kDurationKey = "duration_ms";

} // namespace

MediaResumeStore::MediaResumeStore(QString filePath)
    : store_(std::move(filePath), kMaxEntries)
{
}

QString MediaResumeStore::defaultFilePath()
{
    return PerFileStore::pathInSettingsDirectory(QStringLiteral("media_positions.ini"));
}

bool MediaResumeStore::isWorthResuming(qint64 positionMs, qint64 durationMs)
{
    return durationMs > 0 && positionMs >= kMinResumePositionMs &&
           positionMs <= durationMs - kEndMarginMs;
}

QString MediaResumeStore::keyFor(const QUrl& url)
{
    if (!url.isValid() || url.isEmpty())
        return {};

    QByteArray identity;

    if (url.isLocalFile())
    {
        const QFileInfo info(url.toLocalFile());

        if (!info.exists())
            return {};

        identity = info.canonicalFilePath().toUtf8() + '|' + QByteArray::number(info.size()) + '|' +
                   QByteArray::number(info.lastModified().toMSecsSinceEpoch());
    }
    else
    {
        // Credentials are not part of the identity (and must not be hashed
        // into a file anyone could compare against).
        identity = url.adjusted(QUrl::RemoveUserInfo | QUrl::RemoveFragment).toEncoded();
    }

    return PerFileStore::keyOf(identity);
}

std::optional<qint64> MediaResumeStore::positionFor(const QUrl& url, qint64 durationMs) const
{
    const QVariantMap values = store_.read(keyFor(url));

    if (!values.contains(kPositionKey))
        return std::nullopt;

    const qint64 position = values.value(kPositionKey).toLongLong();
    const qint64 storedDuration = values.value(kDurationKey).toLongLong();

    if (std::abs(storedDuration - durationMs) > kDurationToleranceMs)
        return std::nullopt;

    if (!isWorthResuming(position, durationMs))
        return std::nullopt;

    return std::max<qint64>(0, position - kRewindMs);
}

void MediaResumeStore::save(const QUrl& url, qint64 positionMs, qint64 durationMs) const
{
    const QString key = keyFor(url);

    // Nothing to resume: the entry goes.
    if (!isWorthResuming(positionMs, durationMs))
    {
        store_.removeEntry(key);
        return;
    }

    store_.write(key, {{kPositionKey, positionMs}, {kDurationKey, durationMs}});
}

void MediaResumeStore::forget(const QUrl& url) const
{
    store_.removeEntry(keyFor(url));
}

} // namespace fluvel
