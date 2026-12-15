// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import org.kde.kirigami as Kirigami
import FluvelSet

// A still image and its contour, run as in the full screen of the image window: restart,
// pause, step and converge at the bottom, the way back at the top left.
Rectangle {
    id: page

    signal requestBack
    signal requestImage

    color: "black"

    Material.theme: Material.Dark

    Shortcut {
        sequences: ["Esc", "Back"]
        enabled: page.visible
        onActivated: page.requestBack()
    }

    // Nothing goes through to the video behind.
    MouseArea {
        anchors.fill: parent
    }

    GestureView {
        id: gestures

        anchors.fill: parent
        imageSize: frameView.imageSize

        FrameView {
            id: frameView

            anchors.fill: parent
            // The zoom scales what is painted: without smoothing, its pixels stay sharp.
            smooth: false
            onImageSizeChanged: gestures.reset()
            Component.onCompleted: ImageSession.setView(frameView)
        }
    }

    Controls.Label {
        anchors.left: parent.left
        anchors.top: backButton.bottom
        anchors.margins: Kirigami.Units.largeSpacing
        visible: frameView.hasImage && text.length > 0
        text: ImageSession.statsText
        color: "white"
        font: Kirigami.Theme.smallFont
        padding: Kirigami.Units.smallSpacing
        background: Rectangle {
            color: Qt.rgba(0, 0, 0, 0.6)
            radius: Kirigami.Units.cornerRadius
        }
    }

    RoundIconButton {
        id: backButton

        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        iconPath: "actions/go-next-symbolic"
        iconRotation: 180
        label: qsTr("Back")
        onClicked: page.requestBack()
    }

    RoundIconButton {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        iconPath: "file/document-open-symbolic"
        label: qsTr("Open an image")
        onClicked: page.requestImage()
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing * 2

        RoundIconButton {
            size: Kirigami.Units.gridUnit * 3.5
            enabled: ImageSession.ready
            iconPath: ImageSession.started ? "media/media-playlist-repeat-symbolic"
                                           : "media/media-playback-start-symbolic"
            label: ImageSession.started ? qsTr("Restart") : qsTr("Start")
            onClicked: ImageSession.restart()
        }

        RoundIconButton {
            id: pauseButton

            size: Kirigami.Units.gridUnit * 3.5
            enabled: ImageSession.running || ImageSession.suspended
            label: ImageSession.suspended ? qsTr("Resume") : qsTr("Pause")
            onClicked: ImageSession.togglePause()

            FlipIcon {
                anchors.centerIn: parent
                width: Math.round(pauseButton.size * pauseButton.iconScale)
                height: width
                iconPath: ImageSession.suspended ? "media/media-playback-start-symbolic"
                                                 : "media/media-playback-pause-symbolic"
                color: pauseButton.enabled ? pauseButton.Material.foreground
                                           : pauseButton.Material.hintTextColor
            }
        }

        RoundIconButton {
            size: Kirigami.Units.gridUnit * 3.5
            enabled: ImageSession.ready
            iconPath: "actions/go-next-symbolic"
            label: qsTr("Step")
            onClicked: ImageSession.step()
        }

        RoundIconButton {
            size: Kirigami.Units.gridUnit * 3.5
            enabled: ImageSession.ready
            iconPath: "media/media-seek-forward-symbolic"
            label: qsTr("Converge")
            onClicked: ImageSession.converge()
        }
    }
}
