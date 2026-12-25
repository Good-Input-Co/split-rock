// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A card's buttons, in reach whatever the window's height: in their own place
// at the card's end while that shows, and along the window's bottom edge while
// the card runs on past it.
Item {
    id: foot
    required property CardFrame frame
    default property alias buttons: flow.data

    width: frame.innerWidth
    height: flow.height
    // Over what the card scrolls beneath them.
    z: 1

    // How far the window's bottom edge is above the card's end.
    readonly property real below: frame.viewBottom < 0 ? 0 : Math.max(0, frame.height - frame.viewBottom)

    // The ground under the buttons, from edge to edge of the window. It takes
    // the taps that miss them, so none reaches what is hidden below.
    Rectangle {
        visible: foot.below > 0
        x: -16
        y: flow.y - 12
        width: foot.width + 32
        height: flow.height + 28
        color: theme.sheet
        Rectangle {
            width: parent.width
            height: 1
            color: theme.line
        }
        MouseArea {
            anchors.fill: parent
        }
    }

    Flow {
        id: flow
        y: -foot.below
        width: parent.width
        spacing: 10
    }
}
