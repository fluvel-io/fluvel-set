// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_geometry.hpp"
#include "volume_view.hpp"

#include <QString>

#include <optional>

namespace fluvel
{

/**
 * @brief Remembers the orientation and the spacing that the user chose for a volume file or
 *        folder.
 *
 * A file may give no orientation or spacing, or wrong ones: the user changes them after the
 * loading (see VolumeController::setOrientation() and VolumeController::setSpacing()). When the
 * same file or folder is opened again, it gets the ones chosen then, instead of those of the
 * file. Each of them is remembered on its own: a file may have a chosen spacing and its own
 * orientation.
 *
 * DICOM is left out: its orientation and spacing are reliable, and a choice of the user is never
 * remembered for it (see VolumeController). A raw file keeps them with its other parameters in
 * RawVolumeStore.
 *
 * They are kept in a small INI file next to the other settings files, like the parameters of
 * RawVolumeStore. A file is identified by a hash of its canonical path and of its size, a folder
 * by a hash of its canonical path, so the INI file holds no path.
 *
 * The store is a plain value type: every call opens, updates and closes the file.
 */
class VolumeGeometryStore
{
public:
    /// Oldest entries are dropped beyond this count.
    static constexpr int kMaxEntries{200};

    /// What was chosen for a file or folder: each part may be missing.
    struct Entry
    {
        std::optional<VolumeOrientation> orientation;
        std::optional<fluvel_ip::VoxelSpacing> spacing;
    };

    /**
     * @brief Constructs a store backed by the given INI file.
     *
     * @param filePath Path of the INI file. Defaults to the settings directory.
     */
    explicit VolumeGeometryStore(QString filePath = defaultFilePath());

    /// Default INI file path, next to the other settings files.
    [[nodiscard]] static QString defaultFilePath();

    /// What was chosen for the file or folder (nothing when it is unknown).
    [[nodiscard]] Entry entryFor(const QString& path) const;

    /// Remembers the orientation chosen for the file or folder.
    void saveOrientation(const QString& path, const VolumeOrientation& orientation) const;

    /// Forgets the orientation chosen for the file or folder: it opens with its own again.
    void forgetOrientation(const QString& path) const;

    /// Remembers the spacing chosen for the file or folder.
    void saveSpacing(const QString& path, const fluvel_ip::VoxelSpacing& spacing) const;

    /// Forgets the spacing chosen for the file or folder: it opens with its own again.
    void forgetSpacing(const QString& path) const;

private:
    /// Key of a file or folder in the INI file, empty when it does not exist.
    [[nodiscard]] static QString keyFor(const QString& path);

    /// Removes @p names of the entry of @p path, and the entry itself when nothing is left.
    void forget(const QString& path, const QStringList& names) const;

    QString filePath_;
};

} // namespace fluvel
