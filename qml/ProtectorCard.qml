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
            return qsTr("today")
        if (days === 1)
            return qsTr("yesterday")
        if (days < 7)
            return qsTr("%1 days ago").arg(days)
        return then.toLocaleDateString(Qt.locale(), qsTr("d MMM", "how a day is written"))
    }

    // What Protector watches, each as good, worth a look or a problem, with
    // its switch.
    function watchRows() {
        const rows = []
        const d = card.sense("downloads")
        rows.push({ id: "downloads", icon: Icons.download, title: qsTr("Downloads"),
                    state: !d.available ? "warn" : d.on ? "good" : "bad",
                    detail: !d.available ? language.say(d.why) + " " + qsTr("Downloads aren't checked.")
                          : d.on ? card.p.checkedToday > 0 ? qsTr("Checked for known malware as they arrive; %1\u00a0today.").arg(card.p.checkedToday)
                                                           : qsTr("Checked for known malware as they arrive.")
                          : qsTr("Off: downloads aren't checked."),
                    action: d.available ? (d.on ? qsTr("Turn off") : qsTr("Turn on")) : "", name: "downloads", on: !!d.on })
        const s = card.sense("startup")
        rows.push({ id: "startup", icon: Icons.power, title: qsTr("Starting by itself"),
                    state: s.on ? "good" : "bad",
                    detail: s.on ? qsTr("Anything new set to start is shown here first.")
                                 : qsTr("Off: a program could set itself to start without a word."),
                    action: s.on ? qsTr("Turn off") : qsTr("Turn on"), name: "startup", on: !!s.on })
        const k = card.sense("secrets")
        rows.push({ id: "secrets", icon: Icons.key, title: qsTr("Passwords and keys"),
                    state: !k.available ? "warn" : k.on ? "good" : "bad",
                    detail: !k.available ? language.say(k.why)
                          : k.on ? qsTr("A program reading saved browser passwords, SSH keys or the password keeper is noticed.")
                          : qsTr("Off: a program could read saved passwords without a word."),
                    action: k.available ? (k.on ? qsTr("Turn off") : qsTr("Turn on")) : "", name: "secrets", on: !!k.on })
        const f = card.sense("firewall")
        if (f.available)
            rows.push({ id: "firewall", icon: Icons.shield, title: qsTr("Firewall"),
                        state: f.on ? "good" : "bad",
                        detail: f.on ? qsTr("Nothing on the network can connect in. Apps connect out as usual.")
                                     : qsTr("Off: anything on the network can try to connect in."),
                        action: f.on ? qsTr("Turn off") : qsTr("Turn on"), name: "firewall", on: !!f.on })
        const t = card.sense("tightening")
        if (t.available)
            rows.push({ id: "tightening", icon: Icons.lock, title: qsTr("System tightening"),
                        state: t.on ? "good" : "warn",
                        detail: t.on ? qsTr("Kernel settings and parts a desktop never needs are locked down.")
                                     : qsTr("Off: the system's looser settings apply from the next start."),
                        action: t.on ? qsTr("Turn off") : qsTr("Turn on"), name: "tightening", on: !!t.on })
        const r = card.sense("remoteLogin")
        if (r.available)
            rows.push({ id: "remoteLogin", icon: Icons.monitor, title: qsTr("Remote login"),
                        state: r.on ? "warn" : "good",
                        detail: !r.on ? qsTr("Off: no one can sign in from another computer.")
                              : r.keysOnly === false ? qsTr("On, and it may let anyone with a password sign in from another computer. Turn it off.")
                              : qsTr("On, with keys only: someone holding your key can sign in from another computer."),
                        action: r.on ? qsTr("Turn off") : qsTr("Turn on"), name: "remoteLogin", on: !!r.on })
        const w = card.p.weekly || ({})
        const warnings = (w.warnings || []).length
        rows.push({ id: "weekly", icon: Icons.pulse, title: qsTr("Security check"),
                    state: !w.time ? "warn" : warnings > 0 ? "warn" : "good",
                    detail: card.p.checking ? qsTr("Checking now; it takes a minute or two.")
                          : !w.time ? qsTr("Not run yet. It runs by itself once a week.")
                          : warnings === 0 ? qsTr("Checked %1: nothing to fix.").arg(card.when(w.time))
                          : warnings === 1 ? qsTr("Checked %1: 1 thing worth a look. Health check copies them for help.").arg(card.when(w.time))
                          : qsTr("Checked %1: %2 things worth a look. Health check copies them for help.").arg(card.when(w.time)).arg(warnings),
                    action: card.p.checking ? "" : qsTr("Check now"), name: "weekly", on: false })
        // The hourly copies of the person's own files, where inputOS keeps them.
        const c = card.p.copies || ({})
        if (c.count > 0)
            rows.push({ id: "copies", icon: Icons.history, title: qsTr("Hourly copies of your files"),
                        state: "good",
                        detail: qsTr("The newest is from %1. Bring back a file as it was, beside the one you have now.").arg(card.at(c.newest)),
                        action: qsTr("Bring a file back"), name: "copies", on: false })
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
        return day === qsTr("today") ? qsTr("%1 today").arg(time) : day === qsTr("yesterday") ? qsTr("yesterday %1").arg(time)
             : then.toLocaleDateString(Qt.locale(), qsTr("d MMM", "how a day is written")) + " " + time
    }

    function bytes(n) {
        if (n >= 1073741824)
            return language.say((n / 1073741824).toFixed(1) + "\u00a0GB")
        if (n >= 1048576)
            return language.say(Math.round(n / 1048576) + "\u00a0MB")
        if (n >= 1024)
            return language.say(Math.round(n / 1024) + "\u00a0KB")
        return qsTr("%1\u00a0bytes").arg(n)
    }

    function shortName(path) {
        const parts = path.split("/")
        return parts[parts.length - 1]
    }

    function keepWords(alert) {
        switch (alert.rule) {
        case "startup": return qsTr("Keep it", "a program that starts by itself")
        case "secrets": return qsTr("Allow it")
        default: return qsTr("Got it")
        }
    }

    headingName: "protectorHeading"
    heading: card.files && card.stage === "done" ? qsTr("Bring a file back")
           : card.stage === "looking" ? qsTr("Looking at Protector")
           : card.stage === "missing" ? qsTr("Protector isn't running")
           : card.alerts.length === 1 ? qsTr("1 thing to decide")
           : card.alerts.length > 1 ? qsTr("%1 things to decide").arg(card.alerts.length)
           : card.checking ? qsTr("Having a look around")
           : card.bad > 0 ? qsTr("Protection is partly off")
           : qsTr("Protected")
    sub: card.stage === "missing" ? qsTr("It runs underneath the desktop, as part of the system. Restarting the computer starts it again.")
       : card.busy ? language.say(card.job.doing) + "…"
       : card.files ? qsTr("From the hourly copies of your home. A file comes back beside the one you have now, never over it.")
       : card.quiet && card.off.length > 0 ? (card.off.length === 1 ? qsTr("1 thing is turned off. Nothing it sees leaves this computer.")
                                                                  : qsTr("%1 things are turned off. Nothing it sees leaves this computer.").arg(card.off.length))
       : qsTr("Rules and known-malware lists, no AI. Nothing it sees leaves this computer.")
    working: card.stage === "looking" || card.job.doing !== "" || card.checking
    buttons: {
        if (card.stage === "looking")
            return []
        const close = { name: "protectorClose", text: qsTr("Close"), off: card.busy }
        if (card.stage === "missing")
            return [{ name: "protectorAgain", text: qsTr("Look again"), main: true }, close]
        if (card.files)
            return [{ name: "filesDone", text: qsTr("Done"), main: true, off: card.busy }]
                .concat(card.job.copy > 0 ? [{ name: "filesUp", text: card.job.folder ? qsTr("Up a folder") : qsTr("Other times"), off: card.busy }] : [])
        if (card.alerts.length > 0)
            return [close]
        if (card.off.length > 0)
            return [{ name: "protectorAllOn", text: card.off.length === 1 ? qsTr("Turn it on") : qsTr("Turn everything on"), main: true, off: card.busy }, close]
        return [{ name: "protectorCheck", text: qsTr("Check now"), off: card.busy || card.checking }, close]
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
        text: language.say(card.job.problem)
        tone: theme.bad
    }
    LookingTile {
        visible: card.stage === "looking"
        rows: 6
    }

    StepTile {
        visible: card.stage === "missing"
        title: qsTr("What to try")
        steps: [qsTr("Look again. It may only just be starting."), qsTr("Still not there? Save your work and restart the computer."), qsTr("Nothing is watching until it runs, so take care with new downloads.")]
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
                title: language.say(modelData.title)
                detail: language.say(modelData.body)
                Pill {
                    objectName: "alertStop"
                    visible: (modelData.actions || []).indexOf("stop") >= 0
                    enabled: !card.busy
                    implicitHeight: 40
                    filled: index === 0
                    text: qsTr("Stop it")
                    onClicked: card.job.stop(modelData.id)
                }
                Pill {
                    objectName: "alertFix"
                    visible: !!modelData.fix && !!modelData.fix.text
                    enabled: !card.busy
                    implicitHeight: 40
                    filled: index === 0
                    text: modelData.fix ? language.say(modelData.fix.text) : ""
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
                detail: modelData.kind === "download" ? qsTr("Set aside %1. Matched %2.").arg(card.when(modelData.when)).arg(modelData.signature || qsTr("a known harmful program"))
                                                      : qsTr("Set aside %1. Stopped from starting by itself.").arg(card.when(modelData.when))
                Pill {
                    enabled: !card.busy
                    implicitHeight: 40
                    text: qsTr("Put back")
                    onClicked: card.job.putBack(modelData.id)
                }
                Pill {
                    enabled: !card.busy
                    implicitHeight: 40
                    text: qsTr("Delete for good")
                    onClicked: card.job.remove(modelData.id)
                }
            }
        }
    }

    // What it watches.
    Tile {
        objectName: "protectorWatching"
        visible: card.stage === "done" && !card.files
        title: qsTr("Watching")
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
        title: card.chores.length > 1 ? qsTr("Checks and copies") : qsTr("Checks")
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
        text: card.job.folder ? qsTr("Brought back as “%1” in %2. The file you have now wasn't touched.").arg(card.shortName(card.job.brought)).arg(card.shortName(card.job.folder))
                              : qsTr("Brought back as “%1” in your home folder. The file you have now wasn't touched.").arg(card.shortName(card.job.brought))
        tone: theme.good
    }
    Tile {
        objectName: "protectorFiles"
        visible: card.stage === "done" && card.files
        title: card.job.copy > 0
               ? qsTr("Your files at %1").arg(card.at(card.job.copyTime)) + (card.job.folder ? "  ·  " + card.job.folder.split("/").join(" › ") : "")
               : qsTr("Pick a time to look back to")
        CardRow {
            visible: card.job.copy === 0 && card.job.copies.length === 0 && !card.busy
            icon: Icons.history
            title: qsTr("No hourly copies yet")
            detail: qsTr("The first is made within the hour.")
        }
        CardRow {
            visible: card.job.copy > 0 && card.job.entries.length === 0 && !card.busy
            icon: Icons.folder
            title: qsTr("Nothing of yours in this folder at that time")
        }
        Repeater {
            model: card.job.copy === 0 ? card.job.copies : []
            CardRow {
                required property var modelData
                required property int index
                objectName: "copy-" + modelData.number
                icon: Icons.history
                title: card.at(modelData.time)
                detail: index === 0 ? qsTr("The newest copy") : ""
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
                detail: modelData.folder ? qsTr("Folder") : qsTr("%1 · changed %2").arg(card.bytes(modelData.size)).arg(card.at(modelData.time))
                button: card.busy || modelData.folder ? "" : qsTr("Bring back")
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
