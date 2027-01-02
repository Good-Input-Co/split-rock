// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Steps to take, or that will be taken, in order.
Tile {
    id: tile
    property var steps: []
    Repeater {
        model: tile.steps
        Item {
            required property string modelData
            required property int index
            readonly property bool reads: true
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Step %1 of %2. %3").arg(index + 1).arg(tile.steps.length).arg(modelData)
            Accessible.focusable: true
            KeyLine { }
            width: parent ? parent.width : 0
            height: Math.max(44, words.implicitHeight + 14)
            Rectangle {
                id: count
                x: 8
                y: 8
                width: 28; height: 28; radius: 14
                color: theme.key
                Text {
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: index + 1
                    color: theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
            }
            Text {
                id: words
                x: 50
                y: Math.max(7, count.y + (count.height - implicitHeight) / 2)
                width: parent.width - 58
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: modelData
                color: theme.text
                font.pixelSize: 15
            }
        }
    }
}
