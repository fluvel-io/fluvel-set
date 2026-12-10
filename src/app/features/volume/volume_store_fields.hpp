// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_geometry.hpp"
#include "volume_view.hpp"

#include <QStringList>
#include <QVariantMap>

#include <optional>

/**
 * @brief The values of a volume that the stores keep for a file (see PerFileStore), each one
 *        under the same names whatever the store.
 *
 * A store writes the values it keeps into the named values of an entry, and reads them back.
 * Reading is strict: a value missing from an entry (written before the store kept it) or edited
 * by hand into something that means nothing gives no value, and the store chooses its default.
 * Another value (the intensity window, for example) is added here the same way, then kept by any
 * store that wants it.
 */
namespace fluvel::volume_store_fields
{

/// Writes the orientation into the values of an entry.
void writeOrientation(QVariantMap& values, const VolumeOrientation& orientation);

/// The orientation of an entry, nothing when it has none.
[[nodiscard]] std::optional<VolumeOrientation> readOrientation(const QVariantMap& values);

/// The names of the orientation, to remove it from an entry (see PerFileStore::remove()).
[[nodiscard]] QStringList orientationNames();

/// Writes the spacing into the values of an entry.
void writeSpacing(QVariantMap& values, const fluvel_ip::VoxelSpacing& spacing);

/// True when the entry has a spacing, valid or not.
[[nodiscard]] bool hasSpacing(const QVariantMap& values);

/// The spacing of an entry, nothing when it has none or when it is not valid (not a positive
/// finite number along each axis).
[[nodiscard]] std::optional<fluvel_ip::VoxelSpacing> readSpacing(const QVariantMap& values);

/// The names of the spacing, to remove it from an entry (see PerFileStore::remove()).
[[nodiscard]] QStringList spacingNames();

} // namespace fluvel::volume_store_fields
