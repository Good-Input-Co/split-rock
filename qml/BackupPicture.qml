// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"
import "BackupArt.js" as Art

// The Backup card's picture: a boat at the jetty that takes a locked chest of
// copies away from the house. The boat is the drive: tied up when it is
// plugged in, out by the island when it isn't. What is in the chest is what
// is in the backup.
Item {
    id: picture
    required property SceneClock clock
    // none, run, done, away, cut, full, bad or open.
    property string pose: "none"
    // How many of the six things are in the chest, while it stands open.
    property int packed: 0
    // Untied, as it can go; its lock asks for the password; the cat watches.
    property bool untied: false
    property bool asks: false
    // Goes up by one for every wrong password.
    property int wrong: 0
    property string name

    // Off until the card knows how the backup is, so it opens on that rather
    // than playing how it got there.
    property bool settled: false
    readonly property bool moves: settled && !clock.still

    readonly property var day: clock.day
    readonly property bool shut: pose === "done" || pose === "bad" || pose === "away"
    readonly property bool away: pose === "away"
    readonly property real unit: Math.max(0.01, Math.min(width / 360, height / 340))
    readonly property rect view: Qt.rect(150 - width / unit / 2, 320 - height / unit, width / unit, height / unit)
    clip: true

    onWrongChanged: if (wrong > 0 && !clock.still) shake.restart()

    component Part: Drawn {
        day: picture.day
        zoom: picture.unit
    }
    component Fade: Behavior {
        enabled: picture.moves
        NumberAnimation { duration: 300 }
    }

    // Where the boat lies, the same for its back and its front, with what is
    // in it between them.
    QtObject {
        id: boat
        property real x: picture.away ? 52 : picture.pose === "cut" ? 26 : 0
        property real y: picture.away ? 72 : picture.pose === "full" ? 4 : 0
        property real size: picture.away ? 0.2 : 1
        readonly property real lean: picture.shut ? -0.8 + 1.6 * picture.clock.sway(5) : 0
        readonly property real lift: picture.shut ? 2 * picture.clock.sway(5) : 0
        Behavior on x { enabled: picture.moves; NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic } }
        Behavior on y { enabled: picture.moves; NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic } }
        Behavior on size { enabled: picture.moves; NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic } }
    }
    component Afloat: Item {
        transform: [
            Rotation { origin.x: 224; origin.y: 270; angle: boat.lean },
            Translate { y: boat.lift },
            Scale { xScale: boat.size; yScale: boat.size },
            Translate { x: boat.x; y: boat.y }
        ]
    }

    Item {
        x: -picture.view.x * picture.unit
        y: -picture.view.y * picture.unit
        scale: picture.unit
        transformOrigin: Item.TopLeft

        // The lake, six tenths of its size: the far shore is further off here.
        Lake {
            clock: picture.clock
            zoom: picture.unit
            high: Qt.point(66, 40)
            x: picture.view.x
            y: picture.view.y
            width: picture.view.width
            height: Math.max(0, 240 - picture.view.y)
            view: Qt.rect((x - 20) / 0.6, (y + 48) / 0.6, width / 0.6, height / 0.6)
        }
        Part {
            drawing: Art.island(picture.day.season)
            box: Qt.rect(picture.view.x, 40, picture.view.width, 280)
        }
        Rectangle {
            x: picture.view.x
            y: picture.view.y
            width: picture.view.width
            height: picture.view.height
            color: picture.day.dc
            opacity: picture.day.da
        }

        Afloat {
            Part { drawing: Art.HULL; box: Qt.rect(106, 200, 236, 50); mipmap: true }
            Part {
                drawing: Art.LID_OPEN
                box: Qt.rect(146, 100, 148, 90)
                opacity: picture.shut ? 0 : 1
                Fade on opacity {}
            }
        }
        Repeater {
            model: Art.THINGS
            Part {
                id: thing
                required property int index
                required property string modelData
                objectName: "thing-" + index
                // The top of the pile goes in first.
                readonly property bool inside: picture.shut || 5 - index < picture.packed
                readonly property var at: inside ? Art.PACKED[index] : Art.WAITING[index]
                drawing: modelData
                box: Qt.rect(-2, -2, 50, 48)
                x: at[0] - 2
                y: at[1] - 2
                // What is in the boat moves with it, not after it.
                property real aboard: inside ? 1 : 0
                Behavior on aboard { enabled: picture.moves && thing.visible; NumberAnimation { duration: 900; easing.type: Easing.InOutCubic } }
                transform: Translate { x: thing.aboard * boat.x; y: thing.aboard * boat.y }
                rotation: at[2]
                transformOrigin: Item.TopLeft
                visible: !picture.shut
                Behavior on x { enabled: picture.moves && thing.visible; NumberAnimation { duration: 900; easing.type: Easing.InOutCubic } }
                Behavior on y { enabled: picture.moves && thing.visible; NumberAnimation { duration: 900; easing.type: Easing.InOutCubic } }
                Behavior on rotation { enabled: picture.moves && thing.visible; NumberAnimation { duration: 900 } }
            }
        }
        Afloat {
            Part { drawing: Art.CHEST; box: Qt.rect(156, 170, 128, 82); mipmap: true }
            Part {
                drawing: Art.HOLE
                box: Qt.rect(220, 170, 80, 64)
                opacity: picture.pose === "bad" ? 1 : 0
                Fade on opacity {}
            }
            Part {
                drawing: Art.LID_SHUT
                box: Qt.rect(156, 128, 128, 50)
                mipmap: true
                opacity: picture.shut ? 1 : 0
                Fade on opacity {}
            }
            Part {
                id: lock
                drawing: Art.LOCK
                box: Qt.rect(200, 156, 40, 50)
                mipmap: true
                opacity: picture.shut ? 1 : 0
                transformOrigin: Item.Top
                Fade on opacity {}
                SequentialAnimation {
                    id: shake
                    loops: 3
                    NumberAnimation { target: lock; property: "rotation"; to: 9; duration: 50 }
                    NumberAnimation { target: lock; property: "rotation"; to: -9; duration: 90 }
                    NumberAnimation { target: lock; property: "rotation"; to: 0; duration: 50 }
                }
            }
            Part {
                objectName: "catOnChest"
                drawing: Art.CAT
                box: Qt.rect(-12, -52, 122, 74)
                x: 158; y: 82
                opacity: picture.pose === "done" && !picture.asks ? 1 : 0
                Fade on opacity {}
            }
            Part { drawing: Art.SIDE; box: Qt.rect(104, 202, 240, 96); mipmap: true }
            Text {
                objectName: "boatName"
                x: 136; y: 253
                width: 164; height: 24
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 11
                font.pixelSize: 17
                font.weight: Font.Bold
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: picture.pose === "none" ? "" : picture.name
                color: "#F8F8FF"
            }
        }
        Part {
            drawing: Art.TIED
            box: Qt.rect(100, 228, 24, 34)
            opacity: picture.away || picture.untied || picture.pose === "cut" ? 0 : 1
            Fade on opacity {}
        }
        Part { drawing: Art.NEAR; box: Qt.rect(picture.view.x, 276, picture.view.width, 60) }
        Part {
            drawing: Art.jetty(picture.day.season)
            box: Qt.rect(picture.view.x, 160, picture.view.width, 164)
        }
        Part {
            drawing: Art.LOOSE
            box: Qt.rect(98, 240, 20, 50)
            opacity: picture.away || picture.untied || picture.pose === "cut" ? 1 : 0
            Fade on opacity {}
        }
        // Waiting on the jetty for the boat to come back.
        Part {
            objectName: "catWaiting"
            drawing: Art.CAT
            box: Qt.rect(-12, -52, 122, 74)
            x: -36; y: 207
            opacity: picture.away ? 1 : 0
            Fade on opacity {}
        }
        Part { drawing: Art.LANTERN; box: Qt.rect(84, 178, 40, 48) }
        Part {
            drawing: Art.GLOW
            box: Qt.rect(33, 142, 140, 140)
            detail: 0.5
            opacity: picture.day.go
            visible: opacity > 0.01
        }
        Falling {
            clock: picture.clock
            zoom: picture.unit
            x: picture.view.x
            y: picture.view.y
            width: picture.view.width
            height: picture.view.height
        }
    }
}
