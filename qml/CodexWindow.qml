// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import "Icons.js" as Icons

// Ask Codex (docs/ASK.md, Codex): one conversation with Codex in a window of
// its own, drawn like a Helper, that a card workspace places like any other.
// Everything Codex says is under its name; a change it proposes waits on a
// Do it row; Keep as a note keeps the conversation, and closing forgets it.
Window {
    id: codexWindow
    objectName: "codexWindow"
    title: qsTr("Ask Codex")
    color: theme.sheet
    width: 560
    height: 680
    minimumWidth: 360
    minimumHeight: 420
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint

    Theme { id: theme }

    readonly property string phase: chat.phase
    readonly property bool talking: phase === "ready" || phase === "working"

    onClosing: chat.end()

    WindowBar {
        id: bar
        window: codexWindow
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
        // The newest words stay in sight as they come.
        onContentHeightChanged: if (contentHeight > height) contentY = contentHeight - height

        WheelScroll { flickable: scroller }

        CardFrame {
            id: frame
            y: bar.tall - 8
            width: scroller.width

            CardHead {
                icon: Icons.chat
                heading: qsTr("Ask Codex")
                sub: qsTr("With your ChatGPT plan · closes when you're done")
            }

            Column {
                objectName: "codex-turns"
                width: frame.innerWidth
                spacing: 8
                Repeater {
                    model: chat.turns
                    Column {
                        id: turn
                        required property var modelData
                        readonly property bool mine: modelData.who === "you"
                        width: frame.innerWidth
                        spacing: 4
                        // Who is speaking, every time it is Codex.
                        Text {
                            visible: !turn.mine
                            text: "Codex"
                            color: theme.quiet
                            font.pixelSize: 12
                        }
                        Rectangle {
                            objectName: turn.mine ? "codex-turn-you" : "codex-turn-codex"
                            anchors.right: turn.mine ? parent.right : undefined
                            width: Math.min(frame.innerWidth * 0.85, said.implicitWidth + 28)
                            height: said.implicitHeight + 20
                            radius: 12
                            color: turn.mine ? theme.raised : theme.inset
                            Text {
                                id: said
                                x: 14; y: 10
                                width: Math.min(frame.innerWidth * 0.85 - 28, implicitWidth)
                                text: turn.modelData.text
                                color: theme.text
                                font.pixelSize: 15
                                lineHeight: 1.3
                                wrapMode: Text.Wrap
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }
                Text {
                    visible: codexWindow.phase === "working"
                    text: qsTr("Codex is thinking…")
                    color: theme.quiet
                    font.pixelSize: 13
                }
            }

            // Each item Codex read in the person's own apps, since its words
            // went to OpenAI with the question.
            Text {
                objectName: "codex-read"
                visible: chat.read.length > 0
                width: frame.innerWidth
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: qsTr("Codex read: %1").arg(chat.read.join("; "))
                color: theme.quiet
                font.pixelSize: 13
            }

            // A change Codex proposed: nothing happens until Do it.
            CardRow {
                objectName: "codex-proposal"
                visible: chat.proposal.title !== undefined
                icon: Icons.sliders
                reserve: proposalPills.implicitWidth + 12
                title: chat.proposal.title || ""
                detail: {
                    const state = chat.proposal.state
                    if (state === "making") return qsTr("Making the change…")
                    if (state === "done") return qsTr("Done")
                    if (state === "failed") return qsTr("That didn't work. Nothing else was changed.")
                    if (state === "undoing") return qsTr("Putting it back…")
                    if (state === "undone") return qsTr("Put back as it was")
                    if (state === "undoFailed") return qsTr("Putting it back didn't work")
                    return (chat.proposal.what ? language.say(chat.proposal.what) + " · " : "") + language.say(chat.proposal.undoWay || "")
                }
                Row {
                    id: proposalPills
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Pill {
                        objectName: "codex-not-now"
                        visible: chat.proposal.state === "offered"
                        implicitHeight: 32
                        padding: 12
                        fontSize: 13
                        text: qsTr("Not now")
                        onClicked: chat.notNow()
                    }
                    Pill {
                        objectName: "codex-do-it"
                        visible: chat.proposal.state === "offered"
                        implicitHeight: 32
                        padding: 12
                        fontSize: 13
                        filled: true
                        text: qsTr("Do it")
                        onClicked: chat.doIt()
                    }
                    Pill {
                        objectName: "codex-undo"
                        visible: chat.proposal.canUndo === true
                        implicitHeight: 32
                        padding: 12
                        fontSize: 13
                        text: qsTr("Undo")
                        onClicked: chat.undo()
                    }
                }
            }

            // Signing in, through Codex's own page in the browser.
            Column {
                objectName: "codex-sign-in"
                visible: ["starting", "signIn", "signingIn", "signedIn", "problem", "unavailable"].indexOf(codexWindow.phase) >= 0
                width: frame.innerWidth
                spacing: 12
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: {
                        switch (codexWindow.phase) {
                        case "starting": return qsTr("Starting Codex…")
                        case "signIn": return qsTr("Sign in to Codex with ChatGPT")
                        case "signingIn": return qsTr("Finish signing in to ChatGPT in your browser.")
                        case "signedIn": return qsTr("Signed in. Codex is ready for your bigger questions.")
                        }
                        return language.say(chat.problem)
                    }
                    color: theme.text
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    lineHeight: 1.3
                }
                Text {
                    visible: codexWindow.phase === "signIn" || codexWindow.phase === "signingIn"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: qsTr("Codex signs you in through its own page, and your ChatGPT plan pays for what it does. %1 never sees your password, your account or your bill.").arg(productTitle)
                    color: theme.quiet
                    font.pixelSize: 13
                    lineHeight: 1.3
                }
                Flow {
                    width: parent.width
                    spacing: 8
                    Pill {
                        objectName: "codex-sign-in-button"
                        visible: codexWindow.phase === "signIn"
                        filled: true
                        text: chat.signInName !== "" ? chat.signInName : qsTr("Sign in")
                        onClicked: chat.signIn()
                    }
                    Pill {
                        visible: codexWindow.phase === "signingIn" && chat.signInPage !== ""
                        text: qsTr("Open the sign-in page again")
                        onClicked: Qt.openUrlExternally(chat.signInPage)
                    }
                }
            }

            Text {
                objectName: "codex-notice"
                visible: text !== ""
                width: frame.innerWidth
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: language.say(chat.notice)
                color: theme.quiet
                font.pixelSize: 13
            }
        }
    }

    // What to ask next, and the way out.
    Column {
        id: foot
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        spacing: 12

        Rectangle {
            visible: codexWindow.talking || codexWindow.phase === "signedIn"
            width: parent.width
            height: 44
            radius: 22
            color: theme.inset
            TextInput {
                id: field
                objectName: "codex-field"
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                verticalAlignment: TextInput.AlignVCenter
                color: theme.text
                font.pixelSize: 15
                clip: true
                enabled: codexWindow.phase !== "working"
                onAccepted: {
                    chat.ask(text)
                    text = ""
                }
                Text {
                    visible: field.text === ""
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Ask Codex something else")
                    color: theme.quiet
                    font.pixelSize: 15
                }
            }
        }

        Flow {
            width: parent.width
            spacing: 8
            Pill {
                objectName: "codex-keep"
                visible: chat.turns.length > 0
                // Once kept, it opens the note in Notes, which outlives this
                // window.
                enabled: chat.kept ? chat.keptOpens : codexWindow.phase !== "working"
                text: chat.kept ? (chat.keptOpens ? qsTr("Open the note") : qsTr("Kept as a note")) : qsTr("Keep as a note")
                onClicked: chat.kept ? chat.openKept() : chat.keep()
            }
            Pill {
                objectName: "codex-stop"
                visible: codexWindow.phase === "working"
                text: qsTr("Stop")
                onClicked: chat.stop()
            }
            Pill {
                objectName: "codex-close"
                text: qsTr("Close")
                onClicked: codexWindow.close()
            }
        }
    }
}
