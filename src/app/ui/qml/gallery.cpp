// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "gallery.hpp"

#include <QStandardPaths>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJniArray>
#include <QJniObject>
#endif

namespace fluvel::gallery
{

bool isSupported()
{
#ifdef Q_OS_IOS
    return false;
#else
    return true;
#endif
}

QString stagingDirectory()
{
#ifdef Q_OS_ANDROID
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
#else
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
#endif
}

bool add(const QString& filePath)
{
#ifdef Q_OS_ANDROID
    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QJniArray<jbyte> data(file.readAll());
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    const QJniObject name = QJniObject::fromString(QFileInfo(filePath).fileName());

    const jboolean added = QJniObject::callStaticMethod<jboolean>(
        "org/fluvel/set/GalleryStore", "saveImage",
        "(Landroid/content/Context;[BLjava/lang/String;)Z", context.object(), data.arrayObject(),
        name.object());

    file.remove();

    return added == JNI_TRUE;
#else
    // Already written where it belongs.
    return !filePath.isEmpty();
#endif
}

} // namespace fluvel::gallery
