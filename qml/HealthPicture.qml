// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Health check's picture: a plant on the window sill with a leaf for each
// thing it reads. A leaf whose thing needs a look droops and yellows; with
// every leaf up, the plant flowers.
ScenePicture {
    id: scene
    room: "health"
    windows: [{ x: 4, y: -92, width: 292, height: 300, view: Qt.rect(112, -76, 329, 338), high: Qt.point(206, 14) },
              { x: -420, y: -60, width: 210, height: 250, view: Qt.rect(-330, -39.5, 260, 309.5), high: Qt.point(-150, -600) },
              { x: 520, y: -60, width: 210, height: 250, view: Qt.rect(-130, -39.5, 260, 309.5), high: Qt.point(-150, -600) }]
    light: [Qt.rect(-10, 231, 300, 29)]
    // One for each leaf, from the lowest up: whether its thing is well.
    property var leaves: []
    property bool reading: false
    readonly property bool blooms: !reading && leaves.length > 0 && leaves.every(well => well)

    SceneLayer {
        picture: scene; name: "curtains"; box: Qt.rect(-48, -116, 396, 480)
        transform: Matrix4x4 {
            matrix: Qt.matrix4x4(1, Math.tan((-0.4 + 1.2 * scene.clock.sway(9)) * Math.PI / 180), 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
        }
    }
    SceneLayer { picture: scene; name: "table"; box: Qt.rect(-15, 36, 316, 267) }
    SceneLayer {
        picture: scene; name: "steam"; box: Qt.rect(11, 206, 21, 36)
        opacity: 0.6 - 0.4 * scene.clock.sway(3.6)
        transform: Translate { y: -5 * scene.clock.sway(3.6) }
    }
    SceneLayer {
        id: flower
        picture: scene; name: "flower"; box: Qt.rect(114, 2, 71, 70)
        property real open: scene.blooms ? 1 : 0
        Behavior on open { NumberAnimation { duration: 900; easing.type: Easing.OutBack } }
        visible: open > 0
        transform: Scale { origin.x: 35; origin.y: 44; xScale: Math.max(0, flower.open); yScale: Math.max(0, flower.open) }
    }
    Repeater {
        // Where each leaf leaves the stem, and to which side.
        model: [[150, 212, -1], [150, 198, 1], [149, 176, -1], [150, 160, 1], [149, 138, -1], [150, 122, 1], [149, 100, -1], [150, 86, 1], [149, 66, -1], [150, 54, 1]]
        Item {
            id: leaf
            required property var modelData
            required property int index
            readonly property int side: modelData[2]
            readonly property real reach: 96 - index * 4.6
            readonly property bool dry: !scene.reading && scene.leaves[index] === false
            property real droop: dry ? 1 : 0
            Behavior on droop { NumberAnimation { duration: 1100; easing.type: Easing.OutBack } }
            visible: index < scene.leaves.length || scene.reading
            x: modelData[0]
            y: modelData[1]
            rotation: side * (-16 + 66 * droop + (scene.reading ? -4 + 8 * scene.clock.sway(1.5, index * 0.4) : -1.4 + 3.2 * scene.clock.sway(5.5, index * 0.6)))
            transformOrigin: Item.TopLeft
            component Side: SceneLayer {
                picture: scene
                box: Qt.rect(leaf.modelData[0] - (leaf.side < 0 ? leaf.reach + 4 : 4), leaf.modelData[1] - 34, leaf.reach + 8, 48)
                x: box.x - leaf.x
                y: -34
            }
            Side { name: "leaf-" + leaf.index }
            Side { name: "dry-" + leaf.index; opacity: Math.max(0, Math.min(1, leaf.droop)) }
        }
    }
}
