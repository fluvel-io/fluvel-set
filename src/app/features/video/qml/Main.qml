// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls.Material
import org.kde.kirigami as Kirigami
import FluvelSet

// One screen, the video, with the settings sliding over it and the display settings rising
// from the bottom, as on a phone: the page stack of
// Kirigami would show the pages side by side on a wide window.
Kirigami.ApplicationWindow {
    id: root

    // Indigo of Fluvel Set.
    readonly property color accentColor: "#5856d6"
    // The same hue, lighter, to be read on a dark surface.
    readonly property color darkAccentColor: "#b4b2ff"
    // Accent of what follows the theme of the user.
    readonly property color themeAccentColor: Material.theme === Material.Dark ? darkAccentColor
                                                                               : accentColor

    property bool settingsOpen: false
    property bool displayOpen: false
    property bool aboutOpen: false
    property bool howItWorksOpen: false
    property bool imageOpen: false
    // The video was on when the image view was opened: the way back starts it again.
    property bool videoWasOn: false

    function openImage() {
        if (imageOpen)
            return;

        // On a phone, the file dialog sends the application to the background, which stops the
        // camera: the image may be chosen before the application is active again.
        videoWasOn = VideoSession.state !== VideoSession.Stopped
                     || VideoSession.isRestartPending();
        VideoSession.stop();
        imageOpen = true;
    }

    function leaveImage() {
        ImageSession.leave();
        imageOpen = false;
    }

    function closeImage() {
        // The page is still shown during its fade: a second back does nothing.
        if (!imageOpen)
            return;

        leaveImage();

        // The way back leads to the main view, the camera, even if a media was open before
        // the image. A camera that was stopped stays stopped.
        const fromMedia = VideoSession.source === VideoSession.Media;

        if (VideoSession.cameraAvailable && (fromMedia || videoWasOn))
            VideoSession.returnToCamera();
        else if (videoWasOn)
            VideoSession.resume();
    }

    title: "Fluvel Set"
    //width: 960
    //height: 680
    width: 420
    height: 800
    visible: true

    Kirigami.Theme.highlightColor: themeAccentColor
    Material.theme: Material.System
    Material.accent: themeAccentColor

    // The Back key of Android closes the panel on top. The pages have their own for the rest
    // (full screen, way back to the camera): they are off while a panel is open.
    Shortcut {
        sequence: "Back"
        enabled: root.displayOpen || root.settingsOpen || root.aboutOpen || root.howItWorksOpen
        onActivated: {
            if (root.howItWorksOpen)
                root.howItWorksOpen = false;
            else if (root.aboutOpen)
                root.aboutOpen = false;
            else if (root.settingsOpen)
                root.settingsOpen = false;
            else
                root.displayOpen = false;
        }
    }

    Item {
        // Since Android 15, the application is drawn under the bars of the system: the pages stay
        // inside the safe area, so that none of their buttons is hidden by a bar.
        anchors.fill: parent
        anchors.topMargin: root.SafeArea.margins.top
        anchors.bottomMargin: root.SafeArea.margins.bottom
        anchors.leftMargin: root.SafeArea.margins.left
        anchors.rightMargin: root.SafeArea.margins.right
        clip: true

        VideoPage {
            id: videoPage

            Material.accent: root.darkAccentColor
            anchors.fill: parent
            // Any panel over the video: its buttons and gestures are off.
            panelOpen: root.settingsOpen || root.aboutOpen || root.howItWorksOpen
                       || root.imageOpen
            displayOpen: root.displayOpen
            // The video stays whole above the panel.
            bottomInset: root.displayOpen ? displayPanel.height : 0
            onRequestSettings: root.settingsOpen = true
            onRequestDisplay: root.displayOpen = true
            onRequestHowItWorks: root.howItWorksOpen = true
            onRequestAbout: root.aboutOpen = true
            onRequestImage: root.openImage()
            onRequestVideo: {
                if (root.imageOpen)
                    root.leaveImage();
            }
        }

        ImagePage {
            id: imagePage

            // From 0 (left) to 1 (shown): the page fades in and out, without moving. The camera
            // that starts again on the way back has its own opening: a slide would be too much.
            property real shown: root.imageOpen ? 1 : 0

            Behavior on shown {
                NumberAnimation {
                    duration: 250
                    easing.type: Easing.OutCubic
                }
            }

            Material.accent: root.darkAccentColor
            anchors.fill: parent
            visible: shown > 0
            opacity: shown
            z: 4
            settingsOpen: root.settingsOpen
            displayOpen: root.displayOpen
            bottomInset: root.displayOpen ? displayPanel.height : 0
            onRequestSettings: root.settingsOpen = true
            onRequestDisplay: root.displayOpen = true
            onRequestBack: root.closeImage()
            onRequestSources: button => videoPage.showSources(button)
        }

        DisplayPanel {
            id: displayPanel

            stillImage: root.imageOpen

            // Material lightens this accent itself for the switches, not for the sliders.
            Material.accent: root.accentColor
            Kirigami.Theme.highlightColor: root.accentColor
            sliderColor: root.darkAccentColor
            anchors.left: parent.left
            anchors.right: parent.right
            height: Math.round(parent.height * 0.5)
            y: root.displayOpen ? parent.height - height : parent.height
            visible: y < parent.height
            z: 5
            onRequestClose: root.displayOpen = false

            Behavior on y {
                NumberAnimation {
                    duration: 200
                    easing.type: Easing.OutCubic
                }
            }
        }

        SettingsPage {
            stillImage: root.imageOpen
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

        HowItWorksPanel {
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width
            x: root.howItWorksOpen ? 0 : parent.width
            visible: x < parent.width
            z: 11
            onRequestBack: root.howItWorksOpen = false

            Behavior on x {
                NumberAnimation {
                    duration: 200
                    easing.type: Easing.OutCubic
                }
            }
        }

        AboutPanel {
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width
            x: root.aboutOpen ? 0 : parent.width
            visible: x < parent.width
            z: 11
            onRequestBack: root.aboutOpen = false

            Behavior on x {
                NumberAnimation {
                    duration: 200
                    easing.type: Easing.OutCubic
                }
            }
        }
    }
}
