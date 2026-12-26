// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"
import "Motion.js" as Motion

// Protector's picture: the dog in the yard. Both eyes open while everything
// is on, one with one thing off, asleep with more; it has a good look around
// while the security check runs, and is pleased for a moment after.
ScenePicture {
    id: scene
    room: "protector"
    indoors: false
    property int off: 0
    property bool looking: false
    property bool pleased: false

    readonly property bool asleep: off > 1 && !looking && !pleased
    readonly property bool dozy: off === 1 && !looking && !pleased
    readonly property real now: clock.time

    // The turns of one look around: left with a sniff, right with a sniff, up.
    function around(left, right, up) {
        return looking ? Motion.at(now, 5.2, [[0, 0], [0.1, left], [0.32, left], [0.44, right], [0.64, right], [0.74, up], [0.88, up], [1, 0]]) : 0
    }
    readonly property real sniff: !looking ? 0
        : -2 * Motion.at(now, 5.2, [[0, 0], [0.13, 0], [0.16, 1], [0.19, 0], [0.22, 1], [0.25, 0], [0.28, 1], [0.31, 0], [0.47, 0], [0.5, 1], [0.53, 0], [0.56, 1], [0.59, 0], [1, 0]])

    Lake {
        x: scene.view.x
        y: scene.view.y
        width: scene.view.width
        height: Math.max(0, 262 - scene.view.y)
        clock: scene.clock
        zoom: scene.unit
        high: Qt.point(136, 10)
        view: Qt.rect(x + 99, y + 68, width, height)
    }
    SceneLayer { picture: scene; name: "hill" }
    Repeater {
        model: [["birch", -112, 252, 176], ["pine", -10, 250, 190], ["pine", -62, 256, 140], ["pine", 40, 244, 120], ["pine", -190, 262, 210], ["pine", -270, 262, 150],
                ["birch", 376, 250, 170], ["pine", 440, 256, 170], ["pine", 486, 262, 220], ["birch", 536, 262, 150], ["pine", 580, 260, 150]]
        Tree {
            required property var modelData
            clock: scene.clock
            zoom: scene.unit
            kind: modelData[0]
            atX: modelData[1]
            atY: modelData[2]
            tall: modelData[3]
            visible: scene.shows(atX - reach, atY - tall, reach * 2, tall)
        }
    }
    SceneLayer { picture: scene; name: "yard" }
    Falling {
        clock: scene.clock
        zoom: scene.unit
        x: scene.view.x
        y: scene.view.y
        width: scene.view.width
        height: scene.view.height
    }
    Flies {
        picture: scene
        fireflies: [Qt.point(-10, 200), Qt.point(30, 120), Qt.point(210, 70), Qt.point(300, 180), Qt.point(330, 120), Qt.point(-80, 170), Qt.point(400, 190), Qt.point(160, 40)]
        butterflies: [{ x: 60, y: 60, colour: "#E9B44C" }, { x: 250, y: 54, colour: "#F39A83" }]
    }
    Rectangle {
        x: scene.view.x
        y: scene.view.y
        width: scene.view.width
        height: scene.view.height
        color: scene.day.dc
        opacity: scene.day.da * 0.55
    }
    SceneLayer { picture: scene; name: "house"; box: Qt.rect(-4, 48, 308, 252) }

    SceneLayer {
        picture: scene; name: "tail"; box: Qt.rect(256, 220, 34, 48)
        transform: Rotation {
            origin.x: 6
            origin.y: 42
            angle: scene.asleep ? 40
                 : scene.pleased ? -16 + 22 * scene.clock.sway(0.28)
                 : Motion.at(scene.now, scene.looking ? 2.6 : scene.dozy ? 9 : 4.5, [[0, 0], [0.06, -15], [0.12, 3], [0.18, -15], [0.24, 3], [0.3, -15], [0.36, 3], [0.46, 0], [1, 0]])
        }
    }
    SceneLayer { picture: scene; name: "dog"; box: Qt.rect(163, 186, 108, 106) }

    // The head, everything of it on one neck.
    Item {
        id: head
        x: 214
        y: 190
        property real down: scene.asleep ? 1 : 0
        property real tilt: scene.asleep ? -7 : scene.dozy ? 3 : 0
        Behavior on down { NumberAnimation { duration: 900; easing.type: Easing.OutBack } }
        Behavior on tilt { NumberAnimation { duration: 900; easing.type: Easing.OutBack } }
        transform: [
            Rotation {
                origin.y: 6
                angle: scene.looking ? scene.around(-5, 5, 0)
                     : scene.pleased ? -3 + 7 * scene.clock.sway(0.65)
                     : scene.asleep ? 0 : Motion.at(scene.now, 9, [[0, 0], [0.4, 0], [0.52, 5], [0.72, 5], [1, 0]])
            },
            Rotation { angle: head.tilt },
            Translate { x: scene.around(-7, 7, 0); y: 16 * head.down + (scene.asleep ? 2 * scene.clock.sway(3) : 0) }
        ]

        component Bit: SceneLayer {
            picture: scene
            x: box.x - 214
            y: box.y - 190
        }
        component Ear: Bit {
            property real turn: 0
            property real hinge: 184
            transform: Rotation { origin.x: hinge - box.x; origin.y: 98 - box.y; angle: turn }
        }
        Bit { name: "head"; box: Qt.rect(162, 84, 104, 120) }
        Bit {
            name: "blaze"; box: Qt.rect(196, 84, 36, 70)
            transform: Rotation { origin.x: 18; origin.y: 4; angle: scene.around(9, -8, 0) }
        }
        Ear { name: "ear-left"; box: Qt.rect(145, 88, 49, 68); hinge: 184; turn: scene.pleased ? 12 * scene.clock.sway(0.65) : scene.around(12, 5, 15) }
        Ear { name: "ear-right"; box: Qt.rect(234, 88, 49, 68); hinge: 244; turn: scene.pleased ? -12 * scene.clock.sway(0.65) : scene.around(-5, -12, -15) }
        Item {
            x: scene.around(-13, 12, 0)
            y: scene.around(1, 1, -9)
            Bit { name: "muzzle"; box: Qt.rect(184, 140, 60, 58) }
            Bit {
                id: tongue
                name: "tongue"; box: Qt.rect(202, 171, 24, 25)
                property real out: scene.pleased ? 1 : 0
                Behavior on out { NumberAnimation { duration: 300; easing.type: Easing.OutBack } }
                visible: out > 0
                transform: Scale { origin.y: 2; yScale: Math.max(0, tongue.out) }
            }
            Bit { name: "nose"; box: Qt.rect(199, 147, 30, 20); transform: Translate { y: scene.sniff } }
        }
        Item {
            x: scene.around(-9, 8, 0)
            y: scene.around(0, 0, -3)
            // A blink every six seconds and a half.
            readonly property real lids: scene.looking || scene.pleased ? 1 : Motion.at(scene.now, 6.5, [[0, 1], [0.95, 1], [0.975, 0.08], [1, 1]])
            component Eye: Bit {
                property bool shut: false
                opacity: shut ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: 250 } }
                transform: Scale { origin.y: 7; yScale: parent.lids }
            }
            Eye { name: "eye-left"; box: Qt.rect(186, 126, 15, 15); shut: scene.asleep }
            Eye { name: "eye-right"; box: Qt.rect(228, 126, 15, 15); shut: scene.asleep || scene.dozy }
            Bit { name: "shut-left"; box: Qt.rect(183, 130, 20, 11); opacity: scene.asleep ? 1 : 0; Behavior on opacity { NumberAnimation { duration: 250 } } }
            Bit { name: "shut-right"; box: Qt.rect(225, 130, 20, 11); opacity: scene.asleep || scene.dozy ? 1 : 0; Behavior on opacity { NumberAnimation { duration: 250 } } }
        }
    }
}
