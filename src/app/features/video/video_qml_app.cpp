// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_qml_app.hpp"

#include "application_settings.hpp"
#include "camera_permission.hpp"
#include "icon_loader.hpp"
#include "image_session_model.hpp"
#include "video_session_model.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#include <memory>

namespace fluvel
{

int runVideoQmlApp(QGuiApplication& app)
{
    // Material everywhere, the desktop included: the interface looks as on a phone.
    QQuickStyle::setStyle(QStringLiteral("Material"));

#ifdef FLUVEL_PLATFORM_DESKTOP
    // The drawing, as for the widget windows: sharp at the size the desktop asks for.
    QGuiApplication::setWindowIcon(il::appIcon());
#endif

    std::unique_ptr<VideoSessionModel> session;
    std::unique_ptr<ImageSessionModel> imageSession;
    std::unique_ptr<QQmlApplicationEngine> engine;

    // The display settings are not saved at each change. A phone may kill an application
    // that is in the background: save when it leaves the foreground.
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &app,
                     [](Qt::ApplicationState state)
                     {
                         if (state != Qt::ApplicationActive)
                             ApplicationSettings::instance().saveQuiet();
                     });

    // The camera can only be opened once the user allowed it: the session and the
    // interface are created after the answer.
    CameraPermission permission;

    permission.request(
        [&](bool cameraAllowed)
        {
            session = std::make_unique<VideoSessionModel>(cameraAllowed);

            VideoSessionModel::setInstance(session.get());

            imageSession = std::make_unique<ImageSessionModel>();

            ImageSessionModel::setInstance(imageSession.get());

            engine = std::make_unique<QQmlApplicationEngine>();

#ifdef FLUVEL_DEV_QML_IMPORT_DIR
            // Development build: Kirigami is not in the Qt that runs the application.
            engine->addImportPath(QStringLiteral(FLUVEL_DEV_QML_IMPORT_DIR));
#endif

            QObject::connect(
                engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                []()
                {
                    QCoreApplication::exit(-1);
                },
                Qt::QueuedConnection);

            engine->loadFromModule("FluvelSet", "Main");

            // The view is connected by now: the first frames are shown.
            session->startAutomatically();
        });

    const int code = QGuiApplication::exec();

    ApplicationSettings::instance().saveQuiet();

    // The interface goes before the session it shows.
    engine.reset();
    session.reset();
    imageSession.reset();

    return code;
}

} // namespace fluvel
