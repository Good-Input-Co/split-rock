// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import co.goodinput.scene
import "qrc:/goodinput/scene"
import "Icons.js" as Icons

// Backup: a copy of the person's files on another drive, kept up by itself,
// and got back from it, here or on a new computer (src/app/Backup.h,
// docs/BACKUP.md).
HelperPage {
    id: card
    objectName: "backupCard"
    readonly property var job: helpers.backup
    readonly property string stage: job.stage
    readonly property string drive: language.say(job.drive)
    readonly property bool setting: stage === "password" || stage === "change"
    readonly property bool typed: first.text.length >= 8 && first.text === again.text
    readonly property bool two: tileWidth >= 600
    // All of the backup's dates, not only the newest.
    property bool older: false
    property bool copied: false
    property bool shown: false
    // Whether what is on the drive goes too, once backups stop.
    property bool wipe: false

    readonly property var icons: ({ pictures: Icons.image, videos: Icons.play, documents: Icons.file, music: Icons.music, desktop: Icons.monitor,
                                    downloads: Icons.download, settings: Icons.sliders, folder: Icons.folder })

    onStageChanged: {
        copied = false
        if (stage === "ending")
            wipe = false
        if (stage !== "changing" && stage !== "starting") {
            first.text = again.text = ""
            shown = false
        }
        if (stage !== "opening")
            secret.text = ""
        scroller.contentY = 0
        if (stage === "password" || stage === "change")
            Qt.callLater(() => first.forceActiveFocus())
        else if (stage === "open")
            Qt.callLater(() => secret.forceActiveFocus())
    }

    function upper(words) { return words.charAt(0).toUpperCase() + words.slice(1) }
    readonly property string lastWords: job.lastDay === "" ? "" : language.say(job.lastDay) + ", " + language.say(job.lastTime)

    working: ["looking", "starting", "closing", "making", "checking", "changing", "opening", "undoing", "stopping"].indexOf(stage) >= 0
             || ((stage === "running" || stage === "bringing") && job.share <= 0)
    share: (stage === "running" || stage === "bringing") && job.share > 0 ? job.share : -1
    shareWords: language.say(job.progressWords)
    shareEnd: language.say(job.leftWords)

    // A backup's line, which names the drive last when there are more.
    function foundLine(line) {
        const at = line.lastIndexOf(" · On ")
        return at < 0 ? language.say(line) : language.say(line.slice(0, at)) + " · " + qsTr("On %1").arg(line.slice(at + 6))
    }

    heading: {
        switch (stage) {
        case "looking": return qsTr("Looking at your backup")
        case "password": return qsTr("Lock it with a password")
        case "starting": return qsTr("Getting %1 ready").arg(drive)
        case "running": return qsTr("Backing up to %1").arg(drive)
        case "home": return (job.lastDays <= 1 ? qsTr("Backed up %1") : qsTr("Last backed up %1")).arg(language.say(job.lastDay))
        case "closing": return qsTr("Closing %1").arg(drive)
        case "safe": return qsTr("You can unplug %1").arg(drive)
        case "away": return job.lastDays >= 14 ? qsTr("%1 days without a backup").arg(job.lastDays) : qsTr("The drive is away")
        case "cut": return job.first ? qsTr("The first backup isn't finished") : job.cameOut ? qsTr("The drive came out halfway") : qsTr("The last backup was cut short")
        case "full": return job.shortWords !== "" ? qsTr("The drive is too small") : qsTr("The drive is full")
        case "making": return qsTr("Making room")
        case "damaged": return qsTr("Part of the backup is damaged")
        case "checking": return qsTr("Checking every file")
        case "change": return qsTr("Change the password")
        case "changing": return qsTr("Changing the password")
        case "ending": return qsTr("Stop backing up here?")
        case "stopping": return wipe ? qsTr("Deleting the backup") : qsTr("Stopping")
        case "found": return card.several ? qsTr("Pick a backup") : job.hasOwn ? qsTr("Another backup is here") : qsTr("Your files are here")
        case "open": return qsTr("Type its password")
        case "opening": return qsTr("Opening the backup")
        case "pick": return job.chosenSize !== "" ? qsTr("%1 to bring back").arg(language.say(job.chosenSize)) : qsTr("Pick what comes back")
        case "bringing": return qsTr("Bringing your files back")
        case "back": return job.missing.length > 0 || job.shut.length > 0 ? qsTr("Most of your files are back") : qsTr("Your files are back")
        case "undoing": return qsTr("Taking them out again")
        case "failed": return qsTr("That didn't work")
        }
        return job.replacing ? qsTr("Use another drive") : qsTr("No backup yet")
    }
    sub: {
        switch (stage) {
        case "looking": return ""
        case "password": return qsTr("Anyone could pick up %1. Without the password, nobody can read what's on it.").arg(drive)
        case "starting": return qsTr("Nothing on it is erased.")
        case "running": return job.elsewhere ? qsTr("It started by itself, as it does every day. You can close this.") : qsTr("You can close this, and it carries on. The computer stays awake until it's done.")
        case "home": return qsTr("At %1, to %2. It runs by itself every day while the drive is in.").arg(language.say(job.lastTime)).arg(drive)
        case "closing": return qsTr("The last of it is being written.")
        case "safe": return qsTr("Your backup from %1 is on it. Keep it somewhere else if you can, and plug it in again within a week or two.").arg(language.say(job.lastDay))
        case "away": return job.lastDays >= 14 ? qsTr("%1 was last here on %2. Plug it in, and it catches up by itself.").arg(drive).arg(language.say(job.lastDay))
                                                : qsTr("Last backup %1. Plug in %2, and it catches up by itself.").arg(lastWords).arg(drive)
        case "cut": return job.first ? (job.here ? qsTr("What was copied is safe on the drive, and it carries on from there.") : qsTr("Plug %1 back in, and it carries on from where it was.").arg(drive))
                                     : (job.here ? qsTr("Nothing is lost. The backup from %1 is whole, and this one carries on from where it was.")
                                                 : qsTr("Nothing is lost. The backup from %1 is whole, and this one carries on when the drive is back.")).arg(language.say(job.lastDay))
        case "full": return job.shortWords !== "" ? language.say(job.shortWords) + ". " + qsTr("Nothing was copied.") : qsTr("The last backup didn't fit. The one from %1 is safe on it.").arg(language.say(job.lastDay))
        case "making": return qsTr("The oldest dates go. Files you still have stay in the newer ones.")
        case "damaged": return qsTr("%1 may be wearing out. Your files on this computer are fine.").arg(drive)
        case "checking": return qsTr("It reads the whole backup and compares it. You can close this, and it carries on.")
        case "change": return qsTr("The new one opens the backup from now on, and the old one doesn't.")
        case "ending": return qsTr("Nothing starts by itself again, even with %1 plugged in. Your files on this computer stay as they are.").arg(drive)
        case "stopping": return wipe ? qsTr("Leave %1 in until it's done.").arg(drive) : ""
        case "found": return card.several ? qsTr("%1 are here. Pick the one with your files, and bring them to this computer.").arg(job.backups.length)
                                          : (job.replacing ? qsTr("%1 has a backup.") : qsTr("%1 has a backup with files in it. Bring them to this computer?")).arg(drive)
        case "open": return qsTr("The one you picked when you made the backup.")
        case "pick": return qsTr("From %1. Nothing you have here is replaced.").arg(language.say(job.dateWords))
        case "bringing": return qsTr("They're checked here before any of them takes its place.")
        case "back": return job.missing.length > 0 ? qsTr("Some of them couldn't be read from the drive. The rest are in place.")
                          : job.shut.length > 0 ? (job.shut.length === 1 ? qsTr("A folder here can't be written to, so some stayed in the backup. The rest are in place.")
                                                                          : qsTr("Some folders here can't be written to, so some stayed in the backup. The rest are in place."))
                          : job.newComputer ? qsTr("Where they were on your old computer.") : qsTr("Where they were. Nothing was replaced.")
        case "failed": return language.say(job.why)
        case "changing":
        case "opening":
        case "undoing": return ""
        }
        return job.replacing ? qsTr("The one you have now keeps what is on it, and still opens.")
                             : qsTr("If this computer broke or went missing, your files would go with it. Keep a copy on another drive.")
    }
    buttons: {
        const close = { name: "backupClose", text: qsTr("Close") }
        switch (stage) {
        case "password": return [{ name: "backupStart", text: qsTr("Start the backup"), main: true, off: !typed }, { name: "backupBack", text: qsTr("Back") }]
        case "running": return job.elsewhere ? [close] : [{ name: "backupStop", text: qsTr("Stop") }, close]
        case "checking": return [{ name: "backupStop", text: qsTr("Stop") }, close]
        case "home": return [{ name: "backupNow", text: qsTr("Back up now"), main: true }, { name: "backupUnplug", text: qsTr("Unplug safely") }]
        case "safe": return [{ name: "backupClose", text: qsTr("Done"), main: true }]
        case "away": return [close]
        case "cut": return job.here ? [{ name: "backupNow", text: qsTr("Carry on"), main: true }, close] : [close]
        case "full": return job.oldest.length > 0 && job.shortWords === ""
                            ? [{ name: "backupRoom", text: qsTr("Make room"), main: true }, { name: "backupAnother", text: qsTr("Use another drive") }]
                            : [{ name: "backupAnother", text: qsTr("Use another drive"), main: true }, { name: "backupNow", text: qsTr("Try again") }]
        case "damaged": return [{ name: "backupAnother", text: qsTr("Use another drive"), main: true }, { name: "backupClose", text: qsTr("Not now") }]
        case "change": return [{ name: "backupChange", text: qsTr("Change it"), main: true, off: !typed }, { name: "backupBack", text: qsTr("Back") }]
        case "ending": return [{ name: "backupEnd", text: wipe ? qsTr("Stop and delete it") : qsTr("Stop backing up"), main: true }, { name: "backupBack", text: qsTr("Back") }]
        case "found": return [{ name: "backupGet", text: qsTr("Get them back"), main: true }, { name: "backupPass", text: qsTr("Not now") }]
        case "open": return [{ name: "backupOpen", text: qsTr("Open it"), main: true, off: secret.text === "" }, { name: "backupBack", text: qsTr("Back") }]
        case "pick": return [{ name: "backupBring", text: qsTr("Bring them back"), main: true, off: !job.anything }, { name: "backupBack", text: qsTr("Back") }]
        case "bringing": return [{ name: "backupStop", text: qsTr("Stop") }]
        case "back": return job.canUndo ? [{ name: "backupDone", text: qsTr("Done"), main: true }, { name: "backupUndo", text: qsTr("Undo") }] : [{ name: "backupDone", text: qsTr("Done"), main: true }]
        case "failed": return [{ name: "backupAgain", text: qsTr("Look again"), main: true }, close]
        case "none": return [{ name: "backupUse", text: any ? qsTr("Use %1").arg(drive) : qsTr("Pick a drive"), main: true, off: !any },
                             job.replacing ? { name: "backupBack", text: qsTr("Back") } : { name: "backupClose", text: qsTr("Not now") }]
        }
        return []
    }
    readonly property bool any: job.drives.some(d => d.picked)
    // More than one backup to get files back from.
    readonly property bool several: stage === "found" && job.backups.length > 1
    onActed: name => {
        switch (name) {
        case "backupUse": return job.next()
        case "backupStart": return job.start(first.text)
        case "backupChange": return job.changePassword(first.text)
        case "backupBack":
        case "backupAgain": return job.back()
        case "backupNow": return job.backUp()
        case "backupStop": return job.stop()
        case "backupEnd": return job.end(wipe)
        case "backupUnplug": return job.unplug()
        case "backupRoom": return job.makeRoom()
        case "backupAnother": return job.useAnother()
        case "backupGet": return job.getThemBack()
        case "backupPass": return job.notThese()
        case "backupOpen": return job.open(secret.text)
        case "backupBring": return job.bringBack()
        case "backupUndo": return job.undo()
        case "backupDone": return job.newComputer ? job.close() : job.back()
        case "backupClose": return job.close()
        }
    }

    picture: BackupPicture {
        clock: card.clock
        name: card.job.drive === "the drive" ? "" : card.drive  // not translated: compared, not shown
        wrong: card.job.wrong
        untied: card.stage === "safe"
        asks: ["found", "open"].indexOf(card.stage) >= 0 || (card.stage === "opening" && !card.job.newComputer)
        // What it shows holds while the card is looking or between two steps.
        property string held: "none"
        readonly property string wanted: {
            switch (card.stage) {
            case "running": return "run"
            case "home": case "safe": case "closing": case "checking": case "change": case "changing": case "found": case "open": return "done"
            case "away": return "away"
            case "ending": return card.job.here ? "done" : "away"
            case "cut": return card.job.here ? "run" : "cut"
            case "full": case "making": return "full"
            case "damaged": return "bad"
            case "pick": case "bringing": case "back": case "undoing": return "open"
            case "none": case "password": case "starting": return "none"
            }
            return ""
        }
        function hold() {
            if (wanted === "")
                return
            held = wanted
            Qt.callLater(() => settled = true)
        }
        onWantedChanged: hold()
        Component.onCompleted: hold()
        pose: held
        packed: {
            switch (card.stage) {
            // How far one it only watches has got isn't known.
            case "running": return card.job.elsewhere ? 6 : Math.min(6, Math.floor(card.job.share * 6.4))
            case "cut": return 3
            case "full": case "making": return 4
            case "bringing": return 6 - Math.min(6, Math.floor(card.job.share * 6.4))
            case "back": return 0
            }
            return pose === "open" ? 6 : 0
        }
    }

    // The clipboard, through an edit nobody sees.
    TextEdit {
        id: clipboard
        visible: false
        textFormat: TextEdit.PlainText
    }
    Timer {
        id: copiedFor
        interval: 2500
        onTriggered: card.copied = false
    }

    // What has just happened, or why a step didn't.
    Tile {
        visible: note.title !== ""
        TileRow {
            id: note
            objectName: "backupNote"
            icon: card.job.noteBad || card.job.why !== "" ? Icons.alert : Icons.check
            tone: card.job.noteBad || card.job.why !== "" ? theme.warn : theme.good
            title: card.stage === "failed" || card.stage === "looking" ? "" : language.say(card.job.why !== "" ? card.job.why : card.job.note)
        }
    }

    // ------------------------------------------------ setting one up
    Tile {
        visible: card.stage === "none"
        title: qsTr("Pick a drive")
        Grid {
            width: parent.width
            columns: card.two ? Math.max(2, Math.min(3, card.job.drives.length)) : 1
            spacing: 8
            Repeater {
                model: card.stage === "none" ? card.job.drives : []
                Rectangle {
                    id: choice
                    required property var modelData
                    objectName: "drive-" + modelData.device
                    width: (parent.width - 8 * (parent.columns - 1)) / parent.columns
                    height: Math.max(card.two ? 132 : 72, tileWords.implicitHeight + (card.two ? 72 : 24))
                    radius: theme.cardRadius
                    // One that can't be picked is only read, so it lies flat.
                    color: modelData.ok ? "transparent" : theme.key
                    opacity: modelData.ok ? 1 : 0.6
                    activeFocusOnTab: modelData.ok
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: language.say(modelData.title)
                    Accessible.description: language.say(modelData.size) + ", " + language.say(modelData.detail)
                    Accessible.checkable: true
                    Accessible.checked: modelData.picked
                    Accessible.onPressAction: if (modelData.ok) card.job.pickDrive(modelData.device)
                    Keys.onReturnPressed: card.job.pickDrive(modelData.device)
                    Keys.onSpacePressed: card.job.pickDrive(modelData.device)
                    KeyFace {
                        visible: choice.modelData.ok
                        anchors.fill: parent
                        hovered: choiceArea.containsMouse
                        pressed: choiceArea.pressed
                    }
                    Rectangle {
                        visible: choice.modelData.picked
                        anchors.fill: parent
                        radius: choice.radius
                        color: "transparent"
                        border.width: 2
                        border.color: theme.text
                    }
                    MouseArea {
                        id: choiceArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: choice.modelData.ok
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: card.job.pickDrive(choice.modelData.device)
                    }
                    Icon {
                        x: 14; y: 14
                        width: 24; height: 24
                        stroke: 1.8
                        path: Icons.drive
                        color: theme.text
                    }
                    Icon {
                        visible: choice.modelData.picked
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        y: 16
                        width: 18; height: 18
                        stroke: 2.4
                        path: Icons.check
                        color: theme.text
                    }
                    Column {
                        id: tileWords
                        x: card.two ? 14 : 52
                        y: card.two ? 52 : 12
                        width: parent.width - x - (card.two ? 14 : 44)
                        spacing: 1
                        Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: language.say(choice.modelData.title); color: theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: language.say(choice.modelData.size) + " · " + language.say(choice.modelData.detail); color: theme.quiet; font.pixelSize: 14 }
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: choice.radius + 3
                        color: "transparent"
                        border.width: 2
                        border.color: theme.text
                        visible: choice.activeFocus
                    }
                }
            }
        }
        TileRow {
            objectName: "noDrives"
            visible: card.stage === "none" && card.job.drives.length === 0
            icon: Icons.drive
            title: qsTr("Plug in a USB drive")
            detail: qsTr("It shows here by itself. The drive this computer runs from can't hold its own backup")
        }
    }
    Tile {
        visible: card.stage === "none" && !card.job.replacing && card.job.drives.some(d => d.picked && !d.open)
        title: qsTr("Have a backup already?")
        TileRow { objectName: "backupLook"; icon: Icons.search; opens: true; raised: true; title: qsTr("Look for it on %1").arg(card.drive); detail: qsTr("Opens the drive. The files on it stay as they are"); onClicked: card.job.lookOnDrive() }
    }
    Tile {
        visible: (card.stage === "none" || (card.stage === "running" && !card.job.elsewhere)) && card.job.parts.length > 0
        title: card.stage === "running" ? qsTr("Going in") : qsTr("What goes in") + " · " + language.say(card.job.needed)
        Grid {
            id: goingIn
            width: parent.width
            columns: card.two ? 2 : 1
            columnSpacing: 8
            Repeater {
                model: card.stage === "none" || card.stage === "running" ? card.job.parts : []
                TileRow {
                    required property var modelData
                    width: (goingIn.width - 8 * (goingIn.columns - 1)) / goingIn.columns
                    icon: card.icons[modelData.icon]
                    title: language.say(modelData.name)
                    detail: language.say(modelData.files)
                    trailing: language.say(modelData.size)
                    progress: modelData.state
                }
            }
        }
        Aside { text: qsTr("Caches, the Trash and downloaded games stay out. They come back by themselves. Folders kept on another drive stay out too.") }
    }
    Facts {
        visible: card.stage === "none"
        facts: [{ icon: Icons.drive, title: qsTr("Nothing is erased"), detail: qsTr("The drive keeps what's on it") },
                { icon: Icons.lock, title: qsTr("Locked"), detail: qsTr("Nobody who finds it can read it") },
                { icon: Icons.refresh, title: qsTr("Every day"), detail: qsTr("By itself, while the drive is in") }]
    }
    Tile {
        visible: card.setting
        title: card.stage === "change" ? qsTr("Pick a new password") : qsTr("Pick a password")
        Grid {
            x: 8
            width: parent.width - 16
            columns: card.two ? 2 : 1
            spacing: 8
            readonly property real each: (width - 8 * (columns - 1)) / columns
            Field { id: first; objectName: "backupPassword"; width: parent.each; words: qsTr("Password"); eye: true; KeyNavigation.tab: again.input; onSent: again.forceActiveFocus() }
            Field { id: again; objectName: "backupPasswordAgain"; width: parent.each; words: qsTr("The same again"); onSent: if (card.typed) card.acted(card.stage === "change" ? "backupChange" : "backupStart") }
        }
        Aside {
            objectName: "backupHint"
            text: first.text.length > 0 && first.text.length < 8 ? (first.text.length === 7 ? qsTr("1 more to go") : qsTr("%1 more to go").arg(8 - first.text.length))
                : again.text !== "" && first.text !== again.text ? qsTr("The two aren't the same yet")
                : card.typed ? qsTr("Good. Write it down before you start.") : qsTr("At least 8 characters. A few words in a row work well.")
        }
    }
    Tile {
        visible: card.setting
        title: qsTr("When you'll need it")
        TileRow { icon: Icons.undo; title: qsTr("Getting files back on another computer"); detail: qsTr("It asks for this password. Nothing else opens the backup") }
        TileRow { icon: Icons.refresh; title: qsTr("Never for the daily backup"); detail: qsTr("This computer has a key of its own") }
        TileRow { icon: Icons.key; title: qsTr("If you forget it"); detail: qsTr("Set a new one here. If this computer is gone too, nobody can open the backup") }
    }
    Facts {
        visible: card.stage === "running"
        facts: [{ icon: Icons.plug, title: qsTr("If the drive comes out"), detail: qsTr("It carries on next time") },
                { icon: Icons.refresh, title: qsTr("Only what's new"), detail: qsTr("After the first one, it's much quicker") }]
    }

    // ------------------------------------------------ how it is
    Tile {
        visible: ["home", "safe"].indexOf(card.stage) >= 0 && card.job.missed.length > 0
        title: card.job.missed.length === 1 ? qsTr("One file couldn't be read") : qsTr("%1 files couldn't be read").arg(card.job.missed.length)
        Names { names: card.job.missed }
        Aside { text: qsTr("The rest is backed up. These are closed to your account, or were changing at the time.") }
    }
    Tile {
        visible: card.stage === "home"
        title: qsTr("Get files back")
        Grid {
            id: days
            width: parent.width
            columns: card.two ? 2 : 1
            spacing: 8
            Repeater {
                model: card.stage === "home" ? card.job.dates.slice(0, card.older ? undefined : 6) : []
                TileRow {
                    required property var modelData
                    objectName: "date-" + modelData.date.slice(0, 8)
                    width: (days.width - 8 * (days.columns - 1)) / days.columns
                    mark: modelData.day
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
                    opens: true
                    raised: true
                    onClicked: card.job.pickDate(modelData.date)
                }
            }
        }
        TileRow {
            visible: card.stage === "home" && card.job.dates.length === 0
            icon: Icons.history
            title: qsTr("Reading its dates")
        }
        Item {
            visible: card.job.dates.length > 6
            width: parent.width
            height: 44
            Pill {
                objectName: "backupOlder"
                y: 8
                implicitHeight: 36
                text: card.older ? qsTr("Show fewer") : qsTr("Show older dates")
                onClicked: card.older = !card.older
            }
        }
    }
    Tile {
        visible: (card.stage === "home" || card.stage === "full") && card.job.freeWords !== ""
        title: card.drive
        Item {
            width: parent.width
            height: 48
            Rectangle {
                x: 8; y: 6
                width: parent.width - 16
                height: 10
                radius: 5
                color: theme.sunk
                clip: true
                // The backup first, then what else is on the drive.
                Rectangle { width: parent.width * Math.min(1, card.job.backupShare + card.job.otherShare); height: 10; radius: 5; color: theme.edge }
                Rectangle { width: parent.width * card.job.backupShare; height: 10; radius: 5; color: theme.text }
            }
            Text { x: 8; y: 24; textFormat: Text.PlainText; text: language.say(card.job.freeWords); color: theme.quiet; font.pixelSize: 14 }
            Text { anchors.right: parent.right; anchors.rightMargin: 8; y: 24; visible: card.two; textFormat: Text.PlainText; text: language.say(card.job.roomWords); color: theme.quiet; font.pixelSize: 14 }
        }
        TileRow {
            visible: card.stage === "full" && card.job.otherWords !== ""
            icon: Icons.folder
            title: qsTr("Files that aren't part of the backup")
            detail: qsTr("Backup never touches them")
            trailing: language.say(card.job.otherWords)
        }
    }
    Tile {
        visible: card.stage === "home" && card.job.backups.length > 0
        title: qsTr("Also on %1").arg(card.drive)
        TileRow {
            objectName: "backupOthers"
            icon: Icons.history; opens: true; raised: true
            title: card.job.backups.length === 1 ? qsTr("Another backup") : qsTr("%1 more backups").arg(card.job.backups.length)
            detail: card.job.backups.length === 1 ? language.say(card.job.foundName) + ". " + card.foundLine(card.job.foundDetail) : qsTr("Files can be got back from each, with its own password")
            onClicked: card.job.showOthers()
        }
    }
    Tile {
        visible: card.stage === "home"
        title: qsTr("Looking after it")
        gap: 8
        TileRow { objectName: "backupCheck"; icon: Icons.shield; opens: true; raised: true; title: qsTr("Check every file"); detail: card.job.checkedWords !== "" ? language.say(card.job.checkedWords) : qsTr("Reads the whole backup, which can take a while"); onClicked: card.job.checkEveryFile() }
        TileRow { objectName: "backupNewPassword"; icon: Icons.key; opens: true; raised: true; title: qsTr("Change the password"); detail: qsTr("Works from this computer, even if you forgot the old one"); onClicked: card.job.askNewPassword() }
        TileRow { objectName: "backupOther"; icon: Icons.drive; opens: true; raised: true; title: qsTr("Use another drive"); detail: qsTr("This one keeps what it has"); onClicked: card.job.useAnother() }
        TileRow { objectName: "backupEndHome"; icon: Icons.stop; opens: true; raised: true; title: qsTr("Stop backing up here"); detail: qsTr("Nothing starts by itself again"); onClicked: card.job.askToEnd() }
    }
    Tile {
        visible: card.stage === "safe"
        title: qsTr("On the drive")
        TileRow { icon: Icons.lock; title: qsTr("Your files, as of %1").arg(card.lastWords); detail: qsTr("%1, locked with your password").arg(language.say(card.job.lastSize)) }
        TileRow { icon: Icons.file; title: qsTr("A note on how to get them back"); detail: qsTr("For a computer without Backup") }
    }
    Tile {
        readonly property var fresh: card.stage === "away" ? card.job.parts.filter(p => p.fresh > 0) : []
        visible: fresh.length > 0
        title: qsTr("Not backed up yet")
        Grid {
            id: freshGrid
            width: parent.width
            columns: card.two ? 2 : 1
            columnSpacing: 8
            Repeater {
                model: freshGrid.parent.parent.fresh
                TileRow {
                    required property var modelData
                    width: (freshGrid.width - 8 * (freshGrid.columns - 1)) / freshGrid.columns
                    icon: card.icons[modelData.icon]
                    tone: card.job.lastDays >= 14 ? theme.warn : theme.text
                    title: language.say(modelData.name)
                    detail: modelData.icon === "settings" ? qsTr("Changed") : qsTr("%1 new or changed").arg(language.say(modelData.fresh.toLocaleString(Qt.locale("en_US"), "f", 0)))
                }
            }
        }
    }
    Tile {
        visible: card.stage === "away"
        title: qsTr("Can't find the drive?")
        gap: 8
        TileRow { objectName: "backupOtherAway"; icon: Icons.drive; opens: true; raised: true; title: qsTr("Start again on another one"); detail: qsTr("If the old one turns up, its files can still be got back"); onClicked: card.job.useAnother() }
        TileRow { objectName: "backupEndAway"; icon: Icons.stop; opens: true; raised: true; title: qsTr("Stop backing up here"); detail: qsTr("Nothing starts by itself again"); onClicked: card.job.askToEnd() }
    }
    Tile {
        visible: card.stage === "ending"
        title: qsTr("The backup on %1").arg(card.drive)
        TileRow { objectName: "backupEndKeep"; visible: card.job.here; ticked: card.wipe ? 0 : 2; title: qsTr("Keep it"); detail: qsTr("Its password still opens it, here or on another computer. Nothing else does"); onClicked: card.wipe = false }
        TileRow { objectName: "backupEndDelete"; visible: card.job.here; ticked: card.wipe ? 2 : 0; title: qsTr("Delete it"); detail: qsTr("Every date in it goes, and can't be got back. Everything else on the drive stays"); onClicked: card.wipe = true }
        TileRow { visible: !card.job.here; icon: Icons.drive; title: qsTr("It stays on the drive"); detail: qsTr("Its password still opens it. To delete it as well, plug the drive in first") }
    }
    Tile {
        visible: card.stage === "cut"
        title: qsTr("What happens next")
        TileRow { mark: "1"; title: card.job.here ? qsTr("Press Carry on, or leave it to the daily backup") : qsTr("Plug %1 back in").arg(card.drive) }
        TileRow { mark: "2"; title: qsTr("It looks the drive over, which can take a minute") }
        TileRow { mark: "3"; title: qsTr("It carries on, and copies only what is missing") }
    }
    Tile {
        visible: card.stage === "cut" && (card.job.reachedWords !== "" || !card.job.first)
        title: qsTr("Where it got to")
        TileRow { visible: card.job.reachedWords !== ""; icon: Icons.drive; title: qsTr("This backup"); detail: qsTr("%1. That part doesn't have to be copied again").arg(language.say(card.job.reachedWords)) }
        TileRow { visible: !card.job.first; icon: Icons.history; title: card.upper(card.lastWords); detail: qsTr("Finished, and still there"); progress: "done" }
    }
    Tile {
        visible: card.stage === "full" && card.job.oldest.length > 0 && card.job.shortWords === ""
        title: qsTr("Make room takes out the oldest dates")
        Repeater {
            model: card.stage === "full" ? card.job.oldest : []
            TileRow {
                required property var modelData
                icon: Icons.trash
                title: language.say(modelData.title)
                detail: qsTr("Files you still have stay in the newer dates")
            }
        }
    }
    Tile {
        visible: card.stage === "damaged"
        title: card.job.lost.length === 0 ? qsTr("What it found") : card.job.lost.length === 1 ? qsTr("One file is damaged") : qsTr("%1 files are damaged").arg(card.job.lost.length)
        action: card.job.lost.length === 0 ? "" : card.copied ? qsTr("Copied") : qsTr("Copy the list")
        onActed: {
            clipboard.text = card.job.lostText()
            clipboard.selectAll()
            clipboard.copy()
            clipboard.text = ""
            card.copied = true
            copiedFor.restart()
        }
        Names { names: card.job.lost.map(f => f.title) }
        Aside { text: card.job.lost.length > 0 ? qsTr("They can't be read from the backup. Everything else in it can.") : qsTr("Some of the backup can't be read. Bringing files back still brings every one that is whole.") }
    }
    Facts {
        visible: card.stage === "damaged"
        facts: [{ icon: Icons.drive, title: qsTr("Start on a new drive"), detail: qsTr("A first backup of everything, on a drive you trust") },
                { icon: Icons.history, title: qsTr("Keep this one for now"), detail: qsTr("What is whole in it can still be got back") }]
    }

    Tile {
        visible: ["cut", "full", "damaged"].indexOf(card.stage) >= 0
        title: qsTr("Don't want it any more?")
        TileRow { objectName: "backupEndOther"; icon: Icons.stop; opens: true; raised: true; title: qsTr("Stop backing up here"); detail: qsTr("Nothing starts by itself again"); onClicked: card.job.askToEnd() }
    }

    // ------------------------------------------------ getting files back
    Tile {
        visible: card.stage === "found" || card.stage === "open"
        title: card.several ? qsTr("Backups found") : qsTr("On %1").arg(card.drive)
        TileRow { visible: !card.several; icon: Icons.drive; title: language.say(card.job.foundName); detail: card.foundLine(card.job.foundDetail) }
        Repeater {
            model: card.several ? card.job.backups.length : 0
            TileRow {
                required property int index
                readonly property var one: card.job.backups[index] || ({})
                objectName: "found-" + index
                ticked: one.picked ? 2 : 0
                title: language.say(one.title || "")
                detail: card.foundLine(one.detail || "")
                onClicked: card.job.pickBackup(one.backup)
            }
        }
        Item {
            visible: card.stage === "open"
            width: parent.width
            height: secret.height + 8
            Field { id: secret; objectName: "backupSecret"; x: 8; width: Math.min(parent.width - 16, 420); words: qsTr("Password"); eye: true; onSent: card.job.open(text) }
        }
        Aside {
            visible: card.stage === "open"
            objectName: "backupWrong"
            bad: card.job.wrong > 0
            text: card.job.wrong > 0 ? qsTr("That password doesn't open this backup. Capital letters count.") : qsTr("Nothing is copied yet.")
        }
    }
    Tile {
        visible: card.stage === "found"
        title: qsTr("What happens")
        TileRow { mark: "1"; title: qsTr("You type the password you picked for it") }
        TileRow { mark: "2"; title: qsTr("You choose what comes back") }
        TileRow { mark: "3"; title: qsTr("Your files are copied here and checked"); detail: qsTr("The backup stays as it is") }
    }
    Tile {
        visible: card.stage === "open"
        title: qsTr("Forgot it?")
        TileRow { icon: Icons.key; title: qsTr("Use the old computer, if it still starts"); detail: qsTr("Open Backup there and press Change the password") }
        TileRow { icon: Icons.lock; title: qsTr("Without that, nobody can open it"); detail: qsTr("That is what keeps it private") }
    }
    Tile {
        visible: card.stage === "pick"
        title: qsTr("What comes back")
        Repeater {
            model: card.stage === "pick" ? card.job.items : []
            TileRow {
                id: item
                required property var modelData
                objectName: "item-" + modelData.path
                icon: card.icons[modelData.icon]
                title: modelData.depth > 0 ? modelData.title : language.say(modelData.title)
                detail: language.say(modelData.detail)
                trailing: language.say(modelData.size)
                ticked: modelData.ticked
                inset: Math.min(4, modelData.depth) * 24
                reserve: modelData.folder ? 40 : 0
                onClicked: card.job.toggle(modelData.path)
                // Its folder opens in place, to pick from inside it.
                Item {
                    objectName: "inside-" + item.modelData.path
                    visible: item.modelData.folder
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 44; height: 44
                    activeFocusOnTab: visible
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Look inside %1").arg(language.say(item.modelData.title))
                    Accessible.onPressAction: card.job.lookInside(item.modelData.path)
                    Keys.onReturnPressed: card.job.lookInside(item.modelData.path)
                    Keys.onSpacePressed: card.job.lookInside(item.modelData.path)
                    Rectangle {
                        anchors.fill: parent
                        radius: 22
                        color: insideArea.pressed ? theme.line : insideArea.containsMouse ? theme.chip : "transparent"
                        border.width: parent.activeFocus ? 2 : 0
                        border.color: theme.text
                    }
                    Icon {
                        anchors.centerIn: parent
                        width: 16; height: 16
                        rotation: item.modelData.open ? 180 : 0
                        path: Icons.chevron
                        color: theme.quiet
                    }
                    MouseArea {
                        id: insideArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: card.job.lookInside(item.modelData.path)
                    }
                }
            }
        }
    }
    Facts {
        visible: card.stage === "pick"
        facts: [{ icon: Icons.copy, title: qsTr("If a file is here already"), detail: qsTr("The same one is left alone. A different one goes beside it") },
                { icon: Icons.undo, title: qsTr("If it's wrong"), detail: qsTr("One press takes it out again") }]
    }
    Tile {
        visible: card.stage === "back" && card.job.missing.length > 0
        title: card.job.missing.length === 1 ? qsTr("One file couldn't be read") : qsTr("%1 files couldn't be read").arg(card.job.missing.length)
        Names { names: card.job.missing }
        Aside { text: qsTr("An older date may still have them whole.") }
    }
    Tile {
        objectName: "backupShut"
        visible: card.stage === "back" && card.job.shut.length > 0
        title: card.job.shut.length === 1 ? qsTr("One folder here can't be written to") : qsTr("%1 folders here can't be written to").arg(card.job.shut.length)
        Names { names: card.job.shut.map(name => language.say(name)) }
        Aside { text: qsTr("What belongs there is safe in the backup. Change who can write to the folder, in its properties in Files, then bring it back again.") }
    }
    Tile {
        visible: card.stage === "back" || card.stage === "bringing"
        title: card.stage === "back" ? qsTr("Back in place") : qsTr("Coming back")
        Grid {
            id: placed
            width: parent.width
            columns: card.two ? 2 : 1
            columnSpacing: 8
            Repeater {
                model: card.stage === "back" || card.stage === "bringing" ? card.job.places : []
                TileRow {
                    required property var modelData
                    width: (placed.width - 8 * (placed.columns - 1)) / placed.columns
                    icon: card.icons[modelData.icon]
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
                    trailing: card.stage === "bringing" ? language.say(modelData.size) : ""
                    button: card.stage === "back" && modelData.path !== "" ? qsTr("Open") : ""
                    onClicked: card.job.show(modelData.path)
                }
            }
        }
    }
    Facts {
        visible: card.stage === "bringing"
        facts: [{ icon: Icons.plug, title: qsTr("If it's cut off"), detail: qsTr("Nothing here has changed yet, and it carries on") }]
    }
    Tile {
        visible: card.stage === "back" && card.job.beside.length > 0
        title: card.job.beside.length === 1 ? qsTr("One you already had, but different") : qsTr("%1 you already had, but different").arg(card.job.beside.length)
        Repeater {
            model: card.stage === "back" ? card.job.beside.slice(0, 20) : []
            TileRow {
                required property var modelData
                icon: Icons.file
                title: modelData.title
                detail: language.say(modelData.detail)
                button: qsTr("Show")
                onClicked: card.job.show(modelData.path)
            }
        }
        Aside { visible: card.job.beside.length > 20; text: card.job.beside.length === 21 ? qsTr("And 1 more, each beside its own file.") : qsTr("And %1 more, each beside its own file.").arg(card.job.beside.length - 20) }
    }
    Tile {
        visible: card.stage === "back" && card.job.newComputer && !card.job.hasOwn
        title: card.job.kept ? qsTr("Backup is on for this computer") : qsTr("Keep this backup going?")
        TileRow {
            objectName: "backupKeep"
            icon: card.job.kept ? Icons.check : Icons.drive
            tone: card.job.kept ? theme.good : theme.text
            title: card.job.kept ? qsTr("Every day, to %1").arg(card.drive) : qsTr("Back this computer up to %1").arg(card.drive)
            detail: card.job.kept ? qsTr("By itself, while the drive is in") : qsTr("Same drive and password, and it keeps the older dates")
            button: card.job.kept ? "" : qsTr("Turn on")
            onClicked: card.job.keepGoing()
        }
    }

    // ------------------------------------------------ their parts
    component Aside: Text {
        property bool bad: false
        x: 8
        width: parent ? parent.width - 16 : 0
        topPadding: 6
        bottomPadding: 8
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: bad ? theme.bad : theme.quiet
        font.pixelSize: 14
    }
    // File names, as many as fit a glance.
    component Names: Text {
        property var names: []
        x: 8
        width: parent ? parent.width - 16 : 0
        visible: names.length > 0
        wrapMode: Text.WrapAnywhere
        textFormat: Text.PlainText
        lineHeight: 1.35
        text: names.slice(0, 8).join("\n") + (names.length > 8 ? "\n" + qsTr("and %1 more").arg(names.length - 8) : "")
        color: theme.text
        font.pixelSize: 14
    }
    component Facts: Tile {
        id: facts_
        property var facts: []
        Grid {
            width: parent.width
            // Side by side only where each has room for its words.
            columns: width / facts_.facts.length >= 300 ? facts_.facts.length : 1
            columnSpacing: 8
            Repeater {
                model: facts_.facts
                TileRow {
                    required property var modelData
                    width: (parent.width - 8 * (parent.columns - 1)) / parent.columns
                    icon: modelData.icon
                    title: language.say(modelData.title)
                    detail: language.say(modelData.detail)
                }
            }
        }
    }
    // A password's field, with an eye to see it.
    component Field: Rectangle {
        id: field
        property string words
        property bool eye: false
        property alias text: typedIn.text
        property alias input: typedIn
        signal sent()
        function forceActiveFocus() { typedIn.forceActiveFocus() }
        implicitHeight: 48
        radius: theme.cardRadius
        color: theme.sunk
        border.width: typedIn.activeFocus ? 2 : 0
        border.color: theme.edge
        MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; onClicked: typedIn.forceActiveFocus() }
        Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; stroke: 1.9; path: Icons.key; color: theme.quiet }
        Text {
            visible: typedIn.text === ""
            x: 44
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: field.words
            color: theme.quiet
            font.pixelSize: 16
        }
        TextInput {
            id: typedIn
            x: 44
            width: parent.width - 44 - (field.eye ? 48 : 12)
            height: parent.height
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            echoMode: card.shown ? TextInput.Normal : TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            selectByMouse: true
            color: theme.text
            selectionColor: theme.accent
            selectedTextColor: theme.accentInk
            font.pixelSize: 16
            Accessible.role: Accessible.EditableText
            Accessible.passwordEdit: true
            Accessible.name: field.words
            onAccepted: field.sent()
        }
        Item {
            objectName: "eye"
            visible: field.eye
            anchors.right: parent.right
            anchors.rightMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            width: 44; height: 44
            activeFocusOnTab: field.eye
            Accessible.role: Accessible.Button
            Accessible.name: card.shown ? qsTr("Hide the password") : qsTr("Show the password")
            Accessible.onPressAction: card.shown = !card.shown
            Keys.onSpacePressed: card.shown = !card.shown
            Icon { anchors.centerIn: parent; width: 18; height: 18; stroke: 1.9; path: card.shown ? Icons.eyeOff : Icons.eye; color: parent.activeFocus ? theme.text : theme.quiet }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: card.shown = !card.shown }
        }
    }
}
