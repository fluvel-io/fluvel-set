// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import org.kde.kirigami as Kirigami

// Symbolic icon that turns over when it changes: the old one turns away and fades out while
// the new one comes in turning the other way, as the flip effect of AnimatedIcon does for
// the widgets.
Item {
    id: root

    // Path of the icon in the resources, without "qrc:/icons/" and ".svg".
    property string iconPath
    property color color: "white"

    property string currentPath
    property string previousPath
    // 0: the previous icon is shown, 1: the current one.
    property real progress: 1
    // Each change turns the other way than the one before.
    property real direction: -1

    readonly property real angle: direction * 80 * Math.sin(progress * Math.PI)

    onIconPathChanged: {
        previousPath = currentPath;
        currentPath = iconPath;

        // The first icon is shown at once.
        if (previousPath.length === 0)
            return;

        direction = -direction;
        flip.restart();
    }

    NumberAnimation {
        id: flip

        target: root
        property: "progress"
        from: 0
        to: 1
        duration: 220
        easing.type: Easing.InOutSine
    }

    component Face: Kirigami.Icon {
        id: face

        property string path
        property real angle: 0

        anchors.fill: parent
        source: path.length > 0 ? "qrc:/icons/" + path + ".svg" : ""
        isMask: true
        color: root.color
        visible: opacity > 0

        // The narrowing first, then the rotation, both around the center.
        transform: [
            Scale {
                origin.x: face.width / 2
                origin.y: face.height / 2
                xScale: Math.abs(Math.cos(face.angle * Math.PI / 180))
            },
            Rotation {
                origin.x: face.width / 2
                origin.y: face.height / 2
                angle: face.angle
            }
        ]
    }

    Face {
        path: root.previousPath
        angle: root.angle
        opacity: 1 - root.progress
    }

    Face {
        path: root.currentPath
        angle: -root.angle
        opacity: root.progress
    }
}
