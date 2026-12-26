// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"
import "PorchArt.js" as Art
import "Amounts.js" as Amounts

// The Update card's picture: what is waiting, delivered to the porch. Each
// box is as big as its download, on one scale (Amounts.js), and is gone once
// what it stands for is in.
Item {
    id: porch
    required property SceneClock clock
    // What is waiting: name, bytes and how many packages, each.
    property var parcels: []
    // How many packages are in so far.
    property int arrived: 0
    property bool working: false

    readonly property var day: clock.day
    readonly property var boxes: Amounts.boxes(parcels, 242, 205)
    readonly property var open: Amounts.opened(boxes, arrived)

    // The whole of the picture's middle always shows; a wider or taller place
    // shows more of the house and the lake.
    readonly property real unit: Math.min(width / 360, height / 340)
    readonly property rect view: unit > 0 ? Qt.rect(150 - width / unit / 2, 320 - height / unit, width / unit, height / unit) : Qt.rect(0, 0, 0, 0)
    clip: true

    component Part: Drawn {
        day: porch.day
        zoom: porch.unit
    }

    Item {
        x: -porch.view.x * porch.unit
        y: -porch.view.y * porch.unit
        scale: porch.unit
        transformOrigin: Item.TopLeft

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
        Repeater {
            model: [["birch", 420, 280, 150], ["pine", 300, 276, 150], ["pine", 352, 284, 196], ["pine", 470, 282, 130], ["birch", 560, 284, 170]]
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
            box: Qt.rect(-40, 180, 60, 110)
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
                drawing: Art.parcel(modelData.width, modelData.height, ["#E8755A", "#3B70A6", "#9982BD", "#5BA67B", "#E9B44C", "#5491CC"][index % 6])
                box: Qt.rect(0, -modelData.height, modelData.width, modelData.height)
                x: 16 + modelData.x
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
        Part {
            drawing: Art.GLOW
            box: Qt.rect(118, -102, 172, 172)
            opacity: porch.day.go
            visible: opacity > 0.01
            detail: 0.5
        }
    }
}
