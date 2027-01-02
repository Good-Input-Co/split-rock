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
    readonly property string drive: job.drive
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
    readonly property string lastWords: job.lastDay === "" ? "" : job.lastDay + ", " + job.lastTime

    working: ["looking", "starting", "closing", "making", "checking", "changing", "opening", "undoing", "stopping"].indexOf(stage) >= 0
             || ((stage === "running" || stage === "bringing") && job.share <= 0)
    share: (stage === "running" || stage === "bringing") && job.share > 0 ? job.share : -1
    shareWords: job.progressWords
    shareEnd: job.leftWords

    heading: {
        switch (stage) {
        case "looking": return "Looking at your backup"
        case "password": return "Lock it with a password"
        case "starting": return "Getting " + drive + " ready"
        case "running": return "Backing up to " + drive
        case "home": return job.lastDays <= 1 ? "Backed up " + job.lastDay : "Last backed up " + job.lastDay
        case "closing": return "Closing " + drive
        case "safe": return "You can unplug " + drive
        case "away": return job.lastDays >= 14 ? job.lastDays + " days without a backup" : "The drive is away"
        case "cut": return job.first ? "The first backup isn't finished" : job.cameOut ? "The drive came out halfway" : "The last backup was cut short"
        case "full": return job.shortWords !== "" ? "The drive is too small" : "The drive is full"
        case "making": return "Making room"
        case "damaged": return "Part of the backup is damaged"
        case "checking": return "Checking every file"
        case "change": return "Change the password"
        case "changing": return "Changing the password"
        case "ending": return "Stop backing up here?"
        case "stopping": return wipe ? "Deleting the backup" : "Stopping"
        case "found": return card.several ? "Pick a backup" : job.hasOwn ? "Another backup is here" : "Your files are here"
        case "open": return "Type its password"
        case "opening": return "Opening the backup"
        case "pick": return job.chosenSize !== "" ? job.chosenSize + " to bring back" : "Pick what comes back"
        case "bringing": return "Bringing your files back"
        case "back": return job.missing.length > 0 || job.shut.length > 0 ? "Most of your files are back" : "Your files are back"
        case "undoing": return "Taking them out again"
        case "failed": return "That didn't work"
        }
        return job.replacing ? "Use another drive" : "No backup yet"
    }
    sub: {
        switch (stage) {
        case "looking": return ""
        case "password": return "Anyone could pick up " + drive + ". Without the password, nobody can read what's on it."
        case "starting": return "Nothing on it is erased."
        case "running": return job.elsewhere ? "It started by itself, as it does every day. You can close this." : "You can close this, and it carries on. The computer stays awake until it's done."
        case "home": return "At " + job.lastTime + ", to " + drive + ". It runs by itself every day while the drive is in."
        case "closing": return "The last of it is being written."
        case "safe": return "Your backup from " + job.lastDay + " is on it. Keep it somewhere else if you can, and plug it in again within a week or two."
        case "away": return job.lastDays >= 14 ? drive + " was last here on " + job.lastDay.replace("today", "this day") + ". Plug it in, and it catches up by itself."
                                                : "Last backup " + lastWords + ". Plug in " + drive + ", and it catches up by itself."
        case "cut": return job.first ? (job.here ? "What was copied is safe on the drive, and it carries on from there." : "Plug " + drive + " back in, and it carries on from where it was.")
                                     : "Nothing is lost. The backup from " + job.lastDay + " is whole, and this one carries on " + (job.here ? "from where it was." : "when the drive is back.")
        case "full": return job.shortWords !== "" ? job.shortWords + ". Nothing was copied." : "The last backup didn't fit. The one from " + job.lastDay + " is safe on it."
        case "making": return "The oldest dates go. Files you still have stay in the newer ones."
        case "damaged": return drive + " may be wearing out. Your files on this computer are fine."
        case "checking": return "It reads the whole backup and compares it. You can close this, and it carries on."
        case "change": return "The new one opens the backup from now on, and the old one doesn't."
        case "ending": return "Nothing starts by itself again, even with " + drive + " plugged in. Your files on this computer stay as they are."
        case "stopping": return wipe ? "Leave " + drive + " in until it's done." : ""
        case "found": return card.several ? job.backups.length + " are here. Pick the one with your files, and bring them to this computer." : drive + " has a backup" + (job.replacing ? "." : " with files in it. Bring them to this computer?")
        case "open": return "The one you picked when you made the backup."
        case "pick": return "From " + job.dateWords + ". Nothing you have here is replaced."
        case "bringing": return "They're checked here before any of them takes its place."
        case "back": return job.missing.length > 0 ? "Some of them couldn't be read from the drive. The rest are in place."
                          : job.shut.length > 0 ? (job.shut.length === 1 ? "A folder" : "Some folders") + " here can't be written to, so some stayed in the backup. The rest are in place."
                          : job.newComputer ? "Where they were on your old computer." : "Where they were. Nothing was replaced."
        case "failed": return job.why
        case "changing":
        case "opening":
        case "undoing": return ""
        }
        return job.replacing ? "The one you have now keeps what is on it, and still opens."
                             : "If this computer broke or went missing, your files would go with it. Keep a copy on another drive."
    }
    buttons: {
        const close = { name: "backupClose", text: "Close" }
        switch (stage) {
        case "password": return [{ name: "backupStart", text: "Start the backup", main: true, off: !typed }, { name: "backupBack", text: "Back" }]
        case "running": return job.elsewhere ? [close] : [{ name: "backupStop", text: "Stop" }, close]
        case "checking": return [{ name: "backupStop", text: "Stop" }, close]
        case "home": return [{ name: "backupNow", text: "Back up now", main: true }, { name: "backupUnplug", text: "Unplug safely" }]
        case "safe": return [{ name: "backupClose", text: "Done", main: true }]
        case "away": return [close]
        case "cut": return job.here ? [{ name: "backupNow", text: "Carry on", main: true }, close] : [close]
        case "full": return job.oldest.length > 0 && job.shortWords === ""
                            ? [{ name: "backupRoom", text: "Make room", main: true }, { name: "backupAnother", text: "Use another drive" }]
                            : [{ name: "backupAnother", text: "Use another drive", main: true }, { name: "backupNow", text: "Try again" }]
        case "damaged": return [{ name: "backupAnother", text: "Use another drive", main: true }, { name: "backupClose", text: "Not now" }]
        case "change": return [{ name: "backupChange", text: "Change it", main: true, off: !typed }, { name: "backupBack", text: "Back" }]
        case "ending": return [{ name: "backupEnd", text: wipe ? "Stop and delete it" : "Stop backing up", main: true }, { name: "backupBack", text: "Back" }]
        case "found": return [{ name: "backupGet", text: "Get them back", main: true }, { name: "backupPass", text: "Not now" }]
        case "open": return [{ name: "backupOpen", text: "Open it", main: true, off: secret.text === "" }, { name: "backupBack", text: "Back" }]
        case "pick": return [{ name: "backupBring", text: "Bring them back", main: true, off: !job.anything }, { name: "backupBack", text: "Back" }]
        case "bringing": return [{ name: "backupStop", text: "Stop" }]
        case "back": return job.canUndo ? [{ name: "backupDone", text: "Done", main: true }, { name: "backupUndo", text: "Undo" }] : [{ name: "backupDone", text: "Done", main: true }]
        case "failed": return [{ name: "backupAgain", text: "Look again", main: true }, close]
        case "none": return [{ name: "backupUse", text: any ? "Use " + drive : "Pick a drive", main: true, off: !any },
                             job.replacing ? { name: "backupBack", text: "Back" } : { name: "backupClose", text: "Not now" }]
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
        name: card.drive === "the drive" ? "" : card.drive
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
            title: card.stage === "failed" || card.stage === "looking" ? "" : card.job.why !== "" ? card.job.why : card.job.note
        }
    }

    // ------------------------------------------------ setting one up
    Tile {
        visible: card.stage === "none"
        title: "Pick a drive"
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
                    Accessible.name: modelData.title
                    Accessible.description: modelData.size + ", " + modelData.detail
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
                        Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: choice.modelData.title; color: theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: choice.modelData.size + " · " + choice.modelData.detail; color: theme.quiet; font.pixelSize: 14 }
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
            title: "Plug in a USB drive"
            detail: "It shows here by itself. The drive this computer runs from can't hold its own backup"
        }
    }
    Tile {
        visible: card.stage === "none" && !card.job.replacing && card.job.drives.some(d => d.picked && !d.open)
        title: "Have a backup already?"
        TileRow { objectName: "backupLook"; icon: Icons.search; opens: true; raised: true; title: "Look for it on " + card.drive; detail: "Opens the drive. The files on it stay as they are"; onClicked: card.job.lookOnDrive() }
    }
    Tile {
        visible: (card.stage === "none" || (card.stage === "running" && !card.job.elsewhere)) && card.job.parts.length > 0
        title: card.stage === "running" ? "Going in" : "What goes in · " + card.job.needed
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
                    title: modelData.name
                    detail: modelData.files
                    trailing: modelData.size
                    progress: modelData.state
                }
            }
        }
        Aside { text: "Caches, the Trash and downloaded games stay out. They come back by themselves. Folders kept on another drive stay out too." }
    }
    Facts {
        visible: card.stage === "none"
        facts: [{ icon: Icons.drive, title: "Nothing is erased", detail: "The drive keeps what's on it" },
                { icon: Icons.lock, title: "Locked", detail: "Nobody who finds it can read it" },
                { icon: Icons.refresh, title: "Every day", detail: "By itself, while the drive is in" }]
    }
    Tile {
        visible: card.setting
        title: card.stage === "change" ? "Pick a new password" : "Pick a password"
        Grid {
            x: 8
            width: parent.width - 16
            columns: card.two ? 2 : 1
            spacing: 8
            readonly property real each: (width - 8 * (columns - 1)) / columns
            Field { id: first; objectName: "backupPassword"; width: parent.each; words: "Password"; eye: true; KeyNavigation.tab: again.input; onSent: again.forceActiveFocus() }
            Field { id: again; objectName: "backupPasswordAgain"; width: parent.each; words: "The same again"; onSent: if (card.typed) card.acted(card.stage === "change" ? "backupChange" : "backupStart") }
        }
        Aside {
            objectName: "backupHint"
            text: first.text.length > 0 && first.text.length < 8 ? (8 - first.text.length) + " more to go"
                : again.text !== "" && first.text !== again.text ? "The two aren't the same yet"
                : card.typed ? "Good. Write it down before you start." : "At least 8 characters. A few words in a row work well."
        }
    }
    Tile {
        visible: card.setting
        title: "When you'll need it"
        TileRow { icon: Icons.undo; title: "Getting files back on another computer"; detail: "It asks for this password. Nothing else opens the backup" }
        TileRow { icon: Icons.refresh; title: "Never for the daily backup"; detail: "This computer has a key of its own" }
        TileRow { icon: Icons.key; title: "If you forget it"; detail: "Set a new one here. If this computer is gone too, nobody can open the backup" }
    }
    Facts {
        visible: card.stage === "running"
        facts: [{ icon: Icons.plug, title: "If the drive comes out", detail: "It carries on next time" },
                { icon: Icons.refresh, title: "Only what's new", detail: "After the first one, it's much quicker" }]
    }

    // ------------------------------------------------ how it is
    Tile {
        visible: ["home", "safe"].indexOf(card.stage) >= 0 && card.job.missed.length > 0
        title: card.job.missed.length === 1 ? "One file couldn't be read" : card.job.missed.length + " files couldn't be read"
        Names { names: card.job.missed }
        Aside { text: "The rest is backed up. These are closed to your account, or were changing at the time." }
    }
    Tile {
        visible: card.stage === "home"
        title: "Get files back"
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
                    title: modelData.title
                    detail: modelData.detail
                    opens: true
                    raised: true
                    onClicked: card.job.pickDate(modelData.date)
                }
            }
        }
        TileRow {
            visible: card.stage === "home" && card.job.dates.length === 0
            icon: Icons.history
            title: "Reading its dates"
        }
        Item {
            visible: card.job.dates.length > 6
            width: parent.width
            height: 44
            Pill {
                objectName: "backupOlder"
                y: 8
                implicitHeight: 36
                text: card.older ? "Show fewer" : "Show older dates"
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
            Text { x: 8; y: 24; textFormat: Text.PlainText; text: card.job.freeWords; color: theme.quiet; font.pixelSize: 14 }
            Text { anchors.right: parent.right; anchors.rightMargin: 8; y: 24; visible: card.two; textFormat: Text.PlainText; text: card.job.roomWords; color: theme.quiet; font.pixelSize: 14 }
        }
        TileRow {
            visible: card.stage === "full" && card.job.otherWords !== ""
            icon: Icons.folder
            title: "Files that aren't part of the backup"
            detail: "Backup never touches them"
            trailing: card.job.otherWords
        }
    }
    Tile {
        visible: card.stage === "home" && card.job.backups.length > 0
        title: "Also on " + card.drive
        TileRow {
            objectName: "backupOthers"
            icon: Icons.history; opens: true; raised: true
            title: card.job.backups.length === 1 ? "Another backup" : card.job.backups.length + " more backups"
            detail: card.job.backups.length === 1 ? card.job.foundName + ". " + card.job.foundDetail : "Files can be got back from each, with its own password"
            onClicked: card.job.showOthers()
        }
    }
    Tile {
        visible: card.stage === "home"
        title: "Looking after it"
        gap: 8
        TileRow { objectName: "backupCheck"; icon: Icons.shield; opens: true; raised: true; title: "Check every file"; detail: card.job.checkedWords !== "" ? card.job.checkedWords : "Reads the whole backup, which can take a while"; onClicked: card.job.checkEveryFile() }
        TileRow { objectName: "backupNewPassword"; icon: Icons.key; opens: true; raised: true; title: "Change the password"; detail: "Works from this computer, even if you forgot the old one"; onClicked: card.job.askNewPassword() }
        TileRow { objectName: "backupOther"; icon: Icons.drive; opens: true; raised: true; title: "Use another drive"; detail: "This one keeps what it has"; onClicked: card.job.useAnother() }
        TileRow { objectName: "backupEndHome"; icon: Icons.stop; opens: true; raised: true; title: "Stop backing up here"; detail: "Nothing starts by itself again"; onClicked: card.job.askToEnd() }
    }
    Tile {
        visible: card.stage === "safe"
        title: "On the drive"
        TileRow { icon: Icons.lock; title: "Your files, as of " + card.lastWords; detail: card.job.lastSize + ", locked with your password" }
        TileRow { icon: Icons.file; title: "A note on how to get them back"; detail: "For a computer without Backup" }
    }
    Tile {
        readonly property var fresh: card.stage === "away" ? card.job.parts.filter(p => p.fresh > 0) : []
        visible: fresh.length > 0
        title: "Not backed up yet"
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
                    title: modelData.name
                    detail: modelData.icon === "settings" ? "Changed" : modelData.fresh.toLocaleString(Qt.locale("en_US"), "f", 0) + " new or changed"
                }
            }
        }
    }
    Tile {
        visible: card.stage === "away"
        title: "Can't find the drive?"
        gap: 8
        TileRow { objectName: "backupOtherAway"; icon: Icons.drive; opens: true; raised: true; title: "Start again on another one"; detail: "If the old one turns up, its files can still be got back"; onClicked: card.job.useAnother() }
        TileRow { objectName: "backupEndAway"; icon: Icons.stop; opens: true; raised: true; title: "Stop backing up here"; detail: "Nothing starts by itself again"; onClicked: card.job.askToEnd() }
    }
    Tile {
        visible: card.stage === "ending"
        title: "The backup on " + card.drive
        TileRow { objectName: "backupEndKeep"; visible: card.job.here; ticked: card.wipe ? 0 : 2; title: "Keep it"; detail: "Its password still opens it, here or on another computer. Nothing else does"; onClicked: card.wipe = false }
        TileRow { objectName: "backupEndDelete"; visible: card.job.here; ticked: card.wipe ? 2 : 0; title: "Delete it"; detail: "Every date in it goes, and can't be got back. Everything else on the drive stays"; onClicked: card.wipe = true }
        TileRow { visible: !card.job.here; icon: Icons.drive; title: "It stays on the drive"; detail: "Its password still opens it. To delete it as well, plug the drive in first" }
    }
    Tile {
        visible: card.stage === "cut"
        title: "What happens next"
        TileRow { mark: "1"; title: card.job.here ? "Press Carry on, or leave it to the daily backup" : "Plug " + card.drive + " back in" }
        TileRow { mark: "2"; title: "It looks the drive over, which can take a minute" }
        TileRow { mark: "3"; title: "It carries on, and copies only what is missing" }
    }
    Tile {
        visible: card.stage === "cut" && (card.job.reachedWords !== "" || !card.job.first)
        title: "Where it got to"
        TileRow { visible: card.job.reachedWords !== ""; icon: Icons.drive; title: "This backup"; detail: card.job.reachedWords + ". That part doesn't have to be copied again" }
        TileRow { visible: !card.job.first; icon: Icons.history; title: card.upper(card.lastWords); detail: "Finished, and still there"; progress: "done" }
    }
    Tile {
        visible: card.stage === "full" && card.job.oldest.length > 0 && card.job.shortWords === ""
        title: "Make room takes out the oldest dates"
        Repeater {
            model: card.stage === "full" ? card.job.oldest : []
            TileRow {
                required property var modelData
                icon: Icons.trash
                title: modelData.title
                detail: "Files you still have stay in the newer dates"
            }
        }
    }
    Tile {
        visible: card.stage === "damaged"
        title: card.job.lost.length === 0 ? "What it found" : card.job.lost.length === 1 ? "One file is damaged" : card.job.lost.length + " files are damaged"
        action: card.job.lost.length === 0 ? "" : card.copied ? "Copied" : "Copy the list"
        onActed: {
            clipboard.text = card.job.lostText()
            clipboard.selectAll()
            clipboard.copy()
            clipboard.text = ""
            card.copied = true
            copiedFor.restart()
        }
        Names { names: card.job.lost.map(f => f.title) }
        Aside { text: card.job.lost.length > 0 ? "They can't be read from the backup. Everything else in it can." : "Some of the backup can't be read. Bringing files back still brings every one that is whole." }
    }
    Facts {
        visible: card.stage === "damaged"
        facts: [{ icon: Icons.drive, title: "Start on a new drive", detail: "A first backup of everything, on a drive you trust" },
                { icon: Icons.history, title: "Keep this one for now", detail: "What is whole in it can still be got back" }]
    }

    Tile {
        visible: ["cut", "full", "damaged"].indexOf(card.stage) >= 0
        title: "Don't want it any more?"
        TileRow { objectName: "backupEndOther"; icon: Icons.stop; opens: true; raised: true; title: "Stop backing up here"; detail: "Nothing starts by itself again"; onClicked: card.job.askToEnd() }
    }

    // ------------------------------------------------ getting files back
    Tile {
        visible: card.stage === "found" || card.stage === "open"
        title: card.several ? "Backups found" : "On " + card.drive
        TileRow { visible: !card.several; icon: Icons.drive; title: card.job.foundName; detail: card.job.foundDetail }
        Repeater {
            model: card.several ? card.job.backups.length : 0
            TileRow {
                required property int index
                readonly property var one: card.job.backups[index] || ({})
                objectName: "found-" + index
                ticked: one.picked ? 2 : 0
                title: one.title || ""
                detail: one.detail || ""
                onClicked: card.job.pickBackup(one.backup)
            }
        }
        Item {
            visible: card.stage === "open"
            width: parent.width
            height: secret.height + 8
            Field { id: secret; objectName: "backupSecret"; x: 8; width: Math.min(parent.width - 16, 420); words: "Password"; eye: true; onSent: card.job.open(text) }
        }
        Aside {
            visible: card.stage === "open"
            objectName: "backupWrong"
            bad: card.job.wrong > 0
            text: card.job.wrong > 0 ? "That password doesn't open this backup. Capital letters count." : "Nothing is copied yet."
        }
    }
    Tile {
        visible: card.stage === "found"
        title: "What happens"
        TileRow { mark: "1"; title: "You type the password you picked for it" }
        TileRow { mark: "2"; title: "You choose what comes back" }
        TileRow { mark: "3"; title: "Your files are copied here and checked"; detail: "The backup stays as it is" }
    }
    Tile {
        visible: card.stage === "open"
        title: "Forgot it?"
        TileRow { icon: Icons.key; title: "Use the old computer, if it still starts"; detail: "Open Backup there and press Change the password" }
        TileRow { icon: Icons.lock; title: "Without that, nobody can open it"; detail: "That is what keeps it private" }
    }
    Tile {
        visible: card.stage === "pick"
        title: "What comes back"
        Repeater {
            model: card.stage === "pick" ? card.job.items : []
            TileRow {
                id: item
                required property var modelData
                objectName: "item-" + modelData.path
                icon: card.icons[modelData.icon]
                title: modelData.title
                detail: modelData.detail
                trailing: modelData.size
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
                    Accessible.name: "Look inside " + item.modelData.title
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
        facts: [{ icon: Icons.copy, title: "If a file is here already", detail: "The same one is left alone. A different one goes beside it" },
                { icon: Icons.undo, title: "If it's wrong", detail: "One press takes it out again" }]
    }
    Tile {
        visible: card.stage === "back" && card.job.missing.length > 0
        title: card.job.missing.length === 1 ? "One file couldn't be read" : card.job.missing.length + " files couldn't be read"
        Names { names: card.job.missing }
        Aside { text: "An older date may still have them whole." }
    }
    Tile {
        objectName: "backupShut"
        visible: card.stage === "back" && card.job.shut.length > 0
        title: card.job.shut.length === 1 ? "One folder here can't be written to" : card.job.shut.length + " folders here can't be written to"
        Names { names: card.job.shut }
        Aside { text: "What belongs there is safe in the backup. Change who can write to the folder, in its properties in Files, then bring it back again." }
    }
    Tile {
        visible: card.stage === "back" || card.stage === "bringing"
        title: card.stage === "back" ? "Back in place" : "Coming back"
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
                    title: modelData.title
                    detail: modelData.detail
                    trailing: card.stage === "bringing" ? modelData.size : ""
                    button: card.stage === "back" && modelData.path !== "" ? "Open" : ""
                    onClicked: card.job.show(modelData.path)
                }
            }
        }
    }
    Facts {
        visible: card.stage === "bringing"
        facts: [{ icon: Icons.plug, title: "If it's cut off", detail: "Nothing here has changed yet, and it carries on" }]
    }
    Tile {
        visible: card.stage === "back" && card.job.beside.length > 0
        title: card.job.beside.length === 1 ? "One you already had, but different" : card.job.beside.length + " you already had, but different"
        Repeater {
            model: card.stage === "back" ? card.job.beside.slice(0, 20) : []
            TileRow {
                required property var modelData
                icon: Icons.file
                title: modelData.title
                detail: modelData.detail
                button: "Show"
                onClicked: card.job.show(modelData.path)
            }
        }
        Aside { visible: card.job.beside.length > 20; text: "And " + (card.job.beside.length - 20) + " more, each beside its own file." }
    }
    Tile {
        visible: card.stage === "back" && card.job.newComputer && !card.job.hasOwn
        title: card.job.kept ? "Backup is on for this computer" : "Keep this backup going?"
        TileRow {
            objectName: "backupKeep"
            icon: card.job.kept ? Icons.check : Icons.drive
            tone: card.job.kept ? theme.good : theme.text
            title: card.job.kept ? "Every day, to " + card.drive : "Back this computer up to " + card.drive
            detail: card.job.kept ? "By itself, while the drive is in" : "Same drive and password, and it keeps the older dates"
            button: card.job.kept ? "" : "Turn on"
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
        text: names.slice(0, 8).join("\n") + (names.length > 8 ? "\nand " + (names.length - 8) + " more" : "")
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
                    title: modelData.title
                    detail: modelData.detail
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
            Accessible.name: card.shown ? "Hide the password" : "Show the password"
            Accessible.onPressAction: card.shown = !card.shown
            Keys.onSpacePressed: card.shown = !card.shown
            Icon { anchors.centerIn: parent; width: 18; height: 18; stroke: 1.9; path: card.shown ? Icons.eyeOff : Icons.eye; color: parent.activeFocus ? theme.text : theme.quiet }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: card.shown = !card.shown }
        }
    }
}
