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
    heading: card.stage === "next" ? qsTr("%1?").arg(language.say(card.repair.title || "")) : language.say(card.job.heading)
    sub: language.say(card.job.sub)
    working: card.looking || card.making

    // The first sentence of what a repair does, for a row that offers it.
    function brief(words) { return words.split(". ")[0].replace(/\.$/, "") + "." }

    buttons: {
        const close = { name: "fixClose", text: qsTr("Close") }, back = { name: "fixBack", text: qsTr("Back") }
        const start = { name: "fixHome", text: qsTr("Back to the start") }
        const make = { name: "fixMake", text: language.say(card.repair.title || ""), main: true }
        const another = card.next ? { name: "fixNext", text: qsTr("Try the next one"), main: true } : { name: "fixSpent", text: qsTr("Something else"), main: true }
        switch (card.stage) {
        case "home": return [close]
        case "parts": case "reading": case "looking": return [back]
        case "found": return card.offered ? [make, back] : [back, close]
        case "next": return [make, back]
        case "undone": case "spent": return [start, close]
        case "done":
            if (card.job.noPoint)
                return [{ name: "fixWithout", text: qsTr("Go on without one"), main: true }, start]
            if (card.verdict === "stopped")
                return [start, close]
            if (!card.helped)
                return [another].concat(card.job.canUndo ? [{ name: "fixUndo", text: qsTr("Undo") }] : []).concat([close])
            return [{ name: "fixClose", text: card.verdict === "ask" ? qsTr("It works") : qsTr("Done"), main: true }].concat(card.job.canUndo ? [{ name: "fixUndo", text: qsTr("Undo") }] : [])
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
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
                    acts: true
                    onClicked: card.job.pick(modelData.id)
                    HoverHandler { onHoveredChanged: card.hovered = hovered ? kindCell.modelData.id : card.hovered === kindCell.modelData.id ? "" : card.hovered }
                }
            }
            GridCell {
                objectName: "fix-words"
                visible: card.job.search
                icon: Icons.chat
                title: qsTr("Something else")
                detail: qsTr("Say it in your own words")
                acts: true
                onClicked: card.job.say()
            }
        }
    }

    Tile {
        objectName: "fixParts"
        visible: card.stage === "parts" && card.job.parts.length > 0
        title: qsTr("Changed lately")
        TileGrid {
            least: 300
            Repeater {
                model: card.stage === "parts" ? card.job.parts : []
                GridCell {
                    required property var modelData
                    objectName: "part-" + modelData.package
                    icon: Icons.box
                    appIcon: modelData.icon === "" ? "" : "image://appicon/" + modelData.icon
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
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
            title: qsTr("What it does")
            detail: language.say(card.repair.does || "")
        }
        FactTile {
            icon: card.repair.oneWay ? Icons.alert : Icons.undo
            tone: card.repair.oneWay ? theme.warn : theme.quiet
            title: card.repair.oneWay ? qsTr("No way back") : qsTr("The way back")
            detail: language.say(card.repair.back || "")
        }
        FactTile {
            icon: card.repair.password ? Icons.lock : Icons.check
            title: card.repair.password ? qsTr("Needs your password") : qsTr("No password")
            detail: card.repair.password ? qsTr("Once, in the system's own window.") : qsTr("It is a setting of your own.")
        }
    }

    // Do they hear it, does it open; and the next one where it doesn't.
    Tile {
        objectName: "fixAttempt"
        visible: card.stage === "done" && card.helped && (card.job.attempt.title !== undefined || card.verdict === "ask")
        title: card.job.attempt.title !== undefined ? language.say(card.job.attempt.title) : qsTr("Does it look right now?")
        TileGrid {
            least: 340
            GridCell {
                objectName: "fixTry"
                visible: card.job.attempt.title !== undefined
                icon: Icons.play
                title: qsTr("Try it")
                detail: language.say(card.job.attempt.detail || "")
                button: language.say(card.job.attempt.button || "")
                onClicked: card.job.tryIt()
            }
            GridCell {
                objectName: "fixStill"
                icon: Icons.circleX
                title: qsTr("Still wrong?")
                detail: card.next ? qsTr("Next to try: %1").arg(language.say(card.next.title)) : qsTr("There are other ways to go on.")
                button: card.next ? qsTr("Try the next") : qsTr("Show them")
                onClicked: card.next ? card.job.choose(card.next.key) : card.job.giveUp()
            }
        }
    }

    Tile {
        objectName: "fixSeen"
        visible: card.job.seen.length > 0 && (card.stage === "found" || (card.stage === "done" && !card.helped))
        title: card.stage === "done" ? qsTr("What %1 sees now").arg(productName) : qsTr("What %1 found").arg(productName)
        TileGrid {
            least: 264
            Repeater {
                model: card.stage === "found" || card.stage === "done" ? card.job.seen : []
                GridCell {
                    required property var modelData
                    icon: card.seenSigns[modelData.id] || Icons.check
                    standing: modelData.state
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
                }
            }
        }
    }

    Tile {
        objectName: "fixOthers"
        visible: card.job.others.length > 0 && (card.stage === "found" || card.stage === "next" || card.stage === "undone" || (card.stage === "done" && (!card.helped || card.job.area === "starts")))
        // There, each is another thing that is gone, not another way.
        title: card.job.area === "starts" ? qsTr("The others") : card.stage === "done" ? qsTr("Next to try") : qsTr("If that isn't it")
        TileGrid {
            least: 300
            Repeater {
                model: card.job.others
                GridCell {
                    required property var modelData
                    objectName: "other-" + modelData.key
                    icon: Icons.wrench
                    title: language.say(modelData.title)
                    detail: language.say(card.brief(modelData.does))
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
        title: qsTr("Where to go from here")
        TileGrid {
            least: 300
            GridCell {
                icon: Icons.undo
                title: qsTr("What changed")
                detail: qsTr("Undo the last thing that changed")
                opens: true
                onClicked: helpers.openChore("changes")
            }
            GridCell {
                visible: card.job.takesPoints
                icon: Icons.history
                title: qsTr("Restore points")
                detail: qsTr("Go back to a day when it worked")
                opens: true
                onClicked: helpers.openChore("restore")
            }
            GridCell {
                visible: card.job.search
                icon: Icons.chat
                title: qsTr("Ask")
                detail: qsTr("Say what happens, in your own words")
                opens: true
                onClicked: card.job.say()
            }
            GridCell {
                visible: helpers.report.here
                icon: Icons.file
                title: qsTr("Report a problem")
                detail: qsTr("What this computer knows, for you to read and send")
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
        title: qsTr("This is in What changed")
        detail: card.job.canUndo ? qsTr("With its way back, for as long as you want it.") : qsTr("So you can see later what was done, and when.")
        opens: true
        onClicked: helpers.openChore("changes")
    }
}
