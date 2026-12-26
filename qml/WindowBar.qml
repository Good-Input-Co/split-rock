// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import co.goodinput.topbar
import "qrc:/goodinput/topbar"

// The bar along the top of every Split Rock window, as every Good Input app
// has it: the icon, the window's buttons, and nothing else. It is the window's
// own colour, so the card runs to the top; what scrolls under it is shaded a
// little at its edge. Where nothing else on the desktop names the window, its
// name stands by the icon.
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
        named: !WindowMenu.namedElsewhere
        ink: theme.text
        ground: theme.sheet
        wash: theme.keyHover
        press: theme.keyPressed
    }
}
