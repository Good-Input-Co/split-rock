// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Protector Helper, the Security page: what Protector asks the person to
// decide, what it watches, and what it set aside (src/app/ProtectorHelper.h).
// Every change goes through the register and the system's password prompt.
CardFrame {
    id: card
    objectName: "protectorCard"
    readonly property var job: helpers.protector
    readonly property string stage: card.job.stage
    readonly property var p: card.job.protection
    readonly property var alerts: card.job.alerts
    readonly property var aside: card.job.setAside
    readonly property bool working: card.job.doing !== ""
    readonly property var rows: card.watchRows()
    readonly property int bad: card.rows.filter(r => r.state === "bad").length
    readonly property int warn: card.rows.filter(r => r.state === "warn").length
    hue: card.stage === "missing" || card.alerts.some(a => a.level === "island") || card.bad > 0 ? "coral"
       : card.alerts.length > 0 || card.warn > 0 ? "amber" : "green"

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
        return then.toLocaleDateString(Qt.locale(), "d MMM")  // not translated: a date pattern
    }

    // What Protector watches, each as good, worth a look or a problem, with
    // its switch.
    function watchRows() {
        const rows = []
        const d = card.sense("downloads")
        rows.push({ id: "downloads", title: qsTr("Downloads"),
                    state: !d.available ? "warn" : d.on ? "good" : "bad",
                    detail: !d.available ? language.say(d.why) + " " + qsTr("Downloads aren't checked.")
                          : d.on ? card.p.checkedToday > 0 ? qsTr("Checked for known malware as they arrive; %1 today.").arg(card.p.checkedToday)
                                                          : qsTr("Checked for known malware as they arrive.")
                          : qsTr("Off: downloads aren't checked."),
                    action: d.available ? (d.on ? qsTr("Turn off") : qsTr("Turn on")) : "", name: "downloads", on: !!d.on })
        const s = card.sense("startup")
        rows.push({ id: "startup", title: qsTr("Starting by itself"),
                    state: s.on ? "good" : "bad",
                    detail: s.on ? qsTr("Anything new set to start is shown here first.")
                                 : qsTr("Off: a program could set itself to start without a word."),
                    action: s.on ? qsTr("Turn off") : qsTr("Turn on"), name: "startup", on: !!s.on })
        const k = card.sense("secrets")
        rows.push({ id: "secrets", title: qsTr("Passwords and keys"),
                    state: !k.available ? "warn" : k.on ? "good" : "bad",
                    detail: !k.available ? language.say(k.why)
                          : k.on ? "A program reading saved browser passwords, SSH keys or the password keeper is noticed."  // not translated: a second reader first
                          : "Off: a program could read saved passwords without a word.",  // not translated: a second reader first
                    action: k.available ? (k.on ? qsTr("Turn off") : qsTr("Turn on")) : "", name: "secrets", on: !!k.on })
        const f = card.sense("firewall")
        if (f.available)
            rows.push({ id: "firewall", title: qsTr("Firewall"),
                        state: f.on ? "good" : "bad",
                        detail: f.on ? qsTr("Nothing on the network can connect in. Apps connect out as usual.")
                                     : qsTr("Off: anything on the network can try to connect in."),
                        action: f.on ? qsTr("Turn off") : qsTr("Turn on"), name: "firewall", on: !!f.on })
        const t = card.sense("tightening")
        if (t.available)
            rows.push({ id: "tightening", title: qsTr("System tightening"),
                        state: t.on ? "good" : "warn",
                        detail: t.on ? qsTr("Kernel settings and parts a desktop never needs are locked down.")
                                     : qsTr("Off: the system's looser settings apply from the next start."),
                        action: t.on ? qsTr("Turn off") : qsTr("Turn on"), name: "tightening", on: !!t.on })
        const r = card.sense("remoteLogin")
        if (r.available)
            rows.push({ id: "remoteLogin", title: qsTr("Remote login"),
                        state: r.on ? "warn" : "good",
                        detail: r.on ? "On, with keys only: someone holding your key can sign in from another computer."  // not translated: a second reader first
                                     : "Off: no one can sign in from another computer.",  // not translated: a second reader first
                        action: r.on ? qsTr("Turn off") : qsTr("Turn on"), name: "remoteLogin", on: !!r.on })
        const w = card.p.weekly || ({})
        const warnings = (w.warnings || []).length
        rows.push({ id: "weekly", title: qsTr("Security check"),
                    state: !w.time ? "warn" : warnings > 0 ? "warn" : "good",
                    detail: card.p.checking ? qsTr("Checking now; it takes a minute or two.")
                          : !w.time ? qsTr("Not run yet. It runs by itself once a week.")
                          : warnings === 0 ? qsTr("Checked %1: nothing to fix.").arg(card.when(w.time))
                          : warnings === 1 ? qsTr("Checked %1: 1 thing worth a look. Health check copies it for help.").arg(card.when(w.time))
                          : qsTr("Checked %1: %2 things worth a look. Health check copies them for help.").arg(card.when(w.time)).arg(warnings),
                    action: card.p.checking ? "" : qsTr("Check now"), name: "weekly", on: false })
        // The hourly copies of the person's own files, where inputOS keeps them.
        const c = card.p.copies || ({})
        if (c.count > 0)
            rows.push({ id: "copies", title: qsTr("Hourly copies of your files"),
                        state: "good",
                        detail: "The newest is from %1. Bring back a file as it was, beside the one you have now.".arg(card.clock(c.newest)),  // not translated: a second reader first
                        action: qsTr("Bring a file back"), name: "copies", on: false })
        return rows
    }

    readonly property bool files: card.job.filesOpen

    // A copy's time, as a person says it: "10:00 today", "yesterday 16:00",
    // "18 Dec 09:00".
    function clock(iso) {
        if (!iso)
            return ""
        const then = new Date(iso)
        const time = then.toLocaleTimeString(Qt.locale(), "HH:mm")
        const day = card.when(iso)
        return day === qsTr("today") ? qsTr("%1 today").arg(time) : day === qsTr("yesterday") ? qsTr("yesterday %1").arg(time)
             : then.toLocaleDateString(Qt.locale(), "d MMM") + " " + time  // not translated: a date pattern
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
        case "startup": return "Keep it"  // not translated: a second reader first
        case "secrets": return "Allow it"  // not translated: a second reader first
        default: return "Got it"  // not translated: a second reader first
        }
    }

    CardHead {
        headingObjectName: "protectorHeading"
        tone: card.tone
        icon: Icons.shield
        spinning: card.working
        heading: card.files && card.stage === "done" ? qsTr("Bring a file back")
               : card.stage === "looking" ? qsTr("Looking at Protector")
               : card.stage === "missing" ? qsTr("Protector isn't running")
               : card.alerts.length === 1 ? qsTr("1 thing to decide")
               : card.alerts.length > 1 ? qsTr("%1 things to decide").arg(card.alerts.length)
               : card.bad > 0 ? qsTr("Protection is partly off")
               : qsTr("Protected")
        sub: card.stage === "missing" ? qsTr("It runs underneath the desktop, as part of the system. Restarting the computer starts it again.")
           : card.working ? language.say(card.job.doing) + "…"
           : card.files ? "From the hourly copies of your home. A file comes back beside the one you have now, never over it."  // not translated: a second reader first
           : qsTr("Rules and known-malware lists, no AI. Nothing it sees leaves this computer.")
    }

    CardNote {
        visible: card.job.problem !== ""
        text: language.say(card.job.problem)
        tone: theme.bad
    }

    // How it stands, in colour, as Health check says it.
    Flow {
        visible: card.stage === "done" && !card.files
        width: card.innerWidth
        spacing: 16
        Repeater {
            model: [{ n: card.alerts.length, words: qsTr("to decide"),
                      color: card.alerts.some(a => a.level === "island") ? theme.bad : theme.warn },
                    { n: card.aside.length, words: qsTr("set aside"), color: theme.bad },
                    { n: card.rows.filter(r => r.state === "good").length, words: qsTr("on guard"), color: theme.good }].filter(c => c.n > 0)
            Item {
                height: 20
                width: tally.implicitWidth
                Row {
                    id: tally
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8; height: 8; radius: 4
                        color: modelData.color
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: modelData.n + " " + modelData.words
                        color: theme.quiet
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                }
            }
        }
    }

    Column {
        visible: card.stage === "looking"
        width: card.innerWidth
        spacing: 8
        Repeater {
            model: 4
            Rectangle {
                width: card.innerWidth
                height: 56; radius: theme.cardRadius
                color: theme.inset
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    NumberAnimation { from: 0.5; to: 1; duration: 700; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 1; to: 0.5; duration: 700; easing.type: Easing.InOutSine }
                }
            }
        }
    }

    // To decide: each alert in Protector's own words, with its choices.
    Column {
        objectName: "protectorAlerts"
        visible: card.stage === "done" && !card.files && card.alerts.length > 0
        width: card.innerWidth
        spacing: 8
        Repeater {
            model: card.stage === "done" ? card.alerts : []
            Rectangle {
                objectName: "alert-" + modelData.rule
                width: card.innerWidth
                height: alertColumn.implicitHeight + 24
                radius: theme.cardRadius
                color: theme.inset
                Column {
                    id: alertColumn
                    x: 12
                    y: 12
                    width: parent.width - 24
                    spacing: 12
                    Row {
                        width: parent.width
                        spacing: 0
                        Item {
                            width: 32; height: 24
                            Rectangle {
                                anchors.centerIn: parent
                                width: 10; height: 10; radius: 5
                                color: modelData.level === "island" ? theme.bad : theme.warn
                            }
                        }
                        Column {
                            width: parent.width - 44
                            x: 12
                            spacing: 4
                            Text {
                                width: parent.width
                                text: language.say(modelData.title)
                                textFormat: Text.PlainText
                                color: theme.text
                                font.pixelSize: 16
                                font.weight: Font.Medium
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                width: parent.width
                                text: language.say(modelData.body)
                                textFormat: Text.PlainText
                                color: theme.quiet
                                font.pixelSize: 14
                                lineHeight: 1.3
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                    Flow {
                        x: 44
                        width: parent.width - 44
                        spacing: 10
                        Pill {
                            objectName: "alertStop"
                            visible: (modelData.actions || []).indexOf("stop") >= 0
                            enabled: !card.working
                            implicitHeight: 40
                            padding: 16
                            fontSize: 15
                            filled: true
                            tone: card.tone
                            toneInk: theme.hueInk
                            text: "Stop it"  // not translated: a second reader first
                            onClicked: card.job.stop(modelData.id)
                        }
                        Pill {
                            objectName: "alertFix"
                            visible: !!modelData.fix && !!modelData.fix.text
                            enabled: !card.working
                            implicitHeight: 40
                            padding: 16
                            fontSize: 15
                            filled: true
                            tone: card.tone
                            toneInk: theme.hueInk
                            text: modelData.fix ? language.say(modelData.fix.text) : ""
                            onClicked: card.job.fix(modelData.id)
                        }
                        Pill {
                            objectName: "alertKeep"
                            enabled: !card.working
                            implicitHeight: 40
                            padding: 16
                            fontSize: 15
                            text: card.keepWords(modelData)
                            onClicked: card.job.keep(modelData.id)
                        }
                    }
                }
            }
        }
    }

    // What it set aside, each with the way back.
    Column {
        objectName: "protectorAside"
        visible: card.stage === "done" && !card.files && card.aside.length > 0
        width: card.innerWidth
        spacing: 8
        Text {
            text: "Set aside"  // not translated: a second reader first
            color: theme.quiet
            font.pixelSize: 13
            font.weight: Font.Medium
        }
        Repeater {
            model: card.stage === "done" ? card.aside : []
            Rectangle {
                width: card.innerWidth
                height: asideColumn.implicitHeight + 24
                radius: theme.cardRadius
                color: theme.inset
                Column {
                    id: asideColumn
                    x: 12
                    y: 12
                    width: parent.width - 24
                    spacing: 12
                    Row {
                        width: parent.width
                        Item {
                            width: 32; height: 24
                            Rectangle {
                                anchors.centerIn: parent
                                width: 10; height: 10; radius: 5
                                color: modelData.kind === "download" ? theme.bad : theme.warn
                            }
                        }
                        Column {
                            x: 12
                            width: parent.width - 44
                            spacing: 4
                            Text {
                                width: parent.width
                                text: modelData.name
                                textFormat: Text.PlainText
                                color: theme.text
                                font.pixelSize: 16
                                font.weight: Font.Medium
                                elide: Text.ElideMiddle
                            }
                            Text {
                                width: parent.width
                                textFormat: Text.PlainText
                                text: (modelData.kind === "download"
                                       ? qsTr("Matched %1").arg(modelData.signature || qsTr("a known harmful program"))
                                       : qsTr("Stopped from starting by itself"))
                                      + " · " + card.when(modelData.when)
                                color: theme.quiet
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                    Flow {
                        x: 44
                        width: parent.width - 44
                        spacing: 10
                        Pill {
                            enabled: !card.working
                            implicitHeight: 40
                            padding: 16
                            fontSize: 15
                            text: "Put back"  // not translated: a second reader first
                            onClicked: card.job.putBack(modelData.id)
                        }
                        Pill {
                            enabled: !card.working
                            implicitHeight: 40
                            padding: 16
                            fontSize: 15
                            text: "Delete for good"  // not translated: a second reader first
                            onClicked: card.job.remove(modelData.id)
                        }
                    }
                }
            }
        }
    }

    // What it watches.
    Column {
        objectName: "protectorWatching"
        visible: card.stage === "done" && !card.files
        width: card.innerWidth
        spacing: 8
        Text {
            visible: card.alerts.length > 0 || card.aside.length > 0
            text: qsTr("Watching")
            color: theme.quiet
            font.pixelSize: 13
            font.weight: Font.Medium
        }
        Repeater {
            model: card.stage === "done" ? card.rows : []
            CardRow {
                objectName: "protector-" + modelData.id
                standing: modelData.state
                tone: modelData.state === "bad" ? theme.bad : modelData.state === "warn" ? theme.warn : theme.good
                title: modelData.title
                detail: modelData.detail
                trailing: card.working ? "" : modelData.action
                acts: !card.working && modelData.action !== ""
                onClicked: modelData.id === "weekly" ? card.job.runCheck()
                         : modelData.id === "copies" ? card.job.openFiles()
                         : card.job.setSwitch(modelData.name, !modelData.on)
            }
        }
    }

    // Bringing a file back: first the time, then the folders of that copy.
    Column {
        objectName: "protectorFiles"
        visible: card.stage === "done" && card.files
        width: card.innerWidth
        spacing: 8
        Text {
            width: parent.width
            text: card.job.copy > 0
                  ? qsTr("Your files at %1").arg(card.clock(card.job.copyTime)) + (card.job.folder ? "  ·  " + card.job.folder.split("/").join(" › ") : "")
                  : qsTr("Pick a time to look back to")
            textFormat: Text.PlainText
            color: theme.quiet
            font.pixelSize: 13
            font.weight: Font.Medium
            elide: Text.ElideMiddle
        }
        CardNote {
            objectName: "protectorBrought"
            visible: card.job.brought !== ""
            text: "Brought back as “" + card.shortName(card.job.brought) + "”"  // not translated: a second reader first
                  + (card.job.folder ? " in " + card.shortName(card.job.folder) : " in your home folder")  // not translated: a second reader first
                  + ". The file you have now wasn't touched."  // not translated: a second reader first
            tone: theme.good
        }
        Text {
            visible: card.job.copy === 0 && card.job.copies.length === 0 && !card.working
            width: parent.width
            text: qsTr("No hourly copies yet. The first is made within the hour.")
            color: theme.quiet
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }
        Repeater {
            model: card.job.copy === 0 ? card.job.copies : []
            CardRow {
                objectName: "copy-" + modelData.number
                title: card.clock(modelData.time)
                detail: index === 0 ? qsTr("The newest copy") : ""
                trailing: qsTr("Look")
                acts: !card.working
                onClicked: card.job.lookIn(modelData.number, "")
            }
        }
        Text {
            visible: card.job.copy > 0 && card.job.entries.length === 0 && !card.working
            width: parent.width
            text: qsTr("Nothing of yours in this folder at that time.")
            color: theme.quiet
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }
        Repeater {
            model: card.job.copy > 0 ? card.job.entries : []
            CardRow {
                objectName: "entry-" + modelData.name
                title: modelData.name
                detail: modelData.folder ? qsTr("Folder") : qsTr("%1 · changed %2").arg(card.bytes(modelData.size)).arg(card.clock(modelData.time))
                trailing: card.working ? "" : modelData.folder ? qsTr("Open") : qsTr("Bring back")
                acts: !card.working
                onClicked: modelData.folder
                           ? card.job.lookIn(card.job.copy, card.job.folder ? card.job.folder + "/" + modelData.name : modelData.name)
                           : card.job.bringBack(modelData.name)
            }
        }
    }

    Flow {
        width: card.innerWidth
        spacing: 10
        visible: card.stage === "done" && card.files
        Pill {
            objectName: "filesUp"
            visible: card.job.copy > 0
            enabled: !card.working
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: card.job.folder ? qsTr("Up a folder") : qsTr("Other times")
            onClicked: card.job.up()
        }
        Pill {
            objectName: "filesDone"
            enabled: !card.working
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Done")
            onClicked: card.job.closeFiles()
        }
    }

    Flow {
        width: card.innerWidth
        spacing: 10
        visible: (card.stage === "done" && !card.files) || card.stage === "missing"
        Pill {
            visible: card.stage === "done"
            enabled: !card.working
            implicitHeight: 44
            padding: 16
            fontSize: 15
            iconPath: Icons.refresh
            text: qsTr("Look again")
            onClicked: card.job.check()
        }
        Pill {
            objectName: "protectorClose"
            enabled: !card.working
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Close")
            onClicked: card.job.close()
        }
    }
}
