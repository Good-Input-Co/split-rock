// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// The line around what the keyboard is on.
Rectangle {
    anchors.fill: parent
    radius: parent && parent.radius !== undefined ? parent.radius : 8
    color: "transparent"
    border.width: 2
    border.color: theme.text
    visible: parent !== null && parent.activeFocus
}
