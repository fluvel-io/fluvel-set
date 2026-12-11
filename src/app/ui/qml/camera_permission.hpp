// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QObject>

#include <functional>

namespace fluvel
{

/**
 * @brief Asks the system for the permission to use the camera.
 *
 * Android and iOS ask the user at run time; the desktop needs no permission.
 */
class CameraPermission final : public QObject
{
    Q_OBJECT

public:
    explicit CameraPermission(QObject* parent = nullptr);

    /// Call @p callback with the answer, at once when it is already known.
    void request(std::function<void(bool granted)> callback);
};

} // namespace fluvel
