// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

class QGuiApplication;

namespace fluvel
{

/**
 * @brief Run the QML user interface (Kirigami): the video session alone.
 *
 * Asks for the camera permission (Android, iOS), creates the presenter of the video
 * session, loads the QML module, then runs the event loop.
 *
 * @return The exit code of the application.
 */
int runVideoQmlApp(QGuiApplication& app);

} // namespace fluvel
