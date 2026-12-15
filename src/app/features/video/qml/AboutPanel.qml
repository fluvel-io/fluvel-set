// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// About the application, in a panel that slides over the settings. Kirigami.AboutItem shows
// the version, the links and the libraries. What is read in the application (the licenses)
// is a row with a chevron; what leaves it is a button with an arrow.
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
                    "homepage": "https://fluvel-io.github.io/fluvel-set/",
                    "bugAddress": "https://github.com/fluvel-io/fluvel-set/issues",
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

                LicenseRow {
                    text: "Fluvel Set — CeCILL 2.1"
                    onClicked: licenseSheet.show("CeCILL 2.1", page.unwrapped(AboutInfo.licenseText))
                }

                // The text of the license has to come with the application.
                LicenseRow {
                    text: "Qt, FFmpeg — LGPL v3"
                    onClicked: licenseSheet.show(
                        "LGPL v3",
                        qsTr("This application uses Qt and FFmpeg, under the GNU Lesser General Public License.")
                        + "\n\n" + page.unwrapped(AboutInfo.lgplText))
                }
            }

            // The links and the references that AboutItem has no field for.
            RowLayout {
                Layout.alignment: Qt.AlignHCenter

                Controls.Button {
                    text: qsTr("Documentation") + " ↗"
                    onClicked: Qt.openUrlExternally("https://fluvel-io.github.io/fluvel-set/docs/")
                }

                Controls.Button {
                    text: "GitHub ↗"
                    font.capitalization: Font.MixedCase
                    onClicked: Qt.openUrlExternally("https://github.com/fluvel-io/fluvel-set/")
                }

                Controls.Button {
                    text: "FFmpeg ↗"
                    font.capitalization: Font.MixedCase
                    onClicked: Qt.openUrlExternally("https://ffmpeg.org/")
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
                Layout.bottomMargin: Kirigami.Units.largeSpacing * 2
                wrapMode: Text.WordWrap
            }
        }
    }

    component LicenseRow: Controls.ItemDelegate {
        id: row

        Layout.fillWidth: true
        leftPadding: Kirigami.Units.largeSpacing * 2
        rightPadding: Kirigami.Units.largeSpacing * 2

        contentItem: RowLayout {
            Controls.Label {
                Layout.fillWidth: true
                text: row.text
                elide: Text.ElideRight
            }

            Controls.Label {
                text: "›"
                font.pixelSize: Kirigami.Units.gridUnit * 1.5
                opacity: 0.6
            }
        }
    }

    Kirigami.OverlaySheet {
        id: licenseSheet

        property string content

        function show(name, text) {
            title = name;
            content = text;
            open();
        }

        Controls.Label {
            text: licenseSheet.content
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
        }
    }
}
