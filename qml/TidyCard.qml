// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Tidy up Downloads card: what has piled up in Downloads and on the
// Desktop, in groups that open to each file and its own tick; then one tap
// moves what is ticked to the Trash (src/app/TidyUp.h).
HelperPage {
    id: card
    objectName: "tidyCard"
    readonly property var job: helpers.tidy
    readonly property string stage: card.job.stage
    readonly property var groups: card.job.groups
    // The groups opened to their files, by id.
    property var opened: ({})
    readonly property var signs: ({ installers: Icons.box, copies: Icons.layers, old: Icons.history, screenshots: Icons.image, folders: Icons.folder })
    readonly property var sheets: ({ installers: "box", copies: "copy", old: "page", screenshots: "shot", folders: "box" })

    // The sheets in the box, kept as they are moved.
    property var sheetsOut: []
    // And by name, for the list of what went.
    property var went: []
    function keep() {
        if (card.stage === "looking" || card.stage === "nothing")
            card.sheetsOut = []
        if (card.stage !== "ready")
            return
        const files = []
        // One from each group in turn, so every kind has a place.
        for (let i = 0; files.length < 10 && card.groups.some(group => group.files.length > i); ++i) {
            for (const group of card.groups) {
                const file = group.files[i]
                if (file && files.length < 10)
                    files.push({ sheet: group.id === "old" && /\.(mov|mp4|mkv|webm|avi)$/i.test(file.name) ? "film" : card.sheets[group.id] || "page", goes: file.chosen })
            }
        }
        card.sheetsOut = files
        card.went = card.groups.reduce((all, group) => all.concat(group.files.filter(file => file.chosen).map(file => Object.assign({ group: group.id }, file))), [])
    }
    onGroupsChanged: card.keep()
    onStageChanged: card.keep()
    Component.onCompleted: card.keep()

    // A box to tick, 24 across.
    component Tick: Rectangle {
        property bool checked
        width: 24; height: 24; radius: 12
        color: checked ? theme.accent : "transparent"
        border.width: checked ? 0 : 1.5
        border.color: theme.edge
        Behavior on color { ColorAnimation { duration: 120 } }
        Icon {
            visible: parent.checked
            anchors.centerIn: parent
            width: 14; height: 14
            stroke: 2.6
            path: Icons.check
            color: theme.accentInk
        }
    }

    headingName: "tidyHeading"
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
        case "done": return qsTr("%1. Empty the Trash to free the space for good.").arg(language.say(card.job.movedSize))
                            + (card.job.missed !== "" ? " " + language.say(card.job.missed) : "")
        }
        return language.say(card.job.heldWords) + (card.stage === "ready" && !card.job.whole ? " " + qsTr("The computer was too busy to look at everything.") : "")
    }
    working: card.stage === "looking"
    underShown: card.stage === "moving"
    under: CardProgress {
        topPadding: 8
        barObjectName: "tidyProgress"
        done: card.job.done
        total: card.job.total
        now: language.say(card.job.now)
    }
    buttons: {
        if (card.job.busy || card.stage === "looking")
            return []
        const close = { name: "tidyClose", text: card.stage === "ready" ? qsTr("Not now") : card.stage === "done" ? qsTr("Done") : qsTr("Close"), main: card.stage === "done" }
        switch (card.stage) {
        case "ready": return [{ name: "tidyButton", text: card.job.chosenKb > 0 ? qsTr("Move %1 to the Trash").arg(language.say(card.job.chosenSize)) : qsTr("Move to the Trash"), main: true, off: card.job.chosenCount === 0 }, close]
        case "done": return [close, { name: "tidyTrash", text: qsTr("Open the Trash") }]
        case "failed": return [{ name: "tidyAgain", text: qsTr("Try again"), main: true }, close]
        }
        return [close]
    }
    onActed: name => {
        switch (name) {
        case "tidyButton": return card.job.start()
        case "tidyAgain": return card.job.check()
        case "tidyTrash": return card.job.openTrash()
        case "tidyClose": return card.job.close()
        }
    }

    // The files sticking out of the box.
    picture: TidyPicture {
        clock: card.clock
        files: card.sheetsOut
        moved: card.stage === "moving" || card.stage === "done"
    }

    LookingTile {
        visible: card.stage === "looking"
    }
    Tile {
        objectName: "tidyGroups"
        visible: card.stage === "ready"
        title: qsTr("What could go")
        // Two beside each other where one would be too wide to read across.
        Grid {
            id: sides
            readonly property real each: (width - columnSpacing * (columns - 1)) / columns
            width: parent.width
            columns: width >= 1200 ? 2 : 1
            columnSpacing: 24
            Repeater {
                model: card.stage === "ready" ? card.groups : []
                Column {
                    id: group
                    required property var modelData
                    readonly property bool open: card.opened[group.modelData.id] === true
                    width: sides.each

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
                        height: Math.max(56, groupText.implicitHeight + 16)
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
                            x: 4; width: 44; height: parent.height
                            Tick {
                                anchors.centerIn: parent
                                checked: group.modelData.chosen
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: card.job.choose(group.modelData.id, !group.modelData.chosen)
                            }
                            function clicked() { card.job.choose(group.modelData.id, !group.modelData.chosen) }
                        }
                        Rectangle {
                            x: 52
                            anchors.verticalCenter: parent.verticalCenter
                            width: 36; height: 36; radius: 18
                            color: theme.key
                            Icon {
                                anchors.centerIn: parent
                                width: 18; height: 18
                                stroke: 1.9
                                path: card.signs[group.modelData.id] || Icons.file
                                color: theme.text
                            }
                        }
                        Column {
                            id: groupText
                            x: 102
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - x - 12 - groupEnd.width - 12
                            spacing: 1
                            Text {
                                width: parent.width
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: language.say(group.modelData.title)
                                color: theme.text
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: language.say(group.modelData.detail)
                                color: theme.quiet
                                font.pixelSize: 14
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
                                font.pixelSize: 14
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
                        x: 44
                        width: parent.width - 44
                        Repeater {
                            model: group.open ? group.modelData.files : []
                            Rectangle {
                                id: fileRow
                                required property var modelData
                                objectName: "tidyFile-" + fileRow.modelData.name
                                width: parent.width
                                height: 44
                                radius: theme.cardRadius
                                color: fileArea.pressed ? theme.line : fileArea.containsMouse ? theme.chip : theme.inset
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
                                    x: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    checked: fileRow.modelData.chosen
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
                                    text: language.say(fileRow.modelData.detail) + " · " + language.say(fileRow.modelData.size)
                                    color: theme.quiet
                                    font.pixelSize: 14
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Tile {
        objectName: "tidyWent"
        visible: card.stage === "done" && card.job.moved === card.went.length && card.went.length > 0
        title: qsTr("In the Trash")
        Repeater {
            model: card.stage === "done" ? card.went.slice(0, 40) : []
            CardRow {
                required property var modelData
                icon: card.signs[modelData.group] || Icons.file
                title: modelData.name
                detail: language.say(modelData.detail)
                trailing: language.say(modelData.size)
                tone: theme.quiet
            }
        }
        CardRow {
            visible: card.went.length > 40
            icon: Icons.folder
            title: qsTr("And %1 more").arg(card.went.length - 40)
        }
    }
    TileGrid {
        visible: card.stage === "ready" || card.stage === "done"
        FactTile {
            icon: Icons.history
            title: qsTr("Nothing is gone for good")
            detail: qsTr("Anything in the Trash can be put back where it was")
            tone: theme.good
        }
        FactTile {
            icon: Icons.folder
            title: qsTr("Only these two places")
            detail: qsTr("Downloads and the Desktop")
        }
    }
    StepTile {
        visible: card.stage === "nothing" && card.job.whole
        title: qsTr("It looks for")
        steps: [qsTr("Installers of apps you already have."), qsTr("Copies that match their original."), qsTr("Files you haven't opened in 30 days, and old screenshots.")]
    }
    LogTile {
        body: card.stage === "done" || card.stage === "failed" ? card.job.log : ""
    }
}
