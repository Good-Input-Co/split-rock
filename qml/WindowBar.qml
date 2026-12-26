// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import co.goodinput.topbar
import "qrc:/goodinput/topbar"

// The bar along the top of every Split Rock window, as every Good Input app
// has it: the icon and the window's buttons. It is the window's
// own colour, so the card runs to the top; what scrolls under it is shaded a
// little at its edge. A Helper's window has its name there, which opens the
// menu of them all; another has its name where nothing else on the desktop
// names it.
Item {
    id: root
    required property var window
    property Flickable page: null
    // Where the page's own first line starts, under the bar.
    readonly property int tall: bar.tall
    anchors.fill: parent
    z: 5

    TopBarFade {
        darkPaper: theme.dark
        paper: !root.page ? Qt.rect(0, 0, 0, 0) : Qt.rect(8, root.page.originY + 16 - root.page.contentY, root.width - 16, root.page.contentHeight)
    }
    TopBar {
        id: bar
        readonly property bool helper: root.window.helperName !== undefined
        window: root.window
        icon: "qrc:/goodinput/io.github.carlsonjm.SplitRock.svg"
        name: root.window.title
        words: ({
            menu: qsTr("%1, window menu").arg(name),
            minimize: qsTr("Minimize"),
            maximize: qsTr("Maximize"),
            restore: qsTr("Restore size"),
            close: qsTr("Close")
        })
        named: !bar.helper && !WindowMenu.namedElsewhere
        ink: theme.text
        ground: theme.sheet
        wash: theme.keyHover
        press: theme.keyPressed
        Loader {
            active: bar.helper
            sourceComponent: HelperMenu {
                window: root.window
                name: root.window.helperName
                fact: root.window.fact
                room: bar.width - bar.before - bar.after
            }
        }
    }
}
