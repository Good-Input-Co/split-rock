// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Shore.js" as Shore

// A tree near enough to sway, standing at x and y.
Drawn {
    id: tree
    required property SceneClock clock
    required property string kind
    required property real atX
    required property real atY
    required property real tall
    readonly property real reach: tall * (kind === "pine" ? 0.32 : 0.36)
    day: clock.day
    drawing: Shore.tree(kind, atX, atY, tall, day.season === "winter")
    box: Qt.rect(atX - reach, atY - tall * 1.03, reach * 2, tall * 1.05)
    transformOrigin: Item.Bottom
    rotation: -0.7 + 1.8 * clock.sway(day.wet ? 2.6 : 6, atX % 5)
}
