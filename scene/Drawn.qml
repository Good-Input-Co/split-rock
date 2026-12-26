// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import "Drawing.js" as Draw

// One part of a picture: drawn once into an image at the size it is shown,
// and again only when the day's colours or its size change. Moving, turning
// or fading it afterwards costs no drawing.
Image {
    id: part
    // The drawing, and the part of its sheet this image covers.
    required property string drawing
    required property rect box
    required property var day
    // How many screen pixels one unit of the sheet takes up.
    required property real zoom
    // For something soft or far away: drawn at a part of that size.
    property real detail: 1

    readonly property bool worth: visible && drawing !== "" && zoom > 0 && box.width > 0 && box.height > 0
    x: box.x
    y: box.y
    width: box.width
    height: box.height
    // Never past what a graphics chip takes in one piece.
    readonly property real fine: Math.min(zoom * Screen.devicePixelRatio * detail, 4096 / Math.max(1, box.width, box.height))
    sourceSize: Qt.size(Math.ceil(box.width * fine), Math.ceil(box.height * fine))
    source: worth ? Draw.source(drawing, box, day) : ""
    cache: false
    smooth: true
}
