// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

// Statistics of the processing, on a dark veil: they stay readable over a bright image.
Controls.Label {
    id: root

    // Part of the small font: the same size for the video and for the image.
    readonly property real statsFontScale: 0.85
    // Below this, the statistics could not be read.
    readonly property int minimumStatsPointSize: 6

    // One line per line of the text: on a narrow screen, or in a wordy language, the font
    // shrinks rather than leaving a few characters alone on a line.
    wrapMode: Text.NoWrap
    fontSizeMode: Text.HorizontalFit
    minimumPointSize: minimumStatsPointSize
    horizontalAlignment: Text.AlignHCenter
    color: "white"
    font.family: smallText.font.family
    font.pointSize: smallText.fontInfo.pointSize * statsFontScale
    padding: Kirigami.Units.smallSpacing
    background: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.6)
        radius: Kirigami.Units.cornerRadius
    }

    // Never shown: the size of the small font, however the theme defines it.
    Text {
        id: smallText

        visible: false
        font: Kirigami.Theme.smallFont
    }
}
