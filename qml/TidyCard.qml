// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Tidy up Downloads card: what has piled up in Downloads and on the
// Desktop, in groups that open to each file and its own tick; then one tap
// moves what is ticked to the Trash (src/app/TidyUp.h).
CardFrame {
    id: card
    objectName: "tidyCard"
    readonly property var job: helpers.tidy
    readonly property string stage: card.job.stage
    readonly property var groups: card.job.groups
    // The groups opened to their files, by id.
    property var opened: ({})
    hue: card.stage === "failed" ? "coral" : "teal"

    // A box to tick, 20 square.
    component Tick: Rectangle {
        property bool checked
        property color tone
        width: 20; height: 20; radius: 4
        color: checked ? tone : "transparent"
        border.width: checked ? 0 : 2
        border.color: theme.edge
        Behavior on color { ColorAnimation { duration: 120 } }
        Icon {
            visible: parent.checked
            anchors.centerIn: parent
            width: 14; height: 14
            stroke: 2.4
            path: Icons.check
            color: theme.hueInk
        }
    }

    CardHead {
        headingObjectName: "tidyHeading"
        tone: card.tone
        icon: card.stage === "done" ? Icons.check : card.stage === "failed" ? Icons.alert : Icons.tidy
        spinning: card.stage === "looking"
        heading: {
            switch (card.stage) {
            case "looking": return qsTr("Looking through Downloads")
            case "nothing": return card.job.whole ? qsTr("Nothing to tidy up") : qsTr("Not everything was looked at")
            case "moving": return qsTr("Moving to the Trash")
            case "done": return card.job.moved === 1 ? qsTr("1 file is in the Trash") : qsTr("%1 files are in the Trash").arg(card.job.moved)
            case "failed": return qsTr("Tidying up didn't finish")
            }
            return card.job.chosenKb > 0 ? qsTr("%1 can go to the Trash").arg(language.say(card.job.chosenSize)) : qsTr("Pick what to move")
        }
        sub: {
            switch (card.stage) {
            case "looking": return qsTr("Downloads and the Desktop only. Nothing moves until you say.")
            case "nothing": return !card.job.whole ? qsTr("The computer was too busy. Try again in a moment.") : qsTr("No copies, installers or old files are waiting in Downloads or on the Desktop.")
            case "moving": return ""
            case "failed": return language.say(card.job.why)
            case "done": return language.say(card.job.movedSize) + ". Empty the Trash to free the space for good."  // not translated: a second reader first
                                + (card.job.missed !== "" ? " " + language.say(card.job.missed) : "")
            }
            return language.say(card.job.heldWords) + (card.stage === "ready" && !card.job.whole ? " " + qsTr("The computer was too busy to look at everything.") : "")
        }
    }

    // Looking: soft bars where the list will be.
    CardLooking {
        visible: card.stage === "looking"
        width: card.innerWidth
    }

    Column {
        objectName: "tidyGroups"
        visible: card.stage === "ready"
        width: card.innerWidth
        spacing: 4
        Repeater {
            model: card.stage === "ready" ? card.groups : []
            Column {
                id: group
                required property var modelData
                readonly property bool open: card.opened[group.modelData.id] === true
                readonly property color tone: theme.hue(group.modelData.tone)
                width: card.innerWidth
                spacing: 4

                // Opens it to its files, or folds them away.
                function toggle() {
                    const next = Object.assign({}, card.opened)
                    next[group.modelData.id] = !group.open
                    card.opened = next
                }

                // The group: a tap on the box ticks every file; anywhere else
                // opens it to its files.
                Rectangle {
                    objectName: "tidy-" + group.modelData.id
                    width: parent.width
                    height: Math.max(56, groupText.implicitHeight + 24)
                    radius: theme.cardRadius
                    color: openArea.pressed ? theme.line : openArea.containsMouse ? theme.chip : theme.inset
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Accessible.role: Accessible.Button
                    Accessible.name: language.say(group.modelData.title)
                    Accessible.onPressAction: group.toggle()
                    Accessible.onToggleAction: card.job.choose(group.modelData.id, !group.modelData.chosen)

                    MouseArea {
                        id: openArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: group.toggle()
                    }
                    Item {
                        objectName: "tidyTick-" + group.modelData.id
                        x: 6; width: 44; height: parent.height
                        Tick {
                            anchors.centerIn: parent
                            checked: group.modelData.chosen
                            tone: group.tone
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: card.job.choose(group.modelData.id, !group.modelData.chosen)
                        }
                        function clicked() { card.job.choose(group.modelData.id, !group.modelData.chosen) }
                    }
                    Column {
                        id: groupText
                        x: 56
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - 12 - groupEnd.width - 12
                        spacing: 2
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            text: language.say(group.modelData.title)
                            color: theme.text
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            text: language.say(group.modelData.detail)
                            color: theme.quiet
                            font.pixelSize: 13
                        }
                    }
                    Row {
                        id: groupEnd
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            textFormat: Text.PlainText
                            text: language.say(group.modelData.size)
                            color: group.modelData.chosen ? theme.text : theme.quiet
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 16; height: 16
                            rotation: group.open ? 0 : -90
                            path: Icons.chevron
                            color: theme.quiet
                            Behavior on rotation { NumberAnimation { duration: 120 } }
                        }
                    }
                }

                // Its files, each with its own tick, indented under it.
                Column {
                    visible: group.open
                    x: 32
                    width: parent.width - 32
                    spacing: 4
                    Repeater {
                        model: group.open ? group.modelData.files : []
                        Rectangle {
                            id: fileRow
                            required property var modelData
                            objectName: "tidyFile-" + fileRow.modelData.name
                            width: parent.width
                            height: 44
                            radius: theme.cardRadius
                            color: fileArea.pressed ? theme.line : fileArea.containsMouse ? theme.chip : theme.sheet
                            border.width: 1
                            border.color: theme.hairline
                            Accessible.role: Accessible.CheckBox
                            Accessible.name: fileRow.modelData.name
                            Accessible.checkable: true
                            Accessible.checked: fileRow.modelData.chosen
                            Accessible.onPressAction: fileRow.clicked()
                            Accessible.onToggleAction: fileRow.clicked()
                            function clicked() { card.job.chooseFile(fileRow.modelData.path, !fileRow.modelData.chosen) }
                            MouseArea {
                                id: fileArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: fileRow.clicked()
                            }
                            Tick {
                                x: 12
                                anchors.verticalCenter: parent.verticalCenter
                                checked: fileRow.modelData.chosen
                                tone: group.tone
                            }
                            Text {
                                x: 44
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - x - 12 - fileEnd.width - 12
                                elide: Text.ElideMiddle
                                textFormat: Text.PlainText
                                text: fileRow.modelData.name
                                color: theme.text
                                font.pixelSize: 14
                            }
                            Text {
                                id: fileEnd
                                anchors.right: parent.right
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, parent.width * 0.55)
                                elide: Text.ElideLeft
                                textFormat: Text.PlainText
                                text: language.say(fileRow.modelData.detail + " · " + fileRow.modelData.size)
                                color: theme.quiet
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }
        }
    }

    CardFact {
        visible: card.stage === "ready"
        icon: Icons.history
        label: "Moved to the Trash, so anything can be taken back"  // not translated: a second reader first
    }

    CardProgress {
        visible: card.stage === "moving"
        barObjectName: "tidyProgress"
        tone: card.tone
        done: card.job.done
        total: card.job.total
        now: card.job.now
    }

    CardRow {
        objectName: "tidyTrash"
        visible: card.stage === "done"
        width: card.innerWidth
        icon: Icons.trash
        title: qsTr("Open the Trash")
        detail: "Anything there can be put back where it was"  // not translated: a second reader first
        opens: true
        onClicked: card.job.openTrash()
    }

    Fold {
        width: card.innerWidth
        title: qsTr("Show what it did")
        body: card.stage === "done" || card.stage === "failed" ? card.job.log : ""
    }

    Flow {
        width: card.innerWidth
        spacing: 8
        visible: !card.job.busy
        Pill {
            objectName: "tidyButton"
            visible: card.stage === "ready"
            implicitHeight: 40
            padding: 16
            fontSize: 14
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            enabled: card.job.chosenCount > 0
            iconPath: Icons.trash
            text: card.job.chosenKb > 0 ? qsTr("Move %1 to the Trash").arg(language.say(card.job.chosenSize)) : qsTr("Move to the Trash")
            onClicked: card.job.start()
        }
        Pill {
            visible: card.stage === "failed"
            implicitHeight: 40
            padding: 16
            fontSize: 14
            text: qsTr("Try again")
            onClicked: card.job.check()
        }
        Pill {
            objectName: "tidyClose"
            implicitHeight: 40
            padding: 16
            fontSize: 14
            text: card.stage === "ready" ? qsTr("Not now") : card.stage === "done" ? qsTr("Done") : qsTr("Close")
            onClicked: card.job.close()
        }
    }
}
