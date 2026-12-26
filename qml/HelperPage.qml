// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import co.goodinput.scene
import "qrc:/goodinput/scene"

// A Helper's whole window: a picture that carries how things stand, with the
// headline and the buttons pinned under it, and what it is about in tiles
// beside it. In a narrow window it is one column, the picture first, with the
// buttons along the window's bottom edge.
Item {
    id: page
    focus: true
    // What the picture is, made once.
    property Component picture
    property alias pictureItem: art.item
    // The one thing that moves the picture, only while this window is the one
    // in use.
    readonly property SceneClock clock: SceneClock {
        objectName: "sceneClock"
        inUse: page.visible && page.Window.active
        big: page.width * page.height > 900000
        still: SceneHost.still
        south: SceneHost.south
        onInUseChanged: if (inUse) SceneHost.refresh()
    }
    property string heading
    property string sub
    property string headingName: "pageHeading"
    // What stands under the headline: how far along, or how full.
    property Component under
    property bool underShown: true
    // Shows that something is under way, under the headline.
    property bool working: false
    // How far something has got, 0 to 1, with words under each end of it; -1
    // for nothing under way.
    property real share: -1
    property string shareWords
    property string shareEnd
    // Each: name, text, and main or off where it is; the first is the main
    // one. Tapped, acted says which.
    property var buttons: []
    signal acted(string name)
    // Room kept along the top for the window's bar.
    property real barTall: 44
    default property alias tiles: column.data

    readonly property bool wide: width >= 760
    readonly property bool big: width >= 1500
    readonly property real gap: big ? 12 : 8
    readonly property alias scroller: scroller
    readonly property real tileWidth: column.width
    // The page never grows wider than it reads well.
    readonly property real side: Math.max(10, (width - 2020) / 2)
    readonly property real panelWidth: wide ? Math.round(Math.max(330, (width - side * 2 - gap) / 3)) : width - side * 2

    HoverHandler { onPointChanged: page.clock.touched() }
    Connections {
        target: scroller
        function onContentYChanged() { page.clock.touched() }
    }

    // The page says its headline as it opens and whenever it changes, so an
    // update or a check can be followed to its end by ear.
    readonly property bool inFront: visible && Window.active
    onHeadingChanged: said.start()
    onSubChanged: said.start()
    onInFrontChanged: if (inFront) said.restart()
    Timer {
        id: said
        interval: 400
        property string last
        onTriggered: {
            // Seconds and sizes that count in the smaller line are not repeated.
            const words = page.heading + (page.sub !== "" ? ". " + page.sub : "")
            const steady = words.replace(/[0-9]+/g, "")
            if (!page.inFront || page.heading === "" || steady === last)
                return
            last = steady
            page.Accessible.announce(words, Accessible.Assertive)
        }
    }

    // The arrows go through everything there is to read, and Tab only
    // through what does something.
    function readable(item, found) {
        for (const child of item.children) {
            if (!child.visible || !child.enabled)
                continue
            if (child.reads === true || child.activeFocusOnTab)
                found.push(child)
            readable(child, found)
        }
        return found
    }
    function step(by) {
        const all = readable(column, [])
        if (all.length === 0)
            return
        const now = all.findIndex(item => item.activeFocus)
        const next = now < 0 ? (by > 0 ? 0 : all.length - 1) : now + by
        if (next >= 0 && next < all.length)
            all[next].forceActiveFocus(Qt.TabFocusReason)
    }
    Keys.onDownPressed: step(1)
    Keys.onUpPressed: step(-1)
    // What the keys reach is brought into view.
    Connections {
        target: page.Window.window
        function onActiveFocusItemChanged() {
            const item = page.Window.window.activeFocusItem
            // Words clicked to be copied stay where they are.
            if (!item || !(item.reads === true || item.activeFocusOnTab))
                return
            for (let at = item; at; at = at.parent)
                if (at === column) {
                    page.reveal(item, 0, item.height)
                    return
                }
        }
    }

    // Brings what is typed or opened into view.
    function reveal(item, from, to) {
        const at = item.mapToItem(scroller.contentItem, 0, from).y
        const end = item.mapToItem(scroller.contentItem, 0, to).y
        if (at < scroller.contentY)
            scroller.contentY = Math.max(0, at - 12)
        else if (end > scroller.contentY + scroller.height)
            scroller.contentY = Math.min(Math.max(0, scroller.contentHeight - scroller.height), end - scroller.height + 12)
    }

    Rectangle {
        id: panel
        visible: page.wide
        x: page.side
        y: page.barTall
        width: page.panelWidth
        height: page.height - page.barTall - 10
        radius: theme.cardRadius
        color: theme.inset
    }

    Flickable {
        id: scroller
        x: page.wide ? panel.x + panel.width + page.gap : page.side
        y: page.barTall
        width: page.width - page.side - x
        height: page.height - page.barTall - (page.wide ? 10 : foot.height)
        contentHeight: column.height + (page.wide ? 0 : 10)
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        WheelScroll { flickable: scroller }

        Column {
            id: column
            width: scroller.width
            spacing: page.gap
            Item {
                id: slot
                visible: !page.wide
                width: column.width
                height: page.wide ? 0 : hero.height
            }
        }
    }

    // The picture and the headline: on the panel, or first in the column.
    Rectangle {
        id: hero
        parent: page.wide ? panel : slot
        width: page.panelWidth
        height: page.wide ? panel.height - foot.height : art.height + say.height + 16
        radius: theme.cardRadius
        color: page.wide ? "transparent" : theme.inset
        // The words keep the tallest room they have needed at this width, so
        // the picture above them doesn't jump from step to step.
        property real room: 0
        readonly property real needs: say.implicitHeight + foot.height
        function settle() { if (needs > room) room = needs }
        onNeedsChanged: settle()
        onWidthChanged: { room = 0; settle() }
        Loader {
            id: art
            width: parent.width
            height: page.wide ? Math.max(80, panel.height - Math.max(hero.room, hero.needs)) : page.height < 450 ? 0 : Math.min(210, Math.round((page.height - 360) * 0.7))
            sourceComponent: page.picture
        }
        // The picture's top corners are the panel's own.
        Corner { }
        Corner { mirrored: true; x: hero.width - width }

        Column {
            id: say
            y: art.height
            width: parent.width
            topPadding: page.big ? 24 : 16
            bottomPadding: 8
            leftPadding: page.big ? 28 : 18
            rightPadding: leftPadding
            spacing: page.big ? 8 : 5
            readonly property real room: width - leftPadding * 2
            Text {
                objectName: page.headingName
                width: say.room
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: page.heading
                color: theme.text
                font.pixelSize: page.big ? 30 : 22
                font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Text {
                objectName: "pageSub"
                visible: text !== ""
                width: say.room
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: page.sub
                color: theme.quiet
                font.pixelSize: page.big ? 17 : 15
                lineHeight: 1.15
            }
            Loader {
                active: page.under !== null && page.underShown
                visible: active
                width: say.room
                sourceComponent: page.under
            }
            Item {
                visible: page.share >= 0
                width: say.room
                height: 50
                Rectangle {
                    y: 10
                    width: parent.width
                    height: 8
                    radius: 4
                    color: theme.sunk
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: page.shareWords
                    Rectangle {
                        objectName: "pageShare"
                        width: Math.max(8, parent.width * Math.max(0, page.share))
                        height: 8
                        radius: 4
                        color: theme.accent
                        Behavior on width { NumberAnimation { duration: 300 } }
                    }
                }
                Text { y: 25; textFormat: Text.PlainText; text: page.shareWords; color: theme.quiet; font.pixelSize: 14 }
                Text { y: 25; anchors.right: parent.right; textFormat: Text.PlainText; text: page.shareEnd; color: theme.quiet; font.pixelSize: 14 }
            }
            Item {
                visible: page.working
                width: say.room
                height: 26
                Rectangle {
                    y: 10
                    width: parent.width
                    height: 8
                    radius: 4
                    color: theme.sunk
                    clip: true
                    Rectangle {
                        id: runner
                        width: parent.width * 0.34
                        height: 8
                        radius: 4
                        color: theme.accent
                        SequentialAnimation on x {
                            running: page.working && page.clock.inUse
                            loops: Animation.Infinite
                            NumberAnimation { from: 0; to: runner.parent.width - runner.width; duration: 1300; easing.type: Easing.InOutQuad }
                            NumberAnimation { from: runner.parent.width - runner.width; to: 0; duration: 1300; easing.type: Easing.InOutQuad }
                        }
                    }
                }
            }
        }
    }

    // The buttons: one line where they fit, or the main one on its own with
    // the others sharing the line under it, or each on its own.
    Item {
        id: foot
        readonly property real pad: page.wide ? (page.big ? 28 : 18) : 10
        readonly property real room: width - pad * 2
        readonly property real tall: page.big ? 52 : 44
        x: page.wide ? panel.x : 0
        width: page.wide ? panel.width : page.width
        height: page.buttons.length === 0 ? (page.wide ? 14 : 0) : lines * tall + (lines - 1) * 8 + (page.wide ? 10 + pad : 20)
        y: page.height - height - (page.wide ? 10 : 0)
        property real needed: 0
        // The widest of those that would share the second line.
        property real widest: 0
        readonly property real part: (room - 8 * (page.buttons.length - 2)) / Math.max(1, page.buttons.length - 1)
        readonly property int lines: needed <= room || page.buttons.length < 2 ? 1 : widest > part ? page.buttons.length : 2
        function measure() {
            let sum = 0, most = 0
            for (let i = 0; i < pills.count; ++i) {
                const wide = pills.itemAt(i) ? pills.itemAt(i).implicitWidth : 0
                sum += wide + (i > 0 ? 8 : 0)
                if (i > 0)
                    most = Math.max(most, wide)
            }
            needed = sum
            widest = most
        }

        Rectangle {
            visible: !page.wide && scroller.contentHeight > scroller.height + 1
            width: parent.width
            height: 1
            color: theme.line
        }
        Repeater {
            id: pills
            // By place, so a button stays the same one while the page changes.
            model: page.buttons.length
            onCountChanged: Qt.callLater(foot.measure)
            Pill {
                required property int index
                readonly property var button: page.buttons[index] || ({})
                readonly property bool first: index === 0
                // The main one is twice the others where they share a line.
                readonly property real share: foot.lines === 1
                    ? Math.max(0, foot.room - foot.needed) / (page.buttons.length + 1)
                    : foot.lines === page.buttons.length ? foot.room : foot.part
                objectName: button.name || ""
                filled: button.main === true
                enabled: button.off !== true
                implicitHeight: foot.tall
                height: foot.tall
                fontSize: page.big ? 17 : 15
                text: button.text || ""
                width: foot.lines === 1 ? implicitWidth + share * (first ? 2 : 1) : first ? foot.room : share
                x: {
                    if (foot.lines > 1)
                        return foot.pad + (first || foot.lines === page.buttons.length ? 0 : (index - 1) * (share + 8))
                    let at = foot.pad
                    for (let i = 0; i < index; ++i)
                        at += (pills.itemAt(i) ? pills.itemAt(i).width : 0) + 8
                    return at
                }
                y: 10 + (foot.lines === 1 ? 0 : foot.lines === page.buttons.length ? index : first ? 0 : 1) * (foot.tall + 8)
                onImplicitWidthChanged: Qt.callLater(foot.measure)
                onClicked: page.acted(button.name)
                settling: changed.running
                // A second tap meant for the button that was here is not an
                // answer to the next question.
                readonly property string is: button.name || ""
                onIsChanged: changed.restart()
                Timer { id: changed; interval: 400 }
            }
        }
    }

    // A square corner of the picture, covered to the panel's round one.
    component Corner: Canvas {
        property bool mirrored: false
        width: theme.cardRadius
        height: theme.cardRadius
        property color ground: theme.sheet
        onGroundChanged: requestPaint()
        onPaint: {
            const c = getContext("2d"), r = width
            c.reset()
            c.fillStyle = ground
            c.beginPath()
            if (mirrored) {
                c.moveTo(r, 0); c.lineTo(0, 0); c.arc(0, r, r, -Math.PI / 2, 0, false); c.closePath()
            } else {
                c.moveTo(0, 0); c.lineTo(0, r); c.arc(r, r, r, Math.PI, Math.PI * 1.5, false); c.closePath()
            }
            c.fill()
        }
    }
}
