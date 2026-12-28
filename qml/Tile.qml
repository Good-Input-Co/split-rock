// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A group of a Helper's page: paper on the sheet, with its name along the top
// and a count or a small button at the name's end.
Rectangle {
    id: tile
    property string title
    // At the title's end: a few quiet words, or a button.
    property string trailing
    property string action
    // Between what lies in it: raised buttons stand apart, rows don't.
    property alias gap: inner.spacing
    default property alias content: inner.data
    readonly property real innerWidth: inner.width
    signal acted()

    width: parent ? parent.width : 0
    implicitHeight: inner.y + inner.implicitHeight + 8
    height: implicitHeight
    radius: theme.cardRadius
    color: theme.inset

    Item {
        id: head
        visible: tile.title !== ""
        x: 16
        y: 12
        width: tile.width - 24
        height: 36
        Text {
            anchors.left: parent.left
            anchors.right: end.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            elide: Text.ElideRight
            text: tile.title
            color: theme.text
            font.pixelSize: 16
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Item {
            id: end
            anchors.right: parent.right
            height: parent.height
            width: button.visible ? button.width : words.visible ? words.implicitWidth + 8 : 0
            Text {
                id: words
                visible: tile.trailing !== "" && !button.visible
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                text: tile.trailing
                color: theme.quiet
                font.pixelSize: 14
            }
            Pill {
                id: button
                objectName: "tileAction"
                visible: tile.action !== ""
                implicitHeight: 36
                text: tile.action
                onClicked: tile.acted()
            }
        }
    }

    Column {
        id: inner
        x: 8
        y: head.visible ? head.y + head.height + 6 : 8
        width: tile.width - 16
    }
}
