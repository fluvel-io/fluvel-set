// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import FluvelSet

// The algorithm explained in a few slides, in a panel that slides over the settings. The
// drawings are cut out of the figures of the README (assets/figures/mobile), the texts are
// here, to be translated and read on a phone.
Controls.Page {
    id: page

    signal requestBack

    // The colors of the two lists in the figures, to be read on the background of the theme:
    // the green and the purple are lightened on a dark one, and darkened on a light one.
    readonly property color linColorOnDark: "#34c759"
    readonly property color loutColorOnDark: "#9a98ff"
    readonly property color linColorOnLight: "#1e7a3a"
    readonly property color loutColorOnLight: "#5856d6"
    readonly property bool darkTheme: Material.theme === Material.Dark
    readonly property color linTextColor: darkTheme ? linColorOnDark : linColorOnLight
    readonly property color loutTextColor: darkTheme ? loutColorOnDark : loutColorOnLight

    // The names of the lists, in bold and in the color of their frame in the figures.
    function terms(text) {
        return text.replace(/(^|[^A-Za-z])(Lin|Lout)(?![A-Za-z])/g, function (match, before, term) {
            const color = term === "Lin" ? linTextColor : loutTextColor;
            return before + "<b><font color=\"" + color + "\">" + term + "</font></b>";
        });
    }

    background: Rectangle {
        color: page.Material.backgroundColor
    }

    // One slide: a title, then texts and drawings, scrolled if the screen is too short.
    component Slide: Controls.ScrollView {
        id: slide

        property string title
        default property alias content: column.data

        contentWidth: availableWidth

        ColumnLayout {
            id: column

            x: Kirigami.Units.largeSpacing * 2
            width: slide.availableWidth - 2 * x
            spacing: Kirigami.Units.largeSpacing

            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                text: slide.title
                wrapMode: Text.WordWrap
            }
        }
    }

    // The letters that name a point of a drawing are written in bold (<b>), as in the drawing.
    component Explanation: Controls.Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        textFormat: Text.StyledText
    }

    // An item of a list: the bullet on the left, the text, which wraps, on the right.
    component Bullet: RowLayout {
        property alias text: label.text

        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        Controls.Label {
            Layout.alignment: Qt.AlignTop
            text: "•"
        }

        Controls.Label {
            id: label

            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
    }

    // A drawing, rasterized at the pixel density of the screen.
    component Figure: Image {
        property string name

        Layout.fillWidth: true
        Layout.maximumWidth: 480
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredHeight: implicitWidth > 0 ? width * implicitHeight / implicitWidth : 0
        source: "qrc:/figures/" + name + ".svg"
        sourceSize.width: Math.round(width * Screen.devicePixelRatio)
        fillMode: Image.PreserveAspectFit
    }

    // A cycle of the algorithm, in the color that the figures give it.
    component Cycle: Rectangle {
        property alias title: heading.text
        property alias detail: label.text

        Layout.fillWidth: true
        implicitHeight: box.implicitHeight + Kirigami.Units.largeSpacing * 2
        radius: Kirigami.Units.largeSpacing

        ColumnLayout {
            id: box

            anchors.fill: parent
            anchors.margins: Kirigami.Units.largeSpacing

            Controls.Label {
                id: heading

                Layout.fillWidth: true
                font.bold: true
                color: "white"
                wrapMode: Text.WordWrap
            }

            Controls.Label {
                id: label

                Layout.fillWidth: true
                color: "white"
                wrapMode: Text.WordWrap
            }
        }
    }

    header: Item {
        implicitHeight: closeButton.height + Kirigami.Units.largeSpacing * 2

        Kirigami.Heading {
            anchors.left: parent.left
            anchors.right: closeButton.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Kirigami.Units.largeSpacing * 2
            level: 2
            elide: Text.ElideRight
            text: qsTr("How it works")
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

    footer: RowLayout {
        Controls.ToolButton {
            Layout.margins: Kirigami.Units.largeSpacing
            text: "‹"
            font.pixelSize: Kirigami.Units.gridUnit * 1.5
            enabled: slides.currentIndex > 0
            onClicked: slides.decrementCurrentIndex()
        }

        Item {
            Layout.fillWidth: true
        }

        Controls.PageIndicator {
            count: slides.count
            currentIndex: slides.currentIndex
        }

        Item {
            Layout.fillWidth: true
        }

        Controls.ToolButton {
            Layout.margins: Kirigami.Units.largeSpacing
            text: "›"
            font.pixelSize: Kirigami.Units.gridUnit * 1.5
            enabled: slides.currentIndex < slides.count - 1
            onClicked: slides.incrementCurrentIndex()
        }
    }

    Controls.SwipeView {
        id: slides

        anchors.fill: parent
        clip: true

        Slide {
            title: qsTr("Two representations of the contour")

            Figure {
                name: "lists"
            }

            Explanation {
                text: qsTr("The contour is represented in two ways at once:")
            }
            Bullet {
                text: qsTr("a grid φ (the discrete level set), of the same size as the image, which holds only four values:")
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 2
                spacing: 0

                Explanation {
                    text: qsTr("−3 for the inside region")
                }
                Explanation {
                    text: qsTr("−1 for the inner boundary")
                }
                Explanation {
                    text: qsTr("+1 for the outer boundary")
                }
                Explanation {
                    text: qsTr("+3 for the outside region")
                }
            }
            Bullet {
                text: qsTr("two lists of adjacent points for the two boundaries:")
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 2
                spacing: 0

                Explanation {
                    text: page.terms("Lin") + " (φ = −1)"
                }
                Explanation {
                    text: page.terms("Lout") + " (φ = +1)"
                }
            }
            Explanation {
                text: qsTr("Only the speeds of the points of the lists are computed, so the grid is never scanned entirely: the cost follows the length of the contour, not the size of the image.")
            }
            Explanation {
                text: qsTr("The grid is still needed, because it keeps the spatial information: the neighbors of a point are read directly, which a list cannot give.")
            }
            Explanation {
                text: qsTr("The lists say where to compute, while the grid says how to move the contour.")
            }
            Explanation {
                text: qsTr("This fast level set scheme is the algorithm of Shi and Karl (2008).")
            }
        }

        Slide {
            title: qsTr("Moving the contour")
            Explanation {
                text: page.terms(qsTr("The contour moves by one pixel in two half steps: a <b>switch in</b> moves it outward, a <b>switch out</b> moves it inward. For a <b>switch in</b>, the speeds are first computed on Lout, which is then scanned. The figures follow the case of a point <b>x</b>."))
            }

            Explanation {
                text: page.terms(qsTr("1. Every point of Lout with a strictly positive speed (here <b>x</b>) is moved."))
            }

            Figure {
                name: "switch_1"
                Layout.maximumWidth: 280
            }

            Explanation {
                text: page.terms(qsTr("2. It moves to Lin (φ: +1 → −1), and its outside neighbors (φ = +3) join Lout (φ = +1)."))
            }

            Figure {
                name: "switch_2"
                Layout.maximumWidth: 280
            }

            Explanation {
                text: page.terms(qsTr("3. Once Lout has been scanned, every point of Lin with no outside neighbor leaves the list (φ = −3)."))
            }

            Figure {
                name: "switch_3"
                Layout.maximumWidth: 280
            }

            Explanation {
                text: page.terms(qsTr("A <b>switch out</b> is the reciprocal procedure: the speeds are computed on Lin, and a point with a strictly negative speed moves to Lout (φ: −1 → +1). Its inside neighbors (φ = −3) join Lin (φ = −1), then the points of Lout with no inside neighbor leave the list (φ = +3)."))
            }
        }

        Slide {
            title: qsTr("Following the image (Chan–Vese)")

            Figure {
                name: "chan_vese"
            }

            Figure {
                name: "chan_vese_means"
            }

            Explanation {
                text: qsTr("Each point of the contour joins the region whose mean, c_in or c_out, is closest to its own value: here <b>x</b> joins the inside and <b>y</b> the outside.")
            }
            Explanation {
                text: qsTr("The speed measures how much better the point fits the inside than the outside: positive, the point makes a <b>switch in</b>; negative, a <b>switch out</b>.")
            }
            Explanation {
                text: qsTr("In color, the three components of the chosen color space are compared.")
            }
        }

        Slide {
            title: qsTr("Smoothing")

            Figure {
                name: "majority_vote"
            }

            Explanation {
                text: page.terms(qsTr("Each point of Lin and Lout counts the inside and outside pixels of a disk around it. A point mostly surrounded by the inside joins the inside, a point mostly surrounded by the outside leaves it: the notch <b>a</b> is filled and the spike <b>b</b> shrinks. The image plays no part."))
            }
        }

        Slide {
            title: qsTr("The two cycles")

            Cycle {
                color: "#5856d6"
                title: qsTr("Cycle 1: data")
                detail: qsTr("The contour follows the image: %1 iterations (Na).").arg(VideoSettings.na)
            }

            Cycle {
                color: "#248a3d"
                title: qsTr("Cycle 2: smoothing")
                detail: VideoSettings.smoothing ? qsTr("The contour is smoothed: %1 iterations (Ns).").arg(VideoSettings.ns)
                                                : qsTr("Smoothing is switched off.")
            }

            Explanation {
                text: qsTr("The two cycles alternate.")
            }
            Explanation {
                text: qsTr("They stop when the contour no longer moves, or when the iteration limit is reached.")
            }
            Explanation {
                text: qsTr("On video, each image starts from the contour of the previous one: this is tracking.")
            }
        }
    }
}
