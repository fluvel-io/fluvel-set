// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

Kirigami.Page {
    id: page

    title: qsTr("Video")
    padding: 0

    readonly property bool stopped: VideoSession.state === VideoSession.Stopped
    readonly property bool mediaSource: VideoSession.source === VideoSession.Media

    // Name of the chosen video, from the last part of its URL.
    readonly property string mediaName: {
        const url = VideoSession.mediaUrl.toString();
        return url.length > 0 ? decodeURIComponent(url.substring(url.lastIndexOf("/") + 1)) : "";
    }

    function icon(path) {
        return "qrc:/icons/" + path + ".svg";
    }

    // Open the settings next to the video, once: a second press shows the page already open.
    function openSettings() {
        const stack = applicationWindow().pageStack;

        for (let i = 0; i < stack.depth; ++i) {
            if (stack.get(i).objectName === "settingsPage") {
                stack.currentIndex = i;
                return;
            }
        }

        stack.push(settingsPage);
    }

    Component {
        id: settingsPage

        SettingsPage {}
    }

    actions: [
        Kirigami.Action {
            text: page.stopped ? qsTr("Start") : qsTr("Stop")
            icon.source: page.icon(page.stopped ? "media/media-playback-start-symbolic"
                                                : "media/media-playback-stop-symbolic")
            icon.color: Kirigami.Theme.textColor
            enabled: !page.stopped || VideoSession.canStart
            onTriggered: page.stopped ? VideoSession.start() : VideoSession.stop()
        },
        Kirigami.Action {
            text: VideoSession.paused ? qsTr("Resume") : qsTr("Pause")
            icon.source: page.icon(VideoSession.paused ? "media/media-playback-start-symbolic"
                                                       : "media/media-playback-pause-symbolic")
            icon.color: Kirigami.Theme.textColor
            visible: page.mediaSource
            enabled: !page.stopped
            onTriggered: VideoSession.togglePause()
        },
        Kirigami.Action {
            text: qsTr("Settings")
            icon.source: page.icon("actions/settings-symbolic")
            icon.color: Kirigami.Theme.textColor
            onTriggered: page.openSettings()
        }
    ]

    FileDialog {
        id: videoDialog

        title: qsTr("Open a video")
        nameFilters: [VideoSession.videoFileFilter()]
        onAccepted: {
            VideoSession.mediaUrl = selectedFile;
            VideoSession.start();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Choice of the source.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            Controls.ComboBox {
                id: sourceCombo

                model: [qsTr("Camera"), qsTr("Video file")]
                currentIndex: page.mediaSource ? 1 : 0
                enabled: page.stopped && VideoSession.cameraAvailable && VideoSession.mediaAvailable
                onActivated: index => VideoSession.source = index === 1 ? VideoSession.Media
                                                                        : VideoSession.Camera
            }

            Controls.ComboBox {
                Layout.fillWidth: true
                visible: !page.mediaSource
                model: VideoSession.cameraNames
                currentIndex: VideoSession.cameraIndex
                enabled: VideoSession.cameraNames.length > 1
                onActivated: index => VideoSession.cameraIndex = index
            }

            Controls.Button {
                visible: page.mediaSource
                text: qsTr("Choose a video…")
                icon.source: page.icon("file/document-open-symbolic")
                icon.color: Kirigami.Theme.textColor
                onClicked: videoDialog.open()
            }

            Controls.Label {
                Layout.fillWidth: true
                visible: page.mediaSource
                text: page.mediaName
                elide: Text.ElideMiddle
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: VideoSession.errorMessage.length > 0
            text: VideoSession.errorMessage
            type: Kirigami.MessageType.Error
            actions: [
                Kirigami.Action {
                    text: qsTr("Close")
                    onTriggered: VideoSession.clearError()
                }
            ]
        }

        // The processed frames with the contour.
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "black"

            FrameView {
                id: frameView

                anchors.fill: parent
                Component.onCompleted: VideoSession.setView(frameView)
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                visible: !frameView.hasImage
                Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
                Kirigami.Theme.inherit: false
                text: VideoSession.state === VideoSession.Starting ? qsTr("Starting…")
                                                                   : qsTr("No video")
                explanation: VideoSession.state === VideoSession.Starting
                             ? "" : qsTr("Choose a source, then press Start.")
            }

            Controls.Label {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: Kirigami.Units.smallSpacing
                visible: frameView.hasImage && text.length > 0
                text: VideoSession.statsText
                color: "white"
                font: Kirigami.Theme.smallFont
                style: Text.Outline
                styleColor: "black"
            }
        }
    }
}
