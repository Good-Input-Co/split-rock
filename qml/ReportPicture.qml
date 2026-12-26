// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Report a problem's picture: a letter on the writing desk. It waits in its
// envelope, is written, comes up to be read, and goes in under a seal. Each
// part of the report is two lines on it, and a part left out is gone from the
// letter too. What is private is already inked over.
ScenePicture {
    id: scene
    room: "report"
    windows: [{ x: 150, y: -100, width: 160, height: 196, view: Qt.rect(184, -30, 240, 294), high: Qt.point(244, 30) },
              { x: -330, y: -60, width: 190, height: 200, view: Qt.rect(-330, -39.7, 260, 273.7), high: Qt.point(-150, -600) }]
    // ask, write, read or saved.
    property string pose: "ask"
    // Whether each part, in order, is in the letter; six are drawn.
    property var kept: []

    component Move: NumberAnimation { duration: 600; easing.type: Easing.OutQuint }
    component Fade: NumberAnimation { duration: 300 }

    SceneLayer { picture: scene; name: "envelope"; box: Qt.rect(4, 146, 292, 154) }
    SceneLayer {
        picture: scene; name: "flap-open"; box: Qt.rect(20, 64, 260, 88)
        opacity: scene.pose === "saved" ? 0 : 1
        Behavior on opacity { Fade {} }
    }

    // The letter shows down to the envelope's bottom edge.
    Item {
        x: -30
        y: -400
        width: 360
        height: 680
        clip: true
        Item {
            id: letter
            x: 30
            property real down: scene.pose === "ask" ? 96 : scene.pose === "saved" ? 150 : 0
            y: 400 + down
            opacity: scene.pose === "saved" ? 0 : 1
            Behavior on down { Move {} }
            Behavior on opacity { Fade {} }
            SceneLayer { picture: scene; name: "letter"; box: Qt.rect(52, 12, 196, 234) }
            Repeater {
                model: [[104, 88, -1, 0, 0], [104, 132, 148, 4, 46], [138, 70, -1, 0, 0], [118, 138, 108, -5, 34], [96, 120, -1, 0, 0], [136, 84, 126, 4, 30]]
                Item {
                    required property var modelData
                    required property int index
                    y: 58 + index * 21
                    // The last ones would show in the envelope's fold while it waits.
                    opacity: scene.kept[index] === false || (scene.pose === "ask" && index > 2) ? 0 : 1
                    Behavior on opacity { Fade {} }
                    Repeater {
                        model: 2
                        Rectangle {
                            required property int index
                            x: 72
                            y: index * 9 - 2
                            width: parent.modelData[index] + 4
                            height: 4
                            radius: 2
                            color: "#9BA1B1"
                        }
                    }
                    Rectangle {
                        visible: parent.modelData[2] > 0
                        x: parent.modelData[2]
                        y: parent.modelData[3]
                        width: parent.modelData[4]
                        height: 10
                        radius: 1
                        color: "#141414"
                    }
                }
            }
        }
    }

    SceneLayer { picture: scene; name: "front"; box: Qt.rect(20, 148, 260, 140) }
    SceneLayer {
        id: flap
        picture: scene; name: "flap-closed"; box: Qt.rect(20, 148, 260, 96)
        opacity: scene.pose === "saved" ? 1 : 0
        property real shut: scene.pose === "saved" ? 1 : 0
        transform: Scale { origin.y: 2; yScale: flap.shut }
        Behavior on opacity { Fade {} }
        Behavior on shut { Move {} }
    }
    SceneLayer {
        id: seal
        picture: scene; name: "seal"; box: Qt.rect(122, 196, 57, 50)
        opacity: scene.pose === "saved" ? 1 : 0
        Behavior on opacity { SequentialAnimation { PauseAnimation { duration: scene.pose === "saved" ? 350 : 0 } Fade {} } }
    }
    SceneLayer {
        id: pen
        picture: scene; name: "pen"; box: Qt.rect(210, -22, 80, 92)
        opacity: scene.pose === "write" || scene.pose === "read" ? 1 : 0
        Behavior on opacity { Fade {} }
        // Along a line and back while it writes.
        readonly property bool writing: scene.pose === "write"
        readonly property real along: scene.clock.sway(1)
        transform: Translate {
            x: pen.writing ? -150 + 140 * pen.along : 0
            y: pen.writing ? 60 + 30 * pen.along : 0
            Behavior on x { enabled: !pen.writing; Move {} }
            Behavior on y { enabled: !pen.writing; Move {} }
        }
    }
}
