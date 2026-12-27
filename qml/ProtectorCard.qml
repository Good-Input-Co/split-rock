// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Protector Helper, the Security page: what Protector asks the person to
// decide, what it watches, and what it set aside (src/app/ProtectorHelper.h).
// Every change goes through the register and the system's password prompt.
HelperPage {
    id: card
    objectName: "protectorCard"
    readonly property var job: helpers.protector
    readonly property string stage: card.job.stage
    readonly property var p: card.job.protection
    readonly property var alerts: card.job.alerts
    readonly property var aside: card.job.setAside
    readonly property bool busy: card.job.doing !== ""
    readonly property var rows: card.watchRows()
    readonly property int bad: card.rows.filter(r => r.state === "bad").length
    
    // What it guards with a switch each, then what it does by itself.
    readonly property var guards: card.rows.filter(r => r.id !== "weekly" && r.id !== "copies")
    readonly property var chores: card.rows.filter(r => r.id === "weekly" || r.id === "copies")
    // Off and able to be on; remote login is better off.
    readonly property var off: card.guards.filter(r => r.name !== "remoteLogin" && !r.on && r.action !== "")
    readonly property bool quiet: card.stage === "done" && !card.files && card.alerts.length === 0
    readonly property bool checking: card.stage === "done" && card.p.checking === true

    // Turn everything on, one after another, each with its own password.
    property var waiting: []
    function next() {
        if (card.busy || card.waiting.length === 0)
            return
        if (card.job.problem !== "") {
            card.waiting = []
            return
        }
        const name = card.waiting[0]
        card.waiting = card.waiting.slice(1)
        card.job.setSwitch(name, true)
    }
    onBusyChanged: if (!card.busy) Qt.callLater(card.next)

    // Pleased for a moment, once a look around ends well.
    property bool pleased: false
    onCheckingChanged: {
        if (!card.checking && card.quiet) {
            card.pleased = true
            pleasedFor.restart()
        }
    }
    Timer {
        id: pleasedFor
        interval: 5000
        onTriggered: card.pleased = false
    }

    function sense(name) { return card.p[name] || ({}) }

    // When something happened, as the Helpers say it.
    function when(iso) {
        if (!iso)
            return ""
        const then = new Date(iso)
        const days = Math.floor((new Date().setHours(0, 0, 0, 0) - new Date(then).setHours(0, 0, 0, 0)) / 86400000)
        if (days <= 0)
            return "today"
        if (days === 1)
            return "yesterday"
        if (days < 7)
            return days + " days ago"
        return then.toLocaleDateString(Qt.locale(), "d MMM")
    }

    // What Protector watches, each as good, worth a look or a problem, with
    // its switch.
    function watchRows() {
        const rows = []
        const d = card.sense("downloads")
        rows.push({ id: "downloads", icon: Icons.download, title: "Downloads",
                    state: !d.available ? "warn" : d.on ? "good" : "bad",
                    detail: !d.available ? d.why + " Downloads aren't checked."
                          : d.on ? "Checked for known malware as they arrive"
                                   + (card.p.checkedToday > 0 ? "; " + card.p.checkedToday + "\u00a0today." : ".")
                          : "Off: downloads aren't checked.",
                    action: d.available ? (d.on ? "Turn off" : "Turn on") : "", name: "downloads", on: !!d.on })
        const s = card.sense("startup")
        rows.push({ id: "startup", icon: Icons.power, title: "Starting by itself",
                    state: s.on ? "good" : "bad",
                    detail: s.on ? "Anything new set to start is shown here first."
                                 : "Off: a program could set itself to start without a word.",
                    action: s.on ? "Turn off" : "Turn on", name: "startup", on: !!s.on })
        const k = card.sense("secrets")
        rows.push({ id: "secrets", icon: Icons.key, title: "Passwords and keys",
                    state: !k.available ? "warn" : k.on ? "good" : "bad",
                    detail: !k.available ? k.why
                          : k.on ? "A program reading saved browser passwords, SSH keys or the password keeper is noticed."
                          : "Off: a program could read saved passwords without a word.",
                    action: k.available ? (k.on ? "Turn off" : "Turn on") : "", name: "secrets", on: !!k.on })
        const f = card.sense("firewall")
        if (f.available)
            rows.push({ id: "firewall", icon: Icons.shield, title: "Firewall",
                        state: f.on ? "good" : "bad",
                        detail: f.on ? "Nothing on the network can connect in. Apps connect out as usual."
                                     : "Off: anything on the network can try to connect in.",
                        action: f.on ? "Turn off" : "Turn on", name: "firewall", on: !!f.on })
        const t = card.sense("tightening")
        if (t.available)
            rows.push({ id: "tightening", icon: Icons.lock, title: "System tightening",
                        state: t.on ? "good" : "warn",
                        detail: t.on ? "Kernel settings and parts a desktop never needs are locked down."
                                     : "Off: the system's looser settings apply from the next start.",
                        action: t.on ? "Turn off" : "Turn on", name: "tightening", on: !!t.on })
        const r = card.sense("remoteLogin")
        if (r.available)
            rows.push({ id: "remoteLogin", icon: Icons.monitor, title: "Remote login",
                        state: r.on ? "warn" : "good",
                        detail: !r.on ? "Off: no one can sign in from another computer."
                              : r.keysOnly === false ? "On, and it may let anyone with a password sign in from another computer. Turn it off."
                              : "On, with keys only: someone holding your key can sign in from another computer.",
                        action: r.on ? "Turn off" : "Turn on", name: "remoteLogin", on: !!r.on })
        const w = card.p.weekly || ({})
        const warnings = (w.warnings || []).length
        rows.push({ id: "weekly", icon: Icons.pulse, title: "Security check",
                    state: !w.time ? "warn" : warnings > 0 ? "warn" : "good",
                    detail: card.p.checking ? "Checking now; it takes a minute or two."
                          : !w.time ? "Not run yet. It runs by itself once a week."
                          : "Checked " + card.when(w.time) + ": "
                            + (warnings === 0 ? "nothing to fix."
                               : (warnings === 1 ? "1 thing" : warnings + " things")
                                 + " worth a look. Health check copies them for help."),
                    action: card.p.checking ? "" : "Check now", name: "weekly", on: false })
        // The hourly copies of the person's own files, where inputOS keeps them.
        const c = card.p.copies || ({})
        if (c.count > 0)
            rows.push({ id: "copies", icon: Icons.history, title: "Hourly copies of your files",
                        state: "good",
                        detail: "The newest is from " + card.at(c.newest)
                                + ". Bring back a file as it was, beside the one you have now.",
                        action: "Bring a file back", name: "copies", on: false })
        return rows
    }

    readonly property bool files: card.job.filesOpen

    // A copy's time, as a person says it: "10:00 today", "yesterday 16:00",
    // "18 Dec 09:00".
    function at(iso) {
        if (!iso)
            return ""
        const then = new Date(iso)
        const time = then.toLocaleTimeString(Qt.locale(), "HH:mm")
        const day = card.when(iso)
        return day === "today" ? time + " today" : day === "yesterday" ? "yesterday " + time
             : then.toLocaleDateString(Qt.locale(), "d MMM") + " " + time
    }

    function bytes(n) {
        if (n >= 1073741824)
            return (n / 1073741824).toFixed(1) + "\u00a0GB"
        if (n >= 1048576)
            return Math.round(n / 1048576) + "\u00a0MB"
        if (n >= 1024)
            return Math.round(n / 1024) + "\u00a0KB"
        return n + "\u00a0bytes"
    }

    function shortName(path) {
        const parts = path.split("/")
        return parts[parts.length - 1]
    }

    function keepWords(alert) {
        switch (alert.rule) {
        case "startup": return "Keep it"
        case "secrets": return "Allow it"
        default: return "Got it"
        }
    }

    headingName: "protectorHeading"
    heading: card.files && card.stage === "done" ? "Bring a file back"
           : card.stage === "looking" ? "Looking at Protector"
           : card.stage === "missing" ? "Protector isn't running"
           : card.alerts.length === 1 ? "1 thing to decide"
           : card.alerts.length > 1 ? card.alerts.length + " things to decide"
           : card.checking ? "Having a look around"
           : card.bad > 0 ? "Protection is partly off"
           : "Protected"
    sub: card.stage === "missing" ? "It runs underneath the desktop, as part of the system. Restarting the computer starts it again."
       : card.busy ? card.job.doing + "…"
       : card.files ? "From the hourly copies of your home. A file comes back beside the one you have now, never over it."
       : card.quiet && card.off.length > 0 ? (card.off.length === 1 ? "1 thing is" : card.off.length + " things are") + " turned off. Nothing it sees leaves this computer."
       : "Rules and known-malware lists, no AI. Nothing it sees leaves this computer."
    working: card.stage === "looking" || card.job.doing !== "" || card.checking
    buttons: {
        if (card.stage === "looking")
            return []
        const close = { name: "protectorClose", text: "Close", off: card.busy }
        if (card.stage === "missing")
            return [{ name: "protectorAgain", text: "Look again", main: true }, close]
        if (card.files)
            return [{ name: "filesDone", text: "Done", main: true, off: card.busy }]
                .concat(card.job.copy > 0 ? [{ name: "filesUp", text: card.job.folder ? "Up a folder" : "Other times", off: card.busy }] : [])
        if (card.alerts.length > 0)
            return [close]
        if (card.off.length > 0)
            return [{ name: "protectorAllOn", text: card.off.length === 1 ? "Turn it on" : "Turn everything on", main: true, off: card.busy }, close]
        return [{ name: "protectorCheck", text: "Check now", off: card.busy || card.checking }, close]
    }
    onActed: name => {
        switch (name) {
        case "protectorAgain": return card.job.check()
        case "filesDone": return card.job.closeFiles()
        case "filesUp": return card.job.up()
        case "protectorAllOn":
            card.waiting = card.off.slice(1).map(r => r.name)
            return card.job.setSwitch(card.off[0].name, true)
        case "protectorCheck": return card.job.runCheck()
        case "protectorClose": return card.job.close()
        }
    }

    // The dog in the yard, which dozes off as things are turned off.
    picture: ProtectorPicture {
        clock: card.clock
        off: card.stage === "missing" ? 2 : card.stage === "done" ? card.off.length : 0
        looking: card.stage === "looking" || card.checking
        pleased: card.pleased
    }

    NoteTile {
        visible: card.job.problem !== ""
        text: card.job.problem
        tone: theme.bad
    }
    LookingTile {
        visible: card.stage === "looking"
        rows: 6
    }

    StepTile {
        visible: card.stage === "missing"
        title: "What to try"
        steps: ["Look again. It may only just be starting.", "Still not there? Save your work and restart the computer.", "Nothing is watching until it runs, so take care with new downloads."]
    }

    // To decide: each alert in Protector's own words, with its choices.
    Column {
        objectName: "protectorAlerts"
        visible: card.stage === "done" && !card.files && card.alerts.length > 0
        width: parent.width
        spacing: card.gap
        Repeater {
            model: card.stage === "done" ? card.alerts : []
            Said {
                required property var modelData
                required property int index
                objectName: "alert-" + modelData.rule
                tone: modelData.level === "island" ? theme.bad : theme.warn
                icon: modelData.rule === "startup" ? Icons.power : modelData.rule === "secrets" ? Icons.key : modelData.rule === "malware" ? Icons.bug : Icons.alert
                title: modelData.title
                detail: modelData.body
                Pill {
                    objectName: "alertStop"
                    visible: (modelData.actions || []).indexOf("stop") >= 0
                    enabled: !card.busy
                    implicitHeight: 40
                    filled: index === 0
                    text: "Stop it"
                    onClicked: card.job.stop(modelData.id)
                }
                Pill {
                    objectName: "alertFix"
                    visible: !!modelData.fix && !!modelData.fix.text
                    enabled: !card.busy
                    implicitHeight: 40
                    filled: index === 0
                    text: modelData.fix ? modelData.fix.text : ""
                    onClicked: card.job.fix(modelData.id)
                }
                Pill {
                    objectName: "alertKeep"
                    enabled: !card.busy
                    implicitHeight: 40
                    text: card.keepWords(modelData)
                    onClicked: card.job.keep(modelData.id)
                }
            }
        }
    }

    // What it set aside, each with the way back.
    Column {
        objectName: "protectorAside"
        visible: card.stage === "done" && !card.files && card.aside.length > 0
        width: parent.width
        spacing: card.gap
        Repeater {
            model: card.stage === "done" ? card.aside : []
            Said {
                required property var modelData
                tone: modelData.kind === "download" ? theme.bad : theme.warn
                icon: Icons.box
                title: modelData.name
                detail: "Set aside " + card.when(modelData.when) + ". "
                        + (modelData.kind === "download" ? "Matched " + (modelData.signature || "a known harmful program") + "." : "Stopped from starting by itself.")
                Pill {
                    enabled: !card.busy
                    implicitHeight: 40
                    text: "Put back"
                    onClicked: card.job.putBack(modelData.id)
                }
                Pill {
                    enabled: !card.busy
                    implicitHeight: 40
                    text: "Delete for good"
                    onClicked: card.job.remove(modelData.id)
                }
            }
        }
    }

    // What it watches.
    Tile {
        objectName: "protectorWatching"
        visible: card.stage === "done" && !card.files
        title: "Watching"
        TileGrid {
            // Two even rows on a monitor.
            least: card.narrowed === 1 ? 300 : 200
            Repeater {
                model: card.stage === "done" ? card.guards : []
                GuardTile {
                    required property var modelData
                    objectName: "protector-" + modelData.id
                    icon: modelData.icon
                    standing: modelData.state
                    title: modelData.title
                    detail: modelData.detail
                    switches: modelData.action !== ""
                    checked: modelData.on
                    enabled: !card.busy
                    onClicked: card.job.setSwitch(modelData.name, !modelData.on)
                }
            }
        }
    }
    Tile {
        visible: card.stage === "done" && !card.files
        title: card.chores.length > 1 ? "Checks and copies" : "Checks"
        Repeater {
            model: card.stage === "done" ? card.chores : []
            CardRow {
                required property var modelData
                objectName: "protector-" + modelData.id
                icon: modelData.icon
                standing: modelData.state
                title: modelData.title
                detail: modelData.detail
                button: card.busy ? "" : modelData.action
                onClicked: modelData.id === "weekly" ? card.job.runCheck() : card.job.openFiles()
            }
        }
    }

    // Bringing a file back: first the time, then the folders of that copy.
    NoteTile {
        objectName: "protectorBrought"
        visible: card.stage === "done" && card.files && card.job.brought !== ""
        text: "Brought back as “" + card.shortName(card.job.brought) + "”"
              + (card.job.folder ? " in " + card.shortName(card.job.folder) : " in your home folder")
              + ". The file you have now wasn't touched."
        tone: theme.good
    }
    Tile {
        objectName: "protectorFiles"
        visible: card.stage === "done" && card.files
        title: card.job.copy > 0
               ? "Your files at " + card.at(card.job.copyTime) + (card.job.folder ? "  ·  " + card.job.folder.split("/").join(" › ") : "")
               : "Pick a time to look back to"
        CardRow {
            visible: card.job.copy === 0 && card.job.copies.length === 0 && !card.busy
            icon: Icons.history
            title: "No hourly copies yet"
            detail: "The first is made within the hour."
        }
        CardRow {
            visible: card.job.copy > 0 && card.job.entries.length === 0 && !card.busy
            icon: Icons.folder
            title: "Nothing of yours in this folder at that time"
        }
        Repeater {
            model: card.job.copy === 0 ? card.job.copies : []
            CardRow {
                required property var modelData
                required property int index
                objectName: "copy-" + modelData.number
                icon: Icons.history
                title: card.at(modelData.time)
                detail: index === 0 ? "The newest copy" : ""
                opens: !card.busy
                onClicked: card.job.lookIn(modelData.number, "")
            }
        }
        Repeater {
            model: card.job.copy > 0 ? card.job.entries : []
            CardRow {
                required property var modelData
                objectName: "entry-" + modelData.name
                icon: modelData.folder ? Icons.folder : Icons.file
                title: modelData.name
                detail: modelData.folder ? "Folder" : card.bytes(modelData.size) + " · changed " + card.at(modelData.time)
                button: card.busy || modelData.folder ? "" : "Bring back"
                opens: !card.busy && modelData.folder
                onClicked: modelData.folder
                           ? card.job.lookIn(card.job.copy, card.job.folder ? card.job.folder + "/" + modelData.name : modelData.name)
                           : card.job.bringBack(modelData.name)
            }
        }
    }

    // Something said, on a tile of its own, with what can be done about it.
    component Said: Rectangle {
        id: said
        property color tone
        property string icon
        property string title
        property string detail
        default property alias ways: way.data
        width: parent ? parent.width : 0
        height: saying.implicitHeight + 32
        radius: theme.cardRadius
        color: theme.inset
        Rectangle {
            x: 16; y: 16
            width: 36; height: 36; radius: 18
            color: theme.soft(said.tone, 0.18)
            Icon {
                anchors.centerIn: parent
                width: 18; height: 18
                stroke: 1.9
                path: said.icon
                color: said.tone
            }
        }
        Column {
            id: saying
            x: 66; y: 16
            width: parent.width - x - 16
            spacing: 4
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: said.title
                color: theme.text
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: said.detail
                color: theme.quiet
                font.pixelSize: 15
            }
            Flow {
                id: way
                width: parent.width
                topPadding: 8
                spacing: 8
            }
        }
    }
}
