// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#ifdef FLUVEL_PLATFORM_WINDOWS
#include <shobjidl_core.h>
#include <windows.h>
#endif

// clang-format off
#if defined(FLUVEL_ENABLE_QML_UI)
    #include "video_qml_app.hpp"
#elif defined(FLUVEL_PLATFORM_MOBILE)
    #include "video_window.hpp"
#else
    #include "image_window.hpp"
#endif
// clang-format on

#include "application_settings.hpp"
#include "frame_clock.hpp"
#include "icon_loader.hpp"
#include "translator.hpp"

#include <QCoreApplication>
#include <QGuiApplication>

#if !defined(FLUVEL_ENABLE_QML_UI)
    #include <QApplication>
#endif

int main(int argc, char* argv[])
{
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "");

#ifdef FLUVEL_PLATFORM_ANDROID
    // A video decoded by the hardware stays on the GPU, and the processing thread cannot read
    // its frames: the sound plays and the picture is black. Decode in software, which gives the
    // frames in memory, as the camera does. An empty list means no hardware decoding.
    if (!qEnvironmentVariableIsSet("QT_FFMPEG_DECODING_HW_DEVICE_TYPES"))
        qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "");
#endif

#if defined(FLUVEL_ENABLE_QML_UI)
    // The QML user interface does not use Qt Widgets.
    QGuiApplication app(argc, argv);
#else
    QApplication app(argc, argv);

    // The widget windows of the sessions open and close each other.
    QApplication::setQuitOnLastWindowClosed(false);
#endif

#ifdef FLUVEL_PLATFORM_WINDOWS
    SetCurrentProcessExplicitAppUserModelID(L"io.github.fluvel_io.fluvel-set");
#endif

    QCoreApplication::setOrganizationName("fluvel");
    QCoreApplication::setOrganizationDomain("fluvel-io.github.io");
    QCoreApplication::setApplicationName("fluvel-set");

#ifdef FLUVEL_PLATFORM_LINUX
    QGuiApplication::setDesktopFileName("io.github.fluvel_io.fluvel-set");
#endif

    QGuiApplication::setApplicationDisplayName("Fluvel Set");

    fluvel::FrameClock::init();

    const auto& config = fluvel::ApplicationSettings::instance();
    fluvel::Language language = config.appLanguage();

    const fluvel::Translator translator(app, language);

#ifdef FLUVEL_PLATFORM_DESKTOP
    QGuiApplication::setWindowIcon(fluvel::il::desktopAppIcon());
#endif

#if defined(FLUVEL_ENABLE_QML_UI)

    return fluvel::runVideoQmlApp(app);

#else

#if defined(FLUVEL_PLATFORM_MOBILE)
    auto root = std::make_unique<fluvel::VideoWindow>();
#else
    auto root = std::make_unique<fluvel::ImageWindow>();
#endif

    root->show();

    return QApplication::exec();

#endif
}
