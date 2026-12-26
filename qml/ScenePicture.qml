// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

// A Helper's picture: a room by the lake that keeps the hour and the season,
// with what the picture is about in front (docs/LOOK.md). The drawing is 360
// units wide and stands on its bottom edge in the middle; whatever room is
// left shows more of the house, never a stretched one.
Item {
    id: scene
    // The room's drawing in assets/scenes, and the colour of its wall until
    // it is drawn.
    required property string room
    property color wall: theme.inset
    default property alias content: stage.data

    // How many pixels one unit of the drawing takes.
    readonly property real unit: Math.max(0.1, Math.min(width / 360, height / 340))
    // Small motions rest while the window isn't in use.
    readonly property bool lively: Window.window !== null && Window.window.active && visible

    property date now: new Date()
    readonly property string hour: now.getHours() < 7 || now.getHours() >= 20 ? "night" : now.getHours() >= 17 ? "evening" : "day"
    readonly property string season: ["winter", "winter", "spring", "spring", "spring", "summer", "summer", "summer",
                                      "autumn", "autumn", "autumn", "winter"][now.getMonth()]

    function picture(name, box) {
        return "image://scene/" + name + "/" + hour + "/" + season + "/" + [box.x, box.y, box.width, box.height].map(n => n.toFixed(2)).join(",")
    }
    function pixels(box) {
        return Qt.size(Math.max(1, Math.round(box.width * unit * Screen.devicePixelRatio)),
                       Math.max(1, Math.round(box.height * unit * Screen.devicePixelRatio)))
    }

    clip: true

    Timer {
        interval: 60000
        repeat: true
        running: scene.visible
        triggeredOnStart: false
        onTriggered: scene.now = new Date()
    }

    Rectangle {
        anchors.fill: parent
        color: scene.wall
    }

    // The room fills the picture. While the window is being resized the last
    // one stays, cut to fit, and the right one is drawn once it settles.
    Image {
        id: backdrop
        property rect box
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        verticalAlignment: Image.AlignBottom
        asynchronous: true
        retainWhileLoading: true
        source: box.width > 0 ? scene.picture(scene.room, box) : ""
        sourceSize: box.width > 0 ? scene.pixels(box) : Qt.size(1, 1)
        function settle() {
            if (scene.width < 1 || scene.height < 1)
                return
            const w = scene.width / scene.unit
            const h = scene.height / scene.unit
            box = Qt.rect(150 - w / 2, 320 - h, w, h)
        }
        Component.onCompleted: settle()
    }
    Timer {
        id: settling
        interval: backdrop.box.width > 0 ? 120 : 0
        onTriggered: backdrop.settle()
    }
    onWidthChanged: settling.restart()
    onHeightChanged: settling.restart()

    // The room darkens with the hour; what the picture is about stays lit.
    Rectangle {
        anchors.fill: parent
        color: scene.hour === "night" ? "#0B1530" : "#5A1F3C"
        opacity: scene.hour === "night" ? 0.4 : scene.hour === "evening" ? 0.17 : 0
    }

    // Children are placed in the drawing's units, times unit.
    Item {
        id: stage
        x: scene.width / 2 - 150 * scene.unit
        y: scene.height - 320 * scene.unit
    }
}
