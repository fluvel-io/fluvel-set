// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// About the application, in a panel that slides over the settings. Kirigami.AboutItem shows
// the version and the libraries. The licenses and the links are rows: a chevron for what is
// read in the application, an icon for what leaves it.
Controls.Page {
    id: page

    signal requestBack

    // The license texts are wrapped at 76 columns: each line is joined to the next one, except
    // before an empty or indented line.
    function unwrapped(text) {
        return text.replace(/([^\r\n])\r?\n(?!\s)/g, "$1 ");
    }

    background: Rectangle {
        color: page.Material.backgroundColor
    }

    header: Item {
        implicitHeight: closeButton.height + Kirigami.Units.largeSpacing * 2

        Kirigami.Heading {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Kirigami.Units.largeSpacing * 2
            level: 2
            text: qsTr("About")
        }

        Controls.RoundButton {
            id: closeButton

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: Kirigami.Units.largeSpacing
            width: Kirigami.Units.gridUnit * 3
            height: width
            text: "×"
            font.pixelSize: Kirigami.Units.gridUnit * 1.5
            onClicked: page.requestBack()
        }
    }

    Controls.ScrollView {
        id: scroll

        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Kirigami.Units.largeSpacing

            Kirigami.AboutItem {
                Layout.fillWidth: true

                aboutData: {
                    "displayName": "Fluvel Set",
                    "componentName": "fluvel-set",
                    "desktopFileName": "",
                    "programLogo": "qrc:/icons/app/fluvel.svg",
                    "version": AboutInfo.version,
                    // The commit of a development build, on its own line under the version: the
                    // title of this item does not wrap, and would be cut on a narrow screen.
                    "shortDescription": (AboutInfo.commit ? "commit " + AboutInfo.commit + "\n" : "")
                        + qsTr("Segmentation of images and video with level-set active contours, for research and teaching."),
                    // The links are listed below, with the others.
                    "homepage": "",
                    "bugAddress": "",
                    "copyrightStatement": "© 2010–2026 Fabien Bessy",
                    "otherText": "",
                    // Listed below, together with those of the libraries.
                    "licenses": [],
                    "authors": [
                        {
                            "name": "Fabien Bessy",
                            "task": "",
                            "emailAddress": "fabien.bessy@gmail.com",
                            "webAddress": "",
                            "ocsUsername": ""
                        }
                    ],
                    "credits": [],
                    "translators": []
                }
            }

            // The application has a desktop version, which does more (the volumes are not part of
            // this interface).
            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                level: 3
                text: qsTr("Desktop version")
                wrapMode: Text.WordWrap
            }

            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                Layout.rightMargin: Kirigami.Units.largeSpacing * 2
                text: qsTr("Fluvel Set is also available for Windows, macOS and Linux, with the segmentation of 3D volumes.")
                wrapMode: Text.WordWrap
            }

            LinkRow {
                text: qsTr("Download for computers")
                url: "https://fluvel-io.github.io/fluvel-set/"
            }

            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                level: 3
                text: qsTr("Licenses")
                wrapMode: Text.WordWrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                PanelRow {
                    text: "Fluvel Set — CeCILL 2.1"
                    onClicked: licenseSheet.show("CeCILL 2.1", page.unwrapped(AboutInfo.licenseText))
                }

                // The text of the license has to come with the application.
                PanelRow {
                    text: "Qt, FFmpeg, Breeze — LGPL v3"
                    onClicked: licenseSheet.show(
                        "LGPL v3",
                        qsTr("This application uses Qt and FFmpeg, under the GNU Lesser General Public License.")
                        + "\n" + qsTr("Its icons come from the Breeze icon theme of KDE, under the same license.")
                        + "\n\n" + page.unwrapped(AboutInfo.lgplText))
                }
            }

            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                level: 3
                text: qsTr("Links")
                wrapMode: Text.WordWrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                LinkRow {
                    text: qsTr("Website")
                    url: "https://fluvel-io.github.io/fluvel-set/"
                }

                LinkRow {
                    text: qsTr("Documentation")
                    url: "https://fluvel-io.github.io/fluvel-set/docs/"
                }

                LinkRow {
                    text: qsTr("Source code (GitHub)")
                    url: "https://github.com/fluvel-io/fluvel-set/"
                }

                LinkRow {
                    text: qsTr("Report a bug")
                    url: "https://github.com/fluvel-io/fluvel-set/issues"
                }

                LinkRow {
                    text: "FFmpeg"
                    url: "https://ffmpeg.org/"
                }

                LinkRow {
                    text: "fabien.bessy@gmail.com"
                    url: "mailto:fabien.bessy@gmail.com"
                }
            }

            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                level: 3
                text: qsTr("Scientific Background")
                wrapMode: Text.WordWrap
            }

            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                Layout.rightMargin: Kirigami.Units.largeSpacing * 2
                text: "Shi & Karl (2008)\nChan & Vese (2001)"
                Layout.bottomMargin: Kirigami.Units.largeSpacing * 2
                wrapMode: Text.WordWrap
            }
        }
    }

    component PanelRow: Controls.ItemDelegate {
        id: row

        // The row leaves the application: another icon than the chevron. Both are drawn, not
        // characters: the chevron is thicker than the icons, and Android shows "↗" as a blue emoji.
        property bool external: false
        readonly property real markOpacity: 0.8

        Layout.fillWidth: true
        leftPadding: Kirigami.Units.largeSpacing * 2
        rightPadding: Kirigami.Units.largeSpacing * 2

        contentItem: RowLayout {
            Controls.Label {
                Layout.fillWidth: true
                text: row.text
                elide: Text.ElideRight
            }

            Kirigami.Icon {
                source: "qrc:/icons/actions/" + (row.external ? "open-link" : "go-next") + "-symbolic.svg"
                isMask: true
                color: row.Material.foreground
                implicitWidth: Kirigami.Units.iconSizes.smallMedium
                implicitHeight: implicitWidth
                opacity: row.markOpacity
            }
        }
    }

    component LinkRow: PanelRow {
        property url url

        external: true
        onClicked: Qt.openUrlExternally(url)
    }

    // A dialog of Qt Quick Controls, not a Kirigami.OverlaySheet: the sheet loops on its height
    // when its content is a wrapped text.
    Controls.Dialog {
        id: licenseSheet

        property string content

        function show(name, text) {
            title = name;
            content = text;
            open();
        }

        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - Kirigami.Units.largeSpacing * 2,
                        Kirigami.Units.gridUnit * 30)
        height: parent.height - Kirigami.Units.gridUnit * 4
        modal: true
        standardButtons: Controls.Dialog.Close

        Controls.ScrollView {
            anchors.fill: parent
            contentWidth: availableWidth

            Controls.Label {
                width: parent.width
                text: licenseSheet.content
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
            }
        }
    }
}
