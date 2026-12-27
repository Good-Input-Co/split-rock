// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import "Drawing.js" as Draw

// One part of a picture: drawn once into an image at the size it is shown,
// and again only when the day's colours or its size change. Moving, turning
// or fading it afterwards costs no drawing. The last drawing shows, where it
// was drawn for, until the new one is ready, so a picture never goes blank
// while its window is sized.
Item {
    id: part
    // The drawing, and the part of its sheet this image covers.
    required property string drawing
    required property rect box
    required property var day
    // How many screen pixels one unit of the sheet takes up.
    required property real zoom
    // For something soft or far away: drawn at a part of that size.
    property real detail: 1
    // Whether the same drawing is kept once for all that show it.
    property bool cache: false

    readonly property bool worth: visible && drawing !== "" && zoom > 0 && box.width > 0 && box.height > 0
    x: box.x
    y: box.y
    width: box.width
    height: box.height
    // Never past what a graphics chip takes in one piece.
    readonly property real fine: Math.min(zoom * Screen.devicePixelRatio * detail, 4096 / Math.max(1, box.width, box.height))
    readonly property size wantedSize: Qt.size(Math.ceil(box.width * fine), Math.ceil(box.height * fine))
    readonly property string wanted: worth ? Draw.source(drawing, box, day) : ""
    onWantedChanged: Qt.callLater(draw)
    onWantedSizeChanged: Qt.callLater(draw)
    Component.onCompleted: draw()

    // The one that shows, and the one being drawn.
    property Sheet front: first
    property Sheet back: second
    // One that couldn't be drawn: the last one stays, and it isn't tried again.
    property string failed

    // One drawing at a time: what is asked for meanwhile waits for it, and
    // only the last of it is drawn.
    function draw() {
        if (wanted === "") {
            first.clear()
            second.clear()
            return
        }
        if (back.busy || failed === wanted || (front.asked === wanted && front.sourceSize === wantedSize))
            return
        back.asked = wanted
        back.area = box
        back.sourceSize = wantedSize
        back.source = wanted
    }

    component Sheet: Image {
        property string asked
        property rect area
        readonly property bool busy: asked !== "" && this === part.back
        readonly property real across: part.width / Math.max(0.001, part.box.width)
        readonly property real down: part.height / Math.max(0.001, part.box.height)
        function clear() {
            asked = ""
            source = ""
        }
        x: (area.x - part.box.x) * across
        y: (area.y - part.box.y) * down
        width: area.width * across
        height: area.height * down
        visible: this === part.front
        cache: part.cache
        smooth: true
        onStatusChanged: {
            if (this !== part.back || (status !== Image.Ready && status !== Image.Error))
                return
            if (status === Image.Error) {
                part.failed = asked
                clear()
                Qt.callLater(part.draw)
                return
            }
            const old = part.front
            part.front = this
            part.back = old
            old.clear()
            Qt.callLater(part.draw)
        }
    }
    Sheet { id: first }
    Sheet { id: second }
}
