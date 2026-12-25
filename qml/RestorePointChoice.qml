// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// No restore point could be taken, so the change stopped before anything
// changed: repair them, or go on without one. Once repaired, the same change
// again (src/app/Chore.h, pointsState). Restore points' own card has no change
// waiting and offers only the repair.
Column {
    id: choice
    property var job
    property color tone: theme.accent
    // A change waits for the answer.
    property bool waiting: true
    readonly property string points: choice.job ? choice.job.pointsState : ""
    // The card's heading while it asks, and what it says once repaired.
    readonly property string heading: choice.points === "repairing" ? "Repairing restore points"  // not translated: a second reader first
                                    : choice.points === "repaired" ? "Restore points work again" : "No restore point could be taken"  // not translated: a second reader first
    readonly property string sub: "Nothing has changed yet. Go on, and one is taken first."  // not translated: a second reader first
    visible: choice.points !== ""
    width: parent ? parent.width : 0
    spacing: 14

    CardProgress {
        visible: choice.points === "repairing"
        tone: choice.tone
        total: 0
        now: choice.points !== "repairing" ? "" : choice.job.now !== "" ? language.say(choice.job.now) : "Repairing restore points"  // not translated: a second reader first
    }

    CardNote {
        objectName: "pointsNote"
        visible: text !== "" && !(choice.waiting && choice.points === "repaired")
        tone: choice.points === "repaired" ? theme.good : theme.warn
        text: choice.job ? language.say(choice.job.pointsNote) : ""
    }

    Flow {
        visible: choice.points !== "repairing"
        width: parent.width
        spacing: 10
        Pill {
            objectName: "pointsRepair"
            visible: choice.points === "failed" || choice.points === "unrepaired"
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: choice.points === "failed"
            tone: filled ? choice.tone : theme.accent
            toneInk: theme.hueInk
            iconPath: Icons.history
            text: choice.points === "failed" ? "Repair restore points" : "Try the repair again"  // not translated: a second reader first
            onClicked: choice.job.repairPoints()
        }
        Pill {
            objectName: "pointsAgain"
            visible: choice.waiting && choice.points === "repaired"
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: choice.tone
            toneInk: theme.hueInk
            text: "Go on with it now"  // not translated: a second reader first
            onClicked: choice.job.tryAgain()
        }
        Pill {
            objectName: "pointsWithout"
            visible: choice.waiting && choice.points !== "repaired"
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: "Carry on without one"  // not translated: a second reader first
            onClicked: choice.job.carryOnWithout()
        }
        Pill {
            objectName: "pointsClose"
            visible: choice.waiting
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Close")
            onClicked: choice.job.close()
        }
    }
}
