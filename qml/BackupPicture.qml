// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"

// The Backup card's picture: a boat at the jetty that takes a locked chest of
// copies away from the house. The boat is the drive: tied up when it is
// plugged in, out by the island when it isn't. What is in the chest is what
// is in the backup.
ScenePicture {
    id: scene
    room: "backup"
    indoors: false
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

    readonly property bool shut: pose === "done" || pose === "bad" || pose === "away"
    readonly property bool away: pose === "away"
    // Where each thing waits on the jetty, and where its top shows in the
    // chest: x, y and how it leans.
    readonly property var waiting: [[-30, 216, 0], [13, 215, 0], [56, 215, 0], [12, 173, -3], [-33, 172, 2], [52, 173, 0]]
    readonly property var inChest: [[172, 136, -7], [203, 130, 4], [234, 136, 8], [180, 148, -4], [222, 150, 6], [202, 144, 2]]
    onWrongChanged: if (wrong > 0 && !clock.still) shake.restart()

    component Part: SceneLayer { picture: scene }
    component Fade: Behavior {
        enabled: scene.moves
        NumberAnimation { duration: 300 }
    }

    // Where the boat lies, the same for its back and its front, with what is
    // in it between them.
    QtObject {
        id: boat
        property real x: scene.away ? 52 : scene.pose === "cut" ? 26 : 0
        property real y: scene.away ? 72 : scene.pose === "full" ? 4 : 0
        property real size: scene.away ? 0.2 : 1
        // Far off it is drawn small, as an image shrunk that much would be
        // full of holes.
        readonly property real fine: size < 0.3 ? 0.3 : 1
        readonly property real lean: scene.shut ? -0.8 + 1.6 * scene.clock.sway(5) : 0
        readonly property real lift: scene.shut ? 2 * scene.clock.sway(5) : 0
        Behavior on x { enabled: scene.moves; NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic } }
        Behavior on y { enabled: scene.moves; NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic } }
        Behavior on size { enabled: scene.moves; NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic } }
    }
    component Afloat: Item {
        transform: [
            Rotation { origin.x: 224; origin.y: 270; angle: boat.lean },
            Translate { y: boat.lift },
            Scale { xScale: boat.size; yScale: boat.size },
            Translate { x: boat.x; y: boat.y }
        ]
    }

    // The lake, six tenths of its size: the far shore is further off here.
    // Its hills and sky end before a wide window does, so there each side goes
    // on as its own reflection: far enough out that no cloud drifts through,
    // and that no second lighthouse comes into view.
    component Shore: Lake {
        property real from: x
        clock: scene.clock
        zoom: scene.unit
        high: Qt.point(66, 40)
        y: scene.view.y
        height: Math.max(0, 240 - scene.view.y)
        view: Qt.rect((from - 20) / 0.6, (y + 48) / 0.6, width / 0.6, height / 0.6)
    }
    readonly property real west: -490
    readonly property real east: 800
    readonly property real end: view.x + view.width
    Shore {
        // A little past what shows, so no edge falls inside the last pixel.
        x: Math.max(scene.west, scene.view.x - 1)
        width: Math.min(scene.east, scene.end + 1) - x
    }
    Shore {
        visible: width > 0
        width: Math.max(0, scene.west - scene.view.x)
        x: scene.west - width
        from: scene.west
        transform: Scale { origin.x: (scene.west - scene.view.x) / 2; xScale: -1 }
    }
    Shore {
        visible: width > 0
        width: Math.max(0, scene.end - scene.east)
        x: scene.east
        from: scene.east - width
        transform: Scale { origin.x: (scene.end - scene.east) / 2; xScale: -1 }
    }
    Part {
        name: "lake"
        box: Qt.rect(scene.view.x - 1, 40, scene.view.width + 2, 280)
    }
    Rectangle {
        x: scene.view.x
        y: scene.view.y
        width: scene.view.width
        height: scene.view.height
        color: scene.day.dc
        opacity: scene.day.da
    }

    Afloat {
        Part { name: "hull"; box: Qt.rect(106, 200, 236, 50); detail: boat.fine }
        Part {
            name: "lid-open"
            box: Qt.rect(146, 100, 148, 90)
            opacity: scene.shut ? 0 : 1
            Fade on opacity {}
        }
    }
    Repeater {
        model: 6
        Part {
            id: thing
            required property int index
            objectName: "thing-" + index
            // The top of the pile goes in first.
            readonly property bool inside: scene.shut || 5 - index < scene.packed
            readonly property var at: inside ? scene.inChest[index] : scene.waiting[index]
            name: "thing-" + index
            box: Qt.rect(-2, -2, 50, 48)
            x: at[0] - 2
            y: at[1] - 2
            // What is in the boat moves with it, not after it.
            property real aboard: inside ? 1 : 0
            Behavior on aboard { enabled: scene.moves && thing.visible; NumberAnimation { duration: 900; easing.type: Easing.InOutCubic } }
            transform: Translate { x: thing.aboard * boat.x; y: thing.aboard * boat.y }
            rotation: at[2]
            transformOrigin: Item.TopLeft
            visible: !scene.shut
            Behavior on x { enabled: scene.moves && thing.visible; NumberAnimation { duration: 900; easing.type: Easing.InOutCubic } }
            Behavior on y { enabled: scene.moves && thing.visible; NumberAnimation { duration: 900; easing.type: Easing.InOutCubic } }
            Behavior on rotation { enabled: scene.moves && thing.visible; NumberAnimation { duration: 900 } }
        }
    }
    Afloat {
        Part { name: "chest"; box: Qt.rect(156, 170, 128, 82); detail: boat.fine }
        Part {
            name: "hole"
            box: Qt.rect(220, 170, 80, 64)
            opacity: scene.pose === "bad" ? 1 : 0
            Fade on opacity {}
        }
        Part {
            name: "lid"
            box: Qt.rect(156, 128, 128, 50)
            detail: boat.fine
            opacity: scene.shut ? 1 : 0
            Fade on opacity {}
        }
        Part {
            id: lock
            name: "lock"
            box: Qt.rect(200, 156, 40, 50)
            detail: boat.fine
            opacity: scene.shut ? 1 : 0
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
            name: "cat"
            box: Qt.rect(-12, -52, 122, 74)
            x: 158; y: 82
            opacity: scene.pose === "done" && !scene.asks ? 1 : 0
            Fade on opacity {}
        }
        Part { name: "side"; box: Qt.rect(104, 202, 240, 96); detail: boat.fine }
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
            text: scene.pose === "none" ? "" : scene.name
            color: "#F8F8FF"
        }
    }
    Part {
        name: "tied"
        box: Qt.rect(100, 228, 24, 34)
        opacity: scene.away || scene.untied || scene.pose === "cut" ? 0 : 1
        Fade on opacity {}
    }
    Part { name: "near"; box: Qt.rect(scene.view.x - 1, 276, scene.view.width + 2, 60) }
    Part {
        name: "jetty"
        box: Qt.rect(scene.view.x, 160, scene.view.width, 164)
    }
    Part {
        name: "loose"
        box: Qt.rect(98, 240, 20, 50)
        opacity: scene.away || scene.untied || scene.pose === "cut" ? 1 : 0
        Fade on opacity {}
    }
    // Waiting on the jetty for the boat to come back.
    Part {
        objectName: "catWaiting"
        name: "cat"
        box: Qt.rect(-12, -52, 122, 74)
        x: -36; y: 207
        opacity: scene.away ? 1 : 0
        Fade on opacity {}
    }
    Part { name: "lantern"; box: Qt.rect(84, 178, 40, 48) }
    Part {
        name: "glow"
        box: Qt.rect(33, 142, 140, 140)
        detail: 0.5
        opacity: scene.day.go
        visible: opacity > 0.01
    }
    Falling {
        clock: scene.clock
        zoom: scene.unit
        x: scene.view.x
        y: scene.view.y
        width: scene.view.width
        height: scene.view.height
    }
}
