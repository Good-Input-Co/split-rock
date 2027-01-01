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
    readonly property string keepName: card.limineKeeps ? "Limine's restore tool" : card.job.keepTool.indexOf("btrfs-assistant") === 0 ? "Btrfs Assistant" : card.job.keepTool
    readonly property bool stopped: card.job.pointsState !== "" && (card.stage === "ready" || card.stage === "nothing" || card.stage === "denied")

    function iconFor(kind) {
        return ({ update: Icons.refresh, install: Icons.download, remove: Icons.trash, timeline: Icons.history,
                  boot: Icons.power })[kind] || Icons.shield
    }

    headingName: "restoreHeading"
    heading: {
        switch (card.stage) {
        case "looking": return "Looking at restore points"
        case "nothing": return card.job.configured ? "No restore points yet" : "This computer doesn't take restore points"
        case "unreadable": return "Restore points can't be read right now"
        case "returns": return "A restart goes back to before the update"
        case "denied": return "Seeing them needs your password"
        case "chosen": return (card.job.steps.length > 0 || card.job.keepTool !== "" ? "Going back to " : "Restore point from ")
                              + card.chosen.when.replace(/^(Today|Yesterday)/, w => w.toLowerCase())
        case "booted": return "You're running restore point " + card.job.bootedFrom
        case "keeping": return "Keeping restore point " + card.job.bootedFrom
        case "kept": return "Restore point " + card.job.bootedFrom + " is kept"
        case "confirmClear": return "Clear " + card.job.deletingCount + " older restore points?"
        case "confirmDelete": return "Delete this restore point?"
        case "deleting": return card.job.deletingCount === 1 ? "Deleting the restore point" : "Deleting " + card.job.deletingCount + " restore points"
        }
        return card.points.length === 1 ? "1 restore point" : card.points.length + " restore points"
    }
    sub: {
        switch (card.stage) {
        case "looking": return "Each is how the system was just before a change."
        case "nothing": return card.job.note !== "" ? card.job.note : card.stopped ? "One is taken before each update and install, when they work." : card.job.configured ? "One is taken before each update and install."
                                                   : "This computer isn't set up to take them."
        case "unreadable": return "The program that lists them doesn't work. That doesn't mean there are none."
        case "returns": return "The last update was cut off and left part of the system half changed. Your files are safe."
        case "denied": return card.job.notShown !== "" ? card.job.notShown : "It only reads the list; nothing changes."
        case "chosen": return (card.job.note !== "" ? card.job.note + " " : "") + card.chosen.what + "."
                              + (card.job.homeSeparate ? " Your own files stay as they are now." : "")
        case "booted": return card.job.returns > 0 ? (card.job.note !== "" ? card.job.note + " " : "")
                                  + (card.job.returns === card.job.bootedFrom ? "It's how the system was just before the update that was cut off. The computer starts here until you keep it."
                                                                             : "Nothing is kept yet. A restart goes to number " + card.job.returns + ", from just before the update that was cut off.")
                              : card.job.keepFailed ? card.job.note : (card.job.note !== "" ? card.job.note : "Nothing is kept yet.") + " Restarting normally comes back to how it was."
        case "keeping": return "It asks for your password, then takes a minute or so. Leave the computer on."
        case "kept": return (card.job.note !== "" ? card.job.note + " " : "") + "Restart to finish. The system as it was stays in the list as a restore point, in case you want it back."
        case "confirmClear": return "The newest " + card.kept + " stay, so you can still go back to before the last change. "
                                    + "You can't go back to the cleared ones afterwards."
        case "confirmDelete": return card.chosen.what + ", " + card.chosen.when.replace(/^(Today|Yesterday)/, w => w.toLowerCase())
                                     + ". You can't go back to it afterwards."
        case "deleting": return "The space comes back as it goes. You can keep working."
        }
        return (card.job.note !== "" ? card.job.note + " " : "") + (card.points.length === 1
            ? "It's how the system was just before a change. Pick it to go back to it."
            : "Each is how the system was just before a change. Pick one to go back to it.")
    }
    working: card.stage === "looking" || card.stage === "deleting" || card.stage === "keeping" || card.job.pointsState === "repairing"
    buttons: {
        if (card.working)
            return []
        const close = { name: "restoreClose", text: "Close" }, back = { name: "restoreBack", text: "Back" }
        const restart = { name: "restoreRestart", text: "Restart now", main: true, restarts: true }
        const keep = { name: card.stage === "booted" && card.limineKeeps && !card.job.keepFailed ? "restoreKeep" : "restoreKeepTool",
                       text: card.stage === "booted" && !card.job.keepFailed ? "Keep this" : "Open " + card.keepName, main: true }
        switch (card.stage) {
        case "unreadable": return [{ name: "restoreAgain", text: "Try again", main: true }, close]
        case "returns": return [restart].concat(card.points.length > 0 ? [{ name: "restoreAll", text: "See them all" }] : [], [close])
        case "denied": return [{ name: "restoreShow", text: "Show them", main: true }, close]
        case "chosen": return card.job.starts ? [{ name: "restoreStart", text: "Start it", main: true }, back] : card.job.steps.length > 0 ? [restart, back] : card.job.keepTool !== "" ? [keep, back] : [back, close]
        case "booted": return (card.job.keepTool !== "" ? [keep] : []).concat(card.job.returns > 0 ? [] : [{ name: "restoreNormally", text: "Restart normally", restarts: true }], [close])
        case "kept": return [restart, { name: "restoreClose", text: "Later" }]
        case "confirmClear":
        case "confirmDelete": return [{ name: "restoreConfirmDelete", text: card.stage === "confirmClear" ? "Clear them" : "Delete it", main: true },
                                      { name: "restoreCancelDelete", text: card.stage === "confirmClear" ? "Keep them" : "Keep it" }]
        }
        return (card.stopped ? repair.buttons : []).concat([close])
    }
    onActed: name => {
        switch (name) {
        case "restoreAgain": return card.job.check()
        case "restoreAll": return card.job.showAll()
        case "restoreShow": return card.job.checkAsAdmin()
        case "restoreRestart":
        case "restoreNormally": return card.job.restart()
        case "restoreStart": return card.job.startIt()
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
        points: card.stage === "looking" || card.stage === "denied" || card.stage === "unreadable" ? [] : card.points.map(point => ({ number: point.number, date: Qt.formatDate(point.date, "MMM d") }))
        picked: card.stage === "chosen" || card.stage === "confirmDelete" ? card.chosen.number : card.stage === "returns" ? card.job.returns : ["booted", "keeping", "kept"].includes(card.stage) ? card.job.bootedFrom : -1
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
        text: "The last restore point couldn't be taken. Updates and installs stop before changing anything until they're repaired."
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
        title: "Newest first"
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
                    title: modelData.what
                    detail: modelData.when + "\n" + (modelData.own ? productName : "Automatic") + " · number " + modelData.number
                    onClicked: card.job.choose(modelData.number)
                }
            }
        }
        CardRow {
            visible: card.points.length > 6
            icon: Icons.history
            title: card.all ? "Show the newest 6" : "Show " + (card.points.length - 6) + " more"
            opens: true
            onClicked: card.all = !card.all
        }
    }

    // The way back, step by step.
    StepTile {
        visible: card.stage === "chosen" && card.job.steps.length > 0
        title: "What happens"
        steps: card.stage === "chosen" ? card.job.steps : []
    }
    Tile {
        visible: card.stage === "chosen" || card.stage === "confirmDelete" || (card.stage === "deleting" && card.chosen.number > 0)
        title: "This one"
        CardRow {
            objectName: "restoreDelete"
            icon: card.iconFor(card.chosen.kind)
            title: card.chosen.what || ""
            detail: card.chosen.what ? card.chosen.when + " · " + (card.chosen.own ? productName : "Automatic") + " · number " + card.chosen.number : ""
            button: card.stage === "chosen" && card.chosen.number !== card.job.bootedFrom ? "Delete" : ""
            onClicked: card.job.askDelete()
        }
    }

    NoteTile {
        visible: card.stage === "chosen" && card.job.steps.length === 0
        tone: theme.warn
        text: "This computer's startup menu doesn't list restore points, so there's no safe way back from here."
              + (card.job.keepTool !== "" ? " " + card.keepName + " can put one back." : "")
    }

    NoteTile {
        visible: card.stage === "booted"
        tone: theme.accent
        text: card.limineKeeps ? (card.job.keepFailed ? "Limine's restore tool opens in a window of its own and asks a few questions." : "If everything is right, press Keep this. It asks for your password, puts this one back for good, and then the computer restarts when you say so.")
            : card.job.keepTool !== "" ? "If everything is right, keep it with " + card.keepName + ", the computer's own tool for it."
                                       : "To keep it, restart normally, then put back number " + card.job.bootedFrom + " with Btrfs Assistant. Install an app can add it."
    }

    StepTile {
        visible: card.stage === "returns"
        title: "What to do"
        steps: ["Save anything you have open, then press Restart now.",
                "The computer starts from the restore point taken just before the update, number " + card.job.returns + ". If it doesn't, pick that one in the startup menu, under Restore points.",
                "Open Restore points, press Keep this, and restart once more.", "Open Update and update again."]
    }
    StepTile {
        visible: card.stage === "unreadable"
        title: "What to do"
        steps: ["Restart the computer, then open Restore points again."].concat(card.job.menu !== ""
                ? ["If they still can't be read, the startup menu lists them too: restart, open " + (card.job.menu === "limine" ? card.job.menuFolder : "the snapshots entry") + " there, and pick the one from before things went wrong."]
                : ["If they still can't be read, Health check says what else is wrong."])
    }
    StepTile {
        visible: card.stage === "nothing" && card.job.configured && !card.stopped
        title: "When there is one"
        steps: ["It appears here with what was about to change.", "Pick it to go back to how the system was.", "Look around first: nothing is kept until you say so."]
    }

    Tile {
        visible: card.stage === "ready" && card.job.olderCount > 0
        title: "Clear out"
        CardRow {
            objectName: "restoreClearOlder"
            icon: Icons.trash
            title: card.job.olderCount === 1 ? "1 older one" : card.job.olderCount + " older ones"
            detail: "The newest " + card.kept + " always stay. Needs your password."
            button: "Clear"
            onClicked: card.job.askClearOlder()
        }
    }
    Tile {
        visible: card.stage === "deleting" && !(card.chosen.number > 0)
        title: "Clearing out"
        CardRow {
            icon: Icons.trash
            title: card.job.deletingCount + " older ones"
            detail: "The newest " + card.kept + " stay."
        }
    }
    // Whose they are, and that nobody needs to tidy them away.
    NoteTile {
        visible: card.stage === "ready"
        text: {
            const own = card.job.ownCount
            const whose = own === card.points.length ? productName + " took " + (own === 1 ? "it" : "each one") + " before a change it made."
                        : own === 0 ? "The system takes one by itself before every install, removal and update."
                        : productName + " took " + own + ", before changes it made; the system takes the rest by itself before every install, removal and update."
            return whose + (card.job.keeping !== "" ? " " + card.job.keeping : "")
        }
    }
    TileGrid {
        visible: card.stage === "confirmClear" || card.stage === "confirmDelete"
        FactTile {
            icon: Icons.lock
            title: "Needs your password"
            detail: "Once"
        }
        FactTile {
            icon: Icons.file
            title: "Your files stay"
            detail: "Restore points hold the system"
        }
    }
}
