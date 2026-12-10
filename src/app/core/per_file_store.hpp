// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace fluvel
{

/**
 * @brief A small INI file that keeps a few values for each file (or folder, or URL) the user
 *        worked on.
 *
 * The common part of the stores that remember something about a file: the parameters of a raw
 * volume (RawVolumeStore), the geometry chosen for a volume (VolumeGeometryStore), the playback
 * position of a media (MediaResumeStore). Each of them keeps a PerFileStore and decides two
 * things only:
 * - the identity of an entry (see keyOf()): what makes two files the same one for it (a path
 *   and a size, a modification time, an URL...);
 * - the values of an entry, as named values (see read() and write()). Adding a value to a store
 *   is adding a name: the entries written before simply do not have it, and the store gives its
 *   default then.
 *
 * Each entry is a group of the INI file, named after a hash, so the file holds no path. It also
 * records when it was last written; beyond the maximum number of entries, the oldest ones are
 * dropped.
 *
 * A plain value type: every call opens, updates and closes the file. It is meant for a few calls
 * per minute from the main thread, not for a hot path.
 */
class PerFileStore
{
public:
    /**
     * @brief Constructs a store backed by an INI file.
     *
     * @param filePath Path of the INI file (see pathInSettingsDirectory()).
     * @param maxEntries Oldest entries are dropped beyond this count.
     */
    PerFileStore(QString filePath, int maxEntries);

    /// Path of an INI file named @p fileName, next to the other settings files.
    [[nodiscard]] static QString pathInSettingsDirectory(const QString& fileName);

    /**
     * @brief Key of an entry from its identity: a hash, so that the INI file holds no path.
     *
     * @param identity What identifies the entry for the store (empty: no key).
     * @return The key, empty when @p identity is empty.
     */
    [[nodiscard]] static QString keyOf(const QByteArray& identity);

    /// Path of the INI file.
    [[nodiscard]] const QString& filePath() const noexcept
    {
        return filePath_;
    }

    /// Oldest entries are dropped beyond this count.
    [[nodiscard]] int maxEntries() const noexcept
    {
        return maxEntries_;
    }

    /**
     * @brief The values of an entry.
     *
     * @return The named values, empty when the entry is unknown or the key is empty. The date of
     *         the last write is not one of them.
     */
    [[nodiscard]] QVariantMap read(const QString& key) const;

    /**
     * @brief Writes values into an entry, creating it if needed.
     *
     * The other values of the entry are kept. The entry is dated, and the oldest entries are
     * dropped beyond maxEntries(). Nothing is done for an empty key.
     */
    void write(const QString& key, const QVariantMap& values) const;

    /**
     * @brief Removes some values of an entry.
     *
     * The entry itself goes when no value is left in it. Nothing is done for an empty key.
     */
    void remove(const QString& key, const QStringList& names) const;

    /// Removes a whole entry. Nothing is done for an empty key.
    void removeEntry(const QString& key) const;

private:
    QString filePath_;
    int maxEntries_;
};

} // namespace fluvel
