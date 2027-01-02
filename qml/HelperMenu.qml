// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import co.goodinput.topbar
import "Icons.js" as Icons

// The Helper's name in its window's bar, with the one fact it found, and under
// it the menu of all of them: picking one changes this window to it. A press
// that moves or is held carries the window, as anywhere else on the bar.
Item {
    id: root
    objectName: "helperMenu"
    required property var window
    property string name
    property string fact
    // How far the name may run.
    property real room: 0
    property bool open: false

    // The one here is changing something, so no other may start.
    property int told: 0
    readonly property bool held: told >= 0 && (helpers.changing || (!!root.window.job && !root.window.job.canClose()))
    Connections {
        target: helpers
        function onChoreChanged() { ++root.told }
    }
    // The ones Search lists: Protector and Report a problem only where they are
    // set up, or already open here.
    readonly property var all: [
        { id: "update", name: qsTr("Update"), icon: Icons.refresh },
        { id: "health", name: qsTr("Health check"), icon: Icons.pulse },
        { id: "fix", name: qsTr("Fix a problem"), icon: Icons.wrench },
        { id: "changes", name: qsTr("What changed"), icon: Icons.history },
        { id: "restore", name: qsTr("Restore points"), icon: Icons.undo },
        { id: "backup", name: qsTr("Backup"), icon: Icons.backup },
        { id: "install", name: qsTr("Install a new app"), icon: Icons.download },
        { id: "apps", name: qsTr("Your apps"), icon: Icons.apps },
        { id: "space", name: qsTr("Free up space"), icon: Icons.drive },
        { id: "tidy", name: qsTr("Tidy up Downloads"), icon: Icons.folder },
        { id: "bring", name: qsTr("Bring your things"), icon: Icons.external },
        { id: "pc", name: qsTr("Check this PC"), icon: Icons.laptop }
    ].concat(helpers.protector.here || helpers.chore === "protector" ? [{ id: "protector", name: qsTr("Protector"), icon: Icons.shield }] : [])
     .concat(helpers.report.here || helpers.chore === "report" ? [{ id: "report", name: qsTr("Report a problem"), icon: Icons.chat }] : [])
    readonly property string current: helpers.chore === "install" && helpers.install.yours ? "apps" : helpers.chore

    height: 44
    width: Math.min(room, line.width + 12)
    activeFocusOnTab: true
    Accessible.role: Accessible.ButtonMenu
    Accessible.name: qsTr("%1, all Helpers").arg(name + (fact === "" ? "" : ", " + fact))
    Accessible.onPressAction: toggle()
    Keys.onSpacePressed: show()
    Keys.onReturnPressed: show()
    Keys.onEnterPressed: show()
    Keys.onDownPressed: show()

    function show() {
        list.at = Math.max(0, all.findIndex(h => h.id === current))
        open = true
        list.forceActiveFocus()
    }
    function hide() { open = false }
    // Closed in any way, the menu keeps no keys: they would go on walking it
    // out of sight.
    onOpenChanged: {
        if (!open && list.focus)
            root.forceActiveFocus()
    }
    function toggle() {
        if (open)
            hide()
        else
            show()
    }
    function pick(id) {
        if (!open)
            return
        if (held && id !== current) {
            root.Accessible.announce(words.text, Accessible.Assertive)
            return
        }
        // To the page first, so its name is not said on the way.
        if (id !== current && helpers.openChore(id))
            root.window.toPage()
        open = false
    }

    Shortcut {
        sequence: "F10"
        onActivated: root.toggle()
    }
    Connections {
        target: root.window
        function onActiveChanged() {
            if (!root.window.active)
                root.open = false
        }
    }

    Rectangle {
        x: -8
        y: 7
        width: root.width + 8
        height: 30
        radius: 15
        color: root.open || ((press.pressed || finger.pressed) && !press.gone) ? theme.keyPressed : press.containsMouse ? theme.keyHover : "transparent"
        border.width: root.activeFocus && !root.open ? 2 : 0
        border.color: theme.accent
    }
    Row {
        id: line
        height: parent.height
        spacing: 7
        readonly property real most: root.room - 12 - 14 - spacing
        Text {
            id: called
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, line.most)
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: root.name
            color: theme.text
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
        Text {
            visible: text !== "" && called.width + line.spacing + implicitWidth <= line.most
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: root.fact
            color: theme.quiet
            font.pixelSize: 14
            font.weight: Font.Medium
        }
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 1
            width: 14
            height: 14
            path: Icons.chevron
            color: theme.quiet
            stroke: 2.25
            rotation: root.open ? 180 : 0
        }
    }
    MouseArea {
        id: press
        property bool gone: false
        property point from
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        function carry() {
            if (gone)
                return
            gone = true
            hold.stop()
            root.window.startSystemMove()
        }
        onPressed: mouse => {
            gone = mouse.button === Qt.RightButton
            if (gone) {
                const at = mapToItem(null, mouse.x, mouse.y)
                WindowMenu.open(root.window, at.x, at.y)
                return
            }
            from = Qt.point(mouse.x, mouse.y)
            hold.restart()
        }
        onPositionChanged: mouse => {
            if (pressed && Math.max(Math.abs(mouse.x - from.x), Math.abs(mouse.y - from.y)) >= Qt.styleHints.startDragDistance)
                carry()
        }
        onReleased: hold.stop()
        onCanceled: hold.stop()
        onClicked: {
            if (!gone)
                root.toggle()
        }
        Timer { id: hold; interval: 350; onTriggered: press.carry() }
        // A finger goes past a MouseArea to whatever handlers lie under the
        // bar, unless one here takes it.
        TapHandler {
            id: finger
            acceptedDevices: PointerDevice.TouchScreen
            gesturePolicy: TapHandler.WithinBounds
            longPressThreshold: 0.35
            onPressedChanged: if (pressed) press.gone = false
            onPointChanged: {
                const p = point.position, q = point.pressPosition
                if (pressed && Math.max(Math.abs(p.x - q.x), Math.abs(p.y - q.y)) >= Qt.styleHints.startDragDistance)
                    press.carry()
            }
            onLongPressed: press.carry()
            onTapped: {
                if (!press.gone)
                    root.toggle()
            }
        }
    }

    component Taken: MouseArea {
        id: taken
        signal struck()
        hoverEnabled: true
        onClicked: struck()
        onWheel: wheel => wheel.accepted = true
        TapHandler {
            acceptedDevices: PointerDevice.TouchScreen
            gesturePolicy: TapHandler.WithinBounds
            onTapped: taken.struck()
        }
    }

    // Anywhere else closes it.
    Taken {
        parent: root.window.contentItem
        anchors.fill: parent
        z: 59
        visible: root.open
        onStruck: root.hide()
    }
    Rectangle {
        id: sheet
        objectName: "helperMenuSheet"
        parent: root.window.contentItem
        z: 60
        visible: root.open
        x: 9
        y: 44
        // In two columns where one is too tall for the window, and without
        // the icons where two are too wide for it.
        readonly property real most: root.window.height - y - 10 - 12 - note.height
        readonly property int cols: root.all.length * 44 > most ? 2 : 1
        readonly property int rows: Math.ceil(root.all.length / cols)
        readonly property real row: Math.min(44, Math.floor(most / rows))
        readonly property bool icons: cols === 1 || root.window.width >= 460
        width: Math.min(root.window.width - 18, cols * 256 + 12)
        height: rows * row + 12 + note.height
        radius: 12
        color: theme.dark ? theme.tint(0.10) : "#FFFFFF"
        border.width: 1
        border.color: theme.tint(theme.dark ? 0.2 : 0.16)
        Accessible.role: Accessible.PopupMenu
        Accessible.name: qsTr("All Helpers")

        Taken { anchors.fill: parent }
        Item {
            id: note
            objectName: "helperMenuNote"
            x: 18
            y: 6
            width: parent.width - 36
            height: visible ? words.implicitHeight + 16 : 0
            visible: root.held
            Text {
                id: words
                y: 8
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("%1 is changing something. The others open when it's done.").arg(root.name)
                color: theme.quiet
                font.pixelSize: 13
            }
        }
        FocusScope {
            id: list
            property int at: 0
            anchors.fill: parent
            function step(by) { at = (at + by + root.all.length) % root.all.length }
            onActiveFocusChanged: {
                if (!activeFocus)
                    root.open = false
            }
            Keys.onPressed: event => {
                switch (event.key) {
                case Qt.Key_Down: case Qt.Key_Tab: step(1); break
                case Qt.Key_Up: case Qt.Key_Backtab: step(-1); break
                case Qt.Key_Right: if (at + sheet.rows < root.all.length) at += sheet.rows; break
                case Qt.Key_Left: if (at >= sheet.rows) at -= sheet.rows; break
                case Qt.Key_Home: at = 0; break
                case Qt.Key_End: at = root.all.length - 1; break
                case Qt.Key_Escape: root.hide(); break
                case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space: root.pick(root.all[at].id); break
                default: return
                }
                event.accepted = true
            }
            Repeater {
                model: root.all
                Rectangle {
                    id: entry
                    required property int index
                    required property var modelData
                    readonly property bool here: modelData.id === root.current
                    readonly property bool off: root.held && !here
                    objectName: "menu-" + modelData.id
                    x: 6 + Math.floor(index / sheet.rows) * width
                    y: 6 + note.height + index % sheet.rows * sheet.row
                    width: (sheet.width - 12) / sheet.cols
                    height: sheet.row
                    radius: 8
                    opacity: off ? 0.38 : 1
                    color: here ? theme.tint(theme.dark ? 0.2 : 0.09) : list.at === index && !off ? theme.tint(theme.dark ? 0.15 : 0.05) : "transparent"
                    border.width: list.at === index && here ? 1 : 0
                    border.color: theme.tint(0.3)
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.name
                    Accessible.description: off ? words.text : going.text
                    Accessible.checkable: here
                    Accessible.checked: here
                    Accessible.focused: list.activeFocus && list.at === index
                    Accessible.onPressAction: root.pick(modelData.id)
                    Icon {
                        visible: sheet.icons
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 18
                        path: entry.modelData.icon
                        color: entry.here ? theme.text : theme.quiet
                    }
                    Text {
                        x: sheet.icons ? 42 : 12
                        width: parent.width - x - (going.text === "" ? 4 : going.width + 20)
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: entry.modelData.name
                        color: theme.text
                        font.pixelSize: 15
                        font.weight: entry.here ? Font.DemiBold : Font.Medium
                    }
                    // How far a backup is that goes on behind the others.
                    Text {
                        id: going
                        objectName: "going-" + entry.modelData.id
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        textFormat: Text.PlainText
                        text: entry.modelData.id === "backup" ? language.say(helpers.backup.behindWords) : ""
                        color: theme.quiet
                        font.pixelSize: 14
                    }
                    Taken {
                        anchors.fill: parent
                        onEntered: list.at = entry.index
                        onStruck: root.pick(entry.modelData.id)
                    }
                }
            }
        }
    }
}
