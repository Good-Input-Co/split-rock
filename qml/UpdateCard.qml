// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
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
    readonly property bool listed: card.reading || card.stage === "updating"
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

    readonly property var apps: card.listed ? (card.plan.named || []).concat((card.plan.appNames || []).map(name => ({ name: name, size: "" }))) : []

    headingName: "updateHeading"
    heading: {
        switch (card.stage) {
        case "looking": return "Looking for updates"
        case "rechecking": return "Checking the list once more"
        case "confirming": return "Shuffle may need its own update first"
        case "nothing": return "Everything is up to date"
        case "unfetched": return "Couldn't check for updates"
        case "cutoff": return "The last update was cut off"
        case "inside": return "Updates wait in a restore point"
        case "clearing": return "Putting it right"
        case "updating": return "Updating this computer"
        case "done": return card.heldDone ? "Updated, with some waiting for " + card.result.heldFor : "This computer is up to date"
        case "failed": return card.carrying ? "The update carries on by itself" : card.pointless ? pointsAsk.heading : "The update didn't finish"
        }
        if (card.holding)
            return card.held.heading
        if (card.plan.system < 0)
            return "Update this computer"
        if (card.onlyParts)
            return card.plan.system === 1 ? "1 system update is waiting" : card.plan.system + " system updates are waiting"
        const count = card.plan.system + card.plan.apps
        return count === 1 ? "1 update is waiting" : count + " updates are waiting"
    }
    sub: {
        switch (card.stage) {
        case "looking": return "Checking what's new, the news from Arch, and that it's a good moment."
        case "rechecking": return "Making sure nothing new arrived since you read it."
        case "confirming": return "Read what to know first. Updating anyway is your call."
        case "unfetched": return "The list of what's new couldn't be fetched. Check that this computer is online, then try again."
        case "nothing": return card.plan.community > 0
                               ? "Nothing else needs doing. " + card.plan.community + (card.plan.community === 1 ? " app from the AUR has an update" : " apps from the AUR have updates") + ", which " + productName + " leaves to you."
                               : "Nothing needs doing."
        case "cutoff": return card.goBack ? "It stopped while part of the system was half changed. Your files are safe. Go back to the restore point from before that update, then update again."
                              : card.job.cutOffNote !== "" ? card.job.cutOffNote
                              : "It stopped before it finished, so nothing can install. Put it right, then update again."
        case "inside": return "This computer was started from one, and changes made here are gone after a restart. Keep it, or restart as usual, then update."
        case "clearing": return "Clearing what it left behind."
        case "updating": return "You can keep working. The computer stays awake until it's done."
        case "done": return card.result.installed === 1 ? "1 package was updated."
                           : card.result.installed > 0 ? card.result.installed + " packages were updated." : ""
        case "failed": return card.carrying ? "It keeps going with this card closed, and the computer stays awake until it's done. What changed shows when it's finished."
                                            : card.job.pointsState === "repaired" ? pointsAsk.sub : card.result.why
        }
        if (card.holding)
            return card.held.sub
        if (card.onlyParts)
            return (card.plan.download ? card.plan.download + " to download. " : "") + "No app you use changes."
        const parts = []
        if (card.plan.system > 0)
            parts.push(card.plan.system + " for the system")
        if (card.plan.apps > 0)
            parts.push(card.plan.apps + (card.plan.apps === 1 ? " app" : " apps"))
        const sub = parts.join(" and ")
        return card.plan.download ? sub + " · " + card.plan.download + " to download" : sub
    }
    working: card.stage === "looking" || card.stage === "rechecking" || card.stage === "clearing" || card.job.pointsState === "repairing"
    underShown: card.stage === "updating"
    under: CardProgress {
        topPadding: 8
        barObjectName: "updateProgress"
        done: card.job.done
        total: card.job.total
        now: card.job.now
    }
    buttons: {
        if (card.pointless)
            return pointsAsk.buttons
        const close = { name: "updateClose", text: "Close" }, later = { name: "updateClose", text: "Not now" }
        switch (card.stage) {
        case "looking":
        case "rechecking":
        case "clearing":
        case "updating": return []
        case "cutoff": return [{ name: "updateCutOff", text: card.goBack ? "Restore points" : "Put it right", main: true }, later]
        case "inside": return [{ name: "updateInside", text: "Restore points", main: true }, later]
        case "confirming": return [{ name: "updateAnyway", text: "Update anyway", main: true }, later]
        case "unfetched": return [{ name: "updateAgain", text: "Try again", main: true }, close]
        case "failed": return card.carrying ? [close] : [{ name: "updateAgain", text: "Try again", main: true }, close]
        case "done": return card.result.restart ? [{ name: "restartButton", text: "Restart now", main: true }, { name: "updateClose", text: "Later" }] : [close]
        case "ready": {
            if (!card.holding)
                return [{ name: "updateButton", text: "Update", main: true, off: card.blocked }, later]
            const rest = card.held.restOk === true, go = []
            if (rest)
                go.push({ name: "updateRest", text: "Update the rest", main: true, off: card.blocked })
            if (card.plan.apps > 0)
                go.push({ name: "updateApps", text: rest ? "Update apps only" : "Update apps", main: !rest, off: card.blocked })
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
        case "updateClose": return card.job.close()
        }
        pointsAsk.act(name)
    }

    // What is waiting, on the porch.
    picture: Porch {
        objectName: "updatePorch"
        clock: card.clock
        parcels: card.reading || card.stage === "updating" || card.stage === "failed" ? card.plan.parcels || [] : []
        arrived: card.stage === "updating" || card.stage === "failed" ? card.job.done : 0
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
        title: "Read first"
        Reading {
            objectName: "updateChanged"
            visible: card.reading && card.plan.changed === true
            text: "The list changed since you looked. Read it again before updating."
        }
        Repeater {
            model: card.reading ? card.plan.blockers : []
            Reading { required property string modelData; text: modelData; tone: theme.bad }
        }
        Repeater {
            model: card.reading ? card.plan.warnings : []
            Reading { required property string modelData; text: modelData; tone: card.stage === "confirming" ? theme.bad : theme.warn }
        }
        Repeater {
            model: card.reading ? card.plan.news : []
            Reading {
                required property var modelData
                text: modelData.date + ": " + modelData.title
                tone: theme.accent
                link: modelData.link
                onLinkOpened: url => card.job.openLink(url)
            }
        }
    }

    // The big pieces of the desktop it moves; one that takes a step up says so.
    Tile {
        objectName: "updatePieces"
        visible: card.listed && !card.holding && (card.plan.pieces || []).length > 0
        title: "Big pieces in this update"
        TileGrid {
            Repeater {
                model: card.listed ? card.plan.pieces || [] : []
                GridCell {
                    required property var modelData
                    icon: Icons.layers
                    title: modelData.piece
                    detail: modelData.version
                    trailing: modelData.step ? "New version" : ""
                    tone: theme.warn
                }
            }
        }
    }

    // Held: what waits, then what can go ahead now.
    Tile {
        objectName: "updateWaiting"
        visible: card.holding
        title: "Waiting for " + card.held["for"] + "'s build"
        TileGrid {
            Repeater {
                model: card.holding ? card.held.first || [] : []
                GridCell {
                    required property var modelData
                    icon: Icons.layers
                    standing: "warn"
                    title: modelData.name
                    detail: (modelData.from ? modelData.from + " → " : "") + modelData.to
                }
            }
        }
        CardRow {
            visible: card.held.more > 0
            icon: Icons.box
            title: card.held.moreLabel || ""
            trailing: card.held.moreCount || ""
        }
        Packages { label: "Show what's waiting"; list: card.holding ? card.held.list || [] : [] }
    }
    Tile {
        objectName: "updateReadyNow"
        visible: card.holding && (card.plan.apps > 0 || card.held.restOk === true)
        title: "Ready now"
        CardRow {
            visible: card.plan.apps > 0
            icon: Icons.apps
            title: card.held.apps || ""
            trailing: card.held.appsCount || ""
        }
        CardRow {
            visible: card.held.restOk === true
            icon: Icons.box
            title: card.held.rest || ""
            trailing: card.held.restCount || ""
        }
        Packages { label: "Show what's included"; list: card.holding ? card.held.restList || [] : [] }
    }
    NoteTile {
        objectName: "updateHeldNote"
        visible: card.holding
        text: card.held.note || ""
    }

    // Everything the update installs: the apps people know by name, then the
    // system's own parts, which open to every package with its versions.
    Tile {
        objectName: "updateList"
        visible: card.listed && !card.holding && ((card.plan.list || []).length + (card.plan.appIds || []).length) > 0
        title: card.stage === "updating" ? "What it installs" : "Everything this installs"
        TileGrid {
            least: 330
            rowSpacing: 0
            Repeater {
                model: card.apps
                GridCell {
                    required property var modelData
                    cell: false
                    icon: Icons.box
                    title: modelData.name
                    trailing: modelData.size || ""
                    tone: theme.quiet
                }
            }
        }
        CardRow {
            objectName: "updateParts"
            visible: (card.plan.list || []).length > 0
            icon: Icons.layers
            title: (card.plan.parts || 0) > 0 ? "System parts" : "Versions"
            trailing: (card.plan.parts || 0) > 0 ? card.plan.parts + (card.plan.parts === 1 ? " item" : " items") : ""
            tone: theme.quiet
        }
        Packages { label: "Show what's included"; list: card.listed ? card.plan.list || [] : [] }
    }
    TileGrid {
        visible: card.stage === "ready" && !card.holding
        least: 200
        FactTile {
            icon: Icons.shield
            title: card.plan.snapshots ? "Restore point first" : "No restore point"
            detail: card.plan.snapshots ? "So you can go back" : "This computer doesn't take them"
            tone: card.plan.snapshots ? theme.good : theme.warn
        }
        FactTile {
            visible: card.plan.system !== 0
            icon: Icons.lock
            title: "Needs your password"
            detail: "Once, at the start"
        }
        FactTile {
            visible: card.plan.restartLikely === true
            icon: Icons.power
            title: "Restart after"
            detail: "The new parts start with the computer"
        }
    }

    // Done: what needs the person now.
    NoteTile {
        objectName: "updateStillWaiting"
        visible: card.heldDone
        text: (card.result.heldBack === 1 ? "1 update is" : card.result.heldBack + " updates are")
              + " still waiting for " + card.result.heldFor + "'s build. Open Update again once it's out."
    }
    NoteTile {
        visible: card.stage === "done" && card.result.restart === true
        tone: theme.accent
        text: "Restart to finish: the new parts start with the computer."
    }
    NoteTile {
        objectName: "updateCarryOn"
        visible: card.stage === "done" && !card.result.restart
        tone: theme.good
        text: "Nothing needs a restart: it's safe to carry on as you are."
    }
    NoteTile {
        readonly property int count: (card.result.settingsFiles || []).length
        visible: card.stage === "done" && count > 0
        text: (count === 1 ? "1 settings file has" : count + " settings files have") + " a new version beside yours. Yours were kept."
    }
    NoteTile {
        visible: card.stage === "done" && (card.result.failedServices || []).length > 0
        tone: theme.bad
        text: "Not running since: " + (card.result.failedServices || []).join(", ") + ". Health check shows what stopped."
    }
    Tile {
        visible: (card.stage === "done" || card.stage === "failed") && card.result.restorePoint >= 0
        title: "If anything seems wrong"
        CardRow {
            icon: Icons.history
            title: "Restore point " + card.result.restorePoint + " was taken just before"
            detail: "You can go back to how the computer was"
            button: "Restore points"
            onClicked: helpers.openChore("restore")
        }
    }
    LogTile {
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
                    text: modelData.app ? "app" : (modelData.from ? modelData.from + " → " : "new · ") + modelData.to
                    color: modelData.step ? theme.warn : theme.quiet
                    font.family: theme.mono
                    font.pixelSize: 13
                }
                Text {
                    id: packageSize
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: modelData.size || ""
                    color: theme.quiet
                    font.pixelSize: 13
                }
            }
        }
    }
}
