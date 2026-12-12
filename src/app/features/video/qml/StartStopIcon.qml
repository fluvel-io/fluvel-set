// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Shapes

// The play triangle that turns into the stop square, and back. The triangle is drawn as a
// quadrilateral whose two right corners meet: only the corners move.
Shape {
    id: icon

    property bool stop: false
    property color color: "white"

    // 0: play, 1: stop.
    property real progress: stop ? 1 : 0

    function mix(play, square) {
        return play + (square - play) * icon.progress;
    }

    preferredRendererType: Shape.CurveRenderer

    Behavior on progress {
        NumberAnimation {
            duration: 200
            easing.type: Easing.InOutCubic
        }
    }

    ShapePath {
        strokeWidth: -1
        fillColor: icon.color
        startX: icon.width * icon.mix(0.2, 0.15)
        startY: icon.height * icon.mix(0.08, 0.15)

        PathLine {
            x: icon.width * icon.mix(0.92, 0.85)
            y: icon.height * icon.mix(0.5, 0.15)
        }
        PathLine {
            x: icon.width * icon.mix(0.92, 0.85)
            y: icon.height * icon.mix(0.5, 0.85)
        }
        PathLine {
            x: icon.width * icon.mix(0.2, 0.15)
            y: icon.height * icon.mix(0.92, 0.85)
        }
    }
}
