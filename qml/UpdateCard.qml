// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Update card: what is waiting, then the update itself with its
// progress, then what needs the person afterwards (src/app/SystemUpdate.h).
CardFrame {
    id: card
    objectName: "updateCard"
    readonly property var job: helpers.update
    readonly property string stage: card.job.stage
    readonly property var plan: card.job.plan
    readonly property var result: card.job.result
    readonly property bool blocked: (plan.blockers || []).length > 0
    // The list is on the card while the person decides.
    readonly property bool reading: card.stage === "ready" || card.stage === "confirming"
    // Only the system's own parts change: no app by name, no big piece.
    readonly property bool onlyParts: card.plan.system > 0 && (card.plan.named || []).length === 0
                                      && (card.plan.pieces || []).length === 0 && card.plan.apps === 0
    // Something installed holds part of the update back: what waits, and
    // what can go ahead now.
    readonly property var held: card.plan.held || ({})
    readonly property bool holding: card.reading && !!card.held.heading
    // Cut off with a package half changed: only a restore point finishes it.
    readonly property bool goBack: card.stage === "cutoff" && card.plan.halfway === true && card.plan.snapshots === true
    readonly property bool heldDone: card.stage === "done" && (card.result.heldBack || 0) > 0
    // The wait ended but the update goes on in the register: said calmly.
    readonly property bool carrying: card.stage === "failed" && card.job.carryingOn
    // Stopped before anything changed: no restore point could be taken.
    readonly property bool pointless: card.stage === "failed" && card.job.pointsState !== ""
    hue: card.carrying ? "blue" : card.pointless ? "amber" : card.stage === "failed" ? "coral" : card.stage === "done" ? "green" : "blue"

    // The heading: what the card is, and where it has got to.
    CardHead {
        headingObjectName: "updateHeading"
        tone: card.tone
        icon: card.stage === "done" ? Icons.check : card.stage === "inside" ? Icons.history : card.stage === "unfetched" || card.stage === "cutoff" || (card.stage === "failed" && !card.carrying) ? Icons.alert : Icons.refresh
        spinning: card.stage === "looking" || card.stage === "rechecking" || card.stage === "clearing" || card.stage === "updating"
        heading: {
            switch (card.stage) {
            case "looking": return qsTr("Looking for updates")
            case "rechecking": return qsTr("Checking the list once more")
            case "confirming": return qsTr("Shuffle may need its own update first")
            case "nothing": return qsTr("Everything is up to date")
            case "unfetched": return qsTr("Couldn't check for updates")
            case "cutoff": return qsTr("The last update was cut off")
            case "inside": return "Updates wait in a restore point"  // not translated: a second reader first
            case "clearing": return qsTr("Putting it right")
            case "updating": return qsTr("Updating this computer")
            case "done": return card.heldDone ? qsTr("Updated, with some waiting for %1").arg(card.result.heldFor) : qsTr("This computer is up to date")
            case "failed": return card.carrying ? qsTr("The update carries on by itself") : card.pointless ? pointsAsk.heading : qsTr("The update didn't finish")
            }
            if (card.holding)
                return language.say(card.held.heading)
            if (card.plan.system < 0)
                return qsTr("Update this computer")
            if (card.onlyParts)
                return card.plan.system === 1 ? qsTr("1 system update is waiting") : qsTr("%1 system updates are waiting").arg(card.plan.system)
            const count = card.plan.system + card.plan.apps
            return count === 1 ? qsTr("1 update is waiting") : qsTr("%1 updates are waiting").arg(count)
        }
        sub: {
            switch (card.stage) {
            case "looking": return qsTr("Checking what's new, the news from Arch, and that it's a good moment.")
            case "rechecking": return qsTr("Making sure nothing new arrived since you read it.")
            case "confirming": return "Read the note below. Updating anyway is your call."  // not translated: a second reader first
            case "unfetched": return qsTr("The list of what's new couldn't be fetched. Check that this computer is online, then try again.")
            case "nothing": return card.plan.community > 0
                                   ? (card.plan.community === 1
                                      ? qsTr("Nothing else needs doing. %1 app from the AUR has an update, which %2 leaves to you.")
                                      : qsTr("Nothing else needs doing. %1 apps from the AUR have updates, which %2 leaves to you."))
                                         .arg(card.plan.community).arg(productName)
                                   : qsTr("Nothing needs doing.")
            case "cutoff": return card.goBack ? "It stopped while part of the system was half changed. Your files are safe. Go back to the restore point from before that update, then update again."  // not translated: a second reader first
                                  : card.job.cutOffNote !== "" ? language.say(card.job.cutOffNote)
                                  : "It stopped before it finished, so nothing can install. Put it right, then update again."  // not translated: a second reader first
            case "inside": return "This computer was started from one, and changes made here are gone after a restart. Keep it, or restart as usual, then update."  // not translated: a second reader first
            case "clearing": return qsTr("Clearing what it left behind.")
            case "updating": return qsTr("You can keep working. The computer stays awake until it's done.")
            case "done": return card.result.installed === 1 ? qsTr("1 package was updated.")
                               : card.result.installed > 0 ? qsTr("%1 packages were updated.").arg(card.result.installed) : ""
            case "failed": return card.carrying ? qsTr("It keeps going with this card closed, and the computer stays awake until it's done. What changed shows when it's finished.")
                                                : card.job.pointsState === "repaired" ? pointsAsk.sub : language.say(card.result.why || "")
            }
            if (card.holding)
                return language.say(card.held.sub)
            if (card.onlyParts)
                return (card.plan.download ? qsTr("%1 to download.").arg(language.say(card.plan.download)) + " " : "") + qsTr("No app you use changes.")
            const parts = []
            if (card.plan.system > 0)
                parts.push(qsTr("%1 for the system").arg(card.plan.system))
            if (card.plan.apps > 0)
                parts.push(card.plan.apps === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(card.plan.apps))
            const sub = parts.join(" " + qsTr("and", "between two amounts") + " ")
            return card.plan.download ? sub + " · " + qsTr("%1 to download").arg(language.say(card.plan.download)) : sub
        }
    }

    // Looking: three soft bars where the plan will be.
    CardLooking {
        visible: card.stage === "looking"
        width: card.innerWidth
        bars: [0.9, 0.7, 0.45]
    }

    // Ready: the list changed under the person, then the big pieces of the
    // desktop the update moves, then what to read first.
    CardNote {
        objectName: "updateChanged"
        visible: card.reading && card.plan.changed === true
        width: card.innerWidth
        tone: theme.warn
        text: qsTr("The list changed since you looked. Read it again before updating.")
    }

    Column {
        objectName: "updatePieces"
        visible: card.reading && !card.holding && (card.plan.pieces || []).length > 0
        width: card.innerWidth
        spacing: 6
        Text {
            text: qsTr("Big pieces in this update")
            color: theme.quiet
            font.pixelSize: 13
            font.weight: Font.Medium
        }
        Repeater {
            model: card.reading ? card.plan.pieces || [] : []
            Rectangle {
                width: card.innerWidth
                height: 48
                radius: theme.cardRadius
                color: modelData.step ? theme.soft(theme.warn, 0.16) : theme.inset
                Text {
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - pieceVersion.implicitWidth - 28
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: language.say(modelData.piece)
                    color: theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Text {
                    id: pieceVersion
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: language.say(modelData.version)
                    color: modelData.step ? theme.warn : theme.quiet
                    font.pixelSize: 14
                    font.weight: modelData.step ? Font.Bold : Font.Normal
                }
            }
        }
    }

    Column {
        visible: card.reading
                 && (card.plan.blockers || []).length + (card.plan.warnings || []).length + (card.plan.news || []).length > 0
        width: card.innerWidth
        spacing: 10
        Repeater {
            model: card.reading ? card.plan.blockers : []
            CardNote { text: language.say(modelData); tone: theme.bad }
        }
        Repeater {
            model: card.reading ? card.plan.warnings : []
            CardNote { text: language.say(modelData); tone: card.stage === "confirming" ? theme.bad : theme.warn }
        }
        Repeater {
            model: card.reading ? card.plan.news : []
            CardNote {
                text: language.say(modelData.date) + ": " + modelData.title
                tone: theme.accent
                link: modelData.link
                onLinkOpened: url => card.job.openLink(url)
            }
        }
    }

    // Held: what waits, then what can go ahead now, each opening to its
    // packages.
    Repeater {
        model: card.holding ? [
            { title: qsTr("Waiting for %1's build").arg(card.held["for"]), waiting: true },
            { title: qsTr("Ready now"), waiting: false }
        ].filter(g => g.waiting || card.plan.apps > 0 || card.held.restOk) : []
        Column {
            id: heldGroup
            objectName: modelData.waiting ? "updateWaiting" : "updateReadyNow"
            property bool open: false
            readonly property bool waiting: modelData.waiting
            readonly property var rows: modelData.waiting
                ? (card.held.first || []).map(r => ({ name: language.say(r.name), value: (r.from ? r.from + " → " : "") + r.to }))
                  .concat(card.held.more > 0 ? [{ name: language.say(card.held.moreLabel), value: card.held.moreCount }] : [])
                : (card.plan.apps > 0 ? [{ name: language.say(card.held.apps), value: card.held.appsCount }] : [])
                  .concat(card.held.restOk ? [{ name: language.say(card.held.rest), value: card.held.restCount }] : [])
            readonly property var packages: modelData.waiting ? card.held.list || [] : card.held.restList || []
            width: card.innerWidth
            spacing: 6
            Text {
                textFormat: Text.PlainText
                text: modelData.title
                color: theme.quiet
                font.pixelSize: 13
                font.weight: Font.Medium
            }
            Repeater {
                model: heldGroup.rows
                Rectangle {
                    width: card.innerWidth
                    height: 48
                    radius: theme.cardRadius
                    color: heldGroup.waiting ? theme.soft(theme.warn, 0.16) : theme.inset
                    Text {
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - rowValue.implicitWidth - 28
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: modelData.name
                        color: theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        id: rowValue
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        text: language.say(modelData.value)
                        color: theme.quiet
                        font.pixelSize: 14
                    }
                }
            }
            Item {
                visible: heldGroup.packages.length > 0
                width: groupToggle.implicitWidth + 12
                height: 28
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: groupToggle.text
                Keys.onReturnPressed: heldGroup.open = !heldGroup.open
                Keys.onSpacePressed: heldGroup.open = !heldGroup.open
                Text {
                    id: groupToggle
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: (heldGroup.open ? "▾ " : "▸ ") + (heldGroup.waiting ? qsTr("Show what's waiting") : qsTr("Show what's included"))
                    color: theme.quiet
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: heldGroup.open = !heldGroup.open
                }
            }
            Repeater {
                model: heldGroup.open ? heldGroup.packages : []
                Item {
                    width: card.innerWidth
                    height: 28
                    Text {
                        id: heldName
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, parent.width * 0.5)
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: modelData.name
                        color: theme.text
                        font.family: theme.mono
                        font.pixelSize: 13
                    }
                    Text {
                        anchors.left: heldName.right
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: (modelData.from ? modelData.from + " → " : qsTr("new") + " · ") + modelData.to
                        color: theme.quiet
                        font.family: theme.mono
                        font.pixelSize: 13
                    }
                }
            }
        }
    }

    CardNote {
        objectName: "updateHeldNote"
        visible: card.holding
        width: card.innerWidth
        text: language.say(card.held.note || "")
    }

    // Everything the update installs, in a box of its own so a long list
    // scrolls and the buttons stay in reach.
    Column {
        visible: card.reading && !card.holding && ((card.plan.list || []).length + (card.plan.appIds || []).length) > 0
        width: card.innerWidth
        spacing: 6
        Text {
            text: qsTr("Everything this installs")
            color: theme.quiet
            font.pixelSize: 13
            font.weight: Font.Medium
        }
        Rectangle {
            objectName: "updateList"
            width: card.innerWidth
            height: Math.min(listColumn.implicitHeight, 300) + 16
            radius: theme.cardRadius
            color: theme.sheet
            border.width: 1
            border.color: theme.line
            Flickable {
                id: listScroller
                x: 14; y: 8
                width: parent.width - 28
                height: parent.height - 16
                contentWidth: width
                contentHeight: listColumn.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height
                WheelScroll { flickable: listScroller }
                Column {
                    id: listColumn
                    // Every package with its versions, once asked for.
                    property bool partsOpen: false
                    width: listScroller.width
                    // The apps people know, by name, and the Flatpak apps.
                    Repeater {
                        model: card.reading ? (card.plan.named || []).concat((card.plan.appNames || []).map(name => ({ name: name, size: "app" }))) : []
                        Item {
                            width: listColumn.width
                            height: 32
                            Text {
                                anchors.left: parent.left
                                anchors.right: namedSize.left
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: modelData.name
                                color: theme.text
                                font.pixelSize: 14
                            }
                            Text {
                                id: namedSize
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                textFormat: Text.PlainText
                                text: language.say(modelData.size || "")
                                color: theme.quiet
                                font.pixelSize: 13
                            }
                        }
                    }
                    // The system's own parts in one line, which opens to
                    // every package with its versions.
                    Item {
                        objectName: "updateParts"
                        visible: card.reading && (card.plan.list || []).length > 0
                        width: listColumn.width
                        height: 32
                        Text {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            textFormat: Text.StyledText
                            text: ((card.plan.parts || 0) > 0
                                   ? qsTr("System parts") + "<font color=\"" + theme.quiet + "\"> · "
                                     + (card.plan.parts === 1 ? qsTr("1 item") : qsTr("%1 items").arg(card.plan.parts)) + "</font>"
                                   : qsTr("Versions"))
                            color: theme.text
                            font.pixelSize: 14
                        }
                    }
                    Item {
                        visible: card.reading && (card.plan.list || []).length > 0
                        width: partsToggle.implicitWidth + 12
                        height: 28
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: partsToggle.text
                        Keys.onReturnPressed: listColumn.partsOpen = !listColumn.partsOpen
                        Keys.onSpacePressed: listColumn.partsOpen = !listColumn.partsOpen
                        Text {
                            id: partsToggle
                            anchors.verticalCenter: parent.verticalCenter
                            textFormat: Text.PlainText
                            text: (listColumn.partsOpen ? "▾ " : "▸ ") + qsTr("Show what's included")
                            color: theme.quiet
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: listColumn.partsOpen = !listColumn.partsOpen
                        }
                    }
                    Repeater {
                        model: card.reading && listColumn.partsOpen ? card.plan.list || [] : []
                        Item {
                            width: listColumn.width
                            height: 28
                            Text {
                                id: packageName
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, parent.width * 0.5)
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: modelData.name
                                color: theme.text
                                font.family: theme.mono
                                font.pixelSize: 13
                            }
                            Text {
                                anchors.left: packageName.right
                                anchors.leftMargin: 10
                                anchors.right: packageSize.left
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: modelData.app ? language.say("app") : (modelData.from ? modelData.from + " → " : qsTr("new") + " · ") + modelData.to
                                color: modelData.step ? theme.warn : theme.quiet
                                font.family: theme.mono
                                font.pixelSize: 13
                            }
                            Text {
                                id: packageSize
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                textFormat: Text.PlainText
                                text: language.say(modelData.size || "")
                                color: theme.quiet
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }
        }
    }

    Flow {
        visible: card.stage === "ready" && !card.holding
        width: card.innerWidth
        spacing: 18
        CardFact {
            icon: Icons.shield
            label: card.plan.snapshots ? qsTr("Restore point first") : qsTr("No restore point")
            tone: card.plan.snapshots ? theme.good : theme.warn
        }
        CardFact {
            visible: card.plan.system !== 0
            icon: Icons.lock
            label: qsTr("Needs your password")
        }
        CardFact {
            visible: card.plan.restartLikely
            icon: Icons.power
            label: qsTr("Restart after")
        }
    }

    // Updating: the bar, and what it is doing now.
    CardProgress {
        visible: card.stage === "updating"
        barObjectName: "updateProgress"
        tone: card.tone
        done: card.job.done
        total: card.job.total
        now: language.say(card.job.now)
    }

    // Done: what needs the person now.
    Column {
        visible: card.stage === "done" || card.stage === "failed"
        width: card.innerWidth
        spacing: 10
        CardNote {
            objectName: "updateStillWaiting"
            visible: card.heldDone
            tone: theme.warn
            text: card.result.heldBack === 1 ? qsTr("1 update is still waiting for %1's build. Open Update again once it's out.").arg(card.result.heldFor)
                  : qsTr("%1 updates are still waiting for %2's build. Open Update again once it's out.").arg(card.result.heldBack).arg(card.result.heldFor)
        }
        CardNote {
            visible: card.stage === "done" && card.result.restart
            tone: theme.accent
            text: qsTr("Restart to finish: the new parts start with the computer.")
        }
        CardNote {
            objectName: "updateCarryOn"
            visible: card.stage === "done" && !card.result.restart
            tone: theme.good
            text: qsTr("Nothing needs a restart: it's safe to carry on as you are.")
        }
        CardNote {
            visible: card.stage === "done" && (card.result.settingsFiles || []).length > 0
            text: {
                const n = (card.result.settingsFiles || []).length
                return n === 1 ? "1 settings file has a new version beside yours. Yours was kept."  // not translated: a second reader first
                               : "%1 settings files have a new version beside yours. Yours were kept.".arg(n)  // not translated: a second reader first
            }
        }
        CardNote {
            visible: card.stage === "done" && (card.result.failedServices || []).length > 0
            tone: theme.bad
            text: qsTr("Not running since: %1. Health check shows what stopped.").arg((card.result.failedServices || []).join(", "))
        }
        CardNote {
            visible: card.result.restorePoint >= 0
            tone: theme.good
            text: "Restore point " + card.result.restorePoint + " was taken just before, if anything seems wrong."  // not translated: a second reader first
        }
    }

    Fold {
        width: card.innerWidth
        title: qsTr("Show what it did")
        body: card.stage === "updating" || card.stage === "done" || card.stage === "failed" ? card.job.log : ""
    }

    RestorePointChoice {
        id: pointsAsk
        job: card.job
        tone: card.tone
        visible: card.pointless
    }

    CardButtons {
        frame: card
        visible: card.stage !== "looking" && card.stage !== "rechecking" && card.stage !== "clearing" && card.stage !== "updating" && !card.pointless
        Pill {
            objectName: "updateCutOff"
            visible: card.stage === "cutoff"
            implicitHeight: 44
            padding: 30
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            iconPath: card.goBack ? Icons.history : Icons.lock
            text: card.goBack ? qsTr("Restore points") : "Put it right"  // not translated: a second reader first
            onClicked: card.goBack ? helpers.openChore("restore") : card.job.clearCutOff()
        }
        Pill {
            objectName: "updateInside"
            visible: card.stage === "inside"
            implicitHeight: 44
            padding: 30
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            iconPath: Icons.history
            text: qsTr("Restore points")
            onClicked: helpers.openChore("restore")
        }
        Pill {
            objectName: "updateButton"
            visible: card.stage === "ready" && !card.holding
            implicitHeight: 44
            padding: 30
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            enabled: !card.blocked
            iconPath: Icons.refresh
            text: qsTr("Update")
            onClicked: card.job.start()
        }
        Pill {
            objectName: "updateRest"
            visible: card.holding && card.held.restOk === true
            implicitHeight: 44
            padding: 30
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            enabled: !card.blocked
            iconPath: Icons.refresh
            text: qsTr("Update the rest")
            onClicked: card.job.startRest()
        }
        Pill {
            objectName: "updateApps"
            visible: card.holding && card.plan.apps > 0
            implicitHeight: 44
            padding: card.held.restOk === true ? 16 : 30
            fontSize: card.held.restOk === true ? 15 : 16
            filled: card.held.restOk !== true
            tone: filled ? card.tone : theme.accent
            toneInk: theme.hueInk
            enabled: !card.blocked
            iconPath: card.held.restOk === true ? "" : Icons.refresh
            text: card.held.restOk === true ? qsTr("Update apps only") : qsTr("Update apps")
            onClicked: card.job.startApps()
        }
        Pill {
            objectName: "updateAnyway"
            visible: card.stage === "confirming"
            implicitHeight: 44
            padding: 30
            fontSize: 16
            filled: true
            tone: theme.bad
            toneInk: theme.hueInk
            iconPath: Icons.refresh
            text: "Update anyway"  // not translated: a second reader first
            onClicked: card.job.confirm()
        }
        Pill {
            objectName: "restartButton"
            visible: card.stage === "done" && card.result.restart
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            iconPath: Icons.power
            text: qsTr("Restart now")
            onClicked: card.job.restart()
        }
        Pill {
            objectName: "updateAgain"
            visible: card.stage === "unfetched" || (card.stage === "failed" && !card.carrying && !card.pointless)
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Try again")
            onClicked: card.job.check()
        }
        Pill {
            objectName: "updateClose"
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: card.holding && card.plan.apps <= 0 && card.held.restOk !== true ? qsTr("Close")
                  : card.reading || card.stage === "cutoff" || card.stage === "inside" ? qsTr("Not now") : card.stage === "done" && card.result.restart ? qsTr("Later") : qsTr("Close")
            onClicked: card.job.close()
        }
    }
}
