// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Shore.js" as Shore

// Snow, rain, leaves or petals over an area: two sheets of it at two speeds,
// each one small image laid side by side, so the size of the area costs little.
Item {
    id: root
    required property SceneClock clock
    required property real zoom
    readonly property string kind: Shore.falling(clock.day)
    visible: kind !== ""
    clip: true

    Repeater {
        model: root.kind === "" ? 0 : root.kind === "snow" || root.kind === "rain" ? 2 : 1
        Item {
            id: sheet
            required property int index
            readonly property real fall: {
                switch (root.kind) {
                case "snow": return index === 0 ? 21 : 13
                case "rain": return index === 0 ? 270 : 176
                case "leaves": return 16
                }
                return 12.5
            }
            readonly property bool light: root.kind === "leaves" || root.kind === "petals"
            readonly property int across: Math.ceil((root.width + 24) / Shore.SHEET.width)
            readonly property int down: Math.ceil(root.height / Shore.SHEET.height) + 1
            x: light ? -12 + 21 * root.clock.sway(5) : -12
            y: (root.clock.time * fall) % Shore.SHEET.height - Shore.SHEET.height
            Repeater {
                model: sheet.across * sheet.down
                Drawn {
                    required property int index
                    drawing: Shore.sheet(root.kind, sheet.index === 0)
                    box: Qt.rect(0, 0, Shore.SHEET.width, Shore.SHEET.height)
                    x: index % sheet.across * width
                    y: Math.floor(index / sheet.across) * height
                    day: root.clock.day
                    zoom: root.zoom
                    // Every tile is the same picture, kept once.
                    cache: true
                }
            }
        }
    }
}
