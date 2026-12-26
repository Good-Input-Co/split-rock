// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// Report a problem: the person says what went wrong, this computer adds what
// it knows, and they read all of it before it is saved as one plain text file
// (src/app/ProblemReport.h, docs/REPORT.md).
HelperPage {
    id: card
    objectName: "reportCard"
    readonly property var job: helpers.report
    readonly property string stage: job.stage
    readonly property bool said: job.words.trim() !== ""
    readonly property var parts: job.parts
    readonly property bool empty: job.kept === 0 && !said
    // The part whose words are open, and whether the text was just copied.
    property string open: ""
    property bool copied: false

    onStageChanged: {
        copied = false
        if (stage === "asking") {
            scroller.contentY = 0
            Qt.callLater(() => field.forceActiveFocus())
        } else if (stage === "reading") {
            scroller.contentY = 0
        }
    }
    Component.onCompleted: if (stage === "asking") field.forceActiveFocus()

    working: stage === "writing"
    heading: {
        switch (stage) {
        case "writing": return qsTr("Writing the report")
        case "failed": return qsTr("The report couldn't be written")
        case "reading": return job.problem === "" ? qsTr("Read it before you send it") : qsTr("The report couldn't be saved")
        case "saved": return qsTr("The report is saved")
        }
        return qsTr("What went wrong?")
    }
    sub: {
        switch (stage) {
        case "writing": return qsTr("It only reads. Names, networks and addresses are taken out as it goes.")
        case "failed": return qsTr("Nothing on this computer changed, and what you wrote is still here.")
        case "reading": return job.problem === "room" ? qsTr("There's no room left in your Home folder. You can still copy it.")
                             : job.problem !== "" ? qsTr("Your Home folder didn't take a new file. You can still copy it.")
                             : qsTr("This is all of it. Untick a part to leave it out.")
        case "saved": return qsTr("It's a plain text file in your Home folder. Nothing was sent.")
        }
        return qsTr("Say it in your own words. This computer adds the technical part, and you read it all before it goes anywhere.")
    }
    buttons: {
        const copy = { name: "reportCopy", text: copied ? qsTr("Copied") : qsTr("Copy it"), off: empty }
        switch (stage) {
        case "writing": return [{ name: "reportStop", text: qsTr("Stop") }]
        case "failed": return [{ name: "reportWrite", text: qsTr("Try again"), main: true }, { name: "reportBack", text: qsTr("Back") }]
        case "reading":
            if (job.problem === "")
                return [{ name: "reportSave", text: qsTr("Save the report"), main: true, off: empty }, copy, { name: "reportBack", text: qsTr("Back") }]
            copy.main = true
            return job.problem === "room" ? [copy, { name: "reportSpace", text: qsTr("Free up space") }, { name: "reportSave", text: qsTr("Try again") }]
                                          : [copy, { name: "reportSave", text: qsTr("Try again") }, { name: "reportBack", text: qsTr("Back") }]
        case "saved": return [{ name: "reportShow", text: qsTr("Show it in Files"), main: true }, { name: "reportClose", text: qsTr("Close") }]
        }
        return [{ name: "reportWrite", text: qsTr("Write the report"), main: true }, { name: "reportClose", text: qsTr("Close") }]
    }
    onActed: name => {
        switch (name) {
        case "reportWrite": return job.write()
        case "reportStop":
        case "reportBack": return job.back()
        case "reportSave": return job.save()
        case "reportCopy": return copy()
        case "reportShow": return job.showFile()
        case "reportSpace": helpers.openChore("space"); return
        case "reportClose": return job.close()
        }
    }

    function copy() {
        clipboard.text = job.text()
        clipboard.selectAll()
        clipboard.copy()
        clipboard.text = ""
        copied = true
        copiedFor.restart()
    }
    function size(bytes) {
        return bytes < 1024 ? qsTr("Under 1 KB") : language.say(Math.round(bytes / 1024) + " KB")
    }

    picture: ReportPicture {
        clock: card.clock
        pose: card.stage === "writing" ? "write" : card.stage === "reading" ? "read" : card.stage === "saved" ? "saved" : "ask"
        kept: card.parts.map(p => p.kept)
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

    // Asking: the person's words, then what the report holds and what it
    // never does.
    Tile {
        visible: card.stage === "asking" || card.stage === "failed"
        title: qsTr("What happened")
        Rectangle {
            id: well
            x: 8
            width: parent.width - 16
            height: Math.max(card.big ? 180 : 132, field.implicitHeight + 28)
            radius: theme.cardRadius
            color: theme.sunk
            border.width: field.activeFocus ? 2 : 0
            border.color: theme.edge
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                onClicked: field.forceActiveFocus()
            }
            Text {
                visible: field.text === "" && field.preeditText === ""
                x: 14; y: 14
                width: parent.width - 28
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("What you were doing, what you expected, and what happened instead")
                color: theme.quiet
                font.pixelSize: 16
            }
            TextEdit {
                id: field
                activeFocusOnTab: true
                objectName: "reportWords"
                x: 14; y: 14
                width: parent.width - 28
                height: Math.max(implicitHeight, parent.height - 28)
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                color: theme.text
                selectionColor: theme.accent
                selectedTextColor: theme.accentInk
                font.pixelSize: 16
                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("What happened")
                onTextChanged: card.job.words = text
                // Follows what is typed, not the empty box as it is laid out.
                onCursorRectangleChanged: if (activeFocus && length > 0) card.reveal(field, cursorRectangle.y, cursorRectangle.y + cursorRectangle.height)
                // Tab goes on to the buttons, as in any form.
                Keys.onTabPressed: nextItemInFocusChain(true).forceActiveFocus()
                Keys.onBacktabPressed: nextItemInFocusChain(false).forceActiveFocus()
                Connections {
                    target: card.job
                    function onWordsChanged() {
                        if (field.text !== card.job.words)
                            field.text = card.job.words
                    }
                }
            }
        }
        Item { width: 1; height: 8 }
    }
    Facts {
        title: qsTr("What goes in")
        facts: [{ icon: Icons.monitor, title: qsTr("Which computer this is"), detail: qsTr("Its model, memory, graphics and drives") },
                { icon: Icons.refresh, title: qsTr("What changed lately"), detail: qsTr("System versions and the last updates") },
                { icon: Icons.bug, title: qsTr("What failed"), detail: qsTr("Parts that didn't start, and errors") }]
    }
    Facts {
        title: qsTr("What stays out")
        facts: [{ icon: Icons.folder, title: qsTr("Your files and apps"), detail: qsTr("No file names, and nothing an app said") },
                { icon: Icons.key, title: qsTr("Passwords and keys"), detail: qsTr("A line that mentions one is dropped") },
                { icon: Icons.wifi, title: qsTr("Names and networks"), detail: qsTr("No people, Wi-Fi names or addresses") }]
    }

    // Writing: where the parts will be.
    LookingTile {
        visible: card.stage === "writing"
        title: qsTr("What this computer adds")
        rows: 6
    }

    // Reading: every word of it.
    Tile {
        visible: card.stage === "reading"
        title: qsTr("What you wrote")
        action: card.said ? qsTr("Change it") : qsTr("Add it")
        onActed: card.job.back()
        Text {
            objectName: "reportSaid"
            x: 8
            width: parent.width - 16
            bottomPadding: 8
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: card.said ? card.job.words.trim() : qsTr("Nothing yet. A line about what you were doing helps the most.")
            color: card.said ? theme.text : theme.quiet
            font.pixelSize: card.said ? 16 : 14
            lineHeight: 1.2
        }
    }
    Tile {
        visible: card.stage === "reading"
        title: qsTr("What this computer adds")
        trailing: qsTr("%1 of %2 parts").arg(card.job.kept).arg(card.parts.length)
        Repeater {
            model: card.parts.length
            PartRow {
                required property int index
                readonly property var part: card.parts[index] || ({ id: "", title: "", detail: "", text: "", kept: true })
                objectName: "report-" + part.id
                icon: ({ pc: Icons.monitor, system: Icons.layers, drives: Icons.drive, updates: Icons.refresh,
                         failed: Icons.circleX, errors: Icons.bug, before: Icons.history })[part.id] || Icons.file
                title: language.say(part.title)
                detail: part.kept ? language.say(part.detail) : qsTr("Left out")
                body: part.text
                checkable: true
                checked: part.kept
                open: card.open === part.id
                onTapped: {
                    card.open = card.open === part.id ? "" : part.id
                    if (card.open !== "")
                        Qt.callLater(() => card.reveal(this, 0, Math.min(height, card.scroller.height - 24)))
                }
                onToggled: card.job.keep(part.id, !part.kept)
            }
        }
        Text {
            x: 8
            width: parent.width - 16
            topPadding: 6
            bottomPadding: 8
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            objectName: "reportAside"
            // The file's own lines, as the file has them.
            text: qsTr("The file also says:") + "\n" + [card.job.made, card.job.leftOut].filter(line => line !== "").join("\n")
            color: theme.quiet
            font.pixelSize: 14
        }
    }

    // Saved.
    Tile {
        visible: card.stage === "saved"
        PartRow {
            objectName: "reportFile"
            icon: Icons.file
            title: card.job.fileName
            detail: (card.said ? qsTr("%1 of %2 parts and what you wrote") : qsTr("%1 of %2 parts")).arg(card.job.kept).arg(card.parts.length) + " · " + card.size(card.job.fileSize)
        }
        Row {
            x: 58
            spacing: 8
            bottomPadding: 8
            Pill { objectName: "reportCopySaved"; implicitHeight: 36; text: card.copied ? qsTr("Copied") : qsTr("Copy it"); onClicked: card.copy() }
            Pill { objectName: "reportReadAgain"; implicitHeight: 36; text: qsTr("Read it again"); onClicked: card.job.readAgain() }
        }
    }
    Facts {
        visible: card.stage === "saved"
        title: qsTr("What to do with it")
        facts: [{ icon: Icons.chat, title: qsTr("Hand it on"), detail: qsTr("Give it to whoever helps you, or paste it in") },
                { icon: Icons.pencil, title: qsTr("Edit it first"), detail: qsTr("It opens in any text editor") },
                { icon: Icons.trash, title: qsTr("Delete it after"), detail: qsTr("No other copy is kept") }]
    }
    Tile {
        visible: card.stage === "saved"
        title: qsTr("Can't wait for a fix?")
        CardRow {
            objectName: "reportRestore"
            color: "transparent"
            icon: Icons.history
            title: qsTr("Restore points")
            detail: qsTr("Go back to how the system was before it broke")
            opens: true
            onClicked: helpers.openChore("restore")
        }
    }

    // Three short facts side by side, or one under the other.
    component Facts: Tile {
        id: facts_
        property var facts: []
        visible: card.stage === "asking" || card.stage === "failed"
        Grid {
            width: parent.width
            columns: width >= 600 ? 3 : 1
            columnSpacing: 8
            Repeater {
                model: facts_.facts
                Item {
                    required property var modelData
                    width: (parent.width - 8 * (parent.columns - 1)) / parent.columns
                    height: texts.implicitHeight + 18
                    Icon {
                        x: 8; y: 11
                        width: 18; height: 18
                        stroke: 1.9
                        path: parent.modelData.icon
                        color: theme.quiet
                    }
                    Column {
                        id: texts
                        x: 40; y: 9
                        width: parent.width - 48
                        spacing: 1
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            text: modelData.title
                            color: theme.text
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            text: modelData.detail
                            color: theme.quiet
                            font.pixelSize: 14
                        }
                    }
                }
            }
        }
    }
}
