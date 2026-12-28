// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Bring your things' picture: a suitcase by the window. What is picked to
// come stands in it, what isn't has sunk out of sight, and it is ticked once
// everything is over.
ScenePicture {
    id: scene
    room: "bring"
    windows: [{ x: 60, y: -92, width: 180, height: 190, view: Qt.rect(150, -29.8, 230, 242.8), high: Qt.point(216, 34) },
              { x: -330, y: -60, width: 190, height: 200, view: Qt.rect(-330, -39.7, 260, 273.7), high: Qt.point(-150, -600) }]
    // Which of film, photo, page and folder stand in the case.
    property var packed: []
    property bool usb: false
    property bool done: false

    SceneLayer { picture: scene; name: "lid"; box: Qt.rect(-16, 42, 324, 254) }
    Repeater {
        model: [{ name: "film", box: Qt.rect(30, 88, 100, 115) }, { name: "photo", box: Qt.rect(101, 82, 92, 107) },
                { name: "page", box: Qt.rect(172, 94, 83, 116) }, { name: "folder", box: Qt.rect(82, 110, 83, 92) }]
        SceneLayer {
            required property var modelData
            readonly property bool on: scene.packed.indexOf(modelData.name) >= 0
            picture: scene
            name: modelData.name
            box: modelData.box
            opacity: on ? 1 : 0
            transform: Translate {
                y: on ? 0 : 74
                Behavior on y { NumberAnimation { duration: 650; easing.type: Easing.OutQuint } }
            }
            Behavior on opacity { NumberAnimation { duration: 300 } }
        }
    }
    SceneLayer { picture: scene; name: "case"; box: Qt.rect(-4, 166, 300, 124) }
    SceneLayer {
        visible: scene.usb
        picture: scene; name: "stick"; box: Qt.rect(68, 181, 28, 89)
        transform: Rotation { origin.x: 14; origin.y: 4; angle: -2 + 4 * scene.clock.sway(3) }
    }
    SceneLayer {
        picture: scene; name: "badge"; box: Qt.rect(179, 207, 50, 50)
        opacity: scene.done ? 1 : 0
        scale: scene.done ? 1 : 0.4
        Behavior on scale { NumberAnimation { duration: 600; easing.type: Easing.OutBack } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
}
