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
    // The menu of the sources, shown from the given button.
    signal requestSources(Item button)
    signal requestSettings
    signal requestDisplay

    // A panel over the image: the buttons are off.
    property bool settingsOpen: false
    property bool displayOpen: false
    // Height taken at the bottom by the display panel.
    property real bottomInset: 0

    // Full screen: the buttons are hidden and the image fills the screen, cut at its edges.
    // A double tap enters it and leaves it, as in the video view.
    property bool fullscreen: false

    readonly property bool controlsVisible: !settingsOpen && !displayOpen && !fullscreen

    color: "black"

    Material.theme: Material.Dark

    Shortcut {
        sequences: ["Esc", "Back"]
        enabled: page.visible && page.controlsVisible
        onActivated: page.requestBack()
    }

    Shortcut {
        sequences: ["Esc", "Back"]
        enabled: page.visible && page.fullscreen
        onActivated: page.fullscreen = false
    }

    // Opening of an image: it fades in while growing, as the first frame of a video does.
    ParallelAnimation {
        id: openAnimation

        NumberAnimation {
            target: frameView
            property: "opacity"
            from: 0
            to: 1
            duration: 220
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: frameView
            property: "scale"
            from: 0.9
            to: 1
            duration: 400
            easing.type: Easing.OutCubic
        }
    }

    // Nothing goes through to the video behind.
    MouseArea {
        anchors.fill: parent

        TapHandler {
            acceptedButtons: Qt.LeftButton
            enabled: frameView.hasImage && !page.settingsOpen && !page.displayOpen
            // On the image only, not on the borders around it. Mapped from the scene: the image
            // may be zoomed or turned.
            onDoubleTapped: (eventPoint) => {
                // A disabled button lets the taps through: they are not meant for the image.
                const onButton = [...actionRow.children, saveButton].some(
                    button => button.visible
                              && button.contains(button.mapFromItem(null, eventPoint.scenePosition)));

                if (!onButton
                        && frameView.isOnImage(frameView.mapFromItem(null, eventPoint.scenePosition)))
                    page.fullscreen = !page.fullscreen;
            }
        }
    }

    GestureView {
        id: gestures

        anchors.fill: parent
        anchors.bottomMargin: page.bottomInset
        imageSize: frameView.imageSize
        cropped: page.fullscreen

        FrameView {
            id: frameView

            anchors.fill: parent
            // The zoom scales what is painted: without smoothing, its pixels stay sharp.
            smooth: VideoDisplay.smoothDisplay
            smoothScaling: VideoDisplay.smoothDisplay
            brightness: VideoDisplay.brightness
            contrast: VideoDisplay.contrast
            autoContrast: VideoDisplay.autoContrast
            fillMode: page.fullscreen ? FrameView.PreserveAspectCrop : FrameView.PreserveAspectFit
            onImageSizeChanged: gestures.reset()
            Component.onCompleted: ImageSession.setView(frameView)
        }
    }

    // Statistics of the processing, at the top, between the buttons: they fall on the black band
    // in portrait. A tap on this area, even when they are hidden, shows or hides them.
    Item {
        id: statsArea

        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        // Between the buttons of both sides.
        width: parent.width - 2 * (backButton.width + 2 * Kirigami.Units.largeSpacing)
        height: backButton.height + 2 * Kirigami.Units.largeSpacing

        TapHandler {
            acceptedButtons: Qt.LeftButton
            enabled: page.controlsVisible && frameView.hasImage
            onTapped: VideoDisplay.overlay = !VideoDisplay.overlay
        }

        StatsLabel {
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: Kirigami.Units.largeSpacing
            width: Math.min(implicitWidth, parent.width)
            visible: VideoDisplay.overlay && page.controlsVisible && frameView.hasImage
                     && text.length > 0
            text: ImageSession.statsText
        }
    }

    Connections {
        target: ImageSession

        function onImageOpened() {
            page.fullscreen = false;
            openAnimation.restart();
        }

        function onSnapshotSaved() {
            notice.notify(qsTr("Image saved"));
        }
    }

    Rectangle {
        id: notice

        function notify(text) {
            noticeLabel.text = text;
            noticeTimer.restart();
        }

        // At the bottom, above the buttons, so as not to hide the image.
        anchors.horizontalCenter: parent.horizontalCenter
        y: actionRow.y - height - Kirigami.Units.largeSpacing
        z: 5
        width: noticeLabel.width + Kirigami.Units.largeSpacing * 2
        height: noticeLabel.height + Kirigami.Units.smallSpacing * 2
        radius: Kirigami.Units.cornerRadius
        color: "#99000000"
        opacity: noticeTimer.running ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: 150
            }
        }

        Controls.Label {
            id: noticeLabel

            anchors.centerIn: parent
            width: Math.min(implicitWidth, page.width - Kirigami.Units.largeSpacing * 4)
            wrapMode: Text.WordWrap
            color: "white"
        }

        Timer {
            id: noticeTimer

            interval: 1500
        }
    }

    // The errors stay until closed, as in the video view.
    ErrorMessage {
        anchors.top: displayButton.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: Kirigami.Units.largeSpacing
        width: Math.min(parent.width - Kirigami.Units.largeSpacing * 2,
                        Kirigami.Units.gridUnit * 24)
        z: 20
        visible: ImageSession.errorMessage.length > 0
        text: ImageSession.errorMessage
        closeText: qsTr("Close")
        onClosed: ImageSession.clearError()
    }

    RoundIconButton {
        id: backButton

        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        iconPath: "actions/go-next-symbolic"
        iconRotation: 180
        visible: page.controlsVisible
        label: qsTr("Back")
        onClicked: page.requestBack()
    }

    RoundIconButton {
        id: settingsButton

        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        visible: page.controlsVisible
        iconPath: "actions/settings-symbolic"
        label: qsTr("Settings")
        onClicked: page.requestSettings()
    }

    RoundIconButton {
        id: displayButton

        anchors.right: parent.right
        anchors.top: settingsButton.bottom
        anchors.margins: Kirigami.Units.largeSpacing
        visible: page.controlsVisible
        iconPath: "actions/view-visible-symbolic"
        label: qsTr("View")
        onClicked: page.requestDisplay()
    }

    // The controls of the contour, above the capture and the sources.
    Row {
        id: actionRow

        visible: page.controlsVisible
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: bottomRow.top
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        // The main action, larger than the others.
        RoundIconButton {
            size: Kirigami.Units.gridUnit * 4
            enabled: ImageSession.ready
            iconPath: ImageSession.started ? "media/media-playlist-repeat-symbolic"
                                           : "media/media-playback-start-symbolic"
            label: ImageSession.started ? qsTr("Restart") : qsTr("Start")
            onClicked: ImageSession.restart()
        }

        RoundIconButton {
            id: pauseButton

            anchors.verticalCenter: parent.verticalCenter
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
            anchors.verticalCenter: parent.verticalCenter
            size: Kirigami.Units.gridUnit * 3.5
            enabled: ImageSession.ready
            iconPath: "actions/go-next-symbolic"
            label: qsTr("Step")

            // Held down, it goes on step after step, as in the widgets user interface.
            autoRepeat: true
            autoRepeatDelay: 300
            autoRepeatInterval: 100

            onClicked: ImageSession.step()
        }

        RoundIconButton {
            anchors.verticalCenter: parent.verticalCenter
            size: Kirigami.Units.gridUnit * 3.5
            enabled: ImageSession.ready
            iconPath: "media/media-seek-forward-symbolic"
            label: qsTr("Converge")
            onClicked: ImageSession.converge()
        }
    }

    // The capture and the sources, at the same places as in the video view.
    Item {
        id: bottomRow

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        height: Kirigami.Units.gridUnit * 4
        visible: page.controlsVisible

        RoundIconButton {
            id: saveButton

            anchors.left: parent.horizontalCenter
            anchors.leftMargin: Kirigami.Units.gridUnit * 2 + Kirigami.Units.largeSpacing
            anchors.verticalCenter: parent.verticalCenter
            enabled: frameView.hasImage
            iconPath: "actions/camera-photo-symbolic"
            label: qsTr("Save image")
            onClicked: ImageSession.saveSnapshot()
        }

        RoundIconButton {
            id: sourceButton

            anchors.right: parent.right
            anchors.rightMargin: Kirigami.Units.largeSpacing
            anchors.verticalCenter: parent.verticalCenter
            iconPath: "file/document-open-symbolic"
            label: qsTr("Open an image")
            onClicked: page.requestSources(sourceButton)
        }
    }
}
