// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Check this PC card: what the computer found by itself, one question at a
// time for what only a person can judge, the result, and exactly what would be
// sent before anything is (src/app/PcCheck.h).
CardFrame {
    id: card
    objectName: "pcCard"
    readonly property var job: helpers.pc
    readonly property string stage: card.job.stage
    readonly property var items: card.job.items
    readonly property var question: card.job.question
    readonly property int bad: card.job.failing
    readonly property int good: card.items.filter(i => i.state === "works").length
    readonly property int skipped: card.items.filter(i => i.state === "skipped").length
    // The look came back with something to show.
    readonly property bool looked: card.items.length > 0

    CardHead {
        headingObjectName: "pcHeading"
        tone: card.tone
        icon: Icons.laptop
        heading: card.stage === "looking" ? "Checking this PC"
               : card.stage === "asking" ? card.job.computer
               : card.stage === "preview" ? "What gets sent"
               : card.stage === "sending" ? "One moment"
               : card.stage === "sent" ? "Thank you"
               : !card.looked ? "The check didn't finish"
               : card.bad === 0 ? "Everything checked works"
               : card.bad === 1 ? "1 thing doesn't work" : card.bad + " things don't work"
        sub: card.stage === "looking" ? "It only reads; nothing changes."
           : card.stage === "asking" ? "A few things only you can tell. Question " + card.job.questionNumber + " of\u00a0" + card.job.questionCount + "."
           : card.stage === "preview" ? "This and nothing else: no name, files or serial\u00a0numbers."
           : card.stage === "sending" ? "Talking to Good Input."
           : card.stage === "sent" ? "Your report helps the next person with the same\u00a0PC."
           : !card.looked ? ""
           : card.job.computer + (card.job.shared ? ". You've sent a report from this\u00a0PC."
                                : card.job.unsure ? ". Good Input may have a report from this\u00a0PC."
                                : card.job.tried ? ". Good Input has no report from this\u00a0PC."
                                : ". Nothing has left this\u00a0PC.")
    }

    CardLooking {
        visible: card.stage === "looking" || card.stage === "sending"
        width: card.innerWidth
    }

    // One question at a time, on the sheet itself, where its buttons stand out.
    Column {
        objectName: "pcQuestion"
        visible: card.stage === "asking"
        width: card.innerWidth
        spacing: 16
        Column {
            width: parent.width
            spacing: 4
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: card.question.title || ""
                textFormat: Text.PlainText
                color: theme.text
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: card.question.detail || ""
                textFormat: Text.PlainText
                color: theme.quiet
                font.pixelSize: 15
                lineHeight: 1.35
            }
        }
        Pill {
            objectName: "pcAttempt"
            visible: (card.question.attempt || "") !== ""
            iconPath: card.question.id === "sound" ? Icons.play : card.question.id === "sleep" ? Icons.power : Icons.external
            text: card.question.attempt || ""
            onClicked: card.job.attempt()
        }
        Flow {
            width: parent.width
            spacing: 8
            Pill {
                objectName: "pcWorks"
                filled: true
                iconPath: Icons.check
                text: "Yes"
                onClicked: card.job.answer("works")
            }
            Pill {
                objectName: "pcFails"
                iconPath: Icons.close
                text: "No"
                onClicked: card.job.answer("fails")
            }
            Pill {
                objectName: "pcSkip"
                text: "Skip"
                onClicked: card.job.answer("skipped")
            }
            Pill {
                objectName: "pcBack"
                visible: card.job.questionNumber > 1
                text: "Back"
                onClicked: card.job.back()
            }
        }
    }

    // How it stands, in colour, as Health check says it.
    Flow {
        visible: card.stage === "done" && card.looked
        width: card.innerWidth
        spacing: 16
        Repeater {
            model: [{ n: card.bad, words: card.bad === 1 ? "doesn't work" : "don't work", color: theme.bad },
                    { n: card.good, words: card.good === 1 ? "works" : "work", color: theme.good },
                    { n: card.skipped, words: "not checked", color: theme.edge }].filter(c => c.n > 0)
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
                        text: modelData.n + " " + modelData.words
                        textFormat: Text.PlainText
                        color: theme.quiet
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                }
            }
        }
    }

    // What doesn't work gets a row of its own, with why.
    Column {
        objectName: "pcItems"
        visible: card.stage === "done" && card.bad > 0
        width: card.innerWidth
        spacing: 8
        Repeater {
            model: card.stage === "done" ? card.items.filter(i => i.state === "fails") : []
            CardRow {
                objectName: "pc-" + modelData.id
                standing: "bad"
                title: modelData.title
                detail: modelData.detail
            }
        }
    }

    // The rest at a glance, two across where there is room.
    Rectangle {
        objectName: "pcGlance"
        readonly property var settled: card.items.filter(i => i.state === "works" || i.state === "skipped"
                                                              || (i.state === "fails" && card.stage === "asking"))
        visible: (card.stage === "done" || card.stage === "asking") && settled.length > 0
        width: card.innerWidth
        height: glance.implicitHeight + 24
        radius: theme.cardRadius
        color: theme.inset
        Grid {
            id: glance
            x: 16; y: 12
            width: parent.width - 32
            columns: width >= 400 ? 2 : 1
            columnSpacing: 16
            Repeater {
                model: parent.parent.settled
                Item {
                    width: (glance.width - (glance.columns - 1) * glance.columnSpacing) / glance.columns
                    height: 36
                    Rectangle {
                        id: standing
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8; height: 8; radius: 4
                        color: modelData.state === "works" ? theme.good : modelData.state === "fails" ? theme.bad : theme.edge
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 20
                        width: parent.width - 20
                        elide: Text.ElideRight
                        text: modelData.title + (modelData.state === "skipped" ? ", not checked" : "")
                        textFormat: Text.PlainText
                        color: modelData.state === "skipped" ? theme.quiet : theme.text
                        font.pixelSize: 15
                    }
                }
            }
        }
    }

    // Where it goes comes before what goes, so it is seen however long the
    // list below runs.
    Text {
        textFormat: Text.PlainText
        objectName: "pcGoes"
        visible: card.stage === "sent" || (card.stage === "preview" && card.job.product !== "")
        width: card.innerWidth
        wrapMode: Text.WordWrap
        text: card.stage === "sent"
            ? "It counts toward this model's label on the public list. A model that's new to the list shows up once we've read its name. After a big update, check and send again: the new report takes the old one's\u00a0place."
            : "It goes to goodinput.co and counts toward this model's label on the public list. Good Input sees your internet address as it arrives, and never puts it with the\u00a0report."
        color: theme.quiet
        font.pixelSize: 13
        lineHeight: 1.35
    }

    // Exactly what goes, before it goes.
    Column {
        objectName: "pcSends"
        visible: card.stage === "preview"
        width: card.innerWidth
        spacing: 8
        Rectangle {
            width: parent.width
            height: sent.implicitHeight + 32
            radius: theme.cardRadius
            color: theme.inset
            Column {
                id: sent
                x: 16; y: 16
                width: parent.width - 32
                spacing: 10
                Repeater {
                    model: card.stage === "preview" ? card.job.sends : []
                    Column {
                        width: sent.width
                        spacing: 2
                        Text {
                            width: parent.width
                            text: modelData.title
                            textFormat: Text.PlainText
                            color: theme.text
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: modelData.detail
                            textFormat: Text.PlainText
                            color: theme.quiet
                            font.pixelSize: 13
                            lineHeight: 1.3
                        }
                    }
                }
            }
        }
        Fold {
            objectName: "pcExact"
            width: parent.width
            title: "Show the exact text"
            body: card.job.exactText
            fromEnd: false
        }
    }

    CardButtons {
        frame: card
        visible: card.stage !== "looking" && card.stage !== "sending"
        // Beside the buttons, where the person just tapped.
        CardNote {
            objectName: "pcProblem"
            visible: card.job.problem !== ""
            text: card.job.problem
            tone: theme.bad
        }
        Pill {
            objectName: "pcSend"
            visible: (card.stage === "done" && card.looked && card.job.product !== "") || card.stage === "preview"
            filled: true
            text: card.stage === "preview" ? "Send" : "Send to Good Input"
            onClicked: card.stage === "preview" ? card.job.send() : card.job.preview()
        }
        Pill {
            objectName: "pcList"
            visible: card.stage === "sent"
            filled: true
            text: "See the list"
            onClicked: card.job.openList()
        }
        Pill {
            objectName: "pcTakeBack"
            visible: (card.job.shared || card.job.unsure) && (card.stage === "sent" || card.stage === "done")
            text: "Take my report back"
            onClicked: card.job.takeBack()
        }
        Pill {
            objectName: "pcKeep"
            visible: card.stage === "preview"
            text: "Back"
            onClicked: card.job.back()
        }
        Pill {
            objectName: "pcAgain"
            visible: card.stage === "done"
            iconPath: Icons.refresh
            text: "Check again"
            onClicked: card.job.check()
        }
        Pill {
            objectName: "pcClose"
            visible: card.stage !== "preview"
            text: "Close"
            onClicked: card.job.close()
        }
    }
}
