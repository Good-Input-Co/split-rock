// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"
import "Motion.js" as Motion

// What is in the air of a garden: butterflies on a dry spring or summer day,
// and fireflies on a summer night.
Item {
    id: air
    required property Item picture
    // Where each firefly glows and each butterfly flies.
    property var fireflies: []
    property var butterflies: []
    readonly property var day: picture.day

    Repeater {
        model: air.day.ff > 0.01 ? air.fireflies : []
        Rectangle {
            required property var modelData
            required property int index
            readonly property real pulse: Motion.at(air.picture.clock.time + index * 0.7, 5, [[0, 0], [0.4, 1], [0.6, 1], [1, 0]])
            readonly property real drift: Motion.at(air.picture.clock.time + index * 0.7, 5, [[0, 0], [0.5, 1], [1, 0]])
            x: modelData.x - 2.4 + 9 * drift
            y: modelData.y - 2.4 - 12 * drift
            width: 4.8
            height: 4.8
            radius: 2.4
            color: "#FFE98A"
            opacity: air.day.ff * pulse
        }
    }
    Repeater {
        model: !air.day.wet && air.day.dy > 0.01 && (air.day.season === "spring" || air.day.season === "summer") ? air.butterflies : []
        Item {
            id: butterfly
            required property var modelData
            required property int index
            readonly property real when: air.picture.clock.time + index * 5
            opacity: air.day.dy
            x: modelData.x + Motion.at(when, 15, [[0, 0], [0.2, 24], [0.45, 52], [0.7, 18], [1, 0]])
            y: modelData.y + Motion.at(when, 15, [[0, 0], [0.2, -18], [0.45, 6], [0.7, 22], [1, 0]])
            Drawn {
                day: air.day
                zoom: air.picture.unit
                box: Qt.rect(-11, -8, 22, 16)
                drawing: `<path d="M0 0q-9-10-10-1t10 6zM0 0q9-10 10-1T0 5z" fill="${butterfly.modelData.colour}"/>`
                transform: Scale { origin.x: 11; xScale: 0.35 + 0.65 * air.picture.clock.sway(0.22) }
            }
            Rectangle { x: -0.7; y: -2; width: 1.4; height: 8; radius: 0.7; color: "#141414" }
        }
    }
}
