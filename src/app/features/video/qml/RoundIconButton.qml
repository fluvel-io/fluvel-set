// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import org.kde.kirigami as Kirigami

// Round button with a symbolic icon of the resources, drawn over the video.
Controls.RoundButton {
    id: root

    // Path of the icon in the resources, without "qrc:/icons/" and ".svg".
    property string iconPath
    property real size: Kirigami.Units.gridUnit * 3
    property real iconScale: 0.48
    property real iconRotation: 0

    // Colour of the icon while the button is disabled.
    property color disabledIconColor: Material.hintTextColor

    // What the button does, for the screen readers: there is no text on screen.
    property string label

    width: size
    height: size

    // A dark veil: the button stays readable over a bright image. Grey rather than black:
    // its disc is still seen on the black borders around the image.
    Material.background: Qt.rgba(0.25, 0.25, 0.25, 0.75)

    Accessible.name: label

    Kirigami.Icon {
        anchors.centerIn: parent
        width: Math.round(root.size * root.iconScale)
        height: width
        visible: root.iconPath.length > 0
        source: visible ? "qrc:/icons/" + root.iconPath + ".svg" : ""
        isMask: true
        color: root.enabled ? root.Material.foreground : root.disabledIconColor
        rotation: root.iconRotation

        Behavior on rotation {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutCubic
            }
        }
    }
}
