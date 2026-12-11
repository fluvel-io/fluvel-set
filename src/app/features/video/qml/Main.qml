// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import org.kde.kirigami as Kirigami

Kirigami.ApplicationWindow {
    id: root

    title: "Fluvel Set"
    width: 960
    height: 680
    visible: true

    pageStack.initialPage: VideoPage {}
}
