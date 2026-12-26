// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import "Icons.js" as Icons

// Something the computer does on its own, on a tile that is its switch: the
// sign and the switch along the top, what it does along the bottom.
Rectangle {
    id: guard
    property string icon
    property string title
    property string detail
    // warn or bad where being so needs a look.
    property string standing
    property bool switches: true
    property bool checked: false
    signal clicked()
    readonly property color dot: standing === "bad" ? theme.bad : theme.warn
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.preferredWidth: 1
    implicitHeight: Math.max(132, 72 + words.implicitHeight + 12)
    radius: theme.cardRadius
    color: switches && area.pressed ? theme.line : switches && area.containsMouse ? theme.tint(theme.dark ? 0.18 : 0.13) : theme.cell
    Behavior on color { ColorAnimation { duration: 120 } }
    activeFocusOnTab: switches
    readonly property bool reads: true
    Accessible.role: switches ? Accessible.CheckBox : Accessible.StaticText
    Accessible.name: title
    Accessible.description: (standing === "bad" ? qsTr("Needs attention") + ". " : standing === "warn" ? qsTr("Worth a look") + ". " : "") + detail
    Accessible.focusable: true
    Accessible.checkable: switches
    Accessible.checked: checked
    Accessible.onPressAction: if (switches) clicked()
    Accessible.onToggleAction: if (switches) clicked()
    Keys.onReturnPressed: if (switches) clicked()
    Keys.onSpacePressed: if (switches) clicked()
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        enabled: guard.switches && guard.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: guard.clicked()
    }
    Rectangle {
        x: 12; y: 12
        width: 36; height: 36; radius: 18
        readonly property bool signals: guard.standing === "bad" || guard.standing === "warn"
        color: signals ? theme.soft(guard.dot, 0.18) : theme.round
        Icon {
            anchors.centerIn: parent
            width: 18; height: 18
            stroke: 1.9
            path: guard.icon
            color: parent.signals ? guard.dot : theme.text
        }
    }
    Rectangle {
        visible: guard.switches
        anchors.right: parent.right
        anchors.rightMargin: 12
        y: 16
        width: 46; height: 28; radius: 14
        opacity: guard.enabled ? 1 : 0.5
        color: guard.checked ? theme.on : theme.tint(0.28)
        Behavior on color { ColorAnimation { duration: 160 } }
        Rectangle {
            x: guard.checked ? 21 : 3
            y: 3
            width: 22; height: 22; radius: 11
            color: "#F8F8FF"
            Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        }
    }
    Column {
        id: words
        x: 12
        width: parent.width - 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        spacing: 1
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: guard.title
            color: theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: guard.detail
            color: theme.quiet
            font.pixelSize: 14
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: guard.radius
        color: "transparent"
        border.width: 2
        border.color: theme.text
        visible: guard.activeFocus
    }
}
