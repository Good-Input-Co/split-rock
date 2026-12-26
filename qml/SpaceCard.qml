// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Free up space card: what takes room the person doesn't need, each
// ticked or not, on a bar of the disk; then one tap clears what is ticked
// (src/app/SpaceCleanup.h).
HelperPage {
    id: card
    objectName: "spaceCard"
    readonly property var job: helpers.space
    readonly property string stage: card.job.stage
    readonly property var items: card.job.items
    readonly property bool anyChosen: card.items.some(i => i.chosen)
    // Older restore points, ticked: how much they hold shows only once gone.
    readonly property bool restoresChosen: card.items.some(i => i.id === "restores" && i.chosen)
    // The wait ended but the clearing goes on in the register: said calmly.
    readonly property bool carrying: card.stage === "failed" && card.job.carryingOn
    // Stopped before anything changed: no restore point could be taken.
    readonly property bool pointless: card.stage === "failed" && card.job.pointsState !== ""

    // "1.2 GB", "340 MB".
    function size(kb) {
        if (kb >= 1024 * 1024)
            return language.say((kb / 1024 / 1024).toFixed(kb >= 10 * 1024 * 1024 ? 0 : 1) + " GB")
        return language.say(Math.round(kb / 1024) + " MB")
    }

    // Each row's colour, the same in the jar, on the disk's bar and beside its
    // name.
    readonly property var hues: ({ pkgcache: "#5491CC", cache: "#E8755A", journal: "#E9B44C", orphans: "#9982BD", crashes: "#5BA67B", apps: "#C98B4E",
                                   builds: "#3B70A6", trash: "#9BA1B1", restores: "#C3A9E6" })
    function hue(item) { return card.hues[item.id] || "#7A639F" }

    // What was on offer, kept as it goes: the jar's layers, each with its share
    // still there. Clearing goes down the list, so they drain in that order.
    property var offered: []
    readonly property real going: card.offered.reduce((sum, item) => sum + (item.chosen ? item.kb : 0), 0)
    readonly property real gone: card.stage === "done" ? card.going
                               : card.stage === "clearing" && card.job.total > 0 ? card.going * Math.min(1, card.job.done / card.job.total) : 0
    readonly property var layers: {
        let left = card.gone
        return card.offered.map(item => {
            const from = item.chosen && card.stage !== "ready" ? Math.min(left, item.kb) : 0
            left -= from
            // Unticked, it stays on the computer and is out of the jar.
            const out = !item.chosen && card.stage !== "done" ? item.kb : from
            return { kb: item.kb, colour: card.hue(item), in: item.kb > 0 ? 1 - out / item.kb : 0 }
        })
    }
    function keep() {
        if (card.stage === "ready")
            card.offered = card.items.filter(item => item.kb > 0)
        else if (card.stage === "looking" || card.stage === "nothing")
            card.offered = []
    }
    onItemsChanged: card.keep()
    onStageChanged: card.keep()
    Component.onCompleted: card.keep()

    headingName: "spaceHeading"
    heading: {
        switch (card.stage) {
        case "looking": return qsTr("Looking for space to free up")
        case "nothing": return card.job.whole ? qsTr("Nothing needs clearing") : qsTr("Not everything was looked at")
        case "clearing": return qsTr("Freeing up space")
        case "done": return qsTr("Freed up %1").arg(language.say(card.job.freed))
        case "failed": return card.carrying ? qsTr("Freeing up space carries on by itself") : card.pointless ? pointsAsk.heading : qsTr("Freeing up space didn't finish")
        }
        if (card.job.chosenKb > 0)
            return (card.restoresChosen ? qsTr("Up to %1 can come free, and more from restore points")
                                        : qsTr("Up to %1 can come free")).arg(language.say(card.job.chosenSize))
        return card.restoresChosen ? qsTr("Older restore points can be cleared") : qsTr("Pick what to clear")
    }
    sub: {
        switch (card.stage) {
        case "looking": return qsTr("Old copies, logs, crash reports and leftovers. Nothing changes until you say.")
        case "nothing": return card.job.whole ? qsTr("There are no leftovers worth clearing.") : qsTr("The computer was too busy. Try again in a moment.")
        case "clearing": return qsTr("You can keep working.")
        case "failed": return card.carrying ? qsTr("It keeps going with this card closed. What changed shows when it's done.") : card.job.pointsState === "repaired" ? pointsAsk.sub : language.say(card.job.why)
        case "ready":
            if (card.job.listChanged !== "")
                return language.say(card.job.listChanged)
            break
        case "done":
            if (card.job.heldBack !== "")
                return language.say(card.job.heldBack)
            break
        }
        return card.stage === "done" ? qsTr("Nothing you made or saved was touched.")
             : qsTr("Apps, updates and your files stay.") + (card.job.whole ? "" : " " + qsTr("The computer was too busy to look at everything."))
    }
    working: card.stage === "looking" || card.job.pointsState === "repairing"
    under: Column {
        topPadding: 8
        spacing: 12
        Disk { visible: (card.stage === "ready" || card.stage === "done" || card.stage === "nothing") && card.job.diskKb > 0 }
        CardProgress {
            visible: card.stage === "clearing"
            barObjectName: "spaceProgress"
            done: card.job.done
            total: card.job.total
            now: language.say(card.job.now)
        }
    }
    underShown: card.job.diskKb > 0 || card.stage === "clearing"
    buttons: {
        if (card.pointless)
            return pointsAsk.buttons
        if (card.job.busy || card.stage === "looking")
            return []
        const close = { name: "spaceClose", text: card.stage === "ready" ? qsTr("Not now") : card.stage === "done" ? qsTr("Done") : qsTr("Close"), main: card.stage === "done" }
        if (card.stage === "ready")
            return [{ name: "spaceButton", text: card.job.chosenKb > 0 && !card.restoresChosen ? qsTr("Free up %1").arg(language.say(card.job.chosenSize)) : qsTr("Free up space"), main: true, off: !card.anyChosen }, close]
        return card.stage === "failed" && !card.carrying ? [{ name: "spaceAgain", text: qsTr("Try again"), main: true }, close] : [close]
    }
    onActed: name => {
        switch (name) {
        case "spaceButton": return card.job.start()
        case "spaceAgain": return card.job.check()
        case "spaceClose": return card.job.close()
        }
        pointsAsk.act(name)
    }

    // What can go, in a jar.
    picture: SpacePicture {
        clock: card.clock
        layers: card.layers
        quick: card.stage === "clearing"
    }

    // The disk: what is used, what the ticked rows free, and what is free.
    component Disk: Column {
        width: parent ? parent.width : 0
        spacing: 8
        Rectangle {
            id: track
            objectName: "spaceBar"
            width: parent.width
            height: 12
            radius: 6
            color: theme.chip
            clip: true
            Rectangle {
                id: used
                height: parent.height
                width: parent.width * Math.max(0, Math.min(1, 1 - card.job.freeKb / card.job.diskKb))
                radius: 6
                color: theme.quiet
                Behavior on width { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }
            }
            // The ticked ones, at the end of what is used, each in its colour.
            Row {
                anchors.right: used.right
                height: parent.height
                visible: card.stage === "ready"
                Repeater {
                    model: card.items.filter(i => i.chosen && i.kb > 0)
                    Rectangle {
                        required property var modelData
                        height: track.height
                        width: track.width * modelData.kb / card.job.diskKb
                        color: card.hue(modelData)
                    }
                }
            }
        }
        Item {
            width: parent.width
            height: freeText.implicitHeight
            Text {
                id: freeText
                textFormat: Text.PlainText
                text: qsTr("%1 free of %2").arg(card.size(card.job.freeKb)).arg(card.size(card.job.diskKb))
                color: theme.text
                font.pixelSize: 15
            }
            Text {
                visible: card.stage === "ready" && card.job.chosenKb > 0 && freeText.implicitWidth + implicitWidth + 12 < parent.width
                anchors.right: parent.right
                textFormat: Text.PlainText
                text: qsTr("%1 after").arg(card.size(card.job.freeKb + card.job.chosenKb))
                color: theme.quiet
                font.pixelSize: 15
            }
        }
    }

    LookingTile {
        visible: card.stage === "looking"
    }
    RestorePointChoice {
        id: pointsAsk
        job: card.job
        points: card.pointless ? card.job.pointsState : ""
    }

    Tile {
        objectName: "spaceItems"
        visible: card.stage === "ready" && card.items.length > 0
        title: qsTr("What can go")
        // Two beside each other where one would be too wide to read across.
        Grid {
            id: sides
            readonly property real each: (width - columnSpacing * (columns - 1)) / columns
            width: parent.width
            columns: width >= 1200 ? 2 : 1
            columnSpacing: 24
            Repeater {
                model: card.stage === "ready" ? card.items : []
                CardRow {
                    required property var modelData
                    width: sides.each
                    objectName: "space-" + modelData.id
                    checkable: true
                    checked: modelData.chosen
                    tone: theme.text
                    swatch: modelData.kb > 0 ? card.hue(modelData) : "transparent"
                    swatches: true
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
                    trailing: language.say(modelData.size)
                    list: language.say(modelData.list)
                    entries: modelData.entries || []
                    listTitle: qsTr("Show which")
                    onClicked: card.job.choose(modelData.id, !modelData.chosen)
                }
            }
        }
    }

    // Parts nothing uses, once ticked: every package that will be removed,
    // by name, before the button is pressed. Nothing else goes with them.
    Tile {
        id: removal
        objectName: "spaceRemoveList"
        readonly property var orphans: card.items.find(i => i.id === "orphans" && i.chosen)
        readonly property var names: orphans ? orphans.list.split("\n").filter(n => n !== "") : []
        visible: card.stage === "ready" && removal.names.length > 0
        title: removal.names.length === 1 ? qsTr("This package will be removed") : qsTr("These %1 packages will be removed").arg(removal.names.length)
        ListView {
            id: nameList
            x: 8
            width: parent.width - 16
            height: Math.min(contentHeight, 220)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            model: removal.names
            WheelScroll { flickable: nameList }
            delegate: Text {
                required property string modelData
                width: ListView.view.width
                height: 26
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: modelData
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 13
            }
        }
    }
    TileGrid {
        visible: card.stage === "ready"
        FactTile {
            visible: card.job.needsPassword
            icon: Icons.lock
            title: qsTr("Needs your password")
            detail: qsTr("Once")
        }
        FactTile {
            visible: card.items.some(i => i.id === "orphans" && i.chosen)
            icon: Icons.shield
            title: card.job.takesPoints ? qsTr("Restore point first") : qsTr("No restore point")
            detail: card.job.takesPoints ? qsTr("So you can go back") : qsTr("This computer doesn't take them")
            tone: card.job.takesPoints ? theme.good : theme.warn
        }
    }

    // What the person unticked is still in the jar, and says so.
    Tile {
        objectName: "spaceKept"
        visible: card.stage === "done" && kept.count > 0
        title: qsTr("Still there, because you kept it")
        Repeater {
            id: kept
            model: card.stage === "done" ? card.offered.filter(item => !item.chosen) : []
            CardRow {
                required property var modelData
                swatch: card.hue(modelData)
                title: language.say(modelData.title)
                detail: language.say(modelData.detail)
                trailing: language.say(modelData.size)
                tone: theme.quiet
            }
        }
    }

    // What this never clears by itself: apps, and the person's own files.
    Tile {
        visible: card.stage === "ready" || card.stage === "nothing" || card.stage === "done"
        title: qsTr("More room elsewhere")
        CardRow {
            objectName: "spaceYours"
            visible: card.job.yoursKb > 0
            icon: Icons.apps
            title: qsTr("Your apps")
            detail: qsTr("Apps you added take %1. See which, biggest first.").arg(language.say(card.job.yoursSize))
            opens: true
            onClicked: helpers.openChore("apps")
        }
        CardRow {
            objectName: "spaceTidy"
            icon: Icons.tidy
            title: qsTr("Tidy up Downloads")
            detail: qsTr("Old downloads and copies, to the Trash")
            opens: true
            onClicked: helpers.openChore("tidy")
        }
    }
    LogTile {
        body: card.stage === "done" || card.stage === "failed" ? card.job.log : ""
    }
}
