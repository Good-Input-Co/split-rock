// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Tidy up Downloads' picture: files sticking out of a box marked Downloads.
// Ticked ones stand up, the ones that stay sink back in, and what is moved
// goes into the basket.
ScenePicture {
    id: scene
    room: "tidy"
    windows: [{ x: 172, y: -104, width: 136, height: 150, view: Qt.rect(160, 24.3, 250, 275.7), high: Qt.point(118, 66) }]
    // Each file's sheet (box, page, copy, film or shot) and whether it goes;
    // ten have a place.
    property var files: []
    property bool moved: false

    // Ten places in the box, from the back to the front: x, y and turn.
    readonly property var places: [[58, 88, -9], [142, 100, 10], [118, 92, 4], [14, 98, -8], [90, 98, -4], [106, 106, 5], [134, 116, 8], [154, 122, 15], [44, 114, -3], [72, 118, 6]]
    readonly property int count: Math.min(files.length, places.length)

    Repeater {
        model: scene.count
        SceneLayer {
            id: sheet
            required property int index
            readonly property var file: scene.files[index] || ({ sheet: "page", goes: false })
            // Fewer files spread over the whole box.
            readonly property int slot: Math.min(9, Math.floor((index + 0.5) * scene.places.length / scene.count))
            readonly property var place: scene.places[slot]
            readonly property bool gone: scene.moved && file.goes
            picture: scene
            name: "file-" + file.sheet
            box: Qt.rect(-1, -1, 81, 104)
            z: slot
            x: gone ? 224 + index % 5 * 7 : place[0]
            y: gone ? 150 + index % 3 * 7 : place[1] + (file.goes ? -8 : 46)
            transformOrigin: Item.TopLeft
            scale: 0.72
            rotation: place[2]
            Behavior on x { NumberAnimation { duration: 850; easing.type: Easing.InOutQuad } }
            Behavior on y { NumberAnimation { duration: 700; easing.type: Easing.OutQuint } }
        }
    }
    SceneLayer { picture: scene; name: "box"; box: Qt.rect(-4, 150, 216, 151); z: 20 }
    Text {
        x: 34; y: 213; z: 21
        width: 104
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Downloads")
        color: "#141414"
        font.pixelSize: 15
        font.weight: Font.Bold
    }
    SceneLayer { picture: scene; name: "basket"; box: Qt.rect(198, 186, 118, 114); z: 22 }
}
