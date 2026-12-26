// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// A row in a Tile that opens in place to the exact words it stands for, with
// a tick at its end to leave it out.
Item {
    id: row
    property string icon
    property string title
    property string detail
    property string body
    property bool open: false
    // A tick at its end, and whether it is on.
    property bool checkable: false
    property bool checked: true
    readonly property bool opens: body !== ""
    signal tapped()
    signal toggled()

    width: parent ? parent.width : 0
    height: face.height + (folded.visible ? folded.height + 8 : 0)

    Rectangle {
        id: face
        width: row.width
        height: Math.max(56, words.implicitHeight + 16)
        radius: theme.cardRadius
        color: area.pressed ? theme.line : area.containsMouse ? theme.chip : "transparent"
        Behavior on color { ColorAnimation { duration: 120 } }
        activeFocusOnTab: row.opens
        Accessible.role: Accessible.Button
        Accessible.name: row.title
        Accessible.description: row.detail
        Accessible.onPressAction: if (row.opens) row.tapped()
        Keys.onReturnPressed: if (row.opens) row.tapped()
        Keys.onSpacePressed: if (row.opens) row.tapped()

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            enabled: row.opens
            cursorShape: row.opens ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: row.tapped()
        }

        Rectangle {
            id: glyph
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 36; height: 36; radius: 18
            color: theme.key
            opacity: row.checked ? 1 : 0.55
            Icon {
                anchors.centerIn: parent
                width: 18; height: 18
                stroke: 1.9
                path: row.icon
                color: theme.text
            }
        }
        Column {
            id: words
            anchors.left: glyph.right
            anchors.leftMargin: 14
            anchors.right: chevron.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            opacity: row.checked ? 1 : 0.55
            spacing: 1
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: row.title
                color: theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Text {
                visible: text !== ""
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: row.detail
                color: theme.quiet
                font.pixelSize: 14
            }
        }
        Icon {
            id: chevron
            visible: row.opens
            anchors.right: parent.right
            anchors.rightMargin: row.checkable ? 56 : 12
            anchors.verticalCenter: parent.verticalCenter
            width: row.opens ? 16 : 0
            height: 16
            rotation: row.open ? 180 : 0
            Behavior on rotation { NumberAnimation { duration: 160 } }
            path: Icons.chevron
            color: theme.quiet
        }

        // The tick has a target of its own.
        Item {
            id: tick
            objectName: "partTick"
            visible: row.checkable
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 44; height: 44
            activeFocusOnTab: row.checkable
            Accessible.role: Accessible.CheckBox
            Accessible.name: qsTr("Keep %1 in the report").arg(row.title)
            Accessible.checkable: true
            Accessible.checked: row.checked
            Accessible.onPressAction: row.toggled()
            Accessible.onToggleAction: row.toggled()
            Keys.onReturnPressed: row.toggled()
            Keys.onSpacePressed: row.toggled()
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: tickArea.pressed ? theme.line : tickArea.containsMouse ? theme.chip : "transparent"
            }
            Rectangle {
                anchors.centerIn: parent
                width: 24; height: 24; radius: 12
                color: row.checked ? theme.accent : "transparent"
                border.width: row.checked ? 0 : 1.5
                border.color: theme.edge
                Behavior on color { ColorAnimation { duration: 120 } }
                Icon {
                    visible: row.checked
                    anchors.centerIn: parent
                    width: 14; height: 14
                    stroke: 2.6
                    path: Icons.check
                    color: theme.accentInk
                }
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 4
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: theme.text
                visible: tick.activeFocus
            }
            MouseArea {
                id: tickArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: row.toggled()
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: face.radius
            color: "transparent"
            border.width: 2
            border.color: theme.text
            visible: face.activeFocus
        }
    }

    // The exact words, to read, select and copy. A long one scrolls inside
    // its own box, so the next row stays in reach.
    Rectangle {
        id: folded
        objectName: "partBody"
        visible: row.open && row.opens
        y: face.height
        x: 8
        width: row.width - 16
        height: Math.min(360, exact.implicitHeight) + 24
        radius: theme.cardRadius
        color: theme.sunk
        Flickable {
            id: scroller
            x: 14; y: 12
            width: parent.width - 28
            height: parent.height - 24
            contentWidth: width
            contentHeight: exact.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            WheelScroll { flickable: scroller }
            TextEdit {
                id: exact
                width: scroller.width
                text: folded.visible ? row.body : ""
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: theme.text
                selectionColor: theme.accent
                selectedTextColor: theme.accentInk
                font.family: theme.mono
                font.pixelSize: 13
            }
        }
    }
}
