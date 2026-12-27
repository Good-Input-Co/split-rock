// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Where a list will be, while it is being looked up.
Tile {
    property int rows: 5
    Repeater {
        model: parent.visible ? rows : 0
        Item {
            width: parent ? parent.width : 0
            height: 56
            Rectangle { x: 8; y: 10; width: 36; height: 36; radius: 18; color: theme.key }
            Rectangle { x: 58; y: 15; width: parent.width * 0.42; height: 11; radius: 5.5; color: theme.key }
            Rectangle { x: 58; y: 33; width: parent.width * 0.27; height: 11; radius: 5.5; color: theme.key }
        }
    }
}
