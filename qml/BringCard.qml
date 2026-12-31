// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Bring your things card: the drives another system may be on, the
// password of a locked one, what comes, the old desktop in small with the
// parts of it that come, and how it went (src/app/BringOver.h).
HelperPage {
    id: card
    objectName: "bringCard"
    readonly property var job: helpers.bring
    readonly property string stage: card.job.stage
    // The drive that holds things saved before an install: the one this
    // computer's own install saved to, or the only one found.
    readonly property var savedDrive: card.job.drives.find(d => d.awaited === true)
                                      || (card.job.drives.length === 1 && card.job.drives[0].usb === true ? card.job.drives[0] : null)
    readonly property bool saved: savedDrive !== null

    // The rows of the files step: those of plain files, or those that come
    // only when ticked by name.
    function filesOf(asked) { return card.stage === "files" ? card.job.files.filter(f => f.asked === asked) : [] }
    component FileRow: GridCell {
        required property int index
        property var entry: ({})
        cell: false
        objectName: "bringFile-" + entry.id
        checkable: true
        checked: entry.chosen === true
        tone: theme.text
        title: entry.title || ""
        detail: entry.detail || ""
        trailing: entry.size || ""
        onClicked: card.job.choose(entry.id, !entry.chosen)
    }

    headingName: "bringHeading"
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
        case "programs": return card.job.windows ? "Your programs, and what they become" : "Your apps, added again"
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
        case "programs": return card.job.windows ? "Ticked ones are added for you, free. Untick any you don't want."
                              : "Ticked ones are added from Flathub, free. Many apps can take a while. Untick any you don't want."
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
    working: ["looking", "opening", "reading", "undoing"].indexOf(card.stage) >= 0
    underShown: card.stage === "copying" || card.stage === "files"
    under: Column {
        topPadding: 8
        spacing: 12
        CardProgress {
            visible: card.stage === "copying"
            barObjectName: "bringProgress"
            done: card.job.done
            total: card.job.total
            now: card.job.now
            count: card.job.progressWords
        }
        Room { visible: card.stage === "files" }
    }
    buttons: {
        const back = { name: "bringBack", text: "Back" }
        switch (card.stage) {
        case "drives": {
            const later = { name: "bringClose", text: "Not now" }
            if (card.saved && card.savedDrive.elsewhere !== true)
                return [{ name: "bringSaved", text: "Bring them in", main: true }, later]
            return card.job.drives.length === 0 ? [{ name: "bringAgain", text: "Look again", main: true }, later] : [later]
        }
        case "unlock": return [{ name: "bringUnlock", text: "Unlock", main: true, off: secretField.text === "" }, back]
        case "people":
        case "failed": return card.stage === "failed" ? [back, { name: "bringClose", text: "Close" }] : [back]
        case "files":
        case "programs": {
            const asks = card.stage === "files" && card.job.programs.length > 0
            return [{ name: "bringNext", main: true, off: !card.job.fits || !(asks || card.job.parts.length > 0 || card.job.anything),
                      text: asks ? (card.job.windows ? "Next, your programs" : "Next, your apps") : card.job.parts.length === 0 ? "Bring it over" : card.job.shuffle ? "Next, your setup" : "Next, your desktop" }, back]
        }
        case "setup": return [{ name: "bringStart", text: "Bring it all over", main: true, off: !card.job.anything }, back]
        case "copying": return [{ name: "bringStop", text: "Stop" }]
        case "confirm": return [{ name: "bringTakeBack", text: "Take it back out", main: true }, back]
        case "done":
        case "undone": {
            const close = { name: "bringClose", text: card.stage === "undone" ? "Close" : card.job.signInNeeded ? "Later" : "Done", main: card.stage === "done" && !card.job.signInNeeded }
            return (card.job.signInNeeded ? [{ name: "bringSignOut", text: "Sign out now", main: true }] : []).concat([close])
                .concat(card.stage === "done" && card.job.canUndo ? [{ name: "bringUndo", text: "Undo" }] : [])
        }
        }
        return []
    }
    onActed: name => {
        switch (name) {
        case "bringSaved": return card.job.openDrive(card.savedDrive.device)
        case "bringAgain": return card.job.check()
        case "bringUnlock": return secretField.send()
        case "bringNext": return card.job.next()
        case "bringStart": return card.job.start()
        case "bringStop": return card.job.stop()
        case "bringSignOut": return card.job.signOut()
        case "bringTakeBack":
        case "bringUndo": return card.job.undo()
        case "bringBack": return card.job.back()
        case "bringClose": return card.stage === "drives" ? card.job.notNow() : card.job.close()
        }
    }

    // What comes, standing in the case: films, photos, papers and the rest.
    picture: BringPicture {
        clock: card.clock
        usb: card.job.usb !== "" || (card.stage === "drives" && card.saved)
        done: card.stage === "done"
        packed: {
            if (["files", "programs", "setup", "copying", "done"].indexOf(card.stage) < 0)
                return []
            const kinds = card.job.files.filter(file => file.chosen).map(file => /video|movie|film/i.test(file.id + file.title) ? "film"
                : /picture|photo/i.test(file.id + file.title) ? "photo" : /document/i.test(file.id + file.title) ? "page" : "folder")
            return kinds.filter((kind, at) => kinds.indexOf(kind) === at)
        }
    }

    // The room it takes on this computer.
    component Room: Column {
        width: parent ? parent.width : 0
        spacing: 8
        Rectangle {
            id: room
            width: parent.width
            height: 12; radius: 6
            color: theme.chip
            clip: true
            Rectangle {
                id: used
                height: parent.height; radius: 6
                width: room.width * card.job.usedShare
                color: theme.quiet
            }
            Rectangle {
                x: used.width
                height: parent.height
                width: Math.min(room.width - x, room.width * card.job.chosenShare)
                color: card.job.fits ? theme.accent : theme.bad
                Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
            }
        }
        Flow {
            width: parent.width
            spacing: 12
            Text {
                textFormat: Text.PlainText
                text: card.job.chosenSize + " to bring"
                color: theme.text
                font.pixelSize: 15
            }
            Text {
                textFormat: Text.PlainText
                text: card.job.fits ? card.job.freeAfter + " free after" : "Not enough room. Untick something"
                color: card.job.fits ? theme.quiet : theme.bad
                font.pixelSize: 15
            }
        }
    }

    NoteTile {
        objectName: "bringProblem"
        visible: card.job.problem !== "" && ["drives", "unlock", "files"].indexOf(card.stage) >= 0
        tone: theme.bad
        text: card.job.problem
        // Said as it appears: a reader stays in the box.
        function say() { if (visible) Accessible.announce(text, Accessible.Assertive) }
        onVisibleChanged: say()
        onTextChanged: say()
    }
    NoteTile {
        objectName: "bringOutside"
        visible: card.stage === "files" && card.job.outside !== ""
        text: card.job.outside
        tone: theme.warn
    }
    LookingTile {
        visible: card.working
    }

    // The drives, and what came over before.
    Tile {
        visible: card.stage === "drives" && card.job.drives.length > 0
        title: card.saved ? "" : "Drives found"
        Repeater {
            model: card.stage === "drives" ? card.job.drives : []
            CardRow {
                required property var modelData
                objectName: "bringDrive-" + modelData.device
                icon: modelData.locked ? Icons.lock : Icons.drive
                title: modelData.title
                detail: modelData.detail
                trailing: modelData.locked ? "Locked" : ""
                tone: theme.quiet
                opens: true
                onClicked: card.job.openDrive(modelData.device)
            }
        }
    }
    NoteTile {
        objectName: "bringAwaited"
        visible: card.stage === "drives" && card.saved && card.savedDrive.awaited === true && card.savedDrive.elsewhere !== true
        text: "Not now? Take the USB drive out. Plug it in and this card opens by itself, any day."
    }
    StepTile {
        visible: card.stage === "drives"
        title: "What happens"
        steps: ["Pick where your things are.", "Tick what comes. Nothing on the old drive changes.", "They're copied to the same folders here, and you can undo it."]
    }
    Tile {
        visible: card.stage === "drives" && card.job.earlier.length > 0
        title: "Already brought over"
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

    // The password of a locked drive. It goes to the program that opens the
    // drive and is cleared here at once.
    Rectangle {
        visible: card.stage === "unlock"
        width: parent.width
        height: 56; radius: 28
        color: theme.inset
        border.width: secretField.activeFocus ? 2 : 0
        border.color: theme.accent
        TextInput {
            id: secretField
            activeFocusOnTab: true
            objectName: "bringSecret"
            anchors.fill: parent
            anchors.leftMargin: 22
            anchors.rightMargin: secretShow.visible ? secretShow.width + 16 : 22
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            // The recovery key is read off a phone, so it shows; a screen
            // reader would say it aloud, so there it waits for Show.
            property bool shown: false
            readonly property bool asksToShow: card.job.recoveryKey && reader.on
            echoMode: card.job.recoveryKey && (shown || !asksToShow) ? TextInput.Normal : TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                              | (card.job.recoveryKey ? Qt.ImhPreferNumbers : Qt.ImhNoAutoUppercase)
            color: theme.text
            selectionColor: theme.palette.highlight
            selectedTextColor: theme.palette.highlightedText
            font.pixelSize: 17
            selectByMouse: true
            Accessible.role: Accessible.EditableText
            Accessible.name: card.job.recoveryKey ? "Recovery key" : "Drive password"
            Accessible.passwordEdit: echoMode === TextInput.Password
            function send() {
                const secret = text
                clear()
                card.job.unlock(secret)
            }
            onAccepted: send()
            onVisibleChanged: {
                shown = false;
                visible ? forceActiveFocus() : clear();
            }
            // A reader that has just started learns that the box is hidden
            // from the next move only: the keys leave it and come back.
            readonly property bool readAloud: reader.on
            onReadAloudChanged: {
                shown = false;
                if (readAloud && activeFocus)
                    tellReader.restart();
            }
            Timer {
                id: tellReader
                interval: 700
                onTriggered: {
                    if (!secretField.activeFocus)
                        return;
                    secretField.parent.forceActiveFocus();
                    secretField.forceActiveFocus();
                }
            }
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
        Pill {
            id: secretShow
            objectName: "bringShow"
            visible: secretField.asksToShow
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: secretField.shown ? "Hide" : "Show"
            Accessible.description: "Recovery key"
            onClicked: secretField.shown = !secretField.shown
        }
    }
    CardRow {
        visible: card.stage === "unlock" && card.job.recoveryKey
        icon: Icons.search
        title: "Where to find it"
        detail: "On your phone, open aka.ms/myrecoverykey and sign in with your Microsoft account. It may also be on paper from when you set up the PC."
    }

    Tile {
        visible: card.stage === "people"
        title: "People on that drive"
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

    // Each folder with its own tick.
    Tile {
        visible: card.stage === "files" && card.filesOf(false).length > 0
        title: "Your files"
        TileGrid {
            least: 330
            rowSpacing: 0
            Repeater {
                model: card.filesOf(false).length
                FileRow { entry: card.filesOf(false)[index] || ({}) }
            }
        }
    }
    // What holds passwords or keys is never taken without asking.
    Tile {
        visible: card.stage === "files" && card.filesOf(true).length > 0
        title: "Only if you tick them"
        Text {
            x: 8
            width: parent.width - 16
            bottomPadding: 8
            textFormat: Text.PlainText
            text: "These hold passwords, keys or sign-ins."
            color: theme.quiet
            font.pixelSize: 14
            wrapMode: Text.Wrap
        }
        Repeater {
            model: card.filesOf(true).length
            FileRow { width: parent ? parent.width : 0; entry: card.filesOf(true)[index] || ({}) }
        }
    }
    // Said before anything is copied, while the old system is still there.
    Tile {
        objectName: "bringStays"
        visible: card.stage === "files" && card.job.stays.length > 0
        title: card.job.usb !== "" ? "These weren't saved" : "These stay behind"
        Repeater {
            model: card.stage === "files" ? card.job.stays : []
            CardRow {
                required property var modelData
                icon: Icons.lock
                title: modelData.title
                detail: modelData.detail
            }
        }
    }

    // Each program the old PC had: one that can be added has a tick, the rest
    // say what to use.
    // Another Linux's apps that Flathub doesn't have stand apart, under what
    // the person has to do: among the ticks they look like one that won't take.
    readonly property int byHand: card.stage !== "programs" || card.job.windows ? 0
                                  : card.job.programs.filter(p => p.byHand === true).length
    Tile {
        visible: card.stage === "programs"
        title: card.job.windows ? "Your programs" : "Your apps"
        Repeater {
            model: card.stage === "programs" ? card.job.programs.length - card.byHand : 0
            CardRow {
                required property int index
                readonly property var entry: card.job.programs[index] || ({})
                objectName: "bringProgram-" + entry.id
                checkable: entry.adds === true
                checked: entry.chosen === true
                icon: entry.adds ? "" : Icons.apps
                tone: theme.text
                title: entry.title || ""
                detail: entry.detail || ""
                trailing: entry.trailing || ""
                onClicked: card.job.chooseProgram(entry.id, !entry.chosen)
            }
        }
    }
    Tile {
        visible: card.byHand > 0
        title: "Add these yourself"
        Repeater {
            model: card.byHand
            CardRow {
                required property int index
                // They are the last of the list.
                readonly property var entry: card.job.programs[card.job.programs.length - card.byHand + index] || ({})
                objectName: "bringProgram-" + entry.id
                icon: Icons.apps
                tone: theme.text
                title: entry.title || ""
                detail: entry.detail || ""
            }
        }
    }

    // The old desktop in small: its picture and the apps of its dock that are
    // here, each only while its part is ticked.
    Tile {
        visible: card.stage === "setup"
        title: "How it looked"
        Rectangle {
            id: mini
            objectName: "bringMini"
            function has(id) { return card.job.parts.some(p => p.id === id && p.chosen) }
            x: (parent.width - width) / 2
            width: Math.min(440, parent.width - 16)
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
    }
    Tile {
        visible: card.stage === "setup"
        title: "What comes with it"
        TileGrid {
            Repeater {
                model: card.stage === "setup" ? card.job.parts.length : 0
                GridCell {
                    required property int index
                    readonly property var entry: card.job.parts[index] || ({})
                    objectName: "bringPart-" + entry.id
                    checkable: true
                    checked: entry.chosen === true
                    title: entry.title || ""
                    detail: entry.detail || ""
                    onClicked: card.job.choosePart(entry.id, !entry.chosen)
                }
            }
        }
    }

    Tile {
        visible: (card.stage === "done" || card.stage === "undone") && card.job.results.length > 0
        title: card.stage === "done" ? "What came" : "What went back"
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
