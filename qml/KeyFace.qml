// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// The raised face of a button on paper: lit along its top edge and darker
// along its bottom, each line the face's own shape one pixel out of step.
Item {
    id: key
    property real radius: theme.cardRadius
    property bool hovered: false
    property bool pressed: false
    readonly property color face: pressed ? theme.keyPressed : hovered ? theme.keyHover : theme.key

    Rectangle {
        anchors.fill: parent
        radius: key.radius
        color: Qt.tint(key.face, theme.keyBottom)
    }
    Rectangle {
        anchors.fill: parent
        anchors.bottomMargin: 1
        radius: key.radius
        color: Qt.tint(key.face, theme.keyTop)
    }
    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.bottomMargin: 1
        radius: Math.max(0, key.radius - 0.5)
        color: key.face
        Behavior on color { ColorAnimation { duration: 120 } }
    }
}
