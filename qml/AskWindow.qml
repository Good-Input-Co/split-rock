// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import "Icons.js" as Icons

// Ask Core (docs/AGENT.md): say what you want done, see what it looked at and
// the plan it made, and say yes or not now. Nothing changes before Do it, and
// everything said about a change is Core's own account of it.
Window {
    id: askWindow
    objectName: "askWindow"
    title: "Ask Core"
    color: theme.sheet
    width: 560
    height: 680
    minimumWidth: 360
    minimumHeight: 420
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint

    Theme { id: theme }

    readonly property string phase: job.phase
    readonly property bool fresh: phase === "asking"
    // The person can say something: the next thing, or what to change in a plan.
    readonly property bool listens: fresh || phase === "ended" || (phase === "plan" && !pickingUp)
    readonly property bool thinking: phase === "looking" || phase === "starting" || phase === "checking"
    // What is left of a job that was cut off, and how much of it is settled.
    readonly property bool pickingUp: phase === "plan" && job.cutOff
    readonly property int left: job.steps.filter(s => !s.went).length
    readonly property var made: phase === "ended" || phase === "puttingBack" ? (job.result.changes || []) : []
    // What a step is, as its row says it before the yes.
    readonly property var kinds: ({
        change: { icon: Icons.sliders, says: "Can be put back" },
        back: { icon: Icons.undo, says: "Goes back to how it was" },
        note: { icon: Icons.pencil, says: "Stays in Notes until you remove it" },
        open: { icon: Icons.apps, says: "Opens them, and changes nothing" },
        window: { icon: Icons.external, says: "Opens a window. You finish it there." }
    })
    readonly property bool putBack: job.result.putBack === "back"
    readonly property string modelName: job.model.name || "the model"

    onClosing: job.end()
    onActiveChanged: if (active && field.visible) field.forceActiveFocus()
    onPhaseChanged: if (field.visible && active) field.forceActiveFocus()

    // Words asked while an earlier job came first wait in the field for it.
    Connections {
        target: job
        function onWordsKept(words) { field.text = words }
    }

    function count(n, one, many) {
        return n === 1 ? "1 " + one : n + " " + many
    }

    readonly property string heading: {
        switch (phase) {
        case "asking": return "Ask Core"
        case "needsModel": return "First, a one-time download"
        case "downloading": return "Downloading " + modelName
        case "starting": return "Getting ready"
        case "looking": return "Looking first"
        case "checking": return "Seeing where it stopped"
        case "setDown": return "Waiting for you"
        case "plan":
            if (pickingUp) return "Go on where it stopped?"
            return count(job.steps.length, "step", "steps") + ", if you say yes"
        case "making": return "Doing it"
        case "puttingBack": return "Putting it back"
        }
        if (putBack) return "Put back as it was"
        switch (job.result.outcome) {
        case "done": return "Done"
        case "partly_done": return "Part of it is done"
        case "asked": return "One question first"
        case "answered": return "Core's answer"
        case "stopped": return "Stopped"
        case "gave_up": return "It couldn't finish this"
        }
        return "Nothing was changed"
    }
    readonly property string sub: {
        switch (phase) {
        case "asking": return "It works on this computer, and nothing you ask leaves it."
        case "needsModel": return "Then it works without the internet."
        case "downloading": return "Your words wait here until it's done."
        case "starting": return "The first ask takes a moment longer."
        case "looking": return "Nothing changes while it looks."
        case "checking": return "Nothing changes while it looks."
        case "plan":
            if (!pickingUp) return "Nothing has changed yet."
            if (job.steps.length === 0) return "It stopped before it had a plan. Nothing was changed."
            if (left === 0) return "It stopped as it checked whether that was everything."
            if (left === job.steps.length) return "It stopped before the first step. Nothing has changed yet."
            return "It stopped partway. " + count(left, "step is", "steps are") + " left."
        case "making": return "One step at a time, each one checked." + (job.kept ? " You can close this window." : "")
        }
        // Core's own word on it, above whatever the model answered.
        if (phase === "ended" && job.result.outcome === "answered" && !job.result.changed) return "Nothing was changed."
        return ""
    }

    WindowBar {
        id: bar
        window: askWindow
        page: scroller
    }

    Flickable {
        id: scroller
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: foot.top
        contentHeight: frame.y + frame.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        // Keeps to what is happening now, with what was said before above it,
        // until the person scrolls.
        property bool follows: true
        function follow() {
            if (follows)
                contentY = Math.max(0, Math.min(frame.y + (job.earlier.length ? (newest.visible ? newest : now).mapToItem(frame, 0, 0).y - bar.tall : 0), contentHeight - height))
        }
        onContentHeightChanged: Qt.callLater(follow)
        onHeightChanged: Qt.callLater(follow)
        onMovementStarted: follows = false
        Connections {
            target: job
            function onChanged() {
                if (scroller.phase === askWindow.phase && scroller.said === job.earlier.length)
                    return
                scroller.phase = askWindow.phase
                scroller.said = job.earlier.length
                scroller.follows = true
                Qt.callLater(scroller.follow)
            }
        }
        property string phase
        property int said: 0

        WheelScroll { flickable: scroller }

        CardFrame {
            id: frame
            y: bar.tall - 8
            width: scroller.width

            // What was said before, which is what it remembers.
            Repeater {
                model: job.earlier
                Column {
                    required property var modelData
                    width: frame.innerWidth
                    spacing: 8
                    Said { objectName: "ask-earlier-words"; words: parent.modelData.words; most: frame.innerWidth * 0.85; quiet: true }
                    Repeater {
                        model: parent.modelData.steps
                        Row {
                            required property var modelData
                            width: frame.innerWidth
                            spacing: 8
                            Icon {
                                y: 2
                                width: 14; height: 14
                                path: parent.modelData.went === "done" ? Icons.check : parent.modelData.went === "back" ? Icons.undo : parent.modelData.went ? Icons.alert : Icons.sliders
                                color: theme.quiet
                            }
                            Text {
                                objectName: "ask-earlier-step"
                                width: parent.width - 22
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: (parent.modelData.went === "done" ? "" : parent.modelData.went === "back" ? "Put back: " : "Not done: ") + parent.modelData.words
                                color: theme.quiet
                                font.pixelSize: 13
                            }
                        }
                    }
                    Text {
                        objectName: "ask-earlier-says"
                        visible: text !== ""
                        width: parent.width
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: parent.modelData.says || ""
                        color: theme.quiet
                        font.pixelSize: 15
                        lineHeight: 1.35
                    }
                }
            }

            // Further on, what they say now follows what was said before, and
            // the heading answers it.
            Said { id: newest; objectName: "ask-bubble"; visible: job.words !== "" && job.earlier.length > 0; words: job.words; most: frame.innerWidth * 0.85 }

            CardHead {
                id: now
                headingObjectName: "ask-heading"
                icon: askWindow.phase === "needsModel" || askWindow.phase === "downloading" ? Icons.download
                    : askWindow.pickingUp || askWindow.phase === "setDown" ? Icons.history
                    : askWindow.phase === "plan" || askWindow.phase === "making" ? Icons.sliders
                    : askWindow.phase === "puttingBack" || askWindow.putBack ? Icons.undo
                    : askWindow.phase === "ended" ? (job.result.outcome === "done" || job.result.outcome === "answered" ? Icons.check : job.result.outcome === "asked" ? Icons.chat : Icons.alert)
                    : Icons.chat
                heading: askWindow.heading
                sub: askWindow.sub
            }

            // The person's own words, as they wrote them.
            Said { objectName: "ask-bubble"; visible: job.words !== "" && job.earlier.length === 0; words: job.words; most: frame.innerWidth * 0.85 }

            // Nothing asked yet: what it can do, each a tap to try.
            Column {
                visible: askWindow.fresh
                width: frame.innerWidth
                spacing: 8
                Repeater {
                    model: [
                        { icon: Icons.sliders, words: "Turn on dark mode and make the pointer bigger" },
                        { icon: Icons.tidy, words: "Move the PDFs in Downloads to Documents" },
                        { icon: Icons.history, words: "What changed on this computer this week?" }
                    ]
                    CardRow {
                        required property var modelData
                        objectName: "ask-example"
                        icon: modelData.icon
                        title: modelData.words
                        opens: true
                        onClicked: { field.text = modelData.words; field.forceActiveFocus() }
                    }
                }
            }

            // The model, asked for before anything is fetched.
            Column {
                visible: askWindow.phase === "needsModel" || askWindow.phase === "downloading"
                width: frame.innerWidth
                spacing: 12
                CardProgress {
                    visible: askWindow.phase === "downloading"
                    barObjectName: "ask-progress"
                    done: Math.round(100 * (job.model.progress || 0))
                    total: job.model.state === "verifying" ? 0 : 100
                    showCount: false
                    now: job.model.state === "verifying" ? "Checking that it came through whole"
                        : Math.round(100 * (job.model.progress || 0)) + "% of " + (job.model.size || "")
                }
                Text {
                    visible: askWindow.phase === "needsModel"
                    objectName: "ask-model"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: job.result.text || ""
                    color: theme.text
                    font.pixelSize: 15
                    lineHeight: 1.35
                }
                CardNote {
                    visible: askWindow.phase === "needsModel" && (job.model.problem || "") !== ""
                    text: job.model.problem || ""
                }
                Text {
                    visible: text !== ""
                    width: parent.width
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: [job.model.why || "", job.model.credit ? job.model.credit + "." : ""].join(" ").trim()
                    color: theme.quiet
                    font.pixelSize: 13
                    lineHeight: 1.3
                }
            }

            // What the model makes of it, said to be that, apart from what a
            // yes does, which is Core's own word.
            Column {
                visible: askWindow.phase === "plan" && job.found !== ""
                width: frame.innerWidth
                spacing: 6
                Text {
                    objectName: "ask-found-whose"
                    textFormat: Text.PlainText
                    text: "What Ask makes of it"
                    color: theme.quiet
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                Text {
                    objectName: "ask-found"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: job.found
                    color: theme.text
                    font.pixelSize: 15
                    lineHeight: 1.35
                }
                Text {
                    topPadding: 10
                    textFormat: Text.PlainText
                    text: "What Core would do"
                    color: theme.quiet
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
            }

            // Each step, as it will be made and as it goes.
            Column {
                visible: askWindow.phase === "plan" || askWindow.phase === "making"
                width: frame.innerWidth
                spacing: 8
                Repeater {
                    model: askWindow.phase === "plan" || askWindow.phase === "making" ? job.steps : []
                    CardRow {
                        required property var modelData
                        objectName: "ask-step"
                        icon: modelData.went === "done" ? Icons.check : modelData.went && modelData.went !== "making" ? Icons.alert
                            : askWindow.kinds[modelData.kind] ? askWindow.kinds[modelData.kind].icon : Icons.sliders
                        tone: modelData.went === "done" ? theme.good : modelData.went && modelData.went !== "making" ? theme.warn : theme.accent
                        title: modelData.words
                        detail: modelData.says ? modelData.says : modelData.went === "making" ? "Now" : askWindow.phase === "making" ? "Next"
                            : modelData.changed ? "This isn't quite what you said yes to. Read it again."
                            : askWindow.kinds[modelData.kind] ? askWindow.kinds[modelData.kind].says : ""
                        list: (modelData.names || []).join("\n")
                        listTitle: "See all " + (modelData.names || []).length + " files"
                    }
                }
            }

            // How each change went.
            Column {
                visible: askWindow.made.length > 0
                width: frame.innerWidth
                spacing: 8
                Repeater {
                    model: askWindow.made
                    CardRow {
                        required property var modelData
                        objectName: "ask-made"
                        icon: askWindow.putBack ? Icons.undo : modelData.went === "done" ? Icons.check : Icons.alert
                        tone: modelData.went === "done" ? theme.good : theme.warn
                        title: modelData.words
                        detail: askWindow.putBack && modelData.went === "done" ? "Put back" : modelData.says
                    }
                }
            }
            Text {
                objectName: "ask-says"
                visible: (askWindow.phase === "ended" || askWindow.phase === "setDown") && text !== ""
                width: frame.innerWidth
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: askWindow.putBack ? "" : job.result.putBackSays || (askWindow.made.length > 0 ? job.result.besides || "" : job.result.text || "")
                color: theme.text
                font.pixelSize: 15
                lineHeight: 1.35
            }

            // What it looked at, on this computer and nowhere else.
            Column {
                visible: job.looks.length > 0 && !askWindow.fresh
                width: frame.innerWidth
                spacing: 6
                Text {
                    textFormat: Text.PlainText
                    text: "Looked at"
                    color: theme.quiet
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                Repeater {
                    model: job.looks
                    Row {
                        required property string modelData
                        width: frame.innerWidth
                        spacing: 8
                        Icon {
                            y: 2
                            width: 14; height: 14
                            path: Icons.search
                            color: theme.quiet
                        }
                        Text {
                            objectName: "ask-look"
                            width: parent.width - 22
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: parent.modelData
                            color: theme.quiet
                            font.pixelSize: 13
                        }
                    }
                }
            }
            CardProgress {
                visible: askWindow.thinking
                now: askWindow.phase === "starting" ? "Loading " + askWindow.modelName : "Working it out"
            }
        }
    }

    // The next ask, or the answer to the plan.
    Column {
        id: foot
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        spacing: 12

        Rectangle {
            visible: askWindow.listens
            width: parent.width
            height: 44
            radius: 22
            color: theme.inset
            border.width: field.activeFocus ? 1 : 0
            border.color: theme.edge
            TextInput {
                id: field
                objectName: "ask-field"
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                verticalAlignment: TextInput.AlignVCenter
                color: theme.text
                selectionColor: theme.line
                selectedTextColor: theme.text
                font.pixelSize: 15
                clip: true
                maximumLength: 2000
                visible: parent.visible
                Accessible.name: "What do you want done?"
                onAccepted: askWindow.send()
                Text {
                    visible: field.text === ""
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: askWindow.fresh ? "What do you want done?" : askWindow.phase === "plan" ? "Or say what to change"
                        : job.result.outcome === "asked" ? "Answer" : "Say something else"
                    color: theme.quiet
                    font.pixelSize: 15
                }
            }
        }

        Flow {
            width: parent.width
            spacing: 8
            Pill {
                objectName: "ask-send"
                visible: askWindow.fresh || (askWindow.listens && field.text !== "")
                enabled: field.text.trim() !== ""
                filled: true
                text: askWindow.fresh ? "Ask" : "Send"
                onClicked: askWindow.send()
            }
            Pill {
                objectName: "ask-download"
                visible: askWindow.phase === "needsModel"
                filled: true
                text: "Download" + (job.model.size ? ", " + job.model.size : "")
                onClicked: job.download()
            }
            Pill {
                objectName: "ask-again"
                visible: askWindow.phase === "setDown"
                filled: true
                text: "Look again"
                onClicked: job.open()
            }
            Pill {
                objectName: "ask-yes"
                visible: askWindow.phase === "plan"
                filled: true
                text: job.cutOff ? "Go on" : "Do it"
                onClicked: job.yes()
            }
            Pill {
                objectName: "ask-no"
                visible: askWindow.phase === "plan" || askWindow.phase === "needsModel"
                text: askWindow.pickingUp ? "Leave it" : "Not now"
                onClicked: askWindow.phase === "plan" ? job.no() : job.notNow()
            }
            Pill {
                objectName: "ask-stop"
                visible: askWindow.thinking || askWindow.phase === "making" || askWindow.phase === "downloading"
                text: "Stop"
                onClicked: askWindow.phase === "downloading" ? job.notNow() : job.stop()
            }
            Pill {
                objectName: "ask-put-back"
                visible: askWindow.phase === "ended" && job.result.canPutBack === true
                text: job.result.putBack === "notAll" ? "Try putting it back again" : "Put back"
                iconPath: Icons.undo
                onClicked: job.putBack()
            }
        }
    }

    function send() {
        const words = field.text.trim()
        if (words === "")
            return
        field.text = ""
        job.ask(words)
    }
}
