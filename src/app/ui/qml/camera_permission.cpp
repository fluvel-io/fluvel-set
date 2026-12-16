// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "camera_permission.hpp"

#if defined(FLUVEL_PLATFORM_MOBILE)
#include <QCoreApplication>
#include <QPermissions>
#endif

namespace fluvel
{

CameraPermission::CameraPermission(QObject* parent)
    : QObject(parent)
{
}

// NOLINTNEXTLINE(performance-unnecessary-value-param): the callback is copied into the request on
// mobile, where it is answered later.
void CameraPermission::request(std::function<void(bool granted)> callback)
{
#if defined(FLUVEL_PLATFORM_MOBILE)
    QCameraPermission permission;

    switch (qApp->checkPermission(permission))
    {
        case Qt::PermissionStatus::Granted:
            callback(true);
            return;

        case Qt::PermissionStatus::Denied:
            callback(false);
            return;

        case Qt::PermissionStatus::Undetermined:
            break;
    }

    qApp->requestPermission(permission, this,
                            [callback](const QPermission& answer)
                            { callback(answer.status() == Qt::PermissionStatus::Granted); });
#else
    callback(true);
#endif
}

} // namespace fluvel
