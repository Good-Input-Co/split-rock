// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// The keyboard's place on an item that takes the keys: a 2 px ring of the ink
// around it. An item as wide as its list draws it on its own edge, where the
// list's end can't cut it off.
Rectangle {
    property real reach: 3
    anchors.fill: parent
    anchors.margins: -reach
    radius: height / 2
    color: "transparent"
    border.width: 2
    border.color: theme.text
    visible: parent.activeFocus
}
