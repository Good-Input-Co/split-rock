// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

// Colours follow the desktop's own theme; the mock-up fixes layout, sizes and
// touch targets. Surfaces are tints of the window colour toward its text, so
// light and dark themes keep the mock-up's contrast steps.
QtObject {
    property SystemPalette palette: SystemPalette { colorGroup: SystemPalette.Active }

    // The Helpers' window is a page: the desktop's paper, with tiles a step
    // darker on it and white buttons on those, as the mock-up has it.
    property bool page: false
    readonly property color ground: page ? palette.base : palette.window

    function tint(amount) {
        return Qt.tint(ground, Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, amount))
    }

    readonly property color sheet: ground
    readonly property color text: palette.windowText
    readonly property color panel: tint(0.05)
    readonly property color chip: tint(0.125)
    readonly property color line: tint(0.12)
    readonly property color edge: tint(0.30)
    readonly property color quiet: tint(0.60)
    readonly property color primary: palette.windowText
    readonly property color primaryInk: palette.window
    readonly property bool dark: palette.window.hslLightness < 0.5
    // A step up from the sheet, for what floats on it: the composer, cards.
    readonly property color raised: dark ? tint(0.07) : Qt.tint(palette.window, Qt.rgba(1, 1, 1, 0.75))
    readonly property color hairline: tint(dark ? 0.11 : 0.09)
    // Itasca 2.0 depth on a pill itself: a raised key is lit along its top
    // edge and darker along its bottom; the main button keeps the bottom
    // line only.
    // A key's face stands a step apart from the card it sits on, which is
    // already raised: lighter in dark, a quiet grey on light's white card.
    readonly property color key: dark ? tint(0.13) : page ? "#FFFFFF" : tint(0.06)
    readonly property color keyHover: dark ? tint(0.18) : page ? "#FAFAFD" : tint(0.10)
    readonly property color keyPressed: dark ? tint(0.24) : page ? tint(0.10) : tint(0.14)
    readonly property color keyTop: dark ? Qt.rgba(1, 1, 1, 0.10) : "transparent"
    readonly property color keyBottom: dark ? Qt.rgba(0, 0, 0, 0.35) : Qt.rgba(0, 0, 0, 0.14)
    readonly property color mainBottom: Qt.rgba(0, 0, 0, 0.16)
    // The sheet's subtle fill, inside a card, for its rows.
    readonly property color inset: dark ? tint(0.075) : page ? tint(0.05) : Qt.tint(palette.window, Qt.rgba(1, 1, 1, 0.45))
    // A cell laid on a tile, which is already a step up from the sheet.
    readonly property color cell: dark ? tint(0.13) : tint(0.095)
    // Behind a sign: a step off whatever it is on.
    readonly property color round: Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, dark ? 0.10 : 0.07)
    // A switch that is on.
    readonly property color on: "#3E9E78"
    // A step down, for what is typed in or read out of: fields, exact text and
    // the track of a bar.
    readonly property color sunk: dark ? Qt.darker(palette.window, 1.45) : tint(0.065)
    // The Visual sheet's accent is the text colour itself: suite chrome stays
    // monochrome, and only state (warn, bad, good) takes a colour. Primary
    // actions, progress and focus take it.
    readonly property color accent: palette.windowText
    readonly property color accentInk: dark ? "#141414" : palette.window
    readonly property color warn: dark ? "#F5B83D" : "#9A6700"
    readonly property color bad: dark ? "#FF6B6B" : "#C21F1F"
    readonly property color good: dark ? "#3DDC84" : "#137A3E"
    // Every Helper draws in the text colour, as the Visual sheet asks of the
    // suite's own chrome; a Helper's colour name is kept only to say which it
    // is.
    function hue(name) {
        return accent
    }
    function soft(color, amount) {
        const c = Qt.color(color)
        return Qt.rgba(c.r, c.g, c.b, amount !== undefined ? amount : (dark ? 0.16 : 0.12))
    }
    // The ink on a button filled with a card's colour.
    readonly property color hueInk: accentInk
    readonly property string mono: "monospace"
    // Corners: the Visual sheet's paper tier, for the card and everything laid
    // in it.
    readonly property int cardRadius: 8
}
