// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Install an app's picture: the corner shop. The app hangs over the bag, goes
// in as it installs, and the bag is ticked once it is there.
ScenePicture {
    id: scene
    room: "install"
    property string icon: ""
    property bool shown: false
    // How far in it is, from 0 to 1.
    property real share: 0
    property bool done: false

    SceneLayer { picture: scene; name: "counter"; box: Qt.rect(-30, 56, 360, 238) }
    // Whatever is below the bag's rim is inside it.
    Item {
        x: 0
        y: -160
        width: 300
        height: 283
        clip: true
        AppPicture {
            id: app
            source: scene.icon
            width: 78
            x: 111
            property real drop: !scene.shown ? -160 : scene.done ? 150 : 14 + 112 * scene.share
            Behavior on drop { NumberAnimation { duration: 550; easing.type: Easing.OutQuint } }
            y: 160 + drop - (scene.shown && !scene.done && scene.share === 0 ? 8 * scene.clock.sway(2.2) : 0)
        }
    }
    SceneLayer { picture: scene; name: "bag"; box: Qt.rect(38, 118, 249, 168) }
    SceneLayer {
        picture: scene; name: "badge"; box: Qt.rect(210, 124, 52, 52)
        opacity: scene.done ? 1 : 0
        scale: scene.done ? 1 : 0.4
        Behavior on scale { NumberAnimation { duration: 600; easing.type: Easing.OutBack } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
}
