// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// No restore point could be taken, so the change stopped before anything
// changed: repair them, or go on without one. Once repaired, the same change
// again (src/app/Chore.h, pointsState). The page shows its heading, its line
// and its buttons in place of its own. Restore points' own page has no change
// waiting and offers only the repair.
NoteTile {
    id: choice
    property var job
    // A change waits for the answer.
    property bool waiting: true
    property string points: job ? job.pointsState : ""
    readonly property string heading: points === "repairing" ? qsTr("Repairing restore points")
                                    : points === "repaired" ? qsTr("Restore points work again") : qsTr("No restore point could be taken")
    readonly property string sub: qsTr("Nothing has changed yet. Go on, and one is taken first.")
    readonly property var buttons: {
        const close = { name: "pointsClose", text: qsTr("Close") }
        switch (points) {
        case "failed":
        case "unrepaired": {
            const repair = { name: "pointsRepair", text: points === "failed" ? qsTr("Repair restore points") : qsTr("Try the repair again"), main: true }
            return waiting ? [repair, { name: "pointsWithout", text: qsTr("Carry on without one") }, close] : [repair]
        }
        case "repaired": return waiting ? [{ name: "pointsAgain", text: qsTr("Go on with it now"), main: true }, close] : []
        }
        return []
    }
    function act(name) {
        switch (name) {
        case "pointsRepair": return job.repairPoints()
        case "pointsWithout": return job.carryOnWithout()
        case "pointsAgain": return job.tryAgain()
        case "pointsClose": return job.close()
        }
    }
    objectName: "pointsNote"
    visible: points !== "" && text !== "" && !(waiting && points === "repaired")
    tone: points === "repaired" ? theme.good : theme.warn
    text: !job ? "" : language.say(points === "repairing" && job.now !== "" ? job.now : job.pointsNote)
}
