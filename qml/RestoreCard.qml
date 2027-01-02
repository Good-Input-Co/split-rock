// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Restore points card: each restore point as what was about to happen,
// and the way back to one through the computer's own startup menu
// (src/app/RestorePoints.h).
HelperPage {
    id: card
    objectName: "restoreCard"
    readonly property var job: helpers.restore
    readonly property string stage: card.job.stage
    readonly property var points: card.job.points
    readonly property var chosen: card.job.chosen
    property bool all: false
    readonly property int kept: card.job.kept
    readonly property bool limineKeeps: card.job.keepTool === "limine-snapper-restore"
    readonly property string keepName: card.limineKeeps ? qsTr("Limine's restore tool") : card.job.keepTool.indexOf("btrfs-assistant") === 0 ? "Btrfs Assistant" : card.job.keepTool
    readonly property bool stopped: card.job.pointsState !== "" && (card.stage === "ready" || card.stage === "nothing" || card.stage === "denied")

    // "today, 10:42", as a sentence has it.
    function within(when) {
        return language.say(when.replace(/^(Today|Yesterday)/, w => w.toLowerCase()))
    }
    function iconFor(kind) {
        return ({ update: Icons.refresh, install: Icons.download, remove: Icons.trash, timeline: Icons.history,
                  boot: Icons.power })[kind] || Icons.shield
    }

    headingName: "restoreHeading"
    heading: {
        switch (card.stage) {
        case "looking": return qsTr("Looking at restore points")
        case "nothing": return card.job.configured ? qsTr("No restore points yet") : qsTr("This computer doesn't take restore points")
        case "denied": return qsTr("Seeing them needs your password")
        case "chosen": return (card.job.steps.length > 0 || card.job.keepTool !== "" ? qsTr("Going back to %1") : qsTr("Restore point from %1"))
                              .arg(card.within(card.chosen.when))
        case "booted": return qsTr("You're running restore point %1").arg(card.job.bootedFrom)
        case "keeping": return qsTr("Keeping restore point %1").arg(card.job.bootedFrom)
        case "kept": return qsTr("Restore point %1 is kept").arg(card.job.bootedFrom)
        case "confirmClear": return qsTr("Clear %1 older restore points?").arg(card.job.deletingCount)
        case "confirmDelete": return qsTr("Delete this restore point?")
        case "deleting": return card.job.deletingCount === 1 ? qsTr("Deleting the restore point") : qsTr("Deleting %1 restore points").arg(card.job.deletingCount)
        }
        return card.points.length === 1 ? qsTr("1 restore point") : qsTr("%1 restore points").arg(card.points.length)
    }
    sub: {
        switch (card.stage) {
        case "looking": return qsTr("Each is how the system was just before a change.")
        case "nothing": return card.job.note !== "" ? language.say(card.job.note) : card.stopped ? qsTr("One is taken before each update and install, when they work.") : card.job.configured ? qsTr("One is taken before each update and install.")
                                                   : qsTr("This computer isn't set up to take them.")
        case "denied": return card.job.notShown !== "" ? language.say(card.job.notShown) : qsTr("It only reads the list; nothing changes.")
        case "chosen": return (card.job.note !== "" ? language.say(card.job.note) + " " : "") + language.say(card.chosen.what) + "."
                              + (card.job.homeSeparate ? " " + qsTr("Your own files stay as they are now.") : "")
        case "booted": return card.job.keepFailed ? language.say(card.job.note)
                                                      : card.job.note !== "" ? language.say(card.job.note) + " " + qsTr("Restarting normally comes back to how it was.")
                                                                             : qsTr("Nothing is kept yet. Restarting normally comes back to how it was.")
        case "keeping": return qsTr("It asks for your password, then takes a minute or so. Leave the computer on.")
        case "kept": return (card.job.note !== "" ? language.say(card.job.note) + " " : "")
                            + qsTr("Restart to finish. The system as it was stays in the list as a restore point, in case you want it back.")
        case "confirmClear": return qsTr("The newest %1 stay, so you can still go back to before the last change.").arg(card.kept)
                                    + " " + qsTr("You can't go back to the cleared ones afterwards.")
        case "confirmDelete": return language.say(card.chosen.what) + ", " + card.within(card.chosen.when)
                                     + ". " + qsTr("You can't go back to it afterwards.")
        case "deleting": return qsTr("The space comes back as it goes. You can keep working.")
        }
        return (card.job.note !== "" ? language.say(card.job.note) + " " : "") + (card.points.length === 1
            ? qsTr("It's how the system was just before a change. Pick it to go back to it.")
            : qsTr("Each is how the system was just before a change. Pick one to go back to it."))
    }
    working: card.stage === "looking" || card.stage === "deleting" || card.stage === "keeping" || card.job.pointsState === "repairing"
    buttons: {
        if (card.working)
            return []
        const close = { name: "restoreClose", text: qsTr("Close") }, back = { name: "restoreBack", text: qsTr("Back") }
        const restart = { name: "restoreRestart", text: qsTr("Restart now"), main: true, restarts: true }
        const keep = { name: card.stage === "booted" && card.limineKeeps && !card.job.keepFailed ? "restoreKeep" : "restoreKeepTool",
                       text: card.stage === "booted" && !card.job.keepFailed ? qsTr("Keep this") : qsTr("Open %1").arg(card.keepName), main: true }
        switch (card.stage) {
        case "denied": return [{ name: "restoreShow", text: qsTr("Show them"), main: true }, close]
        case "chosen": return card.job.steps.length > 0 ? [restart, back] : card.job.keepTool !== "" ? [keep, back] : [back, close]
        case "booted": return (card.job.keepTool !== "" ? [keep] : []).concat([{ name: "restoreNormally", text: qsTr("Restart normally"), restarts: true }, close])
        case "kept": return [restart, { name: "restoreClose", text: qsTr("Later") }]
        case "confirmClear":
        case "confirmDelete": return [{ name: "restoreConfirmDelete", text: card.stage === "confirmClear" ? qsTr("Clear them") : qsTr("Delete it"), main: true },
                                      { name: "restoreCancelDelete", text: card.stage === "confirmClear" ? qsTr("Keep them") : qsTr("Keep it") }]
        }
        return (card.stopped ? repair.buttons : []).concat([close])
    }
    onActed: name => {
        switch (name) {
        case "restoreShow": return card.job.checkAsAdmin()
        case "restoreRestart":
        case "restoreNormally": return card.job.restart()
        case "restoreKeep": return card.job.keepThis()
        case "restoreKeepTool": return card.job.openKeepTool()
        case "restoreBack": return card.job.back()
        case "restoreConfirmDelete": return card.job.confirmDelete()
        case "restoreCancelDelete": return card.job.cancelDelete()
        case "restoreClose": return card.job.close()
        }
        repair.act(name)
    }

    // Each a photograph on the line, with the newest at its end.
    picture: RestorePicture {
        clock: card.clock
        points: card.stage === "looking" || card.stage === "denied" ? [] : card.points.map(point => ({ number: point.number, date: point.date.toLocaleDateString(Qt.locale(), qsTr("MMM d", "how a day is written")) }))
        picked: card.stage === "chosen" || card.stage === "confirmDelete" ? card.chosen.number : ["booted", "keeping", "kept"].includes(card.stage) ? card.job.bootedFrom : -1
        onPointPicked: number => {
            if (card.stage === "ready" || card.stage === "chosen")
                card.job.choose(number)
        }
    }

    // The last one couldn't be taken, or the next can't be.
    NoteTile {
        objectName: "restoreStopped"
        visible: card.stopped && card.job.pointsState === "failed"
        tone: theme.warn
        text: qsTr("The last restore point couldn't be taken. Updates and installs stop before changing anything until they're repaired.")
    }
    RestorePointChoice {
        id: repair
        job: card.job
        waiting: false
        points: card.stopped ? card.job.pointsState : ""
    }

    LookingTile {
        visible: card.stage === "looking"
        rows: 6
    }
    Tile {
        objectName: "restorePoints"
        visible: card.stage === "ready"
        title: qsTr("Newest first")
        TileGrid {
            id: wall
            readonly property var shown: card.stage !== "ready" ? [] : card.all ? card.points : card.points.slice(0, 6)
            least: 176
            // One or two don't stretch to fill the row, which would cut the
            // photograph to a strip.
            width: Math.min(parent.width, 348 * shown.length - 8)
            Repeater {
                model: wall.shown
                PhotoTile {
                    required property var modelData
                    objectName: "restore-" + modelData.number
                    clock: card.clock
                    number: modelData.number
                    title: language.say(modelData.what)
                    detail: language.say(modelData.when) + "\n" + (modelData.own ? productName : qsTr("Automatic")) + " · " + qsTr("number %1").arg(modelData.number)
                    onClicked: card.job.choose(modelData.number)
                }
            }
        }
        CardRow {
            visible: card.points.length > 6
            icon: Icons.history
            title: card.all ? qsTr("Show the newest 6") : qsTr("Show %1 more").arg(card.points.length - 6)
            opens: true
            onClicked: card.all = !card.all
        }
    }

    // The way back, step by step.
    StepTile {
        visible: card.stage === "chosen" && card.job.steps.length > 0
        title: qsTr("What happens")
        steps: card.stage === "chosen" ? card.job.steps.map(step => language.say(step)) : []
    }
    Tile {
        visible: card.stage === "chosen" || card.stage === "confirmDelete" || (card.stage === "deleting" && card.chosen.number > 0)
        title: qsTr("This one")
        CardRow {
            objectName: "restoreDelete"
            icon: card.iconFor(card.chosen.kind)
            title: language.say(card.chosen.what || "")
            detail: card.chosen.what ? language.say(card.chosen.when) + " · " + (card.chosen.own ? productName : qsTr("Automatic")) + " · " + qsTr("number %1").arg(card.chosen.number) : ""
            button: card.stage === "chosen" && card.chosen.number !== card.job.bootedFrom ? qsTr("Delete") : ""
            onClicked: card.job.askDelete()
        }
    }

    NoteTile {
        visible: card.stage === "chosen" && card.job.steps.length === 0
        tone: theme.warn
        text: qsTr("This computer's startup menu doesn't list restore points, so there's no safe way back from here.")
              + (card.job.keepTool !== "" ? " " + qsTr("%1 can put one back.").arg(card.keepName) : "")
    }

    NoteTile {
        visible: card.stage === "booted"
        tone: theme.accent
        text: card.limineKeeps ? (card.job.keepFailed ? qsTr("Limine's restore tool opens in a window of its own and asks a few questions.") : qsTr("If everything is right, press Keep this. It asks for your password, puts this one back for good, and then the computer restarts when you say so."))
            : card.job.keepTool !== "" ? qsTr("If everything is right, keep it with %1, the computer's own tool for it.").arg(card.keepName)
                                       : qsTr("To keep it, restart normally, then put back number %1 with Btrfs Assistant. Install an app can add it.").arg(card.job.bootedFrom)
    }

    StepTile {
        visible: card.stage === "nothing" && card.job.configured && !card.stopped
        title: qsTr("When there is one")
        steps: [qsTr("It appears here with what was about to change."), qsTr("Pick it to go back to how the system was."), qsTr("Look around first: nothing is kept until you say so.")]
    }

    Tile {
        visible: card.stage === "ready" && card.job.olderCount > 0
        title: qsTr("Clear out")
        CardRow {
            objectName: "restoreClearOlder"
            icon: Icons.trash
            title: card.job.olderCount === 1 ? qsTr("1 older one") : qsTr("%1 older ones").arg(card.job.olderCount)
            detail: qsTr("The newest %1 always stay. Needs your password.").arg(card.kept)
            button: qsTr("Clear")
            onClicked: card.job.askClearOlder()
        }
    }
    Tile {
        visible: card.stage === "deleting" && !(card.chosen.number > 0)
        title: qsTr("Clearing out")
        CardRow {
            icon: Icons.trash
            title: qsTr("%1 older ones").arg(card.job.deletingCount)
            detail: qsTr("The newest %1 stay.").arg(card.kept)
        }
    }
    // Whose they are, and that nobody needs to tidy them away.
    NoteTile {
        visible: card.stage === "ready"
        text: {
            const own = card.job.ownCount
            const whose = own === card.points.length ? (own === 1 ? qsTr("%1 took it before a change it made.") : qsTr("%1 took each one before a change it made.")).arg(productName)
                        : own === 0 ? qsTr("The system takes one by itself before every install, removal and update.")
                        : qsTr("%1 took %2, before changes it made; the system takes the rest by itself before every install, removal and update.").arg(productName).arg(own)
            return whose + (card.job.keeping !== "" ? " " + language.say(card.job.keeping) : "")
        }
    }
    TileGrid {
        visible: card.stage === "confirmClear" || card.stage === "confirmDelete"
        FactTile {
            icon: Icons.lock
            title: qsTr("Needs your password")
            detail: qsTr("Once")
        }
        FactTile {
            icon: Icons.file
            title: qsTr("Your files stay")
            detail: qsTr("Restore points hold the system")
        }
    }
}
