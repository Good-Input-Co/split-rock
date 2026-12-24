// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A mouse wheel scrolls the given Flickable a steady step: one notch moves 80
// pixels at Plasma's usual three lines per scroll, eased, the same distance
// whatever the mouse reports per notch. A Flickable's own wheel step
// is shorter, and shorter again for mice that report a notch in parts. A
// touchpad's gesture, which carries its own pixel distances and momentum,
// stays with the Flickable.
//
// On Wayland, Qt calls a mouse a touchpad, so the two are told apart by the
// gesture's phase, which a wheel doesn't have. A MouseArea, because it can
// hand a gesture on; a WheelHandler keeps every event it is given. Declare it
// first in the Flickable.
MouseArea {
    id: area

    required property Flickable flickable
    readonly property real step: Qt.styleHints.wheelScrollLines * 80 / 3

    // Over what is in view of the Flickable, and under all it shows, being its
    // first child: a list inside it has its wheel first.
    x: flickable.contentX
    y: flickable.contentY
    width: flickable.width
    height: flickable.height
    acceptedButtons: Qt.NoButton

    onWheel: event => {
        const flick = area.flickable;
        const top = flick.originY - flick.topMargin;
        const bottom = Math.max(top, flick.originY + flick.contentHeight
            + flick.bottomMargin - flick.height);
        if (event.phase !== Qt.NoScrollPhase || event.angleDelta.y === 0 || bottom - top < 0.5) {
            event.accepted = false;
            return;
        }
        const from = glide.running ? glide.to : flick.contentY;
        const to = Math.max(top, Math.min(bottom,
            from - event.angleDelta.y / 120 * area.step));
        if (Math.abs(to - from) < 0.5)
            return;
        flick.cancelFlick();
        glide.stop();
        glide.from = flick.contentY;
        glide.to = to;
        glide.duration = Math.max(50, Math.min(200,
            Math.abs(to - flick.contentY) * 200 / area.step));
        glide.start();
    }

    NumberAnimation {
        id: glide
        target: area.flickable
        property: "contentY"
        easing.type: Easing.OutCubic
    }
}
