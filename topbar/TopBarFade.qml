import QtQuick

// What the bar casts on a paper that has gone under it, and on nothing else.
// The shade is one soft shadow drawn once (make-fade.py): pulled in from the
// paper's sides and up behind the bar, so only its far end shows and it ends
// in nothing. How much of it shows follows how far the paper has gone under.
Item {
    id: fade
    objectName: "topBarFade"

    // The paper, in this item's own place: x, y, width, height; y is below
    // zero once it has gone under the bar.
    property rect paper: Qt.rect(0, 0, 0, 0)
    property bool darkPaper: false
    property bool darkWindow: false
    readonly property real strength: darkPaper ? 0.28 : darkWindow ? 0.12 : 0.08
    readonly property real cap: Math.min(96, paper.width / 3)

    y: 44
    x: paper.x
    width: paper.width
    height: Math.max(0, Math.min(18, paper.y + paper.height))
    clip: height < 18
    opacity: strength * Math.max(0, Math.min(1, -paper.y / 24))
    visible: opacity > 0 && height > 0

    Image { width: fade.cap; height: 18; source: "fade-end.png"; smooth: true }
    Image { x: fade.cap; width: Math.max(0, fade.width - 2 * fade.cap); height: 18; source: "fade-middle.png"; smooth: true }
    Image { x: fade.width - fade.cap; width: fade.cap; height: 18; mirror: true; source: "fade-end.png"; smooth: true }
}
