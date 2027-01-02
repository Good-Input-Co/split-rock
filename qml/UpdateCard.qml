// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Update card: what is waiting, then the update itself with its
// progress, then what needs the person afterwards (src/app/SystemUpdate.h).
HelperPage {
    id: card
    objectName: "updateCard"
    readonly property var job: helpers.update
    readonly property string stage: card.job.stage
    readonly property var plan: card.job.plan
    readonly property var result: card.job.result
    readonly property bool blocked: (plan.blockers || []).length > 0
    // The list is on the card while the person decides.
    readonly property bool reading: card.stage === "ready" || card.stage === "confirming"
    // And stays there while it installs, so there is always what is coming.
    readonly property bool listed: card.reading || card.stage === "updating" || (card.stage === "done" && !card.heldDone) || card.untouched
    // It failed before any package went in: all of it still waits.
    readonly property bool untouched: card.stage === "failed" && card.job.done === 0 && !card.carrying && !card.pointless
    // Only the system's own parts change: no app by name, no big piece.
    readonly property bool onlyParts: card.plan.system > 0 && (card.plan.named || []).length === 0
                                      && (card.plan.pieces || []).length === 0 && card.plan.apps === 0
    // Something installed holds part of the update back: what waits, and
    // what can go ahead now.
    readonly property var held: card.plan.held || ({})
    readonly property bool holding: card.reading && !!card.held.heading
    // Cut off with a package half changed: only a restore point finishes it.
    readonly property bool goBack: card.stage === "cutoff" && card.plan.halfway === true && card.plan.snapshots === true
    readonly property bool heldDone: card.stage === "done" && (card.result.heldBack || 0) > 0
    // The wait ended but the update goes on in the register: said calmly.
    readonly property bool carrying: card.stage === "failed" && card.job.carryingOn
    // Stopped before anything changed: no restore point could be taken.
    readonly property bool pointless: card.stage === "failed" && card.job.pointsState !== ""

    readonly property var apps: card.listed ? (card.plan.named || []).concat(card.plan.appRows || []) : []
    // What is in already: each package as the system says so, the Flathub apps
    // once they all are. After a finished update, everything it installed.
    function arrived(field, name) {
        if (card.stage === "done")
            return true
        const mine = card.stage === "updating" ? (card.plan.list || []).filter(p => p[field] === name) : []
        return mine.length > 0 && mine.every(p => card.job.arrived.indexOf(p.name) >= 0)
    }
    function signFor(piece) {
        return ({ "Linux kernel": Icons.cpu, "KDE Plasma": Icons.appWindow, "KWin, which draws the windows": Icons.appWindow,  // not translated: the Helper's own names
                  "Graphics drivers": Icons.monitor, "NVIDIA graphics drivers": Icons.monitor, "Device firmware": Icons.microchip,  // not translated: the same
                  "The core system library": Icons.library, "System services": Icons.sliders })[piece] || Icons.layers  // not translated: the same
    }

    headingName: "updateHeading"
    heading: {
        switch (card.stage) {
        case "looking": return qsTr("Looking for updates")
        case "rechecking": return qsTr("Checking the list once more")
        case "confirming": return qsTr("Shuffle may need its own update first")
        case "nothing": return qsTr("Everything is up to date")
        case "unfetched": return qsTr("Couldn't check for updates")
        case "cutoff": return qsTr("The last update was cut off")
        case "inside": return qsTr("Updates wait in a restore point")
        case "clearing": return qsTr("Putting it right")
        case "updating": return qsTr("Updating this computer")
        case "done": return card.heldDone ? qsTr("Updated, with some waiting for %1").arg(card.result.heldFor) : card.result.restart ? qsTr("Restart to finish") : qsTr("This computer is up to date")
        case "failed": return card.carrying ? qsTr("The update carries on by itself") : card.pointless ? pointsAsk.heading : qsTr("The update didn't finish")
        }
        if (card.holding)
            return language.say(card.held.heading)
        if (card.plan.system < 0)
            return qsTr("Update this computer")
        if (card.onlyParts)
            return card.plan.system === 1 ? qsTr("1 system update is waiting") : qsTr("%1 system updates are waiting").arg(card.plan.system)
        const count = card.plan.system + card.plan.apps
        return count === 1 ? qsTr("1 update is waiting") : qsTr("%1 updates are waiting").arg(count)
    }
    sub: {
        switch (card.stage) {
        case "looking": return qsTr("Checking what's new, the news from Arch, and that it's a good moment.")
        case "rechecking": return qsTr("Making sure nothing new arrived since you read it.")
        case "confirming": return qsTr("Read what to know first. Updating anyway is your call.")
        case "unfetched": return qsTr("The list of what's new couldn't be fetched. Check that this computer is online, then try again.")
        case "nothing": return card.plan.community > 0
                               ? (card.plan.community === 1 ? qsTr("Nothing else needs doing. %1 app from the AUR has an update, which %2 leaves to you.")
                                                            : qsTr("Nothing else needs doing. %1 apps from the AUR have updates, which %2 leaves to you.")).arg(card.plan.community).arg(productName)
                               : qsTr("Nothing needs doing.")
        case "cutoff": return card.goBack ? qsTr("It stopped while part of the system was half changed. Your files are safe. Go back to the restore point from before that update, then update again.")
                              : card.job.cutOffNote !== "" ? language.say(card.job.cutOffNote)
                              : qsTr("It stopped before it finished. Put it right before you restart, then update again.")
        case "inside": return qsTr("This computer was started from one, and changes made here are gone after a restart. Keep it, or restart as usual, then update.")
        case "clearing": return qsTr("Finishing what it started. Don't turn the computer off.")
        case "updating": return qsTr("You can keep working. The computer stays awake until it's done: don't sign out before then.")
        case "done": return card.result.restart ? qsTr("The new parts start with the computer. Until then, some devices and apps may not work.") : card.result.installed === 1 ? qsTr("1 package was updated.")
                           : card.result.installed > 0 ? qsTr("%1 packages were updated.").arg(card.result.installed) : ""
        case "failed": return card.carrying ? qsTr("It keeps going with this card closed, and the computer stays awake until it's done. What changed shows when it's finished.")
                                            : card.job.pointsState === "repaired" ? pointsAsk.sub : language.say(card.result.why.replace(/^The update didn't finish\. /, ""))
        }
        if (card.holding)
            return language.say(card.held.sub)
        if (card.onlyParts)
            return (card.plan.download ? qsTr("%1 to download.").arg(language.say(card.plan.download)) + " " : "") + qsTr("No app you use changes.")
        const parts = []
        if (card.plan.system > 0)
            parts.push(qsTr("%1 for the system").arg(card.plan.system))
        if (card.plan.apps > 0)
            parts.push(card.plan.apps === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(card.plan.apps))
        const sub = parts.join(" " + qsTr("and", "between two amounts") + " ")
        return card.plan.download ? sub + " · " + qsTr("%1 to download").arg(language.say(card.plan.download)) : sub
    }
    working: card.stage === "looking" || card.stage === "rechecking" || card.stage === "clearing" || card.job.pointsState === "repairing"
    underShown: card.stage === "updating"
    under: CardProgress {
        topPadding: 8
        barObjectName: "updateProgress"
        done: card.job.done
        total: card.job.total
        now: language.say(card.job.now)
    }
    buttons: {
        if (card.pointless)
            return pointsAsk.buttons
        const close = { name: "updateClose", text: qsTr("Close") }, later = { name: "updateClose", text: qsTr("Not now") }
        switch (card.stage) {
        case "looking":
        case "rechecking":
        case "clearing":
        case "updating": return []
        case "cutoff": return [{ name: "updateCutOff", text: card.goBack ? qsTr("Restore points") : qsTr("Put it right"), main: true }, later]
        case "inside": return [{ name: "updateInside", text: qsTr("Restore points"), main: true }, later]
        case "confirming": return [{ name: "updateAnyway", text: qsTr("Update anyway"), main: true }, later]
        case "unfetched": return [{ name: "updateAgain", text: qsTr("Try again"), main: true }, close]
        case "nothing": return [{ name: "updateAgain", text: qsTr("Look again") }, close]
        case "failed": return card.carrying ? [close]
            : card.result.passwordWrong ? [{ name: "updatePassword", text: qsTr("Type the password again"), main: true }, close]
            : [{ name: "updateAgain", text: qsTr("Try again"), main: true }, close]
        case "done": return card.result.restart ? [{ name: "restartButton", text: qsTr("Restart now"), main: true, restarts: true }, { name: "updateClose", text: qsTr("Later") }] : [close]
        case "ready": {
            if (!card.holding)
                return [{ name: "updateButton", text: qsTr("Update"), main: true, off: card.blocked }, later]
            const rest = card.held.restOk === true, go = []
            if (rest)
                go.push({ name: "updateRest", text: qsTr("Update the rest"), main: true, off: card.blocked })
            if (card.plan.apps > 0)
                go.push({ name: "updateApps", text: rest ? qsTr("Update apps only") : qsTr("Update apps"), main: !rest, off: card.blocked })
            return go.concat([go.length > 0 ? later : close])
        }
        }
        return [close]
    }
    onActed: name => {
        switch (name) {
        case "updateCutOff": return card.goBack ? helpers.openChore("restore") : card.job.clearCutOff()
        case "updateInside": return helpers.openChore("restore")
        case "updateButton": return card.job.start()
        case "updateRest": return card.job.startRest()
        case "updateApps": return card.job.startApps()
        case "updateAnyway": return card.job.confirm()
        case "restartButton": return card.job.restart()
        case "updateAgain": return card.job.check()
        case "updatePassword": return card.job.passwordAgain()
        case "updateClose": return card.job.close()
        }
        pointsAsk.act(name)
    }

    // What is waiting, on the porch.
    picture: Porch {
        objectName: "updatePorch"
        clock: card.clock
        parcels: card.reading || card.stage === "updating" || card.stage === "failed" || card.stage === "cutoff"
                 ? (card.plan.parcels || []).concat((card.plan.parcels || []).length === 0 && card.plan.apps > 0 ? [{ name: "", bytes: 0, count: card.plan.apps }] : []) : []
        arrived: card.stage === "updating" || card.stage === "failed" ? card.job.arrived.length : 0
        working: card.stage === "updating"
        quiet: card.stage === "nothing" || card.stage === "done"
    }

    RestorePointChoice {
        id: pointsAsk
        job: card.job
        points: card.pointless ? card.job.pointsState : ""
    }
    LookingTile {
        visible: card.stage === "looking" || card.stage === "rechecking"
    }

    // What to read first.
    Tile {
        objectName: "updateRead"
        readonly property int lines: (card.plan.blockers || []).length + (card.plan.warnings || []).length + (card.plan.news || []).length
        visible: card.reading && (card.plan.changed === true || lines > 0)
        title: qsTr("Read first")
        Reading {
            objectName: "updateChanged"
            visible: card.reading && card.plan.changed === true
            text: qsTr("The list changed since you looked. Read it again before updating.")
        }
        Repeater {
            model: card.reading ? card.plan.blockers : []
            Reading { required property string modelData; text: language.say(modelData); tone: theme.bad }
        }
        Repeater {
            model: card.reading ? card.plan.warnings : []
            Reading { required property string modelData; text: language.say(modelData); tone: card.stage === "confirming" ? theme.bad : theme.warn }
        }
        Repeater {
            model: card.reading ? card.plan.news : []
            Reading {
                required property var modelData
                text: language.say(modelData.date) + ": " + modelData.title
                tone: theme.accent
                link: modelData.link
                onLinkOpened: url => card.job.openLink(url)
            }
        }
    }

    // The big pieces of the desktop it moves; one that takes a step up says so.
    Tile {
        objectName: "updatePieces"
        visible: (card.reading || card.stage === "updating") && !card.holding && (card.plan.pieces || []).length > 0
        title: qsTr("Big pieces in this update")
        TileGrid {
            Repeater {
                model: card.listed ? card.plan.pieces || [] : []
                GridCell {
                    required property var modelData
                    icon: card.signFor(modelData.piece)
                    title: language.say(modelData.piece)
                    detail: language.say(modelData.version)
                    tag: modelData.step ? qsTr("New version") : ""
                    ticked: card.arrived("piece", modelData.piece)
                    tone: theme.warn
                }
            }
        }
    }

    // Held: what waits, then what can go ahead now.
    Tile {
        objectName: "updateWaiting"
        visible: card.holding
        title: qsTr("Waiting for %1's build").arg(card.held["for"])
        TileGrid {
            Repeater {
                model: card.holding ? card.held.first || [] : []
                GridCell {
                    required property var modelData
                    icon: card.signFor(modelData.piece)
                    standing: "warn"
                    title: language.say(modelData.name)
                    detail: (modelData.from ? modelData.from + " → " : "") + modelData.to
                }
            }
        }
        CardRow {
            visible: card.held.more > 0
            icon: Icons.box
            title: language.say(card.held.moreLabel || "")
            trailing: language.say(card.held.moreCount || "")
        }
        Packages { label: qsTr("Show what's waiting"); list: card.holding ? card.held.list || [] : [] }
    }
    Tile {
        objectName: "updateReadyNow"
        visible: card.holding && (card.plan.apps > 0 || card.held.restOk === true)
        title: qsTr("Ready now")
        CardRow {
            visible: card.plan.apps > 0
            icon: Icons.apps
            title: language.say(card.held.apps || "")
            trailing: language.say(card.held.appsCount || "")
        }
        CardRow {
            visible: card.held.restOk === true
            icon: Icons.box
            title: language.say(card.held.rest || "")
            trailing: language.say(card.held.restCount || "")
        }
        Packages { label: qsTr("Show what's included"); list: card.holding ? card.held.restList || [] : [] }
    }
    NoteTile {
        objectName: "updateHeldNote"
        visible: card.holding
        text: language.say(card.held.note || "")
    }

    // Everything the update installs: the apps people know by name, then the
    // system's own parts, which open to every package with its versions.
    Tile {
        objectName: "updateList"
        visible: card.listed && !card.holding && ((card.plan.list || []).length + (card.plan.appIds || []).length) > 0
        title: card.stage === "done" ? qsTr("Updated") : card.untouched ? qsTr("Still waiting") : qsTr("Everything this installs")
        TileGrid {
            least: 330
            rowSpacing: 0
            Repeater {
                model: card.apps
                GridCell {
                    required property var modelData
                    cell: false
                    icon: Icons.box
                    appIcon: modelData.icon || ""
                    title: language.say(modelData.name)
                    detail: modelData.flathub ? qsTr("From Flathub") : ""
                    ticked: modelData.flathub ? card.stage === "done" && card.result.appsUpdated === true : card.arrived("known", modelData.name)
                    trailing: ticked ? "" : language.say(modelData.size || "")
                    tone: theme.quiet
                }
            }
        }
        CardRow {
            objectName: "updateParts"
            visible: (card.plan.parts || 0) > 0
            icon: Icons.layers
            title: qsTr("System parts")
            trailing: card.plan.parts === 1 ? qsTr("1 item") : qsTr("%1 items").arg(card.plan.parts)
            tone: theme.quiet
            ticked: card.stage === "done"
        }
        Packages { label: qsTr("Show what's included"); list: card.listed ? card.plan.list || [] : [] }
    }
    TileGrid {
        visible: card.stage === "ready" && !card.holding
        least: 200
        FactTile {
            icon: Icons.shield
            title: card.plan.snapshots ? qsTr("Restore point first") : qsTr("No restore point")
            detail: card.plan.snapshots ? qsTr("So you can go back") : qsTr("This computer doesn't take them")
            tone: card.plan.snapshots ? theme.good : theme.warn
        }
        FactTile {
            visible: card.plan.system !== 0
            icon: Icons.lock
            title: qsTr("Needs your password")
            detail: qsTr("Once, at the start")
        }
        FactTile {
            visible: card.plan.restartLikely === true
            icon: Icons.power
            title: qsTr("Restart after")
            detail: qsTr("The new parts start with the computer")
        }
    }

    // Up to date: when it last was, with the ways back.
    Tile {
        objectName: "updateLast"
        visible: card.stage === "nothing"
        title: qsTr("The last update")
        CardRow {
            icon: Icons.refresh
            title: language.say(card.plan.lastUpdate || "") || qsTr("What changed")
            detail: qsTr("What it brought, with its way back")
            button: qsTr("What changed")
            onClicked: helpers.openChore("changes")
        }
        CardRow {
            visible: card.plan.snapshots === true
            icon: Icons.history
            title: qsTr("Restore points")
            detail: qsTr("One is taken before each update")
            button: qsTr("See them")
            onClicked: helpers.openChore("restore")
        }
    }
    StepTile {
        visible: card.stage === "cutoff"
        title: card.goBack ? qsTr("What to do") : qsTr("What putting it right does")
        steps: card.goBack ? [qsTr("Open Restore points and pick the one from before that update."), qsTr("Restart into it, look around, then keep it."), qsTr("Come back here and update again.")]
                           : [qsTr("Clears what the stopped update left behind. It needs your password."), qsTr("Finishes that update, with the files the computer starts from."), qsTr("Looks at what is still waiting.")]
    }
    // It didn't finish: the lines that say why, in the system's own words.
    Tile {
        id: said
        objectName: "updateSaid"
        readonly property var lines: card.stage === "failed" && !card.carrying && !card.pointless
            ? card.job.logToShare().split("\n").filter(l => /^\s*(error|fatal)\b/i.test(l)).slice(-4) : []
        visible: lines.length > 0
        title: qsTr("What it said")
        Text {
            x: 8
            width: parent.width - 16
            bottomPadding: 8
            readonly property bool reads: true
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            Accessible.focusable: true
            KeyLine { }
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
            text: said.lines.join("\n")
            color: theme.quiet
            font.family: "monospace"
            font.pixelSize: 13
        }
        CardRow {
            icon: Icons.file
            title: qsTr("Ask someone for help")
            detail: qsTr("Copies what it printed, without your name or your update key")
            button: copied.running ? qsTr("Copied") : qsTr("Copy for help")
            onClicked: {
                clipboard.text = card.job.logToShare()
                clipboard.selectAll()
                clipboard.copy()
                clipboard.text = ""
                copied.restart()
            }
        }
    }
    TextEdit {
        id: clipboard
        visible: false
    }
    Timer { id: copied; interval: 2500 }

    // It couldn't look: what usually puts that right.
    StepTile {
        visible: card.stage === "unfetched"
        title: qsTr("What to try")
        steps: [qsTr("See whether a website opens. If none does, connect to the internet first."), qsTr("Try again. Nothing on this computer was changed."), qsTr("If websites open and this still fails, the servers may be busy. Come back in an hour.")]
    }
    // No restore point: what each answer does.
    TileGrid {
        width: card.tileWidth
        visible: card.stage === "failed" && card.pointless && card.job.pointsState === "failed" && !card.job.busy
        least: 200
        FactTile {
            icon: Icons.shield
            title: qsTr("Repair restore points")
            detail: qsTr("Needs your password. Then you can update, with a way back")
        }
        FactTile {
            icon: Icons.refresh
            title: qsTr("Carry on without one")
            detail: qsTr("This update only. The next one asks again")
            tone: theme.warn
        }
    }

    // Done: what needs the person now.
    NoteTile {
        objectName: "updateStillWaiting"
        visible: card.heldDone
        text: card.result.heldBack === 1 ? qsTr("1 update is still waiting for %1's build. Open Update again once it's out.").arg(card.result.heldFor)
              : qsTr("%1 updates are still waiting for %2's build. Open Update again once it's out.").arg(card.result.heldBack).arg(card.result.heldFor)
    }
    NoteTile {
        objectName: "updateCarryOn"
        visible: card.stage === "done" && !card.result.restart
        tone: theme.good
        text: qsTr("Nothing needs a restart: it's safe to carry on as you are.")
    }
    NoteTile {
        readonly property int count: (card.result.settingsFiles || []).length
        visible: card.stage === "done" && count > 0
        text: count === 1 ? qsTr("1 settings file has a new version beside yours. Yours were kept.")
                          : qsTr("%1 settings files have a new version beside yours. Yours were kept.").arg(count)
    }
    NoteTile {
        visible: card.stage === "done" && (card.result.failedServices || []).length > 0
        tone: theme.bad
        text: qsTr("Not running since: %1. Health check shows what stopped.").arg((card.result.failedServices || []).join(", "))
    }
    Tile {
        visible: (card.stage === "done" || card.stage === "failed") && card.result.restorePoint >= 0
        title: qsTr("If anything seems wrong")
        CardRow {
            icon: Icons.history
            title: qsTr("Restore point %1 was taken just before").arg(card.result.restorePoint)
            detail: qsTr("You can go back to how the computer was")
            button: qsTr("Restore points")
            onClicked: helpers.openChore("restore")
        }
        CardRow {
            icon: Icons.undo
            title: qsTr("What changed")
            detail: qsTr("Every update and install, each with its way back")
            button: qsTr("Show it")
            onClicked: helpers.openChore("changes")
        }
    }
    LogTile {
        label: card.stage === "updating" ? qsTr("Show what it's doing") : qsTr("Show what it did")
        body: card.stage === "updating" || card.stage === "done" || card.stage === "failed" ? card.job.log : ""
    }

    component Reading: CardNote {
        x: 8
        width: parent ? parent.width - 16 : 0
        topPadding: 6
        bottomPadding: 6
    }

    // Every package of a group with its versions, once asked for.
    component Packages: Column {
        id: packages
        property string label
        property var list: []
        property bool open: false
        visible: list.length > 0
        width: parent ? parent.width : 0
        Item {
            x: 8
            width: toggle.implicitWidth + 12
            height: 36
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: packages.label
            Accessible.description: packages.open ? qsTr("Open") : qsTr("Closed")
            KeyLine { }
            Accessible.onPressAction: packages.open = !packages.open
            Keys.onReturnPressed: packages.open = !packages.open
            Keys.onSpacePressed: packages.open = !packages.open
            Text {
                id: toggle
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                text: (packages.open ? "▾ " : "▸ ") + packages.label
                color: theme.quiet
                font.pixelSize: 14
                font.weight: Font.Medium
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: packages.open = !packages.open
            }
        }
        // A long list scrolls in a box of its own.
        ListView {
            id: view
            visible: packages.open
            x: 8
            width: parent.width - 16
            height: Math.min(contentHeight, 300)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            model: packages.open ? packages.list : []
            WheelScroll { flickable: view }
            delegate: Item {
                required property var modelData
                width: ListView.view.width
                height: 28
                Text {
                    id: packageName
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, parent.width * 0.5)
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: modelData.name
                    color: theme.text
                    font.family: theme.mono
                    font.pixelSize: 13
                }
                Text {
                    anchors.left: packageName.right
                    anchors.leftMargin: 10
                    anchors.right: packageSize.left
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: modelData.app ? language.say("app") : (modelData.from ? modelData.from + " → " : qsTr("new") + " · ") + modelData.to
                    color: modelData.step ? theme.warn : theme.quiet
                    font.family: theme.mono
                    font.pixelSize: 13
                }
                Text {
                    id: packageSize
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: language.say(modelData.size || "")
                    color: theme.quiet
                    font.pixelSize: 13
                }
            }
        }
    }
}
