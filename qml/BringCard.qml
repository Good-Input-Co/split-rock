// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import "Icons.js" as Icons

// The Bring your things card: the drives another system may be on, the
// password of a locked one, what comes, the old desktop in small with the
// parts of it that come, and how it went (src/app/BringOver.h).
Item {
    id: card
    objectName: "bringCard"
    readonly property var job: helpers.bring
    readonly property string stage: card.job.stage
    readonly property bool looking: ["looking", "opening", "reading", "undoing"].indexOf(card.stage) >= 0
    // The drive that holds things saved before an install: the one this
    // computer's own install saved to, or the only one found.
    readonly property var savedDrive: card.job.drives.find(d => d.awaited === true)
                                      || (card.job.drives.length === 1 && card.job.drives[0].usb === true ? card.job.drives[0] : null)
    readonly property bool saved: savedDrive !== null
    readonly property real innerWidth: body.width
    // The buttons stand at the foot of the window, or after a longer card. The
    // window's own bar is above the card.
    readonly property real gap: 20
    readonly property real above: card.parent ? card.parent.y : 0
    readonly property real spare: Math.max(gap, (card.Window.height || 0) - card.above - 32 - body.implicitHeight - buttons.implicitHeight)
    implicitHeight: 32 + body.implicitHeight + spare + buttons.implicitHeight

    // The rows of the files step: those of plain files, or those that come
    // only when ticked by name.
    function filesOf(asked) { return card.stage === "files" ? card.job.files.filter(f => f.asked === asked) : [] }
    component FileRow: CardRow {
        required property int index
        property var entry: ({})
        objectName: "bringFile-" + entry.id
        checkable: true
        checked: entry.chosen === true
        title: entry.title || ""
        detail: entry.detail || ""
        trailing: entry.size || ""
        onClicked: card.job.choose(entry.id, !entry.chosen)
    }

    component Key: Pill {
        implicitHeight: 44
        padding: 18
        fontSize: 15
    }

    Column {
        id: body
        x: 16; y: 16
        width: parent.width - 32
        spacing: card.gap

        CardHead {
            headingObjectName: "bringHeading"
            tone: theme.accent
            icon: {
                switch (card.stage) {
                case "unlock": return Icons.lock
                case "people": return Icons.person
                case "files": return Icons.folder
                case "programs": return Icons.apps
                case "setup": return Icons.sliders
                case "copying": return Icons.bring
                case "done": return Icons.check
                case "confirm": case "undoing": case "undone": return Icons.undo
                case "failed": return Icons.alert
                }
                return Icons.drive
            }
            heading: {
                const n = card.job.drives.length
                switch (card.stage) {
                case "looking": return "Looking for other systems"
                case "drives": return n === 0 ? "No other system is on this computer"
                                    : card.saved ? "Your things are on the " + card.savedDrive.title
                                    : n === 1 ? "Another drive is on this computer" : n + " other drives are on this computer"
                case "unlock": return card.job.recoveryKey ? "Unlock your Windows drive" : "Unlock the drive"
                case "opening": return "Opening the drive"
                case "reading": return "Looking through it"
                case "people": return "Whose things are yours?"
                case "files": return "Pick what comes"
                case "programs": return "Your programs, and what they become"
                case "setup": return card.job.shuffle ? "Your Shuffle setup" : "Your desktop"
                case "copying": return "Bringing your things over"
                case "done": return card.job.cameSize !== "0 KB" ? card.job.cameSize + " came over" : "Your setup came over"
                case "confirm": return "Take it back out?"
                case "undoing": return "Taking it back out"
                case "undone": return card.job.signInNeeded ? "Your setup goes back at your next sign-in" : "Everything is back as it was"
                }
                return "Bringing things over didn't finish"
            }
            sub: {
                switch (card.stage) {
                case "looking": return "On this computer, and on any drive plugged in."
                case "drives": return card.job.drives.length === 0 ? "Plug in the old computer's drive, or the USB drive your things were saved to, then look again."
                                    : card.saved && card.savedDrive.elsewhere === true
                                        ? "Someone else opened the USB drive in their account. Restart the computer, then it opens here."
                                    : card.saved ? "They were saved from " + card.savedDrive.from + " before it was replaced. Nothing on the USB drive changes."
                                    : "Pick the one to bring your things from. Nothing on it changes."
                case "unlock": return card.job.recoveryKey
                                    ? "Windows keeps it locked with a recovery key, a number 48 digits long."
                                    : "Type the password you give it when it starts. It opens read-only and locks again when you're done."
                case "opening": return "This computer may ask for your own password too."
                case "reading": return "Counting files and finding your setup. A full drive takes a few minutes."
                case "people": return "More than one person has files on that drive."
                case "files": return "Each goes to the same folder here. If a file here is different, both stay."
                case "programs": return "Ticked ones are added for you, free. Untick any you don't want."
                case "setup": return card.job.windows ? "A few things from Windows, so this feels like yours. Untick any to start fresh."
                                   : "This is how it looked on " + card.job.system + ". Untick anything you'd rather start fresh."
                case "copying": return "You can keep working. If you stop, it carries on from there next time."
                case "done": return card.job.usb !== "" ? "They're still on the USB drive too. Keep it until you've had a look around."
                                   : card.job.wasLocked && card.job.closed ? card.job.system + " is locked again, just as it was."
                                                       : "Nothing on " + card.job.system + " changed."
                case "confirm": return "Files that came go to the Trash, and settings go back at your next sign-in. What you've changed since stays."
                case "undoing": return "Files go to the Trash."
                case "undone": return "The files that came are in the Trash. " + (card.job.usb !== "" ? "The USB drive" : "The old system") + " never changed."
                case "failed": return card.job.why
                }
                return ""
            }
        }

        CardNote {
            objectName: "bringProblem"
            visible: card.job.problem !== "" && ["drives", "unlock", "files"].indexOf(card.stage) >= 0
            text: card.job.problem
        }

        CardNote {
            objectName: "bringOutside"
            visible: card.stage === "files" && card.job.outside !== ""
            text: card.job.outside
        }

        CardLooking {
            visible: card.looking
            width: card.innerWidth
        }

        // The drives, and what came over before.
        Column {
            visible: card.stage === "drives"
            width: card.innerWidth
            spacing: 8
            Repeater {
                model: card.stage === "drives" ? card.job.drives : []
                CardRow {
                    required property var modelData
                    objectName: "bringDrive-" + modelData.device
                    icon: modelData.locked ? Icons.lock : Icons.drive
                    title: modelData.title
                    detail: modelData.detail
                    trailing: modelData.locked ? "Locked" : ""
                    opens: true
                    onClicked: card.job.openDrive(modelData.device)
                }
            }
        }
        Text {
            objectName: "bringAwaited"
            visible: card.stage === "drives" && card.saved && card.savedDrive.awaited === true && card.savedDrive.elsewhere !== true
            width: card.innerWidth
            text: "Not now? Take the USB drive out. Plug it in and this card opens by itself, any day."
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: theme.quiet
            font.pixelSize: 13
        }
        Column {
            visible: card.stage === "drives" && card.job.earlier.length > 0
            width: card.innerWidth
            spacing: 8
            Text {
                text: "Already brought over"
                color: theme.quiet
                font.pixelSize: 13
                font.weight: Font.Medium
            }
            Repeater {
                model: card.stage === "drives" ? card.job.earlier : []
                CardRow {
                    required property var modelData
                    objectName: "bringEarlier-" + modelData.id
                    icon: Icons.check
                    title: modelData.title
                    detail: modelData.detail
                    button: "Undo"
                    buttonQuiet: true
                    onClicked: card.job.askTakeBack(modelData.id)
                }
            }
        }

        // The password of a locked drive. It goes to the program that opens
        // the drive and is cleared here at once.
        Row {
            visible: card.stage === "unlock"
            width: card.innerWidth
            spacing: 10
            Rectangle {
                width: parent.width - unlockKey.width - parent.spacing
                height: 44; radius: 22
                color: theme.dark ? Qt.darker(theme.sheet, 1.6) : Qt.darker(theme.sheet, 1.05)
                border.width: 1
                border.color: secretField.activeFocus ? theme.accent : theme.hairline
                TextInput {
                    id: secretField
                    objectName: "bringSecret"
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    // The recovery key is read off a phone, so it shows.
                    echoMode: card.job.recoveryKey ? TextInput.Normal : TextInput.Password
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                                      | (card.job.recoveryKey ? Qt.ImhPreferNumbers : Qt.ImhNoAutoUppercase)
                    color: theme.text
                    selectionColor: theme.palette.highlight
                    selectedTextColor: theme.palette.highlightedText
                    font.pixelSize: 16
                    selectByMouse: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: card.job.recoveryKey ? "Recovery key" : "Drive password"
                    Accessible.passwordEdit: !card.job.recoveryKey
                    function send() {
                        const secret = text
                        clear()
                        card.job.unlock(secret)
                    }
                    onAccepted: send()
                    onVisibleChanged: visible ? forceActiveFocus() : clear()
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        elide: Text.ElideRight
                        visible: secretField.text === "" && secretField.preeditText === ""
                        textFormat: Text.PlainText
                        text: card.job.recoveryKey ? "000000-000000-000000-000000-…" : "Drive password"
                        color: theme.quiet
                        font: secretField.font
                    }
                }
            }
            Key {
                id: unlockKey
                objectName: "bringUnlock"
                filled: true
                padding: 26
                enabled: secretField.text !== ""
                text: "Unlock"
                onClicked: secretField.send()
            }
        }
        CardRow {
            visible: card.stage === "unlock" && card.job.recoveryKey
            icon: Icons.search
            title: "Where to find it"
            detail: "On your phone, open aka.ms/myrecoverykey and sign in with your Microsoft account. It may also be on paper from when you set up the PC."
        }

        Column {
            visible: card.stage === "people"
            width: card.innerWidth
            spacing: 8
            Repeater {
                model: card.stage === "people" ? card.job.people : []
                CardRow {
                    required property var modelData
                    objectName: "bringPerson-" + modelData.id
                    icon: Icons.person
                    title: modelData.name
                    opens: true
                    onClicked: card.job.pickPerson(modelData.id)
                }
            }
        }

        // The room it takes, then each folder with its own tick.
        Column {
            visible: card.stage === "files"
            width: card.innerWidth
            spacing: 8
            Rectangle {
                id: room
                width: parent.width
                height: 14; radius: 7
                color: theme.chip
                border.width: 1
                border.color: theme.hairline
                clip: true
                Rectangle {
                    id: used
                    height: parent.height; radius: 7
                    width: Math.max(card.job.usedShare > 0 ? height : 0, room.width * card.job.usedShare)
                    color: theme.edge
                }
                Rectangle {
                    x: used.width > 7 ? used.width - 7 : 0
                    height: parent.height; radius: 7
                    width: card.job.chosenShare > 0 ? Math.min(room.width - x, Math.max(14, room.width * card.job.chosenShare + (used.width - x))) : 0
                    color: card.job.fits ? theme.accent : theme.bad
                    z: -1
                    Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                }
            }
            Item {
                width: parent.width
                height: chosenText.implicitHeight
                Text {
                    id: chosenText
                    textFormat: Text.PlainText
                    text: card.job.chosenSize + " to bring"
                    color: theme.quiet
                    font.pixelSize: 13
                }
                Text {
                    anchors.right: parent.right
                    textFormat: Text.PlainText
                    text: card.job.fits ? card.job.freeAfter + " free after" : "Not enough room. Untick something"
                    color: card.job.fits ? theme.quiet : theme.bad
                    font.pixelSize: 13
                }
            }
        }
        Column {
            visible: card.stage === "files" && card.filesOf(false).length > 0
            width: card.innerWidth
            spacing: 8
            Repeater {
                model: card.filesOf(false).length
                FileRow { entry: card.filesOf(false)[index] || ({}) }
            }
        }
        // What holds passwords or keys is never taken without asking.
        Column {
            visible: card.stage === "files" && card.filesOf(true).length > 0
            width: card.innerWidth
            spacing: 8
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: "These hold passwords, keys or sign-ins, so they come only if you tick them"
                color: theme.quiet
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            Repeater {
                model: card.filesOf(true).length
                FileRow { entry: card.filesOf(true)[index] || ({}) }
            }
        }
        // Said before anything is copied, while the old system is still there.
        Column {
            objectName: "bringStays"
            visible: card.stage === "files" && card.job.stays.length > 0
            width: card.innerWidth
            spacing: 8
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: card.job.usb !== "" ? "These weren't saved" : "These stay behind"
                color: theme.quiet
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            Repeater {
                model: card.stage === "files" ? card.job.stays : []
                CardRow {
                    required property var modelData
                    icon: Icons.lock
                    tone: theme.quiet
                    title: modelData.title
                    detail: modelData.detail
                }
            }
        }

        // Each program the old PC had: one that can be added has a tick, the
        // rest say what to use.
        Column {
            visible: card.stage === "programs"
            width: card.innerWidth
            spacing: 8
            Repeater {
                model: card.stage === "programs" ? card.job.programs.length : 0
                CardRow {
                    required property int index
                    readonly property var entry: card.job.programs[index] || ({})
                    objectName: "bringProgram-" + entry.id
                    checkable: entry.adds === true
                    checked: entry.chosen === true
                    icon: entry.adds ? "" : Icons.apps
                    title: entry.title || ""
                    detail: entry.detail || ""
                    trailing: entry.trailing || ""
                    onClicked: card.job.chooseProgram(entry.id, !entry.chosen)
                }
            }
        }

        // The old desktop in small: its picture and the apps of its dock that
        // are here, each only while its part is ticked.
        Rectangle {
            id: mini
            objectName: "bringMini"
            function has(id) { return card.job.parts.some(p => p.id === id && p.chosen) }
            visible: card.stage === "setup"
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(408, card.innerWidth)
            height: Math.round(width * 0.625)
            radius: 10
            color: theme.chip
            border.width: 1
            border.color: theme.edge
            clip: true
            Image {
                anchors.fill: parent
                anchors.margins: 1
                visible: mini.has("wallpaper")
                source: card.stage === "setup" ? card.job.picture : ""
                sourceSize.width: 816
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
            Rectangle {
                x: 1; y: 1
                width: parent.width - 2; height: 9
                color: "#000000"
                visible: card.job.shuffle && mini.has("dock")
                Rectangle { anchors.centerIn: parent; width: 14; height: 2; radius: 1; color: "#f8f8ff" }
                Rectangle { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 20; height: 2; radius: 1; color: "#f8f8ff" }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 5
                spacing: 4
                visible: mini.has("dock")
                Repeater {
                    model: card.stage === "setup" ? card.job.dock.slice(0, 20) : []
                    Image {
                        required property string modelData
                        visible: status === Image.Ready && implicitWidth > 1
                        width: 12; height: 12
                        source: modelData
                        sourceSize: Qt.size(48, 48)
                        smooth: true
                        mipmap: true
                    }
                }
            }
        }
        Flow {
            visible: card.stage === "setup"
            width: card.innerWidth
            spacing: 8
            Repeater {
                model: card.stage === "setup" ? card.job.parts.length : 0
                CardRow {
                    required property int index
                    readonly property var entry: card.job.parts[index] || ({})
                    objectName: "bringPart-" + entry.id
                    width: card.innerWidth >= 460 ? (card.innerWidth - 8) / 2 : card.innerWidth
                    checkable: true
                    checked: entry.chosen === true
                    title: entry.title || ""
                    detail: entry.detail || ""
                    onClicked: card.job.choosePart(entry.id, !entry.chosen)
                }
            }
        }

        CardProgress {
            visible: card.stage === "copying"
            barObjectName: "bringProgress"
            done: card.job.done
            total: card.job.total
            now: card.job.now
            count: card.job.progressWords
        }

        Column {
            visible: card.stage === "done" || card.stage === "undone"
            width: card.innerWidth
            spacing: 8
            Repeater {
                model: card.stage === "done" || card.stage === "undone" ? card.job.results : []
                CardRow {
                    required property var modelData
                    icon: Icons[modelData.icon]
                    title: modelData.title
                    detail: modelData.detail
                    opens: modelData.list !== ""
                    onClicked: card.job.openList(modelData.list)
                }
            }
        }
    }

    Flow {
        id: buttons
        x: 16
        y: 16 + body.implicitHeight + card.spare
        width: parent.width - 32
        spacing: 10
        Key {
            objectName: "bringNext"
            readonly property bool asks: card.stage === "files" && card.job.programs.length > 0
            visible: card.stage === "files" || card.stage === "programs"
            filled: true
            padding: 26
            enabled: card.job.fits && (asks || card.job.parts.length > 0 || card.job.anything)
            text: asks ? "Next, your programs" : card.job.parts.length === 0 ? "Bring it over" : card.job.shuffle ? "Next, your setup" : "Next, your desktop"
            onClicked: card.job.next()
        }
        Key {
            objectName: "bringStart"
            visible: card.stage === "setup"
            filled: true
            padding: 26
            enabled: card.job.anything
            text: "Bring it all over"
            onClicked: card.job.start()
        }
        Key {
            objectName: "bringStop"
            visible: card.stage === "copying"
            text: "Stop"
            onClicked: card.job.stop()
        }
        Key {
            objectName: "bringSignOut"
            visible: (card.stage === "done" || card.stage === "undone") && card.job.signInNeeded
            filled: true
            padding: 26
            text: "Sign out now"
            onClicked: card.job.signOut()
        }
        Key {
            objectName: "bringTakeBack"
            visible: card.stage === "confirm"
            filled: true
            padding: 26
            text: "Take it back out"
            onClicked: card.job.undo()
        }
        Key {
            objectName: "bringBack"
            visible: ["unlock", "people", "files", "programs", "setup", "confirm", "failed"].indexOf(card.stage) >= 0
            text: "Back"
            onClicked: card.job.back()
        }
        Key {
            objectName: "bringSaved"
            visible: card.stage === "drives" && card.saved && card.savedDrive.elsewhere !== true
            filled: true
            padding: 26
            text: "Bring them in"
            onClicked: card.job.openDrive(card.savedDrive.device)
        }
        Key {
            visible: card.stage === "drives" && card.job.drives.length === 0
            text: "Look again"
            onClicked: card.job.check()
        }
        Key {
            objectName: "bringClose"
            visible: ["drives", "done", "undone", "failed"].indexOf(card.stage) >= 0
            filled: card.stage === "done" && !card.job.signInNeeded
            text: card.stage === "drives" ? "Not now" : card.stage === "done" ? (card.job.signInNeeded ? "Later" : "Done") : "Close"
            onClicked: card.stage === "drives" ? card.job.notNow() : card.job.close()
        }
        Key {
            objectName: "bringUndo"
            visible: card.stage === "done" && card.job.canUndo
            text: "Undo"
            onClicked: card.job.undo()
        }
    }
}
