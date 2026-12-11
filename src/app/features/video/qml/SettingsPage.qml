// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// Settings of the video session, in a panel that slides over the video.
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
            text: qsTr("Settings")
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

            Kirigami.FormLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: qsTr("Cycle 1: data")
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("Iterations (Na):")
                    from: 1
                    to: 200
                    value: VideoSession.na
                    onValueModified: VideoSession.na = value
                }

                Controls.ComboBox {
                    Kirigami.FormData.label: qsTr("Color space:")
                    model: VideoSession.colorSpaceNames()
                    currentIndex: VideoSession.colorSpace
                    onActivated: index => VideoSession.colorSpace = index
                }

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: qsTr("Cycle 2: smoothing")
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Smoothing:")
                    checked: VideoSession.smoothing
                    onToggled: VideoSession.smoothing = checked
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("Iterations (Ns):")
                    from: 1
                    to: 200
                    value: VideoSession.ns
                    enabled: VideoSession.smoothing
                    onValueModified: VideoSession.ns = value
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("Disk radius:")
                    from: 1
                    to: 10
                    value: VideoSession.diskRadius
                    enabled: VideoSession.smoothing
                    onValueModified: VideoSession.diskRadius = value
                }
            }
        }
    }
}
