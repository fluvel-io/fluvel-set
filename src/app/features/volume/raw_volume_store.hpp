// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_loader.hpp"

#include <QString>

#include <optional>

namespace fluvel
{

/**
 * @brief Remembers the parameters a raw volume file was last loaded with.
 *
 * A raw file does not describe its voxels, so the user enters them in RawVolumeDialog. When the
 * same file is opened again, the dialog starts from these parameters, and the user only has to fix
 * the field that was wrong (the voxel type, for example) instead of entering everything again.
 *
 * The orientation is kept with them: it is chosen in the display panel of the volume window (see
 * VolumeController::setOrientation()), and the file opens with it again.
 *
 * The parameters are kept in a small INI file stored next to the other settings files, like the
 * playback positions of MediaResumeStore. A file is identified by a hash of its canonical path and
 * of its size, so the INI file holds no path. The modification time is not part of the identity:
 * copying or touching a raw file does not change its layout, and a file whose size changed would
 * not match the stored parameters anyway.
 *
 * The store is a plain value type: every call opens, updates and closes the file.
 */
class RawVolumeStore
{
public:
    /// Oldest entries are dropped beyond this count.
    static constexpr int kMaxEntries{200};

    /**
     * @brief Constructs a store backed by the given INI file.
     *
     * @param filePath Path of the INI file. Defaults to the settings directory.
     */
    explicit RawVolumeStore(QString filePath = defaultFilePath());

    /// Default INI file path, next to the other settings files.
    [[nodiscard]] static QString defaultFilePath();

    /**
     * @brief Parameters the file was last loaded with.
     *
     * @return std::nullopt when the file is unknown, or when the stored entry is not valid.
     */
    [[nodiscard]] std::optional<volume_loader::RawParameters>
    parametersFor(const QString& path) const;

    /// Remembers the parameters the file was loaded with.
    void save(const QString& path, const volume_loader::RawParameters& parameters) const;

private:
    /// Key of a file in the INI file, empty when the file does not exist.
    [[nodiscard]] static QString keyFor(const QString& path);

    QString filePath_;
};

} // namespace fluvel
