// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import co.goodinput.scene
import "qrc:/goodinput/scene"

// A restore point as its photograph, the same one that hangs in the picture,
// with what was about to change under it.
Rectangle {
    id: photo
    required property SceneClock clock
    property int number
    property string title
    property string detail
    signal clicked()
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.preferredWidth: 1
    implicitHeight: view.height + words.implicitHeight + 22
    radius: theme.cardRadius
    color: area.pressed ? theme.line : area.containsMouse ? theme.tint(theme.dark ? 0.18 : 0.13) : theme.cell
    Behavior on color { ColorAnimation { duration: 120 } }
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: title + ", " + detail
    Accessible.onPressAction: clicked()
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()
    Item {
        id: view
        width: parent.width
        height: Math.round(Math.min(150, Math.max(84, width * 0.55)))
        clip: true
        Drawn {
            // As wide as the tile, cut to its middle.
            readonly property real tall: view.height / Math.max(1, view.width) * 62
            readonly property string name: "view-" + Math.max(0, photo.number) % 9
            day: photo.clock.day
            box: Qt.rect(0, Math.max(0, (56 - tall) * 0.3), 62, Math.min(56, tall))
            zoom: view.width / 62
            x: 0
            y: 0
            width: view.width
            height: view.height
            drawing: SceneHost.part(":/assets/scenes/restore.svg", name, day.season)
        }
    }
    // The photograph's top corners are the tile's own.
    HelperPage.Corner { ground: theme.inset }
    HelperPage.Corner { ground: theme.inset; mirrored: true; x: photo.width - width }
    Column {
        id: words
        x: 12
        y: view.height + 10
        width: parent.width - 24
        spacing: 1
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: photo.title
            color: theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: photo.detail
            color: theme.quiet
            font.pixelSize: 14
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: photo.clicked()
    }
    Rectangle {
        anchors.fill: parent
        radius: photo.radius
        color: "transparent"
        border.width: 2
        border.color: theme.text
        visible: photo.activeFocus
    }
}
