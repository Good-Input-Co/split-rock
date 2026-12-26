// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// A row laid out as one of the cells of a TileGrid.
CardRow {
    cell: true
    // The grid sets its width, not the row it is made from.
    width: 0
}
