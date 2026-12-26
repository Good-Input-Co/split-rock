// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Cells side by side in a Tile, as many as fit, each as wide as the others and
// each row as tall as its tallest. Qt's own GridLayout isn't used: sized while
// its cells are being replaced, which a card in a book is all day, it can reach
// for one that is gone.
Item {
    id: grid
    // The narrowest a cell gets while there is another beside it.
    property real least: 232
    property real columnSpacing: 8
    property real rowSpacing: 8
    width: parent ? parent.width : 0

    property bool placing: false
    property var watched: []
    function place() {
        if (placing || !visible)
            return
        placing = true
        const cells = []
        for (let i = 0; i < children.length; ++i) {
            if (children[i].visible && children[i].implicitHeight > 0)
                cells.push(children[i])
        }
        const fit = Math.max(1, Math.floor((width + columnSpacing) / (least + columnSpacing)))
        const across = Math.max(1, Math.min(fit, cells.length))
        const each = Math.max(0, (width - (across - 1) * columnSpacing) / across)
        let y = 0
        for (let from = 0; from < cells.length; from += across) {
            const row = cells.slice(from, from + across)
            for (const cell of row)
                cell.width = each
            const tall = Math.max(...row.map(cell => cell.implicitHeight))
            row.forEach((cell, i) => {
                cell.x = i * (each + columnSpacing)
                cell.y = y
                cell.height = tall
            })
            y += tall + rowSpacing
        }
        height = Math.max(0, y - rowSpacing)
        placing = false
    }
    // A cell may still change while its card is being taken away.
    function later() {
        if (typeof place === "function" && !placing)
            Qt.callLater(place)
    }
    function watch() {
        for (let i = 0; i < children.length; ++i) {
            const cell = children[i]
            if (watched.indexOf(cell) >= 0)
                continue
            cell.implicitHeightChanged.connect(later)
            cell.visibleChanged.connect(later)
        }
        watched = Array.from(children)
        later()
    }
    onChildrenChanged: watch()
    onWidthChanged: place()
    onVisibleChanged: place()
    onLeastChanged: later()
    Component.onCompleted: {
        watch()
        place()
    }
}
