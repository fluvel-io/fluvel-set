// SPDX-License-Identifier: CECILL-2.1

#include "gpu_viewport.hpp"

#include <QByteArray>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QString>
#include <QSurfaceFormat>

namespace fluvel::gpu_viewport
{

namespace
{

bool probe()
{
    const QByteArray forced = qgetenv("FLUVEL_GPU_VIEWER");
    if (forced == "0")
        return false;
    if (forced == "1")
        return true;

    QOpenGLContext context;
    context.setFormat(QSurfaceFormat::defaultFormat());
    if (!context.create())
        return false;

    QOffscreenSurface surface;
    surface.setFormat(context.format());
    surface.create();
    if (!surface.isValid() || !context.makeCurrent(&surface))
        return false;

    const char* renderer = reinterpret_cast<const char*>(
        context.functions()->glGetString(GL_RENDERER));
    const QString name = renderer ? QString::fromLatin1(renderer).toLower() : QString();
    context.doneCurrent();

    // The software rasterizers of Mesa and of the virtual machines.
    for (const char* software : {"llvmpipe", "softpipe", "swrast", "software", "microsoft basic"})
    {
        if (name.contains(QLatin1String(software)))
            return false;
    }

    return true;
}

} // namespace

bool isAvailable()
{
    static const bool available = probe();
    return available;
}

QOpenGLWidget* create()
{
    return isAvailable() ? new QOpenGLWidget : nullptr;
}

} // namespace fluvel::gpu_viewport
