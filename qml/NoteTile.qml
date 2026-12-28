// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A line to read, on a tile of its own: quiet unless its tone says it matters.
Rectangle {
    id: tile
    property alias text: note.text
    property alias tone: note.tone
    property alias link: note.link
    signal linkOpened(string url)
    readonly property bool reads: text !== ""
    Accessible.role: Accessible.StaticText
    Accessible.name: text
    Accessible.focusable: true
    width: parent ? parent.width : 0
    height: note.implicitHeight + 28
    radius: theme.cardRadius
    color: theme.inset
    CardNote {
        id: note
        x: 16; y: 14
        tone: theme.edge
        width: parent.width - 32
        onLinkOpened: url => tile.linkOpened(url)
    }
    KeyLine { }
}
