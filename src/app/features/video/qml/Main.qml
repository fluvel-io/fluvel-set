// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls.Material
import org.kde.kirigami as Kirigami

// One screen, the video, with the settings sliding over it, as on a phone: the page stack of
// Kirigami would show the pages side by side on a wide window.
Kirigami.ApplicationWindow {
    id: root

    // Indigo of Fluvel Set.
    readonly property color accentColor: "#5856d6"

    property bool settingsOpen: false

    title: "Fluvel Set"
    width: 960
    height: 680
    visible: true

    Kirigami.Theme.highlightColor: accentColor
    Material.theme: Material.System
    Material.accent: accentColor

    Item {
        anchors.fill: parent
        clip: true

        VideoPage {
            anchors.fill: parent
            settingsOpen: root.settingsOpen
            onRequestSettings: root.settingsOpen = true
        }

        SettingsPage {
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width
            x: root.settingsOpen ? 0 : parent.width
            visible: x < parent.width
            z: 10
            onRequestBack: root.settingsOpen = false

            Behavior on x {
                NumberAnimation {
                    duration: 200
                    easing.type: Easing.OutCubic
                }
            }
        }
    }
}
