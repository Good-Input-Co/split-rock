// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import co.goodinput.scene
import "qrc:/goodinput/scene"

// One part of a Helper's picture: a drawing out of its room's file
// (ScenePicture.qml), kept as one image that may move, turn or fade.
Drawn {
    id: layer
    required property Item picture
    required property string name
    day: picture.day
    zoom: picture.unit
    box: picture.view
    drawing: SceneHost.part(picture.file, name, day.season)
}
