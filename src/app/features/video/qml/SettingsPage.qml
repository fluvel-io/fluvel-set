// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import FluvelSet

Kirigami.ScrollablePage {
    id: page

    objectName: "settingsPage"
    title: qsTr("Settings")

    Kirigami.FormLayout {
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
