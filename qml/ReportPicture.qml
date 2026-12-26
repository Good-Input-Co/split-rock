// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Report a problem's picture: a letter on the writing desk. It waits in its
// envelope, is written, comes up to be read, and goes in under a seal. Each
// part of the report is two lines on it, and a part left out is gone from the
// letter too. What is private is already inked over.
ScenePicture {
    id: scene
    room: "report-room"
    wall: "#93B6D8"
    // ask, write, read or saved.
    property string pose: "ask"
    // Whether each part, in order, is in the letter; six are drawn.
    property var kept: []

    component Move: NumberAnimation { duration: 600; easing.type: Easing.OutQuint }
    component Fade: NumberAnimation { duration: 300 }

    SceneLayer { scene: scene; name: "report-envelope" }
    SceneLayer {
        scene: scene; name: "report-flap-open"
        opacity: scene.pose === "saved" ? 0 : 1
        Behavior on opacity { Fade {} }
    }

    // The letter shows down to the envelope's bottom edge.
    Item {
        x: -30 * scene.unit
        y: -400 * scene.unit
        width: 360 * scene.unit
        height: 680 * scene.unit
        clip: true
        Item {
            id: letter
            x: 30 * scene.unit
            property real down: scene.pose === "ask" ? 96 : scene.pose === "saved" ? 150 : 0
            y: (400 + down) * scene.unit
            opacity: scene.pose === "saved" ? 0 : 1
            Behavior on down { Move {} }
            Behavior on opacity { Fade {} }
            SceneLayer { scene: scene; name: "report-letter" }
            Repeater {
                model: [[104, 88, -1, 0, 0], [104, 132, 148, 4, 46], [138, 70, -1, 0, 0], [118, 138, 108, -5, 34], [96, 120, -1, 0, 0], [136, 84, 126, 4, 30]]
                Item {
                    required property var modelData
                    required property int index
                    y: (58 + index * 21) * scene.unit
                    // The last ones would show in the envelope's fold while it waits.
                    opacity: scene.kept[index] === false || (scene.pose === "ask" && index > 2) ? 0 : 1
                    Behavior on opacity { Fade {} }
                    Repeater {
                        model: 2
                        Rectangle {
                            required property int index
                            x: 72 * scene.unit
                            y: (index * 9 - 2) * scene.unit
                            width: (parent.modelData[index] + 4) * scene.unit
                            height: 4 * scene.unit
                            radius: height / 2
                            color: "#9BA1B1"
                        }
                    }
                    Rectangle {
                        visible: parent.modelData[2] > 0
                        x: parent.modelData[2] * scene.unit
                        y: parent.modelData[3] * scene.unit
                        width: parent.modelData[4] * scene.unit
                        height: 10 * scene.unit
                        radius: scene.unit
                        color: "#141414"
                    }
                }
            }
        }
    }

    SceneLayer { scene: scene; name: "report-front" }
    SceneLayer {
        id: flap
        scene: scene; name: "report-flap-closed"
        opacity: scene.pose === "saved" ? 1 : 0
        property real shut: scene.pose === "saved" ? 1 : 0
        transform: Scale { origin.y: 210 * scene.unit; yScale: flap.shut }
        Behavior on opacity { Fade {} }
        Behavior on shut { Move {} }
    }
    SceneLayer {
        id: seal
        scene: scene; name: "report-seal"
        opacity: scene.pose === "saved" ? 1 : 0
        property real size: scene.pose === "saved" ? 1 : 0.4
        transform: Scale { origin.x: 180 * scene.unit; origin.y: 282 * scene.unit; xScale: seal.size; yScale: xScale }
        Behavior on opacity { SequentialAnimation { PauseAnimation { duration: scene.pose === "saved" ? 350 : 0 } Fade {} } }
        Behavior on size { SequentialAnimation { PauseAnimation { duration: scene.pose === "saved" ? 350 : 0 } Move {} } }
    }
    SceneLayer {
        id: pen
        scene: scene; name: "report-pen"
        opacity: scene.pose === "write" || scene.pose === "read" ? 1 : 0
        Behavior on opacity { Fade {} }
        // Along a line and back while it writes; still in a window not in use.
        property real along: 0
        readonly property bool writing: scene.pose === "write"
        transform: Translate {
            x: (pen.writing ? -150 + 140 * pen.along : 0) * scene.unit
            y: (pen.writing ? 60 + 30 * pen.along : 0) * scene.unit
            Behavior on x { enabled: !pen.writing; Move {} }
            Behavior on y { enabled: !pen.writing; Move {} }
        }
        SequentialAnimation on along {
            running: pen.writing
            paused: running && !scene.lively
            loops: Animation.Infinite
            NumberAnimation { from: 0; to: 1; duration: 1000; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1; to: 0; duration: 1000; easing.type: Easing.InOutSine }
        }
    }
}
