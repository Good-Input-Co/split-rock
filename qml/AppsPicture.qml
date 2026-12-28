// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Your apps' picture: the living room shelf with the apps the person added on
// it. The one picked is lifted, and the rest stand back.
ScenePicture {
    id: scene
    room: "yours"
    windows: [{ x: -330, y: -90, width: 200, height: 190, view: Qt.rect(84.2, 0, 315.8, 300), high: Qt.point(118, 66) }]
    light: [Qt.rect(-50, -60, 150, 170), Qt.rect(250, 20, 140, 120)]
    lamp: true
    // Each app's key and icon; twelve have a place. Where there are more, the
    // plant keeps the last one and says so.
    property var apps: []
    readonly property bool more: apps.length > 12
    property string picked: ""
    signal appPicked(string key)
    signal moreAsked()

    SceneLayer { picture: scene; name: "shelf"; box: Qt.rect(8, -69, 300, 365) }
    SceneLayer {
        picture: scene; name: "tail"; box: Qt.rect(80, -13, 27, 34)
        transform: Rotation { origin.x: 6; origin.y: 24; angle: -5 + 10 * scene.clock.sway(2.8) }
    }
    SceneLayer {
        picture: scene; name: "cat"; box: Qt.rect(-10, -52, 104, 56)
        x: 36
        y: -44
        transform: Scale { origin.x: 50; origin.y: 52; yScale: 1 + 0.035 * scene.clock.sway(3.8) }
    }
    Item {
        objectName: "shelfPlant"
        visible: scene.more || scene.apps.length < 12
        x: 206
        y: 204
        width: 62
        height: 72
        SceneLayer { picture: scene; name: "plant"; box: Qt.rect(206, 204, 62, 72); x: 0; y: 0 }
        Rectangle {
            visible: scene.more
            x: 9
            y: 43
            width: 44
            height: 19
            radius: 4
            color: "#F8F8FF"
            Text {
                anchors.centerIn: parent
                text: "more"
                color: "#141414"
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
        }
        MouseArea {
            anchors.fill: parent
            enabled: scene.more
            cursorShape: Qt.PointingHandCursor
            onClicked: scene.moreAsked()
        }
    }
    Repeater {
        model: scene.apps.slice(0, scene.more ? 11 : 12)
        AppPicture {
            required property var modelData
            required property int index
            readonly property bool on: scene.picked === modelData.key
            source: modelData.icon || ""
            width: 50
            x: 40 + index % 4 * 57
            y: [50, 136, 222][Math.floor(index / 4)] + (on ? -14 : 0)
            opacity: scene.picked === "" || on ? 1 : 0.4
            Behavior on y { NumberAnimation { duration: 400; easing.type: Easing.OutQuint } }
            Behavior on opacity { NumberAnimation { duration: 250 } }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: scene.appPicked(parent.modelData.key)
            }
        }
    }
}
