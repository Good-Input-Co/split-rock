// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"
import "PorchArt.js" as Art
import "Amounts.js" as Amounts
import "Motion.js" as Motion

// The Update card's picture: what is waiting, delivered to the porch. Each
// box is as big as its download, on one scale (Amounts.js), and is gone once
// what it stands for is in.
ScenePicture {
    id: porch
    room: "porch"
    indoors: false
    // What is waiting: name, bytes and how many packages, each.
    property var parcels: []
    // How many packages are in so far.
    property int arrived: 0
    property bool working: false
    // Nothing waits: the cat has the last box to itself.
    property bool quiet: false

    readonly property var boxes: Amounts.boxes(parcels, 242, 205)
    readonly property var open: Amounts.opened(boxes, arrived)

    component Part: Drawn {
        day: porch.day
        zoom: porch.unit
    }

    // The lake past the corner of the house, seen the other way round so
    // that its cliff stands at the far side.
    Lake {
        clock: porch.clock
        zoom: porch.unit
        high: Qt.point(150, -40)
        x: Art.CORNER
        y: porch.view.y
        width: Math.max(0, porch.view.x + porch.view.width - Art.CORNER)
        height: Math.max(0, 266 - porch.view.y)
        view: Qt.rect((597.6 - x - width) / 0.8, y / 0.8 + 1, width / 0.8, height / 0.8)
        transform: Scale { origin.x: porch.view.x + porch.view.width > Art.CORNER ? (porch.view.x + porch.view.width - Art.CORNER) / 2 : 0; xScale: -1 }
    }
    Part {
        drawing: Art.ground()
        box: Qt.rect(Art.CORNER, 230, Math.max(0, porch.view.x + porch.view.width - Art.CORNER), Math.max(0, porch.view.y + porch.view.height - 230))
    }
    // The far ones first: each stands on the yard, smaller the nearer it is
    // to the lake.
    Repeater {
        model: [["pine", 296, 252, 104], ["pine", 700, 250, 96], ["birch", 662, 252, 88], ["pine", 336, 262, 150], ["birch", 388, 264, 128],
                ["pine", 742, 262, 146], ["birch", 812, 260, 124], ["pine", 540, 262, 120], ["pine", 442, 280, 206], ["birch", 500, 286, 172],
                ["pine", 906, 278, 200]]
        Tree {
            required property var modelData
            clock: porch.clock
            zoom: porch.unit
            kind: modelData[0]
            atX: modelData[1]
            atY: modelData[2]
            tall: modelData[3]
            visible: atX - reach < porch.view.x + porch.view.width
        }
    }
    Part {
        drawing: Art.house(porch.day.season)
        box: porch.view
    }
    Falling {
        clock: porch.clock
        zoom: porch.unit
        x: porch.view.x
        y: porch.view.y
        width: porch.view.width
        height: porch.view.height
    }
    Flies {
        picture: porch
        fireflies: [Qt.point(290, 170), Qt.point(330, 210), Qt.point(380, 150), Qt.point(430, 220), Qt.point(500, 180)]
    }
    Rectangle {
        x: porch.view.x
        y: porch.view.y
        width: porch.view.width
        height: porch.view.height
        color: porch.day.dc
        opacity: porch.day.da * 0.55
    }
    Part {
        drawing: Art.flowerpot(porch.day.season)
        box: Qt.rect(-92, 116, 96, 182)
    }
    Repeater {
        model: porch.boxes
        Part {
            id: parcel
            required property int index
            required property var modelData
            objectName: "parcel-" + index
            readonly property bool isOpen: porch.open.indexOf(index) >= 0
            // The next to go is the one being worked on.
            readonly property bool isNext: porch.working && !isOpen && porch.boxes.every((b, i) => i === index || porch.open.indexOf(i) >= 0 || b.y < modelData.y || (b.y === modelData.y && i > index))
            drawing: Art.parcel(modelData.width, modelData.height, ["#E8755A", "#3B70A6", "#9982BD", "#5BA67B", "#E9B44C", "#5491CC"][index % 6], modelData.y === 0)
            box: Qt.rect(-6, -modelData.height, modelData.width + 12, modelData.height + 8)
            x: 10 + modelData.x
            y: 286 - modelData.y - modelData.height
            transformOrigin: Item.Bottom
            opacity: isOpen ? 0 : 1
            visible: opacity > 0
            scale: isOpen ? 0.9 : 1
            rotation: isNext ? -1.2 + 2.4 * porch.clock.sway(0.5) : 0
            Behavior on opacity { enabled: !porch.clock.still; NumberAnimation { duration: 260; easing.type: Easing.InCubic } }
            Behavior on scale { enabled: !porch.clock.still; NumberAnimation { duration: 260; easing.type: Easing.InCubic } }
        }
    }
    // Every box open but one, and that one taken.
    Item {
        id: cat
        y: 8
        opacity: porch.quiet ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { enabled: !porch.clock.still; NumberAnimation { duration: 300 } }
        SceneLayer {
            picture: porch; name: "cat-tail"; box: Qt.rect(188, 180, 30, 54)
            transform: Rotation { origin.x: 6; origin.y: 48; angle: -4 + 8 * porch.clock.sway(2.4) }
        }
        SceneLayer { picture: porch; name: "cat"; box: Qt.rect(100, 180, 100, 78) }
        SceneLayer {
            picture: porch; name: "cat-head"; box: Qt.rect(106, 104, 88, 88)
            transform: Rotation { origin.x: 44; origin.y: 76; angle: 4 * Motion.at(porch.clock.time, 5, [[0, 0], [0.5, 0], [0.7, 1], [0.8, 1], [1, 0]]) }
        }
        SceneLayer { picture: porch; name: "open-box"; box: Qt.rect(58, 218, 184, 72) }
    }
    Part {
        drawing: Art.GLOW
        box: Qt.rect(118, -18, 172, 172)
        opacity: porch.day.go
        visible: opacity > 0.01
        detail: 0.5
    }
}
