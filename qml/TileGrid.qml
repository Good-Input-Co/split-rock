// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts

// Cells side by side in a Tile, as many as fit, each row as tall as its
// tallest. A cell asks for its share with
//     Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
GridLayout {
    // The narrowest a cell gets while there is another beside it.
    property real least: 232
    width: parent ? parent.width : 0
    columns: Math.max(1, Math.floor((width + columnSpacing) / (least + columnSpacing)))
    columnSpacing: 8
    rowSpacing: 8
}
