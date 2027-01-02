// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Health check card: each part of the computer as good, worth a look or a
// problem, with the card that helps, or the problem described for someone to
// help with (src/app/HealthCheck.h).
HelperPage {
    id: card
    objectName: "healthCard"
    readonly property var job: helpers.health
    readonly property string stage: card.job.stage
    readonly property var items: card.job.items
    readonly property bool done: card.stage === "done"
    readonly property var signs: ({ services: Icons.sliders, updates: Icons.refresh, restore: Icons.history, space: Icons.drive, drive: Icons.drive,
                                    battery: Icons.bolt, settings: Icons.file, crashes: Icons.bug, pkgcache: Icons.box, restart: Icons.power,
                                    packages: Icons.apps, security: Icons.shield, backup: Icons.backup, downloads: Icons.download })

    // The row whose description was copied last, to say so for a moment.
    property string copied: ""

    function act(item) {
        if (item.action === "ask") {
            clipboard.text = card.job.helpText(item.question)
            clipboard.selectAll()
            clipboard.copy()
            card.copied = item.id
            copiedFor.restart()
        } else if (item.action === "restart") {
            card.job.restart()
        } else if (item.action === "start-off") {
            card.job.turnOff(item.question)
        } else if (item.action === "downloads") {
            card.job.openDownloads()
        } else if (item.action !== "") {
            helpers.openChore(item.action)
        }
    }

    headingName: "healthHeading"
    heading: card.stage === "turning" ? qsTr("Turning it off")
           : !card.done ? qsTr("Checking this computer")
           : card.job.attention === 0 ? qsTr("All good")
           : card.job.attention === 1 ? qsTr("1 thing to look at") : qsTr("%1 things to look at").arg(card.job.attention)
    sub: card.stage === "turning" ? qsTr("The entry itself is kept.")
       : !card.done ? qsTr("It only reads; nothing changes.")
       : (card.job.said !== "" ? language.say(card.job.said) + " " : "") + qsTr("Checked %1.").arg(language.say(card.job.lastChecked.toLowerCase())) + (card.job.watched ? " " + qsTr("It runs by itself once a week.") : "")
    working: !card.done
    buttons: card.done ? [{ name: "healthAgain", text: qsTr("Check again"), main: card.job.attention === 0 }, { name: "healthClose", text: qsTr("Close") }] : []
    onActed: name => name === "healthAgain" ? card.job.check() : card.job.close()

    // A leaf for each thing read. The plant has ten; where there are more,
    // the ones that need a look keep theirs.
    picture: HealthPicture {
        clock: card.clock
        reading: !card.done
        leaves: {
            let all = card.items.map(item => item.state === "good" || item.state === "none")
            while (all.length > 10 && all.lastIndexOf(true) >= 0)
                all.splice(all.lastIndexOf(true), 1)
            return all.slice(0, 10)
        }
    }

    // The clipboard, through an edit nobody sees.
    TextEdit {
        id: clipboard
        visible: false
    }
    Timer {
        id: copiedFor
        interval: 2500
        onTriggered: card.copied = ""
    }

    LookingTile {
        visible: card.stage === "looking"
        rows: 6
    }

    component Finding: GridCell {
        required property var modelData
        objectName: "health-" + modelData.id
        // A finding no card can fix is copied, to ask someone about.
        readonly property bool asks: modelData.action === "ask" && modelData.question !== ""
        readonly property bool canAct: modelData.action !== "" && modelData.action !== "ask"
        icon: card.signs[modelData.id] || (modelData.state === "good" ? Icons.check : Icons.alert)
        standing: modelData.state
        title: language.say(modelData.title)
        detail: language.say(modelData.detail)
        // Nothing here puts it right, so it can be left as it is: "Got it"
        // first, and its other way under it.
        readonly property bool leaves: modelData.mark !== "" && !modelData.seen && modelData.state !== "good"
        readonly property string way: asks ? (card.copied === modelData.id ? qsTr("Copied") : qsTr("Copy for help")) : canAct ? language.say(modelData.actionLabel) : ""
        button: modelData.seen ? qsTr("Undo") : leaves ? qsTr("Got it") : way
        buttonQuiet: modelData.seen || (asks && !leaves)
        second: leaves ? way : ""
        secondWidest: asks ? qsTr("Copy for help") : way
        onClicked: modelData.seen ? card.job.unsee(modelData.id) : leaves ? card.job.see(modelData.id) : card.act(modelData)
        onSecondClicked: card.act(modelData)
    }
    Tile {
        objectName: "healthItems"
        visible: card.done && worse.count > 0
        title: qsTr("Worth a look")
        TileGrid {
            least: 420
            Repeater {
                id: worse
                model: card.done ? card.items.filter(item => item.state === "bad" || item.state === "warn") : []
                Finding { }
            }
        }
    }
    Tile {
        visible: card.done && fine.count > 0
        title: worse.count > 0 ? qsTr("Everything else is fine") : qsTr("Everything is fine")
        TileGrid {
            least: 440
            Repeater {
                id: fine
                model: card.done ? card.items.filter(item => item.state !== "bad" && item.state !== "warn") : []
                Finding { }
            }
        }
    }

    // What the check can't see: the person's own words, with what it knows.
    CardRow {
        objectName: "healthReport"
        visible: card.done && helpers.report.here
        icon: Icons.file
        title: qsTr("Something else wrong?")
        detail: qsTr("Report a problem writes down what this computer knows, for you to read and send.")
        opens: true
        onClicked: helpers.openChore("report")
    }
}
