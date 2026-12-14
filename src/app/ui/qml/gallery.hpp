// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QString>

#include <functional>

class QObject;

/// Where the snapshots of the QML user interface go: the gallery on Android, the photo
/// library on iOS, the folder of the pictures on the desktop.
namespace fluvel::gallery
{

/// Folder where an image must be written before being given to add().
[[nodiscard]] QString stagingDirectory();

/// Adds the image file to the gallery: on mobile, the file is moved there. done() tells
/// whether it succeeded, in the thread of context, possibly later (iOS asks for a
/// permission first).
void add(const QString& filePath, QObject* context, std::function<void(bool)> done);

} // namespace fluvel::gallery
