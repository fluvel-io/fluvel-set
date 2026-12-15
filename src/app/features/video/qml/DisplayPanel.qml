// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// Display settings of the video session, in a panel at the bottom: the video stays visible
// above it, to see each change.
Controls.Page {
    id: page

    signal requestClose

    // Settings of a still image: what is only for the video is hidden.
    property bool stillImage: false

    // The selfie mirror is for the camera: not for a still image, a file or a network stream.
    readonly property bool mirrorAllowed: !stillImage && VideoSession.source === VideoSession.Camera

    // The sliders and the lists take the accent as it is: a lighter one is read better on the
    // dark panel.
    property color sliderColor: Material.accent

    // Shown under the video: dark, not to dazzle nor to bias the eye.
    Material.theme: Material.Dark
    // The texts of Kirigami have their own colors.
    Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
    Kirigami.Theme.inherit: false

    background: Rectangle {
        color: page.Material.backgroundColor
    }

    header: Item {
        implicitHeight: closeButton.height + Kirigami.Units.smallSpacing * 2

        Kirigami.Heading {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Kirigami.Units.largeSpacing * 2
            level: 2
            text: qsTr("View")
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
            onClicked: page.requestClose()
        }
    }

    Shortcut {
        sequence: "Esc"
        enabled: page.visible
        onActivated: page.requestClose()
    }

    // One dialog for both colors.
    ColorDialog {
        id: colorDialog

        property bool inner: false

        onAccepted: {
            if (inner)
                VideoDisplay.innerColor = selectedColor;
            else
                VideoDisplay.outerColor = selectedColor;
        }

        function choose(forInner) {
            inner = forInner;
            selectedColor = forInner ? VideoDisplay.innerColor : VideoDisplay.outerColor;
            open();
        }
    }

    // A color of the contour: the switch shows or hides it, the dot changes it.
    component ContourRow: RowLayout {
        id: contourRow

        property alias checked: visibleSwitch.checked
        property color contourColor
        property string label

        signal toggled
        signal colorRequested

        Controls.Switch {
            id: visibleSwitch

            Accessible.name: contourRow.label
            onToggled: contourRow.toggled()
        }

        Controls.AbstractButton {
            implicitWidth: Kirigami.Units.gridUnit * 2
            implicitHeight: implicitWidth
            Accessible.name: contourRow.label
            onClicked: contourRow.colorRequested()

            background: Rectangle {
                radius: width / 2
                color: contourRow.contourColor
                border.width: 1
                border.color: page.Material.foreground
            }
        }
    }

    Controls.ScrollView {
        id: scroll

        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: scroll.availableWidth

            Kirigami.FormLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing

                Controls.ComboBox {
                    // The current item of the list is written in the accent, as it is.
                    Material.accent: page.sliderColor
                    implicitContentWidthPolicy: Controls.ComboBox.WidestText
                    Kirigami.FormData.label: qsTr("Image:")
                    model: [qsTr("Source"), qsTr("Preprocessed")]
                    enabled: VideoDisplay.hasPreprocessing
                    currentIndex: VideoDisplay.hasPreprocessing && VideoDisplay.preprocessed ? 1 : 0
                    onActivated: index => VideoDisplay.preprocessed = index === 1
                }

                ContourRow {
                    Kirigami.FormData.label: qsTr("Outer Contour")
                    label: qsTr("Outer Contour")
                    checked: VideoDisplay.outerVisible
                    contourColor: VideoDisplay.outerColor
                    onToggled: VideoDisplay.outerVisible = checked
                    onColorRequested: colorDialog.choose(false)
                }

                ContourRow {
                    Kirigami.FormData.label: qsTr("Inner Contour")
                    label: qsTr("Inner Contour")
                    checked: VideoDisplay.innerVisible
                    contourColor: VideoDisplay.innerColor
                    onToggled: VideoDisplay.innerVisible = checked
                    onColorRequested: colorDialog.choose(true)
                }

                Controls.Slider {
                    Material.accent: page.sliderColor
                    Kirigami.FormData.label: qsTr("Contour Width")
                    from: 1
                    to: VideoDisplay.contourThicknessLimit
                    stepSize: 1
                    snapMode: Controls.Slider.SnapAlways
                    value: VideoDisplay.contourThickness
                    onMoved: VideoDisplay.contourThickness = value
                }

                // Where the side of the cameras is known: automatic, on or off.
                Controls.ComboBox {
                    Material.accent: page.sliderColor
                    implicitContentWidthPolicy: Controls.ComboBox.WidestText
                    Kirigami.FormData.label: qsTr("Selfie Mirror")
                    visible: page.mirrorAllowed && VideoDisplay.mirrorAutoAvailable
                    model: [qsTr("Auto"), qsTr("On"), qsTr("Off")]
                    currentIndex: VideoDisplay.mirrorAuto ? 0 : (VideoDisplay.mirrored ? 1 : 2)
                    onActivated: index => {
                        VideoDisplay.mirrorAuto = index === 0;

                        if (index !== 0)
                            VideoDisplay.mirrored = index === 1;
                    }
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Selfie Mirror")
                    visible: page.mirrorAllowed && !VideoDisplay.mirrorAutoAvailable
                    checked: VideoDisplay.mirrored
                    onToggled: VideoDisplay.mirrored = checked
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Smooth Display")
                    checked: VideoDisplay.smoothDisplay
                    onToggled: VideoDisplay.smoothDisplay = checked
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Overlay")
                    checked: VideoDisplay.overlay
                    onToggled: VideoDisplay.overlay = checked
                }

                Controls.Slider {
                    Material.accent: page.sliderColor
                    Kirigami.FormData.label: qsTr("Brightness")
                    from: -VideoDisplay.adjustmentLimit
                    to: VideoDisplay.adjustmentLimit
                    stepSize: 1
                    value: VideoDisplay.brightness
                    onMoved: VideoDisplay.brightness = value
                }

                Controls.Slider {
                    Material.accent: page.sliderColor
                    Kirigami.FormData.label: qsTr("Contrast")
                    from: -VideoDisplay.adjustmentLimit
                    to: VideoDisplay.adjustmentLimit
                    stepSize: 1
                    value: VideoDisplay.contrast
                    onMoved: VideoDisplay.contrast = value
                }

                Controls.Switch {
                    Kirigami.FormData.label: qsTr("Auto contrast")
                    checked: VideoDisplay.autoContrast
                    onToggled: VideoDisplay.autoContrast = checked
                }

                Controls.Button {
                    text: qsTr("Reset")
                    enabled: VideoDisplay.brightness !== 0 || VideoDisplay.contrast !== 0
                             || VideoDisplay.autoContrast
                    onClicked: VideoDisplay.resetAdjustments()
                }
            }
        }
    }
}
