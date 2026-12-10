// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_geometry.hpp"

#include <QString>

#include <optional>

namespace fluvel
{

/**
 * @brief Remembers the orientation that the user chose for a volume file or folder.
 *
 * A file may give no orientation, or a wrong one: the user changes it after the loading (see
 * VolumeController::setOrientation()). When the same file or folder is opened again, its
 * orientation is the one chosen then, instead of the one of the file. DICOM is left out: its
 * orientation is reliable, and a choice of the user is never remembered for it (see
 * VolumeController).
 *
 * The orientations are kept in a small INI file next to the other settings files, like the
 * parameters of RawVolumeStore (which keeps the orientation of a raw file with its other
 * parameters). A file is identified by a hash of its canonical path and of its size, a folder by
 * a hash of its canonical path, so the INI file holds no path.
 *
 * The store is a plain value type: every call opens, updates and closes the file.
 */
class VolumeOrientationStore
{
public:
    /// Oldest entries are dropped beyond this count.
    static constexpr int kMaxEntries{200};

    /**
     * @brief Constructs a store backed by the given INI file.
     *
     * @param filePath Path of the INI file. Defaults to the settings directory.
     */
    explicit VolumeOrientationStore(QString filePath = defaultFilePath());

    /// Default INI file path, next to the other settings files.
    [[nodiscard]] static QString defaultFilePath();

    /// Orientation chosen for the file or folder, if any.
    [[nodiscard]] std::optional<VolumeOrientation> orientationFor(const QString& path) const;

    /// Remembers the orientation chosen for the file or folder.
    void save(const QString& path, const VolumeOrientation& orientation) const;

    /// Forgets the orientation chosen for the file or folder: it opens with its own again.
    void remove(const QString& path) const;

private:
    /// Key of a file or folder in the INI file, empty when it does not exist.
    [[nodiscard]] static QString keyFor(const QString& path);

    QString filePath_;
};

} // namespace fluvel
