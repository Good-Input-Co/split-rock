// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// The person's own words, as they wrote them, on the right.
Rectangle {
    id: said
    property string words
    property real most: 300
    // An earlier message, still there to read.
    property bool quiet: false

    Theme { id: theme }

    anchors.right: parent.right
    width: Math.min(most, line.implicitWidth + 28)
    height: line.implicitHeight + 20
    radius: 12
    color: quiet ? theme.inset : theme.raised
    Text {
        id: line
        objectName: said.quiet ? "ask-earlier-line" : "ask-words"
        x: 14; y: 10
        width: Math.min(said.most - 28, implicitWidth)
        text: said.words
        color: said.quiet ? theme.quiet : theme.text
        font.pixelSize: 15
        lineHeight: 1.3
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
}
