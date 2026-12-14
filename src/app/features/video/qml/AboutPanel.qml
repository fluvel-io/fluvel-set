// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// About the application, in a panel that slides over the settings. Kirigami.AboutItem shows
// the version, the license, the links and the libraries.
Controls.Page {
    id: page

    signal requestBack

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
                    "homepage": "https://fluvel-io.github.io/fluvel-set/",
                    "bugAddress": "https://github.com/fluvel-io/fluvel-set/issues",
                    "copyrightStatement": "© 2010–2026 Fabien Bessy",
                    "otherText": "",
                    "licenses": [
                        {
                            "name": "CeCILL 2.1",
                            "text": AboutInfo.licenseText,
                            "spdx": "CECILL-2.1"
                        }
                    ],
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

            // The links and the references that AboutItem has no field for.
            RowLayout {
                Layout.alignment: Qt.AlignHCenter

                Controls.Button {
                    text: qsTr("Documentation")
                    onClicked: Qt.openUrlExternally("https://fluvel-io.github.io/fluvel-set/docs/")
                }

                Controls.Button {
                    text: "GitHub"
                    onClicked: Qt.openUrlExternally("https://github.com/fluvel-io/fluvel-set/")
                }
            }

            // Written in full: the mail button of AboutItem has an icon of the system theme,
            // which a phone does not have.
            Controls.Button {
                Layout.alignment: Qt.AlignHCenter
                flat: true
                text: "fabien.bessy@gmail.com"
                font.capitalization: Font.MixedCase
                onClicked: Qt.openUrlExternally("mailto:fabien.bessy@gmail.com")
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
                wrapMode: Text.WordWrap
            }

            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                level: 3
                text: qsTr("Third-party software")
                wrapMode: Text.WordWrap
            }

            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                Layout.rightMargin: Kirigami.Units.largeSpacing * 2
                text: qsTr("This application uses Qt and FFmpeg, under the GNU Lesser General Public License.")
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter

                Controls.Button {
                    text: "FFmpeg"
                    font.capitalization: Font.MixedCase
                    onClicked: Qt.openUrlExternally("https://ffmpeg.org/")
                }

                Controls.Button {
                    id: lgplButton

                    text: "LGPL v3"
                    checkable: true
                }
            }

            // The text of the license, shown in place: it has to come with the application.
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 2
                Layout.rightMargin: Kirigami.Units.largeSpacing * 2
                Layout.bottomMargin: Kirigami.Units.largeSpacing * 2
                visible: lgplButton.checked
                text: visible ? AboutInfo.lgplText : ""
                textFormat: Text.PlainText
                font: Kirigami.Theme.smallFont
                wrapMode: Text.WordWrap
            }
        }
    }
}
