// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A card at work: the bar, what it is doing now, and how far it has got.
Column {
    id: progress
    property int done: 0
    property int total: 0
    property string now
    // "3 of 12" beside what it is doing; off where the count means nothing.
    property bool showCount: true
    // How far, in words of the card's own, such as "4 GB of 12 GB".
    property string count: qsTr("%1 of %2").arg(progress.done).arg(progress.total)
    property color tone: theme.accent
    property alias barObjectName: bar.objectName
    width: parent ? parent.width : 0
    spacing: 10
    Rectangle {
        id: bar
        width: parent.width
        height: 8; radius: 4
        color: theme.chip
        Rectangle {
            id: fill
            height: parent.height; radius: 4
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: progress.tone }
                GradientStop { position: 1; color: Qt.lighter(progress.tone, theme.dark ? 1.15 : 1.35) }
            }
            width: progress.total > 0 ? Math.max(height, parent.width * Math.min(1, progress.done / progress.total))
                                      : parent.width * 0.28
            Behavior on width { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
            // Without a count, a stretch of colour moves along the bar.
            SequentialAnimation on x {
                running: progress.total <= 0 && progress.visible
                loops: Animation.Infinite
                // Once there is a count, the bar fills from its start.
                onStopped: fill.x = 0
                NumberAnimation { from: 0; to: bar.width * 0.72; duration: 1100; easing.type: Easing.InOutSine }
                NumberAnimation { from: bar.width * 0.72; to: 0; duration: 1100; easing.type: Easing.InOutSine }
            }
        }
    }
    Row {
        width: parent.width
        Text {
            width: parent.width - countText.width
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: progress.now
            color: theme.text
            font.pixelSize: 15
        }
        Text {
            id: countText
            visible: progress.total > 0 && progress.showCount
            textFormat: Text.PlainText
            text: progress.count
            color: theme.quiet
            font.pixelSize: 14
        }
    }
}
