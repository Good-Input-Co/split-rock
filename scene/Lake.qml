// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Shore.js" as Shore

// The outdoors every picture shares: sky, sun and moon, clouds, the lake and
// the lighthouse, at the hour, season and weather its clock says. `view` is
// the part of the shore's sheet it shows (Shore.js); it fills this item.
Item {
    id: lake
    required property SceneClock clock
    required property rect view
    // How many screen pixels one unit of this item's own size takes up.
    property real zoom: 1
    // Trees at the front, and what falls over the whole of it; a picture with
    // something of its own in front lays a Falling over that instead.
    property bool trees: false
    property bool falls: false
    // Where the sun and the moon pass, on the sheet.
    property point high: Qt.point(118, 66)
    readonly property var day: clock.day
    readonly property bool winter: day.season === "winter"
    readonly property real unit: view.width > 0 ? width / view.width : 1
    readonly property real fine: zoom * unit
    clip: true

    // The strip of the view between two heights, a little wider for what
    // drifts across it.
    function strip(top, bottom, spare) {
        const from = Math.max(top, view.y), to = Math.min(bottom, view.y + view.height)
        return Qt.rect(view.x - spare, from, view.width + 2 * spare, Math.max(0, to - from))
    }

    component Part: Drawn {
        day: lake.day
        zoom: lake.fine
    }

    Item {
        x: -lake.view.x * lake.unit
        y: -lake.view.y * lake.unit
        scale: lake.unit
        transformOrigin: Item.TopLeft

        Part {
            drawing: Shore.sky(lake.day)
            box: lake.view
        }
        Part {
            drawing: Shore.LIGHTS
            box: lake.strip(-20, 114, 44)
            opacity: lake.day.au
            visible: opacity > 0.01
            detail: 0.5
            transform: Translate { x: 40 * lake.clock.sway(14); y: -10 * lake.clock.sway(19) }
        }
        Part {
            drawing: Shore.SUN
            box: Qt.rect(-19, -19, 38, 38)
            x: lake.high.x + lake.day.sunX - 19
            y: lake.high.y + lake.day.sunY - 19
            opacity: (1 - lake.day.ov) * (1 - lake.day.st)
        }
        Part {
            drawing: Shore.MOON
            box: Qt.rect(-16, -16, 32, 32)
            x: lake.high.x + lake.day.moonX - 16
            y: lake.high.y + lake.day.moonY - 16
            opacity: (1 - lake.day.ov) * lake.day.st
        }
        Part {
            drawing: Shore.HIGH
            box: lake.strip(18, 72, 70)
            transform: Translate { x: -50 + 120 * lake.clock.sway(90, 34) }
        }
        Part {
            drawing: Shore.LOW
            box: lake.strip(60, 106, 70)
            transform: Translate { x: 70 - 120 * lake.clock.sway(130, 50) }
        }
        Part {
            drawing: Shore.COVER
            box: lake.strip(-90, 48, 70)
            opacity: lake.day.ov
            visible: opacity > 0.01
            transform: Translate { x: -50 + 120 * lake.clock.sway(70, 20) }
        }
        Part {
            drawing: Shore.GULLS
            box: lake.strip(52, 90, 90)
            visible: !lake.winter
            opacity: lake.day.dy
            transform: Translate { x: -40 + 130 * lake.clock.sway(26, 8); y: 8 - 14 * lake.clock.sway(17, 8) }
        }
        Part {
            drawing: Shore.WATER
            box: lake.strip(140, 480, 0)
        }
        Part {
            drawing: lake.winter ? Shore.RIPPLES_BY_ICE : Shore.RIPPLES
            box: lake.strip(190, 236, 16)
            transform: Translate { x: 16 * lake.clock.sway(7) }
        }
        Part {
            drawing: Shore.BOAT
            box: Qt.rect(82, 154, 38, 48)
            visible: !lake.winter
            transform: Translate { x: -70 + 180 * lake.clock.sway(80, 40) }
        }
        Part {
            drawing: Shore.ICE
            box: lake.strip(204, 236, 0)
            visible: lake.winter
        }
        Part {
            id: beam
            drawing: Shore.BEAM
            box: Qt.rect(-1100, -136, 1100, 254)
            detail: 0.25
            readonly property real turned: Math.cos(Math.PI * lake.clock.time / 5)
            // Seen nearly end on it would be a tall slab, so it is gone by then.
            opacity: lake.day.bm * Math.max(0, Math.min(1, (Math.abs(turned) - 0.31) / 0.4))
            visible: opacity > 0.01
            x: Shore.LAMP.x - 1100
            y: Shore.LAMP.y - 136
            transform: Scale { origin.x: 1100; xScale: beam.turned }
        }
        Part {
            drawing: Shore.cliff(lake.winter)
            box: lake.strip(46, 300, 0)
        }
        Part {
            drawing: '<rect x="-900" y="158" width="2200" height="34" fill="{cl}"/>'
            box: lake.strip(158, 192, 0)
            opacity: lake.day.fg
            visible: opacity > 0.01
        }
        Repeater {
            model: lake.trees ? [["pine", 24, 306, 150], ["birch", 98, 314, 122], ["pine", 68, 314, 104], ["pine", -34, 310, 120], ["birch", -90, 312, 130]] : []
            Tree {
                required property var modelData
                clock: lake.clock
                zoom: lake.fine
                kind: modelData[0]
                atX: modelData[1]
                atY: modelData[2]
                tall: modelData[3]
            }
        }
        Falling {
            visible: lake.falls && kind !== ""
            clock: lake.clock
            zoom: lake.fine
            x: lake.view.x
            y: lake.view.y
            width: lake.view.width
            height: lake.view.height
        }
    }
}
