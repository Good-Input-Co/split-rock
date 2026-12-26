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
        case "writing": return "Writing the report"
        case "failed": return "The report couldn't be written"
        case "reading": return job.problem === "" ? "Read it before you send it" : "The report couldn't be saved"
        case "saved": return "The report is saved"
        }
        return "What went wrong?"
    }
    sub: {
        switch (stage) {
        case "writing": return "It only reads. Names, networks and addresses are taken out as it goes."
        case "failed": return "Nothing on this computer changed, and what you wrote is still here."
        case "reading": return job.problem === "room" ? "There's no room left in your Home folder. You can still copy it."
                             : job.problem !== "" ? "Your Home folder didn't take a new file. You can still copy it."
                             : "This is all of it. Untick a part to leave it out."
        case "saved": return "It's a plain text file in your Home folder. Nothing was sent."
        }
        return "Say it in your own words. This computer adds the technical part, and you read it all before it goes anywhere."
    }
    buttons: {
        const copy = { name: "reportCopy", text: copied ? "Copied" : "Copy it", off: empty }
        switch (stage) {
        case "writing": return [{ name: "reportStop", text: "Stop" }]
        case "failed": return [{ name: "reportWrite", text: "Try again", main: true }, { name: "reportBack", text: "Back" }]
        case "reading":
            if (job.problem === "")
                return [{ name: "reportSave", text: "Save the report", main: true, off: empty }, copy, { name: "reportBack", text: "Back" }]
            copy.main = true
            return job.problem === "room" ? [copy, { name: "reportSpace", text: "Free up space" }, { name: "reportSave", text: "Try again" }]
                                          : [copy, { name: "reportSave", text: "Try again" }, { name: "reportBack", text: "Back" }]
        case "saved": return [{ name: "reportShow", text: "Show it in Files", main: true }, { name: "reportClose", text: "Close" }]
        }
        return [{ name: "reportWrite", text: "Write the report", main: true }, { name: "reportClose", text: "Close" }]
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
        return bytes < 1024 ? "Under 1 KB" : Math.round(bytes / 1024) + " KB"
    }

    picture: ReportPicture {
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
        title: "What happened"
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
                text: "What you were doing, what you expected, and what happened instead"
                color: theme.quiet
                font.pixelSize: 16
            }
            TextEdit {
                id: field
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
                Accessible.name: "What happened"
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
        title: "What goes in"
        facts: [{ icon: Icons.monitor, title: "Which computer this is", detail: "Its model, memory, graphics and drives" },
                { icon: Icons.refresh, title: "What changed lately", detail: "System versions and the last updates" },
                { icon: Icons.bug, title: "What failed", detail: "Parts that didn't start, and errors" }]
    }
    Facts {
        title: "What stays out"
        facts: [{ icon: Icons.folder, title: "Your files and apps", detail: "No file names, and nothing an app said" },
                { icon: Icons.key, title: "Passwords and keys", detail: "A line that mentions one is dropped" },
                { icon: Icons.wifi, title: "Names and networks", detail: "No people, Wi-Fi names or addresses" }]
    }

    // Writing: where the parts will be.
    Tile {
        visible: card.stage === "writing"
        title: "What this computer adds"
        Repeater {
            model: 6
            Item {
                width: parent.width
                height: 56
                Rectangle { x: 8; y: 10; width: 36; height: 36; radius: 18; color: theme.key }
                Rectangle { x: 58; y: 15; width: parent.width * 0.42; height: 11; radius: 5.5; color: theme.key }
                Rectangle { x: 58; y: 33; width: parent.width * 0.27; height: 11; radius: 5.5; color: theme.key }
            }
        }
    }

    // Reading: every word of it.
    Tile {
        visible: card.stage === "reading"
        title: "What you wrote"
        action: card.said ? "Change it" : "Add it"
        onActed: card.job.back()
        Text {
            objectName: "reportSaid"
            x: 8
            width: parent.width - 16
            bottomPadding: 8
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: card.said ? card.job.words.trim() : "Nothing yet. A line about what you were doing helps the most."
            color: card.said ? theme.text : theme.quiet
            font.pixelSize: card.said ? 16 : 14
            lineHeight: 1.2
        }
    }
    Tile {
        visible: card.stage === "reading"
        title: "What this computer adds"
        trailing: card.job.kept + " of " + card.parts.length + " parts"
        Repeater {
            model: card.parts.length
            PartRow {
                required property int index
                readonly property var part: card.parts[index] || ({ id: "", title: "", detail: "", text: "", kept: true })
                objectName: "report-" + part.id
                icon: ({ pc: Icons.monitor, system: Icons.layers, drives: Icons.drive, updates: Icons.refresh,
                         failed: Icons.circleX, errors: Icons.bug, before: Icons.history })[part.id] || Icons.file
                title: part.title
                detail: part.kept ? part.detail : "Left out"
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
            text: "The file also says:\n" + [card.job.made, card.job.leftOut].filter(line => line !== "").join("\n")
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
            detail: card.job.kept + " of " + card.parts.length + " parts" + (card.said ? " and what you wrote" : "") + " · " + card.size(card.job.fileSize)
        }
        Row {
            x: 58
            spacing: 8
            bottomPadding: 8
            Pill { objectName: "reportCopySaved"; implicitHeight: 36; text: card.copied ? "Copied" : "Copy it"; onClicked: card.copy() }
            Pill { objectName: "reportReadAgain"; implicitHeight: 36; text: "Read it again"; onClicked: card.job.readAgain() }
        }
    }
    Facts {
        visible: card.stage === "saved"
        title: "What to do with it"
        facts: [{ icon: Icons.chat, title: "Hand it on", detail: "Give it to whoever helps you, or paste it in" },
                { icon: Icons.pencil, title: "Edit it first", detail: "It opens in any text editor" },
                { icon: Icons.trash, title: "Delete it after", detail: "No other copy is kept" }]
    }
    Tile {
        visible: card.stage === "saved"
        title: "Can't wait for a fix?"
        CardRow {
            objectName: "reportRestore"
            color: "transparent"
            icon: Icons.history
            title: "Restore points"
            detail: "Go back to how the system was before it broke"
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
