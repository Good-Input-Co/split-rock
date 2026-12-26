// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// What was run and what it printed, folded away until asked for.
Tile {
    id: tile
    property alias body: fold.body
    property alias label: fold.title
    property alias fromEnd: fold.fromEnd
    visible: body !== ""
    Fold {
        id: fold
        x: 8
        width: tile.innerWidth - 16
        title: qsTr("Show what it did")
    }
}
