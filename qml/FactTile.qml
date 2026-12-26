// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts

// One short fact on the sheet beside others like it: what to know before
// pressing the main button.
Rectangle {
    id: fact
    property string icon
    property string title
    property string detail
    property color tone: theme.quiet
    readonly property bool reads: title !== ""
    Accessible.role: Accessible.StaticText
    Accessible.name: title
    Accessible.description: detail
    Accessible.focusable: true
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.preferredWidth: 1
    implicitHeight: words.implicitHeight + 28
    radius: theme.cardRadius
    color: theme.inset
    KeyLine { }
    Icon {
        x: 14; y: 15
        width: 18; height: 18
        path: fact.icon
        color: fact.tone
    }
    Column {
        id: words
        x: 44; y: 14
        width: parent.width - 58
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: fact.title
            color: theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        Text {
            visible: text !== ""
            width: parent.width
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: fact.detail
            color: theme.quiet
            font.pixelSize: 14
        }
    }
}
