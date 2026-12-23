// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Effects
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// The video and its contour, with round buttons over it:
// settings at the top right; at the bottom, the camera on the left, start and stop in the
// middle (pause next to it for a video file or a stream), and the video sources on the right.
Item {
    id: page

    // The video is on black: what is shown with it is dark, whatever the theme of the user.
    Material.theme: Material.Dark

    // A panel covers the video: settings, about, how it works or the image view. The display
    // panel is apart, the video stays visible above it.
    property bool panelOpen: false
    property bool displayOpen: false
    /// Why the last image or address could not be opened.
    property string openError: ""
    // Height taken at the bottom by the display panel.
    property real bottomInset: 0

    signal requestSettings
    signal requestDisplay
    signal requestHowItWorks
    signal requestAbout
    signal requestImage
    // A video or a stream was opened: the video has to be shown.
    signal requestVideo

    readonly property bool stopped: VideoSession.state === VideoSession.Stopped
    readonly property bool mediaSource: VideoSession.source === VideoSession.Media
    // Its name is then shown: the screen must not look like the one of the camera.
    readonly property bool stoppedMedia: stopped && mediaSource && VideoSession.mediaName.length > 0
    // Until the stream of a camera is established, its buttons ignore taps: opening
    // and closing it in quick succession freezes it on some devices.
    readonly property bool cameraStarting: !mediaSource
                                           && VideoSession.state === VideoSession.Starting
    // A startup which lasts can be cancelled, without waiting for its timeout.
    property bool cancelAllowed: false

    Timer {
        interval: 2000
        running: page.cameraStarting
        onRunningChanged: page.cancelAllowed = false
        onTriggered: page.cancelAllowed = true
    }
    // Full screen: the buttons are hidden and the video fills the screen, cut at its edges.
    // A double tap enters it and leaves it, as in fluvel-count.
    property bool fullscreen: false

    readonly property bool controlsVisible: !panelOpen && !displayOpen && !fullscreen
    // The camera is the main view: from a media, an arrow leads back to it, as from an image.
    readonly property bool backToCamera: controlsVisible && mediaSource
                                         && VideoSession.cameraAvailable

    // --- Change of camera, as in fluvel-count: the last image of the old camera is veiled, as
    // when the video is stopped, for as long as the next one is not ready. The view then turns at
    // once, from one image to the other: how long a camera takes to open depends on the device,
    // and must not be seen in the middle. The zoom of a camera means nothing for another one: the
    // view is back to 100 % and upright with the new image. ---

    property real flipDirection: 1

    // From the veil to the first frame of the new camera.
    property bool waitingForCamera: false

    readonly property int switchVeilDuration: 150
    // Closing and opening a camera block the interface for a moment: the veil is started before,
    // and is then animated by the thread of the rendering.
    readonly property int veilStartDuration: 30

    readonly property bool switchingCamera: waitingForCamera || flipOut.running
                                            || flipIn.running

    function switchCamera() {
        if (page.switchingCamera)
            return;

        page.flipDirection = -page.flipDirection;

        // Stopped: no frame will come, the camera is only chosen.
        if (page.stopped) {
            VideoSession.nextCamera();
            cameraNamePill.show();
            return;
        }

        // The name of the old camera, still there if it was just chosen.
        cameraNamePill.hide();

        page.waitingForCamera = true;
        frameView.frozen = true;
        page.showVeil(page.switchVeilDuration);
        openTimer.restart();
    }

    // The new camera will send no frame (error, stopped): the view stays as it is.
    function cancelSwitch() {
        openTimer.stop();
        cameraTimeout.stop();
        page.waitingForCamera = false;
        frameView.frozen = false;
    }

    Timer {
        id: openTimer

        interval: page.veilStartDuration

        onTriggered: {
            cameraTimeout.restart();
            VideoSession.nextCamera();

            // From here, the frames are those of the new camera only.
            frameView.dropHeldFrame();
        }
    }

    Timer {
        id: cameraTimeout

        interval: 3000
        onTriggered: {
            page.cancelSwitch();
            gestures.reset();
        }
    }

    NumberAnimation {
        id: flipOut

        target: viewRotation
        property: "angle"
        from: 0
        to: 90 * page.flipDirection
        duration: 180
        easing.type: Easing.InCubic
        onFinished: {
            // Seen from the side: the held frame replaces the old image.
            gestures.reset();
            frameView.frozen = false;
            flipIn.restart();
        }
    }

    NumberAnimation {
        id: flipIn

        target: viewRotation
        property: "angle"
        from: -90 * page.flipDirection
        to: 0
        duration: 220
        easing.type: Easing.OutCubic
        onFinished: cameraNamePill.show()
    }

    // --- Opening of a source: its first frame fades in while growing, as an image does in
    // fluvel-count. A change of camera has its own animation, and a start which the user did
    // not ask (the return from an image) has none. ---

    // True until the first frame of the source being opened is shown.
    property bool opening: true

    // True until the first frame of a source started again on a return is shown: it only
    // fades in, as the opening would be too much for a start the user did not ask.
    property bool returning: false

    // Automatic: the front camera of a phone is mirrored, the other sources are not.
    readonly property bool mirrored: !page.mediaSource
                                     && (VideoDisplay.mirrorAuto ? VideoSession.frontCamera
                                                                 : VideoDisplay.mirrored)

    // For the image on the screen: while a source starts, it is still the one of the previous
    // source, which must not turn over.
    property bool shownMirrored: false

    onMirroredChanged: {
        if (VideoSession.state !== VideoSession.Starting)
            page.shownMirrored = page.mirrored;
    }

    // Source and size of the last frame shown: the zoom and the turn of the view are kept
    // for as long as they do not change, across a stop and a start.
    property string viewSource

    function currentSource() {
        const source = page.mediaSource ? VideoSession.mediaUrl.toString()
                                        : "camera " + VideoSession.cameraIndex;

        return source + " " + frameView.imageSize.width + "x" + frameView.imageSize.height;
    }

    Connections {
        target: VideoSession

        // The image of the previous source must not pass for the one that failed.
        function onMediaOpenFailed() {
            frameView.clear();
        }

        function onStreamLost(message) {
            streamLostLabel.text = message;
            streamLostDialog.open();
        }

        function onSnapshotSaved() {
            cameraNamePill.notify(qsTr("Image saved"));
        }

        function onStateChanged() {
            if (VideoSession.state === VideoSession.Starting) {
                page.openError = "";
                page.opening = !page.switchingCamera && !VideoSession.automaticStart;
                page.returning = !page.switchingCamera && VideoSession.automaticStart;
            }

            if (page.stopped) {
                page.fullscreen = false;
                page.showVeil(page.stopVeilDuration);

                // Cancelled while changing camera.
                if (page.waitingForCamera)
                    page.cancelSwitch();
            }
        }
    }

    // --- The veil: the last frame stays, blurred and darkened, as in the video window. When the
    // video is stopped, and while the camera is changed. ---

    readonly property int stopVeilDuration: 300
    property bool veiled: false

    function showVeil(duration) {
        if (page.veiled)
            return;

        page.veiled = true;
        veilAnimation.duration = duration;
        veilAnimation.restart();
    }

    function clearVeil() {
        veilAnimation.stop();
        page.veiled = false;
        veil.opacity = 0;
    }

    OpacityAnimator {
        id: veilAnimation

        target: veil
        from: 0
        to: 1
        easing.type: Easing.OutCubic
    }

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

    NumberAnimation {
        id: returnAnimation

        target: frameView
        property: "opacity"
        from: 0
        to: 1
        duration: 220
        easing.type: Easing.OutCubic
    }

    // --- Sources ---

    FileDialog {
        id: videoDialog

        title: qsTr("Open a video")
        nameFilters: [VideoSession.videoFileFilter()]
        onAccepted: {
            page.requestVideo();
            VideoSession.openMedia(selectedFile);
        }
    }

    // The menu of the sources, above the button that asks for it, also from the image view.
    function showSources(button) {
        sourceMenu.popup(button, 0, -sourceMenu.implicitHeight);
    }

    function chooseImage() {
        imageDialog.open();
    }

    FileDialog {
        id: imageDialog

        title: qsTr("Open an image")
        nameFilters: [ImageSession.imageFileFilter()]
        onAccepted: {
            page.openError = "";

            if (ImageSession.open(selectedFile)) {
                page.requestImage();
            } else {
                // Told here: the image view must not tell it again.
                page.openError = ImageSession.errorMessage;
                ImageSession.clearError();
            }
        }
    }

    // Dialogs of Qt Quick Controls: those of Kirigami keep the colors of the theme of the user.
    // They are shown over the video, hence dark.
    Controls.Dialog {
        id: streamDialog

        Material.theme: Material.Dark
        Material.accent: page.Material.accent

        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - Kirigami.Units.largeSpacing * 2,
                        Kirigami.Units.gridUnit * 24)
        modal: true
        // The default veil of the dark theme is a light one.
        Controls.Overlay.modal: Rectangle {
            color: "#99000000"
        }
        title: qsTr("Network stream")
        standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel
        onOpened: {
            streamField.forceActiveFocus();
            streamField.selectAll();
        }
        onAccepted: {
            page.openError = "";

            if (VideoSession.openStream(streamField.text))
                page.requestVideo();
            else
                page.openError = qsTr("This address is not valid.");
        }

        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Kirigami.Units.smallSpacing

            Controls.Label {
                Layout.fillWidth: true
                text: qsTr("Address of the stream (RTSP, HTTP, HLS):")
                wrapMode: Text.WordWrap
            }

            Controls.TextField {
                id: streamField

                Layout.fillWidth: true
                placeholderText: "rtsp://192.168.1.10:554/stream"
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                onAccepted: streamDialog.accept()
            }

            // The addresses already played: a tap puts one in the field.
            RowLayout {
                Layout.fillWidth: true
                visible: VideoSession.streamHistory.length > 0

                Controls.Label {
                    Layout.fillWidth: true
                    text: qsTr("Recent streams")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }

                Controls.ToolButton {
                    text: qsTr("Clear history")
                    font: Kirigami.Theme.smallFont
                    onClicked: VideoSession.clearStreamHistory()
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 9)
                visible: VideoSession.streamHistory.length > 0
                clip: true
                model: VideoSession.streamHistory

                delegate: Controls.ItemDelegate {
                    required property string modelData

                    width: ListView.view.width
                    text: modelData
                    font: Kirigami.Theme.smallFont
                    onClicked: streamField.text = modelData
                }
            }
        }
    }

    Controls.Menu {
        id: sourceMenu

        // A popup does not take the theme of the page.
        Material.theme: Material.Dark

        Controls.MenuItem {
            text: qsTr("Video file…")
            onTriggered: videoDialog.open()
        }

        Controls.MenuItem {
            text: qsTr("Network stream…")
            onTriggered: streamDialog.open()
        }

        Controls.MenuItem {
            text: qsTr("Image…")
            onTriggered: page.chooseImage()
        }
    }

    // --- The help ---

    Controls.Menu {
        id: helpMenu

        // A popup does not take the theme of the page.
        Material.theme: Material.Dark

        Controls.MenuItem {
            text: qsTr("How it works")
            onTriggered: page.requestHowItWorks()
        }

        Controls.MenuItem {
            text: qsTr("About")
            onTriggered: page.requestAbout()
        }
    }

    // --- The video ---

    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    GestureView {
        id: gestures

        // A panel covers the video: its gestures must not take the touches meant for the panel.
        enabled: !page.panelOpen
        anchors.fill: parent
        anchors.bottomMargin: page.bottomInset
        imageSize: frameView.imageSize
        cropped: page.fullscreen

        Item {
            id: turningView

            anchors.fill: parent

            transform: Rotation {
                id: viewRotation

                origin.x: turningView.width / 2
                origin.y: turningView.height / 2
                axis.x: 0
                axis.y: 1
                axis.z: 0
                angle: 0
            }

            // An item of its own: the effect of the veil cannot read a painted item directly.
            Item {
                id: veilSource

                anchors.fill: parent

                FrameView {
                    id: frameView

                    anchors.fill: parent
                    mirrored: page.shownMirrored
                    smoothScaling: VideoDisplay.smoothDisplay
                    // The zoom scales what is painted: without smoothing, its pixels stay sharp.
                    smooth: VideoDisplay.smoothDisplay
                    brightness: VideoDisplay.brightness
                    contrast: VideoDisplay.contrast
                    autoContrast: VideoDisplay.autoContrast
                    fillMode: page.fullscreen ? FrameView.PreserveAspectCrop : FrameView.PreserveAspectFit
                    Component.onCompleted: VideoSession.setView(frameView)

                    // Nothing to show: back to the buttons.
                    onHasImageChanged: {
                        if (!hasImage) {
                            page.fullscreen = false;
                            gestures.reset();
                        }
                    }

                    // The new camera is ready.
                    onFrameHeld: {
                        if (!page.waitingForCamera || openTimer.running)
                            return;

                        cameraTimeout.stop();
                        flipOut.restart();
                        page.waitingForCamera = false;
                    }

                    onFrameShown: {
                        page.shownMirrored = page.mirrored;

                        // The first frame of the next stream is shown as it is.
                        if (!page.stopped)
                            page.clearVeil();

                        // The zoom of another source does not apply to this one.
                        if ((page.opening || page.returning) && !page.stopped
                                && page.currentSource() !== page.viewSource)
                            gestures.reset();

                        if (!page.stopped)
                            page.viewSource = page.currentSource();

                        if (page.opening && !page.stopped) {
                            page.opening = false;
                            openAnimation.restart();
                        } else if (page.returning && !page.stopped) {
                            page.returning = false;
                            returnAnimation.restart();
                        }
                    }
                }
            }

            // Over the view, so that only an opacity is animated. Drawn by the GPU, only while
            // there is something to veil.
            Item {
                id: veil

                anchors.fill: parent
                visible: page.veiled && frameView.hasImage
                opacity: 0

                Rectangle {
                    anchors.fill: parent
                    color: "black"
                }

                MultiEffect {
                    anchors.fill: parent
                    source: veilSource
                    autoPaddingEnabled: false
                    blurEnabled: true
                    blurMax: 32
                    blur: 0.7
                    saturation: -0.4
                    opacity: 0.45
                }
            }
        }
    }

    // Halfway between the middle, where the name of the camera is shown, and the buttons:
    // in every orientation and size of the window.
    TapHandler {
        acceptedButtons: Qt.LeftButton
        enabled: frameView.hasImage && !page.stopped && !page.panelOpen && !page.displayOpen
        // On the image only, not on the borders around it. Mapped from the scene: the image
        // may be zoomed or turned.
        onDoubleTapped: (eventPoint) => {
            // A disabled button lets the taps through: they are not meant for the image.
            const onButton = [switchButton, startButton, pauseButton].some(
                button => button.visible
                          && button.contains(button.mapFromItem(null, eventPoint.scenePosition)))

            if (!onButton
                    && frameView.isOnImage(frameView.mapFromItem(null, eventPoint.scenePosition)))
                page.fullscreen = !page.fullscreen
        }
    }

    Shortcut {
        sequences: ["Esc", "Back"]
        enabled: page.fullscreen
        onActivated: page.fullscreen = false
    }

    Shortcut {
        sequences: ["Esc", "Back"]
        enabled: page.backToCamera
        onActivated: VideoSession.returnToCamera()
    }

    Kirigami.PlaceholderMessage {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round((parent.height / 2 + startButton.y) / 2 - height / 2)
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !frameView.hasImage && !page.waitingForCamera && !page.displayOpen
        Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
        Kirigami.Theme.inherit: false
        text: VideoSession.state === VideoSession.Starting ? qsTr("Starting…") : ""
        explanation: page.stopped ? qsTr("Press the start button, or open a video.") : ""
    }

    // For a moment: the name of the camera after a change, in the middle, or a confirmation, at
    // the bottom so as not to hide the image.
    Rectangle {
        id: cameraNamePill

        // Empty: the name of the camera.
        property string message

        // Kept while it goes away, although the next camera is already chosen.
        property string cameraName

        function show() {
            message = "";
            cameraName = VideoSession.cameraName;
            pillTimer.restart();
        }

        function hide() {
            pillTimer.stop();
        }

        function notify(text) {
            message = text;
            pillTimer.restart();
        }

        // Above what stands over the start button.
        readonly property real bottomLimit: resumeBanner.visible ? resumeBanner.y
                                            : timeline.visible ? timeline.y
                                            : mediaNamePill.visible ? mediaNamePill.y
                                            : startButton.y

        anchors.horizontalCenter: parent.horizontalCenter
        y: message.length > 0 ? bottomLimit - height - Kirigami.Units.largeSpacing
                              : (parent.height - height) / 2
        z: 5
        width: cameraNameLabel.width + Kirigami.Units.largeSpacing * 2
        height: cameraNameLabel.height + Kirigami.Units.smallSpacing * 2
        radius: height / 2
        color: "#99000000"
        opacity: pillTimer.running ? 1 : 0

        // By the thread of the rendering: the opening of a camera blocks the interface.
        Behavior on opacity {
            OpacityAnimator {
                duration: 150
            }
        }

        Controls.Label {
            id: cameraNameLabel

            anchors.centerIn: parent
            text: cameraNamePill.message.length > 0 ? cameraNamePill.message
                  : cameraNamePill.cameraName.length > 0 ? cameraNamePill.cameraName : qsTr("No camera")
            color: "white"
        }

        Timer {
            id: pillTimer

            interval: 1500
        }
    }

    // Name of the stopped media, above the start button.
    Rectangle {
        id: mediaNamePill

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: startButton.top
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        width: mediaNameLabel.width + Kirigami.Units.largeSpacing * 2
        height: mediaNameLabel.height + Kirigami.Units.smallSpacing * 2
        radius: height / 2
        color: "#99000000"
        visible: page.stoppedMedia && !page.panelOpen && !page.displayOpen

        Controls.Label {
            id: mediaNameLabel

            anchors.centerIn: parent
            width: Math.min(implicitWidth, page.width - Kirigami.Units.largeSpacing * 4)
            // A long address keeps its beginning and its end.
            elide: Text.ElideMiddle
            text: VideoSession.mediaName
            color: "white"
        }
    }

    // Statistics of the processing, at the top, between the buttons: they fall on the black band
    // in portrait. A tap on this area, even when they are hidden, shows or hides them.
    Item {
        id: statsArea

        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        // Between the buttons of both sides.
        width: parent.width - 2 * (helpButton.width + 2 * Kirigami.Units.largeSpacing)
        height: helpButton.height + 2 * Kirigami.Units.largeSpacing

        TapHandler {
            acceptedButtons: Qt.LeftButton
            enabled: page.controlsVisible && frameView.hasImage && !page.stopped
            onTapped: VideoDisplay.overlay = !VideoDisplay.overlay
        }

        StatsLabel {
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: Kirigami.Units.largeSpacing
            width: Math.min(implicitWidth, parent.width)
            visible: VideoDisplay.overlay && frameView.hasImage && !page.stopped && !page.panelOpen
                     && !page.fullscreen && text.length > 0
            text: VideoSession.statsText
        }
    }

    ErrorMessage {
        id: errorNotice

        // Below the buttons of the top: the arrow back to the camera must stay in sight.
        anchors.top: displayButton.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: Kirigami.Units.largeSpacing
        width: Math.min(parent.width - Kirigami.Units.largeSpacing * 2,
                        Kirigami.Units.gridUnit * 24)
        z: 20
        visible: text.length > 0
        text: page.openError || VideoSession.errorMessage
        closeText: qsTr("Close")
        onClosed: {
            page.openError = "";
            VideoSession.clearError();
        }
    }

    // --- Buttons ---

    RoundIconButton {
        id: helpButton

        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        visible: page.controlsVisible && !page.backToCamera
        text: "?"
        font.pixelSize: Math.round(size * 0.45)
        label: qsTr("Help")
        onClicked: helpMenu.popup(helpButton, 0, helpButton.height)
    }

    // In place of the help button: the help belongs to the main view.
    RoundIconButton {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        visible: page.backToCamera
        iconPath: "actions/go-next-symbolic"
        iconRotation: 180
        label: qsTr("Back")
        onClicked: VideoSession.returnToCamera()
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

    // Left: change of camera.
    RoundIconButton {
        id: switchButton

        property bool turned: false
        readonly property real disabledIconOpacity: 0.6

        anchors.left: parent.left
        anchors.verticalCenter: startButton.verticalCenter
        anchors.leftMargin: Kirigami.Units.largeSpacing
        visible: page.controlsVisible && VideoSession.cameraAvailable && !page.mediaSource
                 && VideoSession.cameraNames.length > 1
        iconPath: "actions/camera-switch-symbolic"
        iconRotation: turned ? 180 : 0
        label: qsTr("Switch camera")
        enabled: !page.switchingCamera && !page.cameraStarting
        // Greyed less than the other buttons, so that its rotation stays visible.
        disabledIconColor: Qt.alpha(Material.foreground, disabledIconOpacity)
        onClicked: {
            turned = !turned;
            page.switchCamera();
        }
    }

    RoundIconButton {
        anchors.left: startButton.right
        anchors.verticalCenter: startButton.verticalCenter
        anchors.leftMargin: Kirigami.Units.largeSpacing
        visible: page.controlsVisible
        enabled: frameView.hasImage
        iconPath: "actions/camera-photo-symbolic"
        label: qsTr("Save image")
        onClicked: VideoSession.saveSnapshot()
    }

    RoundIconButton {
        id: pauseButton

        anchors.right: startButton.left
        anchors.verticalCenter: startButton.verticalCenter
        anchors.rightMargin: Kirigami.Units.largeSpacing
        visible: page.controlsVisible && page.mediaSource && !page.stopped
        label: VideoSession.paused ? qsTr("Resume") : qsTr("Pause")
        // Nothing to pause until the first image.
        enabled: VideoSession.state !== VideoSession.Starting
        onClicked: VideoSession.togglePause()

        FlipIcon {
            anchors.centerIn: parent
            width: Math.round(pauseButton.size * pauseButton.iconScale)
            height: width
            iconPath: VideoSession.paused ? "media/media-playback-start-symbolic"
                                          : "media/media-playback-pause-symbolic"
            color: pauseButton.enabled ? pauseButton.Material.foreground
                                       : pauseButton.Material.hintTextColor
        }
    }

    // Above the buttons: the timeline of a video file or of a seekable stream.
    Rectangle {
        id: timeline

        // A click on the duration switches between total and remaining time.
        property bool remainingTime: false

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: startButton.top
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        width: Math.min(parent.width - Kirigami.Units.largeSpacing * 2,
                        Kirigami.Units.gridUnit * 32)
        height: timelineRow.implicitHeight
        radius: height / 2
        color: "#99000000"
        visible: page.controlsVisible && page.mediaSource && !page.stopped && VideoSession.seekable

        RowLayout {
            id: timelineRow

            anchors.fill: parent
            anchors.leftMargin: Kirigami.Units.largeSpacing * 2
            anchors.rightMargin: Kirigami.Units.largeSpacing * 2
            spacing: Kirigami.Units.smallSpacing

            Controls.Label {
                text: VideoSession.formatTime(timelineSlider.value)
                color: "white"
                font.features: { "tnum": 1 }
            }

            Controls.Slider {
                id: timelineSlider

                Layout.fillWidth: true
                from: 0
                to: VideoSession.duration
                Accessible.name: qsTr("Playback position")
                // The video follows the handle while it is dragged.
                onMoved: VideoSession.seek(value)

                // The playback moves the handle, except while the user holds it.
                Binding on value {
                    when: !timelineSlider.pressed
                    value: VideoSession.position
                    restoreMode: Binding.RestoreNone
                }
            }

            Controls.Label {
                text: timeline.remainingTime
                      ? "-" + VideoSession.formatTime(VideoSession.duration - timelineSlider.value)
                      : VideoSession.formatTime(VideoSession.duration)
                color: "white"
                font.features: { "tnum": 1 }

                TapHandler {
                    // Exclusive: two quick taps here must not switch to full screen.
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: timeline.remainingTime = !timeline.remainingTime
                }
            }
        }
    }

    // Offer to resume an unfinished media. It does not veil the video, which plays meanwhile.
    Rectangle {
        id: resumeBanner

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: timeline.visible ? timeline.top : startButton.top
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        width: timeline.width
        height: resumeColumn.implicitHeight + Kirigami.Units.smallSpacing * 2
        radius: Kirigami.Units.largeSpacing
        color: "#cc222222"
        visible: page.controlsVisible && page.mediaSource && !page.stopped
                 && VideoSession.resumeOffer >= 0

        ColumnLayout {
            id: resumeColumn

            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            spacing: 0

            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                text: qsTr("Resume from %1?").arg(VideoSession.formatTime(VideoSession.resumeOffer))
                color: "white"
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight

                Controls.Button {
                    flat: true
                    text: qsTr("Start over")
                    onClicked: VideoSession.declineResume()
                }

                Controls.Button {
                    flat: true
                    highlighted: true
                    text: qsTr("Resume")
                    onClicked: VideoSession.acceptResume()
                }
            }
        }

        // No answer: the playback goes on from the start. The time only runs while the
        // banner is on screen.
        Timer {
            interval: 10000
            running: resumeBanner.visible
            onTriggered: VideoSession.declineResume()
        }
    }

    RoundIconButton {
        id: startButton

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        visible: page.controlsVisible
        size: Kirigami.Units.gridUnit * 4
        // A camera which starts can only be stopped once its startup lasts.
        enabled: page.stopped ? VideoSession.canStart : !page.cameraStarting || page.cancelAllowed
        label: page.stopped ? qsTr("Start") : qsTr("Stop")
        onClicked: {
            if (page.stopped)
                VideoSession.start();
            else
                VideoSession.stop();
        }

        StartStopIcon {
            anchors.centerIn: parent
            width: Math.round(startButton.size * startButton.iconScale)
            height: width
            stop: !page.stopped
            color: startButton.enabled ? startButton.Material.foreground
                                       : startButton.Material.hintTextColor
        }
    }

    // Right: the video sources.
    RoundIconButton {
        id: sourceButton

        anchors.right: parent.right
        anchors.verticalCenter: startButton.verticalCenter
        anchors.rightMargin: Kirigami.Units.largeSpacing
        visible: page.controlsVisible && VideoSession.mediaAvailable
        iconPath: "file/document-open-symbolic"
        label: qsTr("Open a video")
        onClicked: page.showSources(sourceButton)
    }

    // Only for what interrupts the work. A failure to open is a message which does not block.
    Controls.Dialog {
        id: streamLostDialog

        Material.theme: Material.Dark
        Material.accent: Material.color(Material.Red, Material.Shade200)
        Material.background: errorNotice.surfaceColor

        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - Kirigami.Units.largeSpacing * 2,
                        Kirigami.Units.gridUnit * 24)
        modal: true
        // The default veil of the dark theme is a light one.
        Controls.Overlay.modal: Rectangle {
            color: "#99000000"
        }
        standardButtons: Controls.Dialog.Ok

        Controls.Label {
            id: streamLostLabel

            anchors.left: parent.left
            anchors.right: parent.right
            color: Material.color(Material.Red, Material.Shade100)
            wrapMode: Text.WordWrap
        }
    }

    // The name of the first camera, once.
    Component.onCompleted: {
        if (!page.mediaSource && VideoSession.cameraNames.length > 0)
            cameraNamePill.show();
    }
}
