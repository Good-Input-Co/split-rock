// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Check this PC's picture: the computer on the workbench, ticked once
// everything checked works.
ScenePicture {
    id: scene
    room: "pc"
    windows: [{ x: -330, y: -70, width: 220, height: 210, view: Qt.rect(-330, -14.2, 260, 248.2), high: Qt.point(-150, -600) },
              { x: 400, y: -70, width: 220, height: 210, view: Qt.rect(150, 4.9, 240, 229.1), high: Qt.point(216, 40) }]
    lamp: true
    property bool good: false

    SceneLayer { picture: scene; name: "bench"; box: Qt.rect(-50, 86, 406, 226) }
    SceneLayer {
        picture: scene; name: "tick"; box: Qt.rect(66, 110, 59, 59)
        opacity: scene.good ? 1 : 0
        scale: scene.good ? 1 : 0.4
        Behavior on scale { NumberAnimation { duration: 600; easing.type: Easing.OutBack } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
}
