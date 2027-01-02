// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// A row in a list: something to pick, open or read. At its start a round tick,
// an icon, or a dot for how it stands; at its end a size or a count, and a
// chevron when it opens. In a grid of tiles it is a cell of its own.
Rectangle {
    id: row
    property string title
    property string detail
    property string trailing
    // What a tap does, quiet after the trailing words, such as Remove.
    property string action
    property color tone: theme.accent
    property string icon
    // The app's own icon, as image://appicon/ draws it (src/desktop/AppIcons.h);
    // the glyph stays where it has none.
    property string appIcon
    // A box to tick, instead of the icon.
    property bool checkable: false
    property bool checked: false
    // Something to turn on or off: a switch at its end, as checked says.
    property bool switches: false
    // Opens something: a chevron at its end.
    property bool opens: false
    // Does something in place, as its trailing words say, with no chevron.
    property bool acts: false
    // What a tap does, as a button at its end, such as Put back; outlined
    // when quiet, for one that only copies.
    property string button
    property bool buttonQuiet: false
    // A second way, outlined under the button and as wide, such as Copy for
    // help; it has its own tap and its own place for the keys.
    property string second
    // The widest it gets, so neither button moves while its words change.
    property string secondWidest: second
    // good, warn, bad, or none for not known: a dot instead of the icon.
    property string standing
    // What it holds, folded under it.
    property string list
    // The list by the names people know, where it has them (Fold.entries).
    property var entries: []
    property string listTitle: qsTr("Show which")
    // Under its words, in the row's tone, such as New version.
    property string tag
    // Done, or in: a tick at its end.
    property bool ticked: false
    // Room kept at its end for controls of the card's own, such as Do it.
    property real reserve: 0
    // One of a grid of cells, a step above the tile it is on.
    property bool cell: false
    // The colour this stands for in the picture, beside its words.
    // Without one, but beside rows that have theirs, it keeps the room.
    property color swatch: "transparent"
    property bool swatches: false
    // Already done, or set aside: quieter.
    property bool faded: false
    signal clicked()
    signal secondClicked()

    readonly property bool tappable: checkable || switches || opens || acts || button !== ""
    readonly property real leadSize: appPicture.visible && cell ? 44 : 36
    readonly property real leadAt: cell ? 12 : 8
    readonly property bool folds: list !== "" || entries.length > 0
    readonly property color dot: standing === "bad" ? theme.bad : standing === "warn" ? theme.warn : standing === "none" ? theme.edge : theme.good
    width: parent ? parent.width : 0
    implicitHeight: Math.max(cell ? 76 : 56, rowColumn.implicitHeight + (cell ? 24 : 16), second !== "" ? 104 : 0)
    height: implicitHeight
    radius: theme.cardRadius
    color: area.pressed && tappable ? theme.line : area.containsMouse && tappable ? (cell ? theme.tint(theme.dark ? 0.18 : 0.13) : theme.chip) : cell ? theme.cell : theme.inset
    Behavior on color { ColorAnimation { duration: 120 } }
    activeFocusOnTab: tappable
    // The arrows stop here (HelperPage.step); Tab only where a tap does something.
    readonly property bool reads: title !== ""
    Accessible.role: checkable || switches ? Accessible.CheckBox : tappable ? Accessible.Button : Accessible.StaticText
    Accessible.name: title
    Accessible.description: [standing === "bad" ? qsTr("Needs attention") : standing === "warn" ? qsTr("Worth a look") : "",
        ticked ? qsTr("Done") : "", tag, detail, trailing, button !== "" ? button : action].filter(words => words !== "").map(words => words.replace(/\.$/, "")).join(". ")
    Accessible.focusable: true
    Accessible.checkable: checkable || switches
    Accessible.checked: checked
    Accessible.onPressAction: if (tappable) clicked()
    Accessible.onToggleAction: if (checkable || switches) clicked()
    Keys.onReturnPressed: if (tappable) clicked()
    Keys.onSpacePressed: if (tappable) clicked()

    // What the row does on a tap; under the fold, so the fold opens by itself.
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        enabled: row.tappable
        cursorShape: row.tappable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: row.clicked()
    }

    // The start: a tick, an icon or a dot.
    Item {
        id: lead
        x: row.leadAt
        y: row.folds ? row.leadAt + 2 : (row.height - height) / 2
        width: row.leadSize
        height: row.leadSize
        opacity: row.faded ? 0.55 : 1
        Rectangle {
            visible: row.checkable
            anchors.centerIn: parent
            width: 24; height: 24; radius: 12
            color: row.checked ? theme.accent : "transparent"
            border.width: row.checked ? 0 : 1.5
            border.color: theme.edge
            Behavior on color { ColorAnimation { duration: 120 } }
            Icon {
                visible: row.checked
                anchors.centerIn: parent
                width: 14; height: 14
                stroke: 2.6
                path: Icons.check
                color: theme.accentInk
            }
        }
        Image {
            id: appPicture
            visible: !row.checkable && row.appIcon !== "" && status === Image.Ready && implicitWidth > 1
            anchors.fill: parent
            source: row.appIcon
            sourceSize: Qt.size(88, 88)
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
        }
        // A sign in its own round, in the signal's colour where it needs a look.
        Rectangle {
            visible: !row.checkable && row.icon !== "" && !appPicture.visible
            anchors.fill: parent
            radius: width / 2
            readonly property bool signals: row.standing === "bad" || row.standing === "warn"
            color: signals ? theme.soft(row.dot, 0.18) : theme.round
            Icon {
                anchors.centerIn: parent
                width: 18; height: 18
                stroke: 1.9
                path: row.icon
                color: parent.signals ? row.dot : theme.text
            }
        }
        Rectangle {
            visible: !row.checkable && row.standing !== "" && row.icon === ""
            anchors.centerIn: parent
            width: 10; height: 10; radius: 5
            color: row.dot
        }
    }
    Rectangle {
        id: patch
        visible: row.swatches || row.swatch.a > 0
        x: row.checkable ? 54 : 12
        anchors.verticalCenter: lead.verticalCenter
        width: 14; height: 14; radius: 4
        color: row.swatch
        border.width: row.swatch.a > 0 ? 0 : 1.5
        border.color: theme.edge
    }

    Column {
        id: rowColumn
        x: (row.checkable || row.standing !== "" || row.icon !== "" || row.appIcon !== "" ? lead.x + lead.width + (row.cell ? 12 : 14) : 12) + (patch.visible ? 24 : 0)
        y: row.folds ? 10 : (row.height - implicitHeight) / 2
        opacity: row.faded ? 0.55 : 1
        width: parent.width - x - 12 - (trailingRow.implicitWidth > 0 ? trailingRow.implicitWidth + 12 : 0) - (row.opens ? 24 : 0)
               - (rowButton.visible ? rowButton.width + 12 : 0) - (row.switches ? 60 : 0) - row.reserve
        spacing: 1
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: row.title
            color: theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        Text {
            visible: text !== ""
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: row.detail
            color: theme.quiet
            font.pixelSize: 14
        }
        Text {
            visible: row.tag !== ""
            topPadding: 2
            textFormat: Text.PlainText
            text: row.tag
            color: row.tone
            font.pixelSize: 13
            font.weight: Font.Medium
        }
        Fold {
            width: parent.width
            title: row.listTitle
            body: row.list
            entries: row.entries
            fromEnd: false
        }
    }

    Row {
        id: trailingRow
        anchors.right: parent.right
        anchors.rightMargin: (row.opens ? 36 : 12) + (rowButton.visible ? rowButton.width + 12 : 0)
        // Centred on the button beside it, where it has one.
        y: rowButton.visible ? rowButton.y + (rowButton.height - height) / 2 : row.folds ? 18 : (row.height - height) / 2
        spacing: 12
        Text {
            id: trailingText
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== ""
            textFormat: Text.PlainText
            text: row.trailing
            color: (row.checkable && !row.checked) || row.button !== "" ? theme.quiet : row.tone
            font.pixelSize: 14
            font.weight: row.action !== "" ? Font.DemiBold : Font.Medium
        }
        Text {
            visible: text !== ""
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: row.action
            color: theme.quiet
            font.pixelSize: 13
        }
        Rectangle {
            visible: row.ticked
            anchors.verticalCenter: parent.verticalCenter
            width: 24; height: 24; radius: 12
            color: theme.accent
            Icon {
                anchors.centerIn: parent
                width: 14; height: 14
                stroke: 2.6
                path: Icons.check
                color: theme.accentInk
            }
        }
    }

    // The button, 36 tall, at the end: the whole row is its tap.
    Rectangle {
        id: rowButton
        objectName: "rowButton"
        visible: row.button !== ""
        anchors.right: parent.right
        anchors.rightMargin: 12
        y: row.second !== "" ? (row.height - 80) / 2 : row.folds ? 12 : (row.height - height) / 2
        width: Math.max(buttonText.implicitWidth, row.second !== "" ? secondRoom.advanceWidth : 0) + 28
        height: 36
        radius: height / 2
        // A step above the row's own wash, which rises under the pointer.
        color: row.buttonQuiet ? "transparent" : area.pressed ? theme.keyPressed : theme.dark ? theme.tint(area.containsMouse ? 0.32 : 0.22) : theme.key
        Behavior on color { ColorAnimation { duration: 120 } }
        border.width: row.buttonQuiet ? 1 : 0
        border.color: theme.tint(0.35)
        // Its lower edge, as every raised button has.
        Rectangle {
            visible: !row.buttonQuiet
            anchors.fill: parent
            anchors.topMargin: 1
            anchors.bottomMargin: -1
            z: -1
            radius: height / 2
            color: theme.keyBottom
        }
        Text {
            id: buttonText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: row.button
            color: theme.text
            font.pixelSize: 14
            font.weight: Font.Medium
        }
    }

    Rectangle {
        id: secondButton
        objectName: "secondButton"
        visible: row.second !== ""
        anchors.right: rowButton.right
        y: rowButton.y + 44
        width: rowButton.width
        height: 36
        radius: height / 2
        color: secondArea.pressed ? theme.line : secondArea.containsMouse ? theme.tint(0.1) : "transparent"
        Behavior on color { ColorAnimation { duration: 120 } }
        border.width: activeFocus ? 2 : 1
        border.color: activeFocus ? theme.text : theme.tint(0.35)
        activeFocusOnTab: visible
        readonly property bool reads: visible
        Accessible.role: Accessible.Button
        Accessible.name: row.second
        Accessible.description: row.title
        Accessible.onPressAction: row.secondClicked()
        Keys.onReturnPressed: row.secondClicked()
        Keys.onSpacePressed: row.secondClicked()
        TextMetrics {
            id: secondRoom
            font: secondText.font
            text: row.secondWidest
        }
        Text {
            id: secondText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: row.second
            color: theme.text
            font.pixelSize: 14
            font.weight: Font.Medium
        }
        MouseArea {
            id: secondArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: row.secondClicked()
        }
    }

    Rectangle {
        visible: row.switches
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 46; height: 26
        radius: 13
        opacity: row.enabled ? 1 : 0.5
        color: row.checked ? theme.on : theme.tint(0.28)
        Behavior on color { ColorAnimation { duration: 160 } }
        Rectangle {
            x: row.checked ? 23 : 3
            y: 3
            width: 20; height: 20; radius: 10
            color: "#F8F8FF"
            Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        }
    }
    // Where the keyboard is.
    Rectangle {
        objectName: "focusRing"
        anchors.fill: parent
        radius: row.radius
        color: "transparent"
        border.width: 2
        border.color: theme.text
        visible: row.activeFocus
    }

    Icon {
        visible: row.opens
        anchors.right: parent.right
        anchors.rightMargin: 12
        y: row.folds ? 19 : (row.height - height) / 2
        width: 18; height: 18
        rotation: -90
        path: Icons.chevron
        color: theme.quiet
    }
}
