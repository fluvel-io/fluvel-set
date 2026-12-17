// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import org.kde.kirigami as Kirigami

// Error which does not block, shown until closed. Drawn by us: the look is the same on every
// device, whatever its theme.
Controls.Control {
    id: root

    property string text: ""
    property string closeText: ""

    signal closed

    // Dark surface tinted with red, also the one of the dialog of the lost stream.
    readonly property color surfaceColor: "#453b3b"

    Material.theme: Material.Dark
    Material.accent: Material.color(Material.Red, Material.Shade200)

    leftPadding: Kirigami.Units.largeSpacing * 2
    rightPadding: Kirigami.Units.largeSpacing
    topPadding: Kirigami.Units.largeSpacing * 2
    bottomPadding: Kirigami.Units.smallSpacing

    background: Rectangle {
        color: root.surfaceColor
        radius: Kirigami.Units.largeSpacing * 2
    }

    contentItem: Column {
        spacing: Kirigami.Units.smallSpacing

        Controls.Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: root.text
            color: Material.color(Material.Red, Material.Shade100)
        }

        Controls.Button {
            anchors.right: parent.right
            flat: true
            Material.foreground: Material.accent
            text: root.closeText
            onClicked: root.closed()
        }
    }
}
