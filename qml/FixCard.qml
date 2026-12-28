// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Fix a problem card: what has gone wrong, what a look saw, and one repair
// at a time with its way back, judged after it is made (src/app/FixProblem.h).
HelperPage {
    id: card
    objectName: "fixCard"
    readonly property var job: helpers.fix
    readonly property string stage: card.job.stage
    readonly property var repair: card.job.repair
    readonly property bool offered: card.repair.key !== undefined
    readonly property var next: card.job.others.length > 0 ? card.job.others[0] : null
    readonly property string verdict: card.job.verdict
    readonly property bool looking: card.stage === "reading" || card.stage === "looking"
    readonly property bool making: card.stage === "running" || card.stage === "undoing"
    readonly property bool helped: card.verdict === "helped" || card.verdict === "ask"

    readonly property var signs: ({ sound: Icons.volume, network: Icons.wifi, bluetooth: Icons.bluetooth, printing: Icons.printer, screens: Icons.monitor,
                                    desktop: Icons.appWindow, cards: Icons.cards, files: Icons.search, updates: Icons.refresh, apps: Icons.box, part: Icons.cog, starts: Icons.power })
    readonly property var seenSigns: ({ volume: Icons.volume, output: Icons.monitor, system: Icons.sliders, service: Icons.sliders, adapter: Icons.microchip,
                                        internet: Icons.globe, bluetooth: Icons.bluetooth, printer: Icons.printer, waiting: Icons.file, screen: Icons.monitor,
                                        shell: Icons.appWindow, windows: Icons.layers, portal: Icons.folder, index: Icons.search, files: Icons.folder,
                                        cards: Icons.cards, fit: Icons.layers, clock: Icons.watch, lock: Icons.refresh, servers: Icons.globe, own: Icons.box, all: Icons.box,
                                        version: Icons.box, gone: Icons.power, settings: Icons.sliders, before: Icons.history })

    headingName: "fixHeading"
    heading: card.job.heading
    sub: card.job.sub
    working: card.looking || card.making

    // The first sentence of what a repair does, for a row that offers it.
    function brief(words) { return words.split(". ")[0].replace(/\.$/, "") + "." }

    buttons: {
        const close = { name: "fixClose", text: "Close" }, back = { name: "fixBack", text: "Back" }
        const start = { name: "fixHome", text: "Back to the start" }
        const make = { name: "fixMake", text: card.repair.title || "", main: true }
        const another = card.next ? { name: "fixNext", text: "Try the next one", main: true } : { name: "fixSpent", text: "Something else", main: true }
        switch (card.stage) {
        case "home": return [close]
        case "parts": case "reading": case "looking": return [back]
        case "found": return card.offered ? [make, back] : [back, close]
        case "next": return [make, back]
        case "undone": case "spent": return [start, close]
        case "done":
            if (card.job.noPoint)
                return [{ name: "fixWithout", text: "Go on without one", main: true }, start]
            if (card.verdict === "stopped")
                return [start, close]
            if (!card.helped)
                return [another].concat(card.job.canUndo ? [{ name: "fixUndo", text: "Undo" }] : []).concat([close])
            return [{ name: "fixClose", text: card.verdict === "ask" ? "It works" : "Done", main: true }].concat(card.job.canUndo ? [{ name: "fixUndo", text: "Undo" }] : [])
        }
        return []
    }
    onActed: name => {
        switch (name) {
        case "fixClose": return card.job.close()
        case "fixMake": return card.job.make()
        case "fixWithout": return card.job.make(true)
        case "fixUndo": return card.job.undo()
        case "fixNext": return card.job.choose(card.next.key)
        case "fixSpent": return card.job.giveUp()
        // From an app picked out of the list, back to the list.
        case "fixBack": return card.job.back()
        case "fixHome": return card.job.home()
        }
    }
    Keys.onEscapePressed: event => {
        event.accepted = card.stage !== "home" && !card.making
        if (event.accepted)
            card.job.back()
    }

    property string hovered: ""
    // As words, so the picture isn't drawn again each time the job says something.
    readonly property string kinds: card.job.areas.map(kind => kind.id).join(" ")
    picture: FixPicture {
        clock: card.clock
        kinds: card.kinds.split(" ")
        // What starts at sign-in is an app that is gone.
        picked: card.stage === "home" ? "" : card.job.area === "starts" ? "apps" : card.job.area
        well: card.stage === "done" ? card.helped : (card.stage === "found" || card.stage === "next") && card.job.fine
        mending: card.stage === "running"
        hovered: card.hovered
        onChosen: kind => {
            if (!card.making && !(card.stage !== "home" && kind === card.job.area))
                card.job.pick(kind)
        }
    }

    // What has gone wrong.
    Tile {
        objectName: "fixKinds"
        visible: card.stage === "home"
        TileGrid {
            least: 264
            Repeater {
                model: card.stage === "home" ? card.job.areas : []
                GridCell {
                    id: kindCell
                    required property var modelData
                    objectName: "fix-" + modelData.id
                    icon: card.signs[modelData.id]
                    title: modelData.title
                    detail: modelData.detail
                    acts: true
                    onClicked: card.job.pick(modelData.id)
                    HoverHandler { onHoveredChanged: card.hovered = hovered ? kindCell.modelData.id : card.hovered === kindCell.modelData.id ? "" : card.hovered }
                }
            }
            GridCell {
                objectName: "fix-words"
                visible: card.job.search
                icon: Icons.chat
                title: "Something else"
                detail: "Say it in your own words"
                acts: true
                onClicked: card.job.say()
            }
        }
    }

    Tile {
        objectName: "fixParts"
        visible: card.stage === "parts" && card.job.parts.length > 0
        title: "Changed lately"
        TileGrid {
            least: 300
            Repeater {
                model: card.stage === "parts" ? card.job.parts : []
                GridCell {
                    required property var modelData
                    objectName: "part-" + modelData.package
                    icon: Icons.box
                    appIcon: modelData.icon === "" ? "" : "image://appicon/" + modelData.icon
                    title: modelData.title
                    detail: modelData.detail
                    acts: true
                    onClicked: card.job.pickPart(modelData.package)
                }
            }
        }
    }

    LookingTile {
        visible: card.looking
        rows: 3
    }

    // What the repair does, how it goes back, and whether it asks.
    TileGrid {
        objectName: "fixFacts"
        visible: card.offered && (card.stage === "found" || card.stage === "next" || card.stage === "running")
        least: 260
        FactTile {
            icon: Icons.wrench
            title: "What it does"
            detail: card.repair.does || ""
        }
        FactTile {
            icon: card.repair.oneWay ? Icons.alert : Icons.undo
            tone: card.repair.oneWay ? theme.warn : theme.quiet
            title: card.repair.oneWay ? "No way back" : "The way back"
            detail: card.repair.back || ""
        }
        FactTile {
            icon: card.repair.password ? Icons.lock : Icons.check
            title: card.repair.password ? "Needs your password" : "No password"
            detail: card.repair.password ? "Once, in the system's own window." : "It is a setting of your own."
        }
    }

    // Do they hear it, does it open; and the next one where it doesn't.
    Tile {
        objectName: "fixAttempt"
        visible: card.stage === "done" && card.helped && (card.job.attempt.title !== undefined || card.verdict === "ask")
        title: card.job.attempt.title || "Does it look right now?"
        TileGrid {
            least: 340
            GridCell {
                objectName: "fixTry"
                visible: card.job.attempt.title !== undefined
                icon: Icons.play
                title: "Try it"
                detail: card.job.attempt.detail || ""
                button: card.job.attempt.button || ""
                onClicked: card.job.tryIt()
            }
            GridCell {
                objectName: "fixStill"
                icon: Icons.circleX
                title: "Still wrong?"
                detail: card.next ? "Next to try: " + card.next.title : "There are other ways to go on."
                button: card.next ? "Try the next" : "Show them"
                onClicked: card.next ? card.job.choose(card.next.key) : card.job.giveUp()
            }
        }
    }

    Tile {
        objectName: "fixSeen"
        visible: card.job.seen.length > 0 && (card.stage === "found" || (card.stage === "done" && !card.helped))
        title: card.stage === "done" ? "What " + productName + " sees now" : "What " + productName + " found"
        TileGrid {
            least: 264
            Repeater {
                model: card.stage === "found" || card.stage === "done" ? card.job.seen : []
                GridCell {
                    required property var modelData
                    icon: card.seenSigns[modelData.id] || Icons.check
                    standing: modelData.state
                    title: modelData.title
                    detail: modelData.detail
                }
            }
        }
    }

    Tile {
        objectName: "fixOthers"
        visible: card.job.others.length > 0 && (card.stage === "found" || card.stage === "next" || card.stage === "undone" || (card.stage === "done" && (!card.helped || card.job.area === "starts")))
        // There, each is another thing that is gone, not another way.
        title: card.job.area === "starts" ? "The others" : card.stage === "done" ? "Next to try" : "If that isn't it"
        TileGrid {
            least: 300
            Repeater {
                model: card.job.others
                GridCell {
                    required property var modelData
                    objectName: "other-" + modelData.key
                    icon: Icons.wrench
                    title: modelData.title
                    detail: card.brief(modelData.does)
                    opens: true
                    onClicked: card.job.choose(modelData.key)
                }
            }
        }
    }

    // Where a repair doesn't reach.
    Tile {
        objectName: "fixWays"
        visible: card.stage === "spent" || (card.stage === "found" && !card.offered) || (card.stage === "parts" && card.job.parts.length === 0)
        title: "Where to go from here"
        TileGrid {
            least: 300
            GridCell {
                icon: Icons.undo
                title: "What changed"
                detail: "Undo the last thing that changed"
                opens: true
                onClicked: helpers.openChore("changes")
            }
            GridCell {
                visible: card.job.takesPoints
                icon: Icons.history
                title: "Restore points"
                detail: "Go back to a day when it worked"
                opens: true
                onClicked: helpers.openChore("restore")
            }
            GridCell {
                visible: card.job.search
                icon: Icons.chat
                title: "Ask"
                detail: "Say what happens, in your own words"
                opens: true
                onClicked: card.job.say()
            }
            GridCell {
                visible: helpers.report.here
                icon: Icons.file
                title: "Report a problem"
                detail: "What this computer knows, for you to read and send"
                opens: true
                onClicked: helpers.openChore("report")
            }
        }
    }

    // It can be put back later as well.
    CardRow {
        objectName: "fixKept"
        visible: card.stage === "done" && card.job.recorded
        icon: Icons.history
        title: "This is in What changed"
        detail: card.job.canUndo ? "With its way back, for as long as you want it." : "So you can see later what was done, and when."
        opens: true
        onClicked: helpers.openChore("changes")
    }
}
