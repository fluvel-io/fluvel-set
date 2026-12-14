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
    signal requestAbout
    signal requestHowItWorks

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
                    Kirigami.FormData.label: qsTr("Preprocess")
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Downscale")
                    checked: VideoSettings.downscale
                    onToggled: VideoSettings.downscale = checked
                }

                Controls.ComboBox {
                    implicitContentWidthPolicy: Controls.ComboBox.WidestText
                    Kirigami.FormData.label: qsTr("Factor: ")
                    model: [2, 4, 8, 16]
                    enabled: VideoSettings.downscale
                    currentIndex: model.indexOf(VideoSettings.downscaleFactor)
                    onActivated: index => VideoSettings.downscaleFactor = model[index]
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Spatial Smoothing (3×3)")
                    checked: VideoSettings.spatialSmoothing
                    onToggled: VideoSettings.spatialSmoothing = checked
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Motion-Adaptive Smoothing")
                    checked: VideoSettings.temporalSmoothing
                    onToggled: VideoSettings.temporalSmoothing = checked
                }

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: qsTr("Cycle 1: data")
                }

                Controls.ComboBox {
                    implicitContentWidthPolicy: Controls.ComboBox.WidestText
                    Kirigami.FormData.label: qsTr("Connectivity: ")
                    model: [qsTr("4-connected (Von Neumann)"), qsTr("8-connected (Moore)")]
                    currentIndex: VideoSettings.connectivity === 8 ? 1 : 0
                    onActivated: index => VideoSettings.connectivity = index === 1 ? 8 : 4
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("Iterations (Na):")
                    from: 1
                    to: 200
                    value: VideoSettings.na
                    onValueModified: VideoSettings.na = value
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("λout: ")
                    from: 1
                    to: VideoSettings.maxWeight
                    value: VideoSettings.lambdaOut
                    onValueModified: VideoSettings.lambdaOut = value
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("λin: ")
                    from: 1
                    to: VideoSettings.maxWeight
                    value: VideoSettings.lambdaIn
                    onValueModified: VideoSettings.lambdaIn = value
                }

                Controls.ComboBox {
                    implicitContentWidthPolicy: Controls.ComboBox.WidestText
                    Kirigami.FormData.label: qsTr("Color space:")
                    model: VideoSettings.colorSpaceNames()
                    currentIndex: VideoSettings.colorSpace
                    onActivated: index => VideoSettings.colorSpace = index
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("1st component weight: ")
                    from: 1
                    to: VideoSettings.maxWeight
                    value: VideoSettings.weight1
                    onValueModified: VideoSettings.weight1 = value
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("2nd component weight: ")
                    from: 1
                    to: VideoSettings.maxWeight
                    value: VideoSettings.weight2
                    onValueModified: VideoSettings.weight2 = value
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("3rd component weight: ")
                    from: 1
                    to: VideoSettings.maxWeight
                    value: VideoSettings.weight3
                    onValueModified: VideoSettings.weight3 = value
                }

                Kirigami.Separator {
                    Kirigami.FormData.isSection: true
                    Kirigami.FormData.label: qsTr("Cycle 2: smoothing")
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Smoothing:")
                    checked: VideoSettings.smoothing
                    onToggled: VideoSettings.smoothing = checked
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("Iterations (Ns):")
                    from: 1
                    to: 200
                    value: VideoSettings.ns
                    enabled: VideoSettings.smoothing
                    onValueModified: VideoSettings.ns = value
                }

                Controls.SpinBox {
                    Kirigami.FormData.label: qsTr("Disk radius:")
                    from: 1
                    to: 10
                    value: VideoSettings.diskRadius
                    enabled: VideoSettings.smoothing
                    onValueModified: VideoSettings.diskRadius = value
                }

                Controls.Button {
                    text: qsTr("Restore defaults")
                    onClicked: VideoSettings.restoreDefaults()
                }
            }

            Controls.Button {
                Layout.alignment: Qt.AlignHCenter
                flat: true
                text: qsTr("How it works")
                onClicked: page.requestHowItWorks()
            }

            Controls.Button {
                Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                flat: true
                text: qsTr("About")
                onClicked: page.requestAbout()
            }
        }
    }
}
