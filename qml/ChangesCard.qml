// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The What changed card: the last two weeks on this computer, a day at a
// time, each change with the way back that fits it (src/app/RecentChanges.h).
HelperPage {
    id: card
    objectName: "changesCard"
    readonly property var job: helpers.recent
    readonly property string stage: card.job.stage
    readonly property var items: card.job.items
    // The change at the top, with Undo beside it: the latest, until the
    // person undoes one. Then it stays that one, however it went, so that a
    // second tap never lands on another. Any other is undone from its row,
    // which asks first.
    property string undid: ""
    readonly property var latest: card.undid === "" ? card.job.latest : card.items.find(item => item.change === card.undid) || ({})
    readonly property bool undone: card.undid !== "" && card.latest.undone === true
    property bool all: false
    // One day alone, picked on the calendar, as yyyy-MM-dd.
    property string day: ""
    readonly property var picked: card.day === "" ? card.items : card.items.filter(item => item.date === card.day)
    readonly property var shown: card.all || card.day !== "" ? card.picked : card.items.slice(0, 8)
    // What is shown, a day at a time.
    readonly property var shownDays: {
        const days = []
        for (const item of card.shown) {
            if (days.length === 0 || days[days.length - 1].day !== item.day)
                days.push({ day: item.day, items: [] })
            days[days.length - 1].items.push(item)
        }
        return days
    }
    readonly property bool still: card.stage !== "looking" && card.stage !== "working"

    // The row whose description was copied last, to say so for a moment.
    property string copied: ""

    function iconFor(kind) {
        return ({ own: Icons.undo, update: Icons.refresh, install: Icons.download, remove: Icons.trash,
                  apps: Icons.box, settings: Icons.sliders, service: Icons.alert, cut: Icons.alert, restart: Icons.power })[kind] || Icons.history
    }

    // The row whose way back is being asked about, before it is done.
    property var confirming: null
    readonly property bool asking: card.confirming !== null && card.stage === "ready"

    function act(item) {
        switch (item.action) {
        case "restore":
            helpers.openChore("restore")
            break
        case "pc":
            helpers.openChore("pc")
            break
        case "protector":
            helpers.openChore("protector")
            break
        case "restart":
            card.job.restart()
            break
        case "undo":
        case "putback":
        case "start":
        case "goback":
            card.confirming = item
            break
        case "settings":
            card.job.openSettings(item.page)
            break
        case "ask":
            // Described as the Health check describes a problem: what changed,
            // exactly, then what this computer is.
            clipboard.text = helpers.health.helpText(item.help)
            clipboard.selectAll()
            clipboard.copy()
            card.copied = item.id
            copiedFor.restart()
            break
        }
    }

    function undo(change) {
        if (helpers.undoChange(change))
            card.undid = change
    }

    function doIt() {
        const item = card.confirming
        card.confirming = null
        if (item.action === "undo")
            card.undo(item.change)
        else if (item.action === "putback") {
            card.undid = ""
            helpers.putBack(item.id)
        } else if (item.action === "start")
            card.job.startAgain(item.id)
        else if (item.action === "goback")
            card.job.goBack(item.id)
    }

    onStageChanged: {
        if (card.stage !== "ready")
            card.confirming = null
        if (card.stage === "looking") {
            card.day = ""
            card.undid = ""
        }
        if (card.stage === "ready")
            card.showOpenedAt()
    }

    // The change the card was opened at, as from Core's History: its question
    // is asked at once where it has one, and its row stands out in the list.
    property string marked: ""
    function showOpenedAt() {
        const id = card.job.openedAt
        if (id === "")
            return
        card.job.shownOpenedAt()
        const at = card.job.items.findIndex(item => item.id === id)
        if (at < 0)
            return
        card.marked = id
        if (at >= 8)
            card.all = true
        if (["putback", "start", "goback"].includes(card.job.items[at].action))
            card.act(card.job.items[at])
    }
    Component.onCompleted: if (card.stage === "ready") card.showOpenedAt()

    headingName: "changesHeading"
    heading: card.asking ? card.confirming.confirmTitle
           : card.stage === "looking" ? "Looking at what changed"
           : card.stage === "working" ? card.job.now
           : card.stage === "nothing" ? (card.job.whole ? "Nothing changed lately" : "Not everything was looked at")
           : card.day !== "" && card.picked.length > 0 ? card.picked[0].day
           : card.undone && card.latest.title !== undefined ? "Undone: " + card.latest.title
           : card.undid !== "" && helpers.changing ? "Undoing: " + card.latest.title
           : card.undid !== "" && card.latest.title !== undefined ? "Not undone: " + card.latest.title
           : card.latest.title !== undefined ? "Your last change: " + card.latest.title
           : "The last two weeks"
    sub: card.asking ? card.confirming.confirmSub
       : card.stage === "looking" ? "The last two weeks. It only reads; nothing changes."
       : card.stage === "working" ? "This takes a moment. What changed looks again when it's done."
       : card.stage === "nothing" ? (card.job.whole ? "No updates, installs, settings or stopped services in the last two weeks." : "Nothing was found in what was.")
       : card.day !== "" ? (card.picked.length === 1 ? "1 change." : card.picked.length + " changes.")
       : card.undone && card.latest.title !== undefined ? "It is as it was before. Everything else from the last two weeks is here, each with its own way back."
       : card.latest.title !== undefined ? card.latest.day + ". Undo puts it back as it was. Everything else from the last two weeks is here too."
       : "Newest first. Each has its way back."
    working: !card.still
    buttons: {
        if (card.asking) {
            const ways = [{ name: "changesDoIt", text: "Do it", main: true, off: helpers.changing || helpers.choreBusy }]
            if (card.confirming.page !== "")
                ways.push({ name: "changesShowMe", text: "Show me how instead" })
            return ways.concat([{ name: "changesNotNow", text: "Not now" }])
        }
        if (!card.still)
            return []
        const close = { name: "changesClose", text: "Close" }
        if (card.day !== "")
            return [{ name: "changesEveryDay", text: "Show every day" }, close]
        const again = { name: "changesAgain", text: "Look again" }
        return card.stage === "ready" && card.latest.action === "undo"
            ? [{ name: "changesUndoLatest", text: "Undo it", main: true, off: helpers.changing }, again, close] : [again, close]
    }
    onActed: name => {
        switch (name) {
        case "changesDoIt": return card.doIt()
        case "changesShowMe":
            card.job.openSettings(card.confirming.page)
            card.confirming = null
            return
        case "changesNotNow": card.confirming = null; return
        case "changesEveryDay": card.day = ""; return
        case "changesUndoLatest": return card.undo(card.latest.change)
        case "changesAgain": return card.job.check()
        case "changesClose": return card.job.close()
        }
    }

    // A dot for each change, on its day.
    readonly property var hues: ({ own: "#6E8EF5", update: "#4C7DF0", install: "#3E8F7F", remove: "#E8755A", apps: "#3E8F7F",
                                   settings: "#8E7BE0", service: "#E0A93B", cut: "#E0A93B", restart: "#E0A93B" })
    picture: ChangesPicture {
        clock: card.clock
        picked: card.asking ? card.confirming.date : card.day
        marks: {
            const marks = ({})
            for (const item of card.stage === "ready" ? card.items : [])
                marks[item.date] = (marks[item.date] || []).concat([card.hues[item.kind] || "#8E7BE0"])
            return marks
        }
        onDayPicked: date => {
            card.confirming = null
            card.day = date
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

    NoteTile {
        objectName: "changesNotice"
        visible: card.job.notice !== "" && !card.asking && card.still
        tone: theme.accent
        text: card.job.notice
    }

    StepTile {
        visible: card.stage === "nothing" && card.job.whole
        title: "What shows here"
        steps: ["Updates, and apps you install or remove.", "Settings you change, such as a screen's scale or a shortcut.", "Anything that stops working by itself. Each comes with its way back."]
    }

    // Before a way back is taken: what it does, exactly, and the choice.
    CardRow {
        visible: card.asking
        icon: card.asking ? card.iconFor(card.confirming.kind) : ""
        title: card.asking ? card.confirming.title : ""
        detail: card.asking ? card.confirming.detail : ""
    }
    Tile {
        objectName: "changesConfirm"
        visible: card.asking && card.confirming.confirmLines.length > 0
        title: "What this does"
        Repeater {
            model: card.asking ? card.confirming.confirmLines : []
            // "What\nwhat it means", as a row's title and its line under it.
            CardRow {
                required property string modelData
                title: modelData.split("\n")[0]
                detail: modelData.split("\n").slice(1).join(" ")
            }
        }
    }
    LogTile {
        label: "Show details"
        body: card.asking ? card.confirming.exact.join("\n") : ""
    }

    LookingTile {
        visible: card.stage === "looking"
        rows: 6
    }

    // The days, newest first, each a tile of its own.
    Repeater {
        model: card.stage === "ready" && !card.asking ? card.shownDays : []
        Tile {
            required property int index
            required property var modelData
            title: modelData.day
            Repeater {
                model: modelData.items
                CardRow {
                    required property var modelData
                    objectName: "change-" + modelData.id
                    border.width: card.marked === modelData.id ? 2 : 0
                    border.color: theme.accent
                    Component.onCompleted: {
                        if (border.width > 0)
                            Qt.callLater(row => card.reveal(row, 0, row.height), this)
                    }
                    // A change with no way back is copied, to ask someone about.
                    readonly property bool asks: modelData.action === "ask" && modelData.help !== ""
                    readonly property bool canAct: modelData.action !== "" && modelData.action !== "ask"
                                                    && (modelData.action !== "undo" || !helpers.changing)
                    standing: modelData.kind === "service" || modelData.kind === "cut" || modelData.kind === "restart" ? "warn" : ""
                    icon: card.iconFor(modelData.kind)
                    title: modelData.title
                    detail: modelData.detail
                    button: asks ? (card.copied === modelData.id ? "Copied" : "Copy for help") : canAct ? modelData.actionLabel : ""
                    buttonQuiet: asks
                    onClicked: card.act(modelData)
                }
            }
        }
    }
    CardRow {
        objectName: "changesMore"
        visible: card.stage === "ready" && !card.asking && card.day === "" && !card.all && card.items.length > 8
        icon: Icons.history
        title: "Show " + (card.items.length - 8) + " more"
        opens: true
        onClicked: card.all = true
    }
}
