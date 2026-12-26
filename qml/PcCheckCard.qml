// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts
import "Icons.js" as Icons

// The Check this PC card: what the computer found by itself, one question at a
// time for what only a person can judge, the result, and exactly what would be
// sent before anything is (src/app/PcCheck.h).
HelperPage {
    id: card
    objectName: "pcCard"
    readonly property var job: helpers.pc
    readonly property string stage: card.job.stage
    readonly property var items: card.job.items
    readonly property var question: card.job.question
    readonly property int bad: card.job.failing
    // The look came back with something to show.
    readonly property bool looked: card.items.length > 0
    readonly property var signs: ({ sound: Icons.play, microphone: Icons.chat, camera: Icons.image, wifi: Icons.wifi, bluetooth: Icons.wifi, sleep: Icons.power,
                                    graphics: Icons.monitor, screen: Icons.monitor, display: Icons.monitor, touch: Icons.phone, battery: Icons.bolt,
                                    drive: Icons.drive, storage: Icons.drive, fingerprint: Icons.key })
    // Settled so far; while asking, those that don't work are here too.
    readonly property var settled: card.items.filter(i => i.state === "works" || i.state === "skipped" || (i.state === "fails" && card.stage === "asking"))

    headingName: "pcHeading"
    heading: card.stage === "looking" ? qsTr("Checking this PC")
           : card.stage === "asking" ? language.say(card.question.title || "")
           : card.stage === "preview" ? qsTr("What gets sent")
           : card.stage === "sending" ? qsTr("One moment")
           : card.stage === "sent" ? qsTr("Thank you")
           : !card.looked ? qsTr("The check didn't finish")
           : card.bad === 0 ? qsTr("Everything checked works")
           : card.bad === 1 ? qsTr("1 thing doesn't work") : qsTr("%1 things don't work").arg(card.bad)
    sub: card.stage === "looking" ? qsTr("It only reads; nothing changes.")
       : card.stage === "asking" ? (card.question.detail ? language.say(card.question.detail) + " " : "") + qsTr("Question %1 of\u00a0%2.").arg(card.job.questionNumber).arg(card.job.questionCount)
       : card.stage === "preview" ? qsTr("This and nothing else: no name, files or serial\u00a0numbers.")
       : card.stage === "sending" ? qsTr("Talking to Good Input.")
       : card.stage === "sent" ? qsTr("Your report helps the next person with the same\u00a0PC.")
       : !card.looked ? ""
       : language.say(card.job.computer) + ". " + (card.job.shared ? qsTr("You've sent a report from this\u00a0PC.")
                            : card.job.unsure ? qsTr("Good Input may have a report from this\u00a0PC.")
                            : card.job.tried ? qsTr("Good Input has no report from this\u00a0PC.")
                            : qsTr("Nothing has left this\u00a0PC."))
    working: card.stage === "looking" || card.stage === "sending"
    buttons: {
        if (card.working)
            return []
        const close = { name: "pcClose", text: qsTr("Close") }
        if (card.stage === "asking")
            return [{ name: "pcWorks", text: qsTr("Yes"), main: true }, { name: "pcFails", text: qsTr("No") }, { name: "pcSkip", text: qsTr("Skip") }]
        if (card.stage === "preview")
            return [{ name: "pcSend", text: qsTr("Send"), main: true }, { name: "pcKeep", text: qsTr("Back") }]
        const takeBack = card.job.shared || card.job.unsure ? [{ name: "pcTakeBack", text: qsTr("Take my report back") }] : []
        if (card.stage === "sent")
            return [{ name: "pcList", text: qsTr("See the list"), main: true }].concat(takeBack).concat([close])
        const again = { name: "pcAgain", text: qsTr("Check again") }
        return card.looked && card.job.product !== "" ? [{ name: "pcSend", text: qsTr("Send to Good Input"), main: true }, again].concat(takeBack).concat([close]) : [again, close]
    }
    onActed: name => {
        switch (name) {
        case "pcWorks": return card.job.answer("works")
        case "pcFails": return card.job.answer("fails")
        case "pcSkip": return card.job.answer("skipped")
        case "pcSend": return card.stage === "preview" ? card.job.send() : card.job.preview()
        case "pcKeep": return card.job.back()
        case "pcList": return card.job.openList()
        case "pcTakeBack": return card.job.takeBack()
        case "pcAgain": return card.job.check()
        case "pcClose": return card.job.close()
        }
    }

    // The computer on the workbench.
    picture: PcPicture {
        clock: card.clock
        good: card.looked && card.bad === 0 && (card.stage === "done" || card.stage === "preview" || card.stage === "sent")
    }

    NoteTile {
        objectName: "pcProblem"
        visible: card.job.problem !== "" && !card.working
        text: language.say(card.job.problem)
        tone: theme.bad
    }
    LookingTile {
        visible: card.working
        rows: 6
    }

    // One question at a time: what to try first, then the answer on its
    // buttons.
    Tile {
        objectName: "pcQuestion"
        visible: card.stage === "asking"
        title: language.say(card.job.computer)
        CardRow {
            objectName: "pcAttempt"
            visible: (card.question.attempt || "") !== ""
            icon: card.question.id === "sound" ? Icons.play : card.question.id === "sleep" ? Icons.power : Icons.external
            title: qsTr("Try it first")
            detail: qsTr("Then say whether it worked")
            button: language.say(card.question.attempt || "")
            onClicked: card.job.attempt()
        }
        CardRow {
            objectName: "pcBack"
            visible: card.job.questionNumber > 1
            icon: Icons.back
            title: qsTr("Go back a question")
            opens: true
            onClicked: card.job.back()
        }
        CardRow {
            icon: Icons.person
            title: qsTr("Only you can tell")
            detail: qsTr("The rest was checked by itself. Skip leaves this one out.")
        }
    }

    // What doesn't work gets a row of its own, with why.
    Tile {
        objectName: "pcItems"
        visible: card.stage === "done" && card.bad > 0
        title: card.bad === 1 ? qsTr("Doesn't work") : qsTr("Don't work")
        Repeater {
            model: card.stage === "done" ? card.items.filter(i => i.state === "fails") : []
            CardRow {
                required property var modelData
                objectName: "pc-" + modelData.id
                icon: card.signs[modelData.id] || Icons.alert
                standing: "bad"
                title: language.say(modelData.title)
                detail: language.say(modelData.detail)
            }
        }
    }
    // The rest at a glance.
    Tile {
        objectName: "pcGlance"
        visible: (card.stage === "done" || card.stage === "asking") && card.settled.length > 0
        title: card.stage === "asking" ? qsTr("So far") : qsTr("What was checked")
        TileGrid {
            least: 200
            Repeater {
                model: card.settled
                GridCell {
                    required property var modelData
                    implicitHeight: 60
                    icon: modelData.state === "works" ? Icons.check : modelData.state === "fails" ? Icons.close : Icons.arrow
                    standing: modelData.state === "fails" ? "bad" : ""
                    faded: modelData.state === "skipped"
                    title: language.say(modelData.title)
                    detail: modelData.state === "skipped" ? qsTr("Not checked") : ""
                }
            }
        }
    }

    // Where it goes comes before what goes, so it is seen however long the
    // list below runs.
    NoteTile {
        objectName: "pcGoes"
        visible: card.stage === "sent" || (card.stage === "preview" && card.job.product !== "")
        text: card.stage === "sent"
            ? qsTr("It counts toward this model's label on the public list. A model that's new to the list shows up once we've read its name. After a big update, check and send again: the new report takes the old one's\u00a0place.")
            : qsTr("It goes to goodinput.co and counts toward this model's label on the public list. Good Input sees your internet address as it arrives, and never puts it with the\u00a0report.")
    }

    // Exactly what goes, before it goes.
    Tile {
        objectName: "pcSends"
        visible: card.stage === "preview"
        title: qsTr("This and nothing else")
        Repeater {
            model: card.stage === "preview" ? card.job.sends : []
            CardRow {
                required property var modelData
                title: language.say(modelData.title)
                // "Graphics works, Sound works.": each of them by itself.
                detail: modelData.title === "Results"
                    ? modelData.detail.replace(/\.$/, "").split(", ").map(result => language.say(result)).join(", ") + "."
                    : language.say(modelData.detail)
            }
        }
        Fold {
            objectName: "pcExact"
            x: 12
            width: parent.width - 24
            title: qsTr("Show the exact text")
            body: card.job.exactText
            fromEnd: false
        }
    }
}
