// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Restore points' picture: photographs of the computer hung up in the attic,
// the newest six on the lines and the rest in a pile. The one picked comes
// forward.
ScenePicture {
    id: scene
    room: "restore"
    windows: [{ x: 98, y: -114, width: 104, height: 104, view: Qt.rect(170, 30, 240, 240), high: Qt.point(214, 74) }]
    // Each, newest first: its number and a short date.
    property var points: []
    property int picked: -1
    signal pointPicked(int number)

    SceneLayer { picture: scene; name: "lines"; box: Qt.rect(scene.view.x, 0, scene.view.width, 204) }
    SceneLayer { picture: scene; name: "bulbs"; box: Qt.rect(-110, 0, 530, 206); opacity: 1 - 0.18 * scene.clock.sway(4) }
    Repeater {
        model: Math.max(0, Math.min(12, scene.points.length - 6))
        Rectangle {
            required property int index
            x: 206 + index % 2 * 3
            y: 282 - index * 3
            width: 62
            height: 3
            color: index % 2 ? "#E4E4EE" : "#F8F8FF"
        }
    }
    Repeater {
        // Where each hangs, and how it is turned.
        model: [[208, 29, 3], [113, 47, -2], [18, 54, 2], [208, 155, -2], [113, 172, 2], [18, 182, -3]]
        Item {
            id: photo
            required property var modelData
            required property int index
            readonly property var point: scene.points[index] || null
            readonly property bool on: point !== null && point.number === scene.picked
            objectName: "photo-" + index
            visible: point !== null
            x: modelData[0]
            y: modelData[1] + (on ? -7 : 0)
            z: on ? 1 : 0
            width: 74
            height: 86
            Behavior on y { NumberAnimation { duration: 400; easing.type: Easing.OutQuint } }
            transform: Rotation {
                origin.x: 37
                origin.y: -4
                angle: photo.on ? 0 : photo.modelData[2] - 1.2 + 2.4 * scene.clock.sway(6, photo.index * 0.9)
            }
            Rectangle { width: 74; height: 86; color: "#F8F8FF" }
            Rectangle { x: 70; width: 4; height: 86; color: "#E4E4EE" }
            SceneLayer {
                picture: scene
                name: "view-" + (photo.point ? photo.point.number % 9 : 0)
                box: Qt.rect(0, 0, 62, 56)
                x: 6
                y: 7
            }
            Text {
                y: 65
                width: 74
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: photo.point ? language.say(photo.point.date) : ""
                color: "#141414"
                font.pixelSize: 12
                font.weight: Font.Bold
            }
            Rectangle {
                width: 74; height: 86
                color: "#0B1022"
                opacity: scene.picked >= 0 && !photo.on ? 0.42 : 0
                Behavior on opacity { NumberAnimation { duration: 250 } }
            }
            Rectangle { x: 33; y: -10; width: 4; height: 20; color: "#E8755A" }
            Rectangle { x: 37; y: -10; width: 4; height: 20; color: "#C2553D" }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: scene.pointPicked(photo.point.number)
            }
        }
    }
}
