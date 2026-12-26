// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// An app in a picture or a tile: its own icon, or a plain box with a sign
// where it has none.
Item {
    id: app
    property string source
    property string fallback: Icons.box
    width: 44
    height: width
    Image {
        id: own
        anchors.fill: parent
        source: app.source
        visible: status === Image.Ready && implicitWidth > 1
        sourceSize: Qt.size(128, 128)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
    }
    Rectangle {
        visible: !own.visible
        anchors.fill: parent
        anchors.margins: app.width * 0.06
        radius: width * 0.22
        color: "#F8F8FF"
        Icon {
            anchors.centerIn: parent
            width: parent.width * 0.5
            height: width
            path: app.fallback
            color: "#3B70A6"
        }
    }
}
