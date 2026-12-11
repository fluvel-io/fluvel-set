// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_qml_app.hpp"

#include "camera_permission.hpp"
#include "video_session_model.hpp"

#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#include <memory>

namespace fluvel
{

int runVideoQmlApp(QApplication& app)
{
    // Material everywhere, the desktop included: the interface looks as on a phone.
    QQuickStyle::setStyle(QStringLiteral("Material"));

    std::unique_ptr<VideoSessionModel> session;
    std::unique_ptr<QQmlApplicationEngine> engine;

    // The camera can only be opened once the user allowed it: the session and the
    // interface are created after the answer.
    CameraPermission permission;

    permission.request(
        [&](bool cameraAllowed)
        {
            session = std::make_unique<VideoSessionModel>(cameraAllowed);

            VideoSessionModel::setInstance(session.get());

            engine = std::make_unique<QQmlApplicationEngine>();

#ifdef FLUVEL_DEV_QML_IMPORT_DIR
            // Development build: Kirigami is not in the Qt that runs the application.
            engine->addImportPath(QStringLiteral(FLUVEL_DEV_QML_IMPORT_DIR));
#endif

            QObject::connect(
                engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

            engine->loadFromModule("FluvelSet", "Main");

            // The view is connected by now: the first frames are shown.
            session->startAutomatically();
        });

    const int code = QApplication::exec();

    // The interface goes before the session it shows.
    engine.reset();
    session.reset();

    return code;
}

} // namespace fluvel
