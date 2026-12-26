// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"

// Free up space's picture: a pantry jar of what can go, a layer for each row
// of the list. Full to the brim is everything on offer, and every layer is as
// tall as its amount on that one scale, whether the others are in or not. A
// layer that leaves sinks behind the ones under it, and those above ride down.
ScenePicture {
    id: scene
    room: "space"
    // From the bottom up: kb, colour, and in, the share of it that is there.
    property var layers: []
    // Follows an amount as it goes, or settles gently after a tap.
    property bool quick: false
    readonly property real everything: layers.reduce((sum, layer) => sum + layer.kb, 0)
    readonly property real brim: 176
    readonly property real floor: 278

    SceneLayer { picture: scene; name: "jar"; box: Qt.rect(22, 56, 256, 242) }
    Item {
        x: 50
        y: scene.floor - scene.brim - 4
        width: 200
        height: scene.brim + 4
        clip: true
        Repeater {
            id: stack
            model: scene.layers.length
            Drawn {
                id: layer
                required property int index
                readonly property var entry: scene.layers[index] || ({ kb: 0, colour: "#000000", in: 0 })
                readonly property real tall: scene.everything > 0 ? entry.kb / scene.everything * scene.brim : 0
                property real there: entry.in
                Behavior on there { NumberAnimation { duration: scene.quick ? 120 : 700; easing.type: scene.quick ? Easing.Linear : Easing.InOutQuad } }
                // How high this one and all below it reach.
                readonly property real reaches: tall * there + (index > 0 && stack.count > index && stack.itemAt(index - 1) ? stack.itemAt(index - 1).reaches : 0)
                objectName: "layer-" + index
                day: scene.day
                zoom: scene.unit
                box: Qt.rect(0, 0, 200, Math.max(0.01, tall))
                y: scene.brim + 4 - reaches
                z: -index
                drawing: scene.block(entry.colour, tall, index)
            }
        }
    }
    SceneLayer { picture: scene; name: "front"; box: Qt.rect(52, 34, 214, 256) }

    // A plain block, with crumbs of its own shape.
    function block(colour, tall, kind) {
        let crumbs = ""
        for (let k = 0; k < Math.floor(tall / 11) * 4; ++k) {
            const x = 10 + (k * 47 + kind * 13) % 180, y = 7 + Math.floor(k / 4) * 11
            crumbs += kind % 3 === 0 ? `<circle cx="${x}" cy="${y}" r="3.2"/>`
                    : kind % 3 === 1 ? `<rect x="${x - 5}" y="${y - 1.5}" width="10" height="3" rx="1.5"/>`
                                     : `<ellipse cx="${x}" cy="${y}" rx="4.5" ry="2.5"/>`
        }
        return `<rect width="200" height="${tall}" fill="${colour}"/><g fill="#F8F8FF" opacity="0.24">${crumbs}</g>`
    }
}
