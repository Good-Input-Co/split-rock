// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Fix a problem's picture: the mending bench, with one thing on it for each
// kind of fault. Everything works until one is picked: that one comes to the
// middle as it was found, and works again once it is put right.
ScenePicture {
    id: scene
    room: "fix"
    readonly property var panes: [[-285, Qt.rect(90, 30, 360, 235)], [285, Qt.rect(-190, 30, 360, 235)], [-900, Qt.rect(-560, 30, 360, 235)], [900, Qt.rect(-560, 30, 360, 235)]]
    windows: panes.map(pane => ({ x: pane[0], y: -56, width: 300, height: 196, view: pane[1], high: pane[0] < 0 ? Qt.point(206, 70) : Qt.point(118, 70) }))
    // The kinds there are, in the order the page lists them; the one picked,
    // whether it works, and whether it is being mended now.
    property var kinds: []
    property string picked: ""
    property bool well: false
    property bool mending: false
    // The one under the pointer in the page's list.
    property string hovered: ""
    signal chosen(string kind)

    // They fill the bench where it is wide, and keep a size to be seen where
    // it isn't.
    readonly property real size: Math.max(0.9, Math.min(1.4, view.width / 1040))
    readonly property real span: 94 * size
    property real slide: picked === "" ? 0 : -(kinds.indexOf(picked) - (kinds.length - 1) / 2) * span
    Behavior on slide { NumberAnimation { duration: 620; easing.type: Easing.InOutCubic } }

    // The rest stands in the shade of the one picked.
    Rectangle {
        x: scene.view.x
        y: scene.view.y
        z: 1
        width: scene.view.width
        height: scene.view.height
        color: "#141414"
        opacity: scene.picked === "" ? 0 : 0.42
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 400 } }
    }

    Repeater {
        model: scene.kinds
        Item {
            id: thing
            required property string modelData
            required property int index
            readonly property bool mine: scene.picked === modelData
            // From 0, as it was found, to 1, working.
            property real on: !mine || scene.well ? 1 : 0
            Behavior on on { NumberAnimation { duration: 700; easing.type: Easing.InOutQuad } }
            objectName: "bench-" + modelData
            x: 150 + scene.slide + (index - (scene.kinds.length - 1) / 2) * scene.span
            y: 262
            z: mine ? 2 : 0
            scale: scene.size
            transformOrigin: Item.TopLeft
            visible: scene.shows(x - 60 * scene.size, 100, 120 * scene.size, 170)

            component Layer: SceneLayer {
                picture: scene
                zoom: scene.unit * scene.size
                box: Qt.rect(-48, -112, 96, 116)
            }
            Layer { name: "shadow"; box: Qt.rect(-44, -5, 88, 12) }
            Item {
                y: over.containsMouse || scene.hovered === thing.modelData ? -5 : 0
                Behavior on y { NumberAnimation { duration: 160 } }
                rotation: thing.mine && scene.mending ? -1.4 + 2.8 * scene.clock.sway(0.5) : 0
                Loader { sourceComponent: things[thing.modelData] || null }
            }
            readonly property var things: ({ sound: sound, network: network, bluetooth: bluetooth, printing: printing, screens: screens, desktop: desktop,
                                             cards: cards, files: files, updates: updates, apps: apps, part: part })

            Component {
                id: sound
                Item {
                    Layer { name: "sound" }
                    Layer { name: "sound-on"; opacity: thing.on }
                    Repeater {
                        model: [[-46, -84, 0], [-14, -96, 1], [12, -88, 2]]
                        Layer {
                            required property var modelData
                            name: "note"
                            box: Qt.rect(-4, -9, 24, 28)
                            x: modelData[0] - 4
                            y: modelData[1] - 9 - 7 * scene.clock.sway(1.2, modelData[2] * 0.8)
                            opacity: thing.on
                        }
                    }
                }
            }
            Component {
                id: network
                Item {
                    Layer { name: "network" }
                    Layer { name: "network-on"; opacity: thing.on }
                    Layer { name: "near"; opacity: thing.on * (1 - 0.65 * scene.clock.sway(0.9)) }
                    Layer { name: "far"; opacity: thing.on * (1 - 0.65 * scene.clock.sway(0.9, -0.3)) }
                }
            }
            Component {
                id: bluetooth
                Item {
                    Layer { name: "bluetooth" }
                    Layer { name: "bluetooth-on"; opacity: thing.on * (1 - 0.6 * scene.clock.sway(0.9)) }
                }
            }
            Component {
                id: printing
                Item {
                    Item {
                        y: 30 * (1 - thing.on)
                        Layer { name: "paper" }
                        Layer { name: "paper-on"; opacity: thing.on }
                    }
                    Layer { name: "printing" }
                }
            }
            Component {
                id: screens
                Item {
                    Layer { name: "screens" }
                    Layer { name: "screens-on"; opacity: thing.on }
                }
            }
            Component {
                id: desktop
                Item {
                    Layer { name: "desktop" }
                    Layer { name: "desktop-on"; opacity: thing.on }
                    Layer { name: "desktop-over" }
                }
            }
            Component {
                id: cards
                Item {
                    Repeater {
                        model: 5
                        Item {
                            required property int index
                            readonly property int place: index - 2
                            // Fanned in the hand, or sunk in the box.
                            x: place * 2 * (1 - thing.on)
                            y: 18 * (1 - thing.on)
                            rotation: place * (3 + 12 * thing.on)
                            transformOrigin: Item.TopLeft
                            Layer { name: "card-" + index % 2; box: Qt.rect(-19, -76, 38, 54) }
                        }
                    }
                    Layer { name: "cards" }
                }
            }
            Component {
                id: files
                Item {
                    Layer { name: "files" }
                    Item {
                        x: 3 * (1 - thing.on)
                        y: 3 * (1 - thing.on)
                        rotation: 5 * (1 - thing.on)
                        transformOrigin: Item.TopLeft
                        Layer { name: "drawer"; box: Qt.rect(-4, -46, 36, 48) }
                    }
                }
            }
            Component {
                id: updates
                Item {
                    id: face
                    // The hour it is, once it is right.
                    readonly property date now: scene.day ? new Date() : new Date()
                    readonly property real minute: now.getMinutes() * 6
                    readonly property real hour: now.getHours() % 12 * 30 + now.getMinutes() / 2
                    Layer { name: "updates" }
                    Repeater {
                        model: [["minutes", 200], ["hours", 130]]
                        Item {
                            id: hand
                            required property var modelData
                            required property int index
                            y: -38
                            transformOrigin: Item.TopLeft
                            rotation: (index === 0 ? face.minute : face.hour) + modelData[1] * (1 - thing.on)
                            Layer { name: hand.modelData[0]; box: Qt.rect(-4, -24, 8, 28) }
                        }
                    }
                    Layer { name: "pin" }
                }
            }
            Component {
                id: apps
                Item {
                    Repeater {
                        model: [[-30, -66], [-6, -70], [16, -64]]
                        Layer {
                            required property var modelData
                            required property int index
                            readonly property real loose: index === 1 ? 1 - thing.on : 0
                            name: "block-" + index
                            box: Qt.rect(-1, -1, 26, 32)
                            x: modelData[0] - 1 + 2 * loose
                            y: modelData[1] - 1 + 8 * loose
                            rotation: 24 * loose
                        }
                    }
                    Layer { name: "apps" }
                }
            }
            Component {
                id: part
                Item {
                    Layer { name: "part" }
                    Repeater {
                        model: [[-12, -34, 1], [17, -52, -1], [-10, -72, -1]]
                        Item {
                            required property var modelData
                            required property int index
                            // The small one lies on the bench until it is
                            // put back.
                            readonly property real fallen: index === 2 ? 1 - thing.on : 0
                            x: modelData[0] - 22 * fallen
                            y: modelData[1] + 52 * fallen
                            rotation: thing.on === 1 ? modelData[2] * scene.clock.time * 40 % 360 : 20 * fallen
                            transformOrigin: Item.TopLeft
                            Layer { name: "cog-" + index; box: Qt.rect(-24, -24, 48, 48) }
                        }
                    }
                }
            }
            MouseArea {
                id: over
                hoverEnabled: true
                x: -44; y: -112
                width: 88; height: 116
                cursorShape: Qt.PointingHandCursor
                onClicked: scene.chosen(thing.modelData)
            }
        }
    }
}
