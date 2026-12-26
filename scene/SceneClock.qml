// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Day.js" as Day

// The one thing that moves a scene. It ticks only while its window is the one
// in use, someone has touched it in the last minute, and the desktop's
// animations are on; otherwise the picture stands still and costs nothing.
// Everything that sways, drifts or falls is worked out from its time, so
// nothing else in a scene may run an animation of its own without end.
QtObject {
    id: clock
    // The window in use, and the desktop's animations turned off.
    property bool inUse: false
    property bool still: false
    property bool south: false
    // A big window costs more for every picture of it.
    property bool big: false
    // Rain is quick, and needs more pictures a second to look like rain.
    readonly property int beat: day.wet && day.season !== "winter" && !big ? 33 : 50
    readonly property bool playing: inUse && !still && !rested
    property bool rested: false
    // Seconds of motion so far.
    property real time: 0
    // The day outside now, looked at again every five minutes and whenever
    // the window comes back into use.
    property var day: Day.now(new Date(), south)

    function look() {
        clock.day = Day.now(new Date(), clock.south)
    }
    // Someone touched the window.
    function touched() {
        clock.rested = false
        if (clock.playing)
            rest.restart()
    }
    // From 0 to 1 and back, gently, once every two spans.
    function sway(span, start) {
        return (1 - Math.cos(Math.PI * (clock.time + (start || 0)) / span)) / 2
    }

    onInUseChanged: {
        if (!inUse)
            return
        look()
        touched()
    }
    onSouthChanged: look()

    readonly property Timer ticking: Timer {
        interval: clock.beat
        repeat: true
        running: clock.playing
        onTriggered: clock.time += interval / 1000
    }
    readonly property Timer rest: Timer {
        interval: 60000
        running: clock.playing
        onTriggered: clock.rested = true
    }
    readonly property Timer hours: Timer {
        interval: 300000
        repeat: true
        running: clock.inUse
        onTriggered: clock.look()
    }
}
