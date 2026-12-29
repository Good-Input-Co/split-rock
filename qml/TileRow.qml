// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// A row in a Tile: an icon in a round, a title and a line under it, and at
// its end a few quiet words, a tick for what is done, a chevron where a tap
// goes on, or a button. With a tick at its start it is something to pick.
Rectangle {
    id: row
    property string icon
    // In place of the icon, such as a date's day.
    property string mark
    property string title
    property string detail
    property string trailing
    property string button
    // Taps on the whole row do something, with a chevron.
    property bool opens: false
    // It opens, and is drawn as the raised button it is.
    property bool raised: false
    // A tick at its start: 0 off, 1 part of what is in it, 2 on; -1 none.
    property int ticked: -1
    // At its end: done, now or nothing.
    property string progress
    property color tone: theme.text
    // Room before it, for what lies inside the row above.
    property real inset: 0
    // Room at its end for a control of its own.
    property real reserve: 0
    readonly property bool tappable: opens || ticked >= 0
    signal clicked()

    width: parent ? parent.width : 0
    // What stands before its icon and after its end.
    readonly property int edge: raised ? 12 : 8
    implicitHeight: Math.max(raised ? 60 : 56, words.implicitHeight + (raised ? 20 : 16))
    height: implicitHeight
    radius: theme.cardRadius
    color: !tappable || raised ? "transparent" : area.pressed ? theme.line : area.containsMouse ? theme.chip : "transparent"
    Behavior on color { ColorAnimation { duration: 120 } }
    activeFocusOnTab: tappable
    Accessible.role: ticked >= 0 ? Accessible.CheckBox : opens ? Accessible.Button : Accessible.StaticText
    Accessible.name: title
    Accessible.description: detail
    Accessible.checkable: ticked >= 0
    Accessible.checked: ticked === 2
    Accessible.onPressAction: if (tappable) clicked()
    Accessible.onToggleAction: if (ticked >= 0) clicked()
    Keys.onReturnPressed: if (tappable) clicked()
    Keys.onSpacePressed: if (tappable) clicked()

    KeyFace {
        visible: row.raised
        anchors.fill: parent
        hovered: area.containsMouse
        pressed: area.pressed
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        enabled: row.tappable
        cursorShape: row.tappable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: row.clicked()
    }
    Rectangle {
        id: box
        visible: row.ticked >= 0
        x: 10 + row.inset
        anchors.verticalCenter: parent.verticalCenter
        width: 24; height: 24; radius: 12
        color: row.ticked > 0 ? theme.accent : "transparent"
        border.width: row.ticked > 0 ? 0 : 1.5
        border.color: theme.edge
        Icon {
            visible: row.ticked > 0
            anchors.centerIn: parent
            width: 14; height: 14
            stroke: 2.6
            path: row.ticked === 1 ? "M6 12h12" : Icons.check
            color: theme.accentInk
        }
    }
    Rectangle {
        id: glyph
        visible: row.icon !== "" || row.mark !== ""
        x: (row.ticked >= 0 ? 46 : row.edge) + row.inset
        anchors.verticalCenter: parent.verticalCenter
        width: 36; height: 36; radius: 18
        color: row.raised ? theme.round : theme.key
        Icon {
            visible: row.mark === ""
            anchors.centerIn: parent
            width: 18; height: 18
            stroke: 1.9
            path: row.icon
            color: row.tone
        }
        Text {
            visible: row.mark !== ""
            anchors.centerIn: parent
            text: row.mark
            textFormat: Text.PlainText
            color: theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
    }
    Column {
        id: words
        anchors.left: glyph.visible ? glyph.right : parent.left
        anchors.leftMargin: glyph.visible ? 14 : row.edge + row.inset + (row.ticked >= 0 ? 38 : 0)
        anchors.right: end.left
        anchors.rightMargin: end.width > 0 ? 12 : 0
        anchors.verticalCenter: parent.verticalCenter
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
    Row {
        id: end
        anchors.right: parent.right
        anchors.rightMargin: row.edge + 2 + row.reserve
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        Text {
            visible: text !== "" && row.progress === ""
            anchors.verticalCenter: parent.verticalCenter
            text: row.trailing
            textFormat: Text.PlainText
            color: theme.quiet
            font.pixelSize: 14
        }
        Icon {
            visible: row.progress === "done"
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18
            stroke: 2.4
            path: Icons.check
            color: theme.good
        }
        Rectangle {
            visible: row.progress === "now"
            anchors.verticalCenter: parent.verticalCenter
            width: 10; height: 10; radius: 5
            color: theme.accent
        }
        Icon {
            visible: row.opens && row.button === ""
            anchors.verticalCenter: parent.verticalCenter
            width: 16; height: 16
            rotation: -90
            path: Icons.chevron
            color: theme.quiet
        }
        Pill {
            visible: row.button !== ""
            anchors.verticalCenter: parent.verticalCenter
            implicitHeight: 36
            text: row.button
            Accessible.description: row.title
            onClicked: row.clicked()
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: row.radius
        color: "transparent"
        border.width: 2
        border.color: theme.text
        visible: row.activeFocus
    }
}
