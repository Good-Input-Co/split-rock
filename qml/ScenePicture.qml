// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import co.goodinput.scene
import "qrc:/goodinput/scene"

// A Helper's picture: a room by the lake that keeps the hour and the season,
// with what the picture is about in front (docs/LOOK.md). The drawing is 360
// units wide and stands on its bottom edge in the middle; whatever room is
// left shows more of the house, never a stretched one.
Item {
    id: scene
    // The one thing that moves it, from the Helper's page.
    required property SceneClock clock
    // The room's file in assets/scenes. Its part "back" is the wall, "over"
    // what stands before the windows, and "glow", where it has one, the lamp.
    required property string room
    // A place out of doors lays its own ground, trees and sky, in its own
    // order; the rest here is for a room.
    property bool indoors: true
    readonly property string file: ":/assets/scenes/" + room + ".svg"
    // The windows onto the lake: x, y, width and height, the part of the
    // shore each shows, and where the sun passes.
    property var windows: []
    // Where sunlight falls through them: x, y, width, height.
    property var light: []
    property bool lamp: false
    // Children are placed and sized in the drawing's own units.
    default property alias content: stage.data

    readonly property var day: clock.day
    // How many pixels one unit of the drawing takes, and the part of the
    // drawing that shows.
    readonly property real unit: Math.max(0.1, Math.min(width / 360, height / (width > height * 1.3 ? 380 : 340)))
    readonly property rect view: Qt.rect(150 - width / unit / 2, 320 - height / unit, width / unit, height / unit)
    function shows(x, y, w, h) {
        return x < view.x + view.width && x + w > view.x && y < view.y + view.height && y + h > view.y
    }
    clip: true

    Item {
        x: -scene.view.x * scene.unit
        y: -scene.view.y * scene.unit
        scale: scene.unit
        transformOrigin: Item.TopLeft

        Loader {
            active: scene.indoors
            sourceComponent: SceneLayer { picture: scene; name: "back" }
        }
        Repeater {
            model: scene.windows
            Loader {
                required property var modelData
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                // Kept once it has been in view: a wide window made narrow only
                // hides it.
                readonly property bool seen: scene.shows(x, y, width, height)
                visible: seen
                active: seen || item !== null
                sourceComponent: Lake {
                    clock: scene.clock
                    zoom: scene.unit
                    view: modelData.view
                    high: modelData.high
                    trees: modelData.trees !== false
                    falls: modelData.falls !== false
                }
            }
        }
        // It leans and slides as the day goes, and is gone by evening.
        Repeater {
            model: scene.light
            Drawn {
                id: ray
                required property var modelData
                readonly property real w: modelData.width
                readonly property real h: modelData.height
                day: scene.day
                zoom: scene.unit
                x: modelData.x
                y: modelData.y
                box: Qt.rect(0, 0, w, h)
                drawing: `<path d="M0 0h${w * 0.46}v${h * 0.42}h${-w * 0.46}zM${w * 0.54} 0h${w * 0.46}v${h * 0.42}h${-w * 0.46}zM0 ${h * 0.5}h${w * 0.46}v${h * 0.5}h${-w * 0.46}zM${w * 0.54} ${h * 0.5}h${w * 0.46}v${h * 0.5}h${-w * 0.46}z" fill="#FFE1A1"/>`  // not translated: a drawing
                opacity: scene.day.ry
                visible: opacity > 0.01
                transform: Matrix4x4 {
                    matrix: Qt.matrix4x4(1, Math.tan(scene.day.lean * Math.PI / 180), 0, scene.day.rayX, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
                }
            }
        }
        Loader {
            active: scene.indoors && SceneHost.holds(scene.file, "over")
            sourceComponent: SceneLayer { picture: scene; name: "over" }
        }
        // The room darkens with the hour; what the picture is about stays lit.
        Rectangle {
            visible: scene.indoors
            x: scene.view.x
            y: scene.view.y
            width: scene.view.width
            height: scene.view.height
            color: scene.day.dc
            opacity: scene.day.da
        }
        Item { id: stage }
        Loader {
            active: scene.lamp
            sourceComponent: SceneLayer {
                picture: scene
                name: "glow"
                detail: 0.5
                opacity: scene.day.go
                visible: opacity > 0.01
            }
        }
    }
}
