// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// One movable part of a Helper's picture, over its room: a drawing from
// assets/scenes, placed and sized with the rest of the picture. Its parent is
// a ScenePicture's stage.
Image {
    id: layer
    required property ScenePicture scene
    required property string name
    // The part of the drawing it shows, in the drawing's own units.
    property rect box: Qt.rect(-30, -60, 360, 380)

    x: box.x * scene.unit
    y: box.y * scene.unit
    width: box.width * scene.unit
    height: box.height * scene.unit
    source: scene.picture(name, box)
    sourceSize: scene.pixels(box)
    asynchronous: true
    retainWhileLoading: true
}
