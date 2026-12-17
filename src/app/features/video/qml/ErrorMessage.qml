// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

import QtQuick
import QtQuick.Controls.Material
import org.kde.kirigami as Kirigami

// Error message of Kirigami on a background of our own: the one of its style stayed light
// on a phone set to the light theme, under a light text.
Kirigami.InlineMessage {
    id: root

    // Dark surface tinted with red, also the one of the dialog of the lost stream.
    readonly property color surfaceColor: "#453b3b"

    Material.theme: Material.Dark
    type: Kirigami.MessageType.Error
    // The padding of some styles of Kirigami depends on their own background.
    padding: Kirigami.Units.largeSpacing
    background: Rectangle {
        color: root.surfaceColor
        radius: Kirigami.Units.cornerRadius
    }
}
