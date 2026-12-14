// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QString>

/// Where the snapshots of the QML user interface go: the gallery on Android, the folder of
/// the pictures on the desktop. Not supported on iOS yet.
namespace fluvel::gallery
{

[[nodiscard]] bool isSupported();

/// Folder where an image must be written before being given to add().
[[nodiscard]] QString stagingDirectory();

/// Adds the image file to the gallery. On Android, the file is moved there.
[[nodiscard]] bool add(const QString& filePath);

} // namespace fluvel::gallery
