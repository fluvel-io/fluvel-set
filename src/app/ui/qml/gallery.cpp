// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "gallery.hpp"

#include <QDir>
#include <QStandardPaths>

#ifdef Q_OS_IOS
#include <QCoreApplication>
#include <QFile>
#include <QPointer>
#endif

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJniArray>
#include <QJniObject>
#endif

namespace fluvel::gallery
{

#ifdef Q_OS_IOS
// In gallery_ios.mm.
void addToPhotos(const QString& filePath, std::function<void(bool)> done);
#endif

QString stagingDirectory()
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    const QString path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(path);
    return path;
#else
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
#endif
}

// NOLINTNEXTLINE(performance-unnecessary-value-param): "done" is moved into the callback on iOS.
void add(const QString& filePath, QObject* context, std::function<void(bool)> done)
{
#if defined(Q_OS_ANDROID)
    Q_UNUSED(context)

    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly))
    {
        done(false);
        return;
    }

    const QJniArray<jbyte> data(file.readAll());
    const QJniObject androidContext = QNativeInterface::QAndroidApplication::context();
    const QJniObject name = QJniObject::fromString(QFileInfo(filePath).fileName());

    const jboolean added = QJniObject::callStaticMethod<jboolean>(
        "org/fluvel/set/GalleryStore", "saveImage",
        "(Landroid/content/Context;[BLjava/lang/String;)Z", androidContext.object(),
        data.arrayObject(), name.object());

    file.remove();
    done(added == JNI_TRUE);
#elif defined(Q_OS_IOS)
    // Called back on a thread of the system: the answer is brought back to the interface.
    addToPhotos(filePath,
                [context = QPointer<QObject>(context), done = std::move(done)](bool added)
                {
                    QMetaObject::invokeMethod(
                        qApp,
                        [context, done, added]
                        {
                            if (context)
                                done(added);
                        },
                        Qt::QueuedConnection);
                });

    // Already read by addToPhotos().
    QFile::remove(filePath);
#else
    Q_UNUSED(context)

    // Already written where it belongs.
    done(!filePath.isEmpty());
#endif
}

} // namespace fluvel::gallery
