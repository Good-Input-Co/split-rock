// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library
.import "qrc:/goodinput/scene/Drawing.js" as Draw
.import "qrc:/goodinput/scene/Shore.js" as Shore

// The porch where updates are delivered (Porch.qml): the boards, the door and
// the lamp, on a sheet whose middle is 360 by 340 and which runs on to every
// side.
const K = Draw.INK
// The house ends here, and the yard and the lake begin.
const CORNER = 240

function many(count, make) {
    let out = ""
    for (let i = 0; i < count; ++i)
        out += make(i)
    return out
}

function curtains(x, y, w, h) {
    const side = w * 0.31
    return Draw.shape(`M${x} ${y}h${side}q-4 ${h * 0.6} ${-side} ${h * 0.8}zM${x + w} ${y}h${-side}q4 ${h * 0.6} ${side} ${h * 0.8}z`, K.ghost, 'opacity="0.72"')
}

function pane(x, y, w, h) {
    return Draw.rect(x - 9, y - 9, w + 18, h + 18, K.ghost) + Draw.rect(x + w, y - 9, 9, h + 18, K.paper) + Draw.rect(x, y, w, h, "{wn}")
        + curtains(x, y, w, h) + Draw.rect(x + w / 2 - 3, y, 6, h, K.ghost) + Draw.rect(x, y + h * 0.42 - 3, w, 6, K.ghost)
        + Draw.rect(x - 16, y + h + 7, w + 32, 9, K.ghost) + Draw.rect(x - 16, y + h + 16, w + 32, 5, K.paper)
}

function wreath(season) {
    let trim = ""
    switch (season) {
    case "winter": trim = Draw.shape("M116 40l-13-7v15zM116 40l13-7v15z", K.gold); break
    case "spring": trim = Shore.daisy(100, 37, K.blossomL) + Shore.daisy(112, 43) + Shore.daisy(125, 41, K.blossom); break
    case "summer": trim = Shore.daisy(98, 35) + Shore.daisy(110, 42, K.sun) + Shore.daisy(124, 42); break
    case "autumn": trim = Shore.pumpkin(116, 48, 0.4); break
    }
    return Draw.line("M91 18a25 25 0 1 0 50 0a25 25 0 1 0-50 0", "{w1}", 13) + Draw.line("M91 18a25 25 0 1 0 50 0a25 25 0 1 0-50 0", "{w2}", 5, 'stroke-dasharray="0.6 2"') + trim
}

function flowerpot(season) {
    let grows = ""
    switch (season) {
    case "winter": grows = Shore.pine(-12, 268, 62, true); break
    case "spring": grows = Shore.tulip(-20, 264, K.coral, K.coralD, 26) + Shore.tulip(-4, 264, K.blossom, K.blossomD, 24) + Shore.tulip(-12, 264, K.sun, K.gold, 34); break
    case "summer": grows = Shore.sunflower(-12, 264, 52); break
    case "autumn": grows = [[-20, 252, 9], [-4, 252, 9], [-12, 242, 10]].map(c => Draw.dot(c[0], c[1], c[2], K.leaf)).join("")
        + [[-12, 252, 7], [-20, 244, 5], [-3, 244, 5]].map(c => Draw.dot(c[0], c[1], c[2], K.gold)).join(""); break
    }
    return Draw.shape("M-28 262h32l-4 26h-24z", K.blue) + Draw.shape("M-8 262h12l-4 26h-12z", K.blueD) + grows
}

function yard(season) {
    switch (season) {
    case "winter": return Draw.shape("M-2000 262H262v7" + many(30, i => `q${-18 - i % 3 * 6} ${7 + i % 2 * 4} ${-60 - i % 3 * 12} 0`) + "H-2000z", "{sw}")
    case "spring": return [286, 300, 322, 340, 368, 392, 440].map((x, i) => Shore.tulip(x, 292 + i % 2 * 8, [K.coral, K.sun, K.blossom][i % 3], [K.coralD, K.gold, K.blossomD][i % 3], 18)).join("")
    case "summer": return [288, 310, 334, 372, 410, 470].map((x, i) => Shore.daisy(x, 286 + i % 3 * 9)).join("")
    }
    return Shore.pumpkin(312, 304, 0.9) + Shore.pumpkin(286, 300, 0.55) + Draw.shape("M340 300q30-26 66 0z", K.leaf)
}

function house(season) {
    const box = season === "winter" ? "" : [[52, K.coral], [78, K.gold], [104, K.blossom], [130, K.coral], [156, K.gold]]
        .map(f => Draw.dot(f[0] + 10, -206, 9, K.pineL) + Draw.dot(f[0] + 8, -210, 5, f[1])).join("")
    return Draw.rect(-2000, -1500, 2244, 1765, "#6FA3C6") + Draw.line(many(52, i => `M-2000 ${246 - i * 19}H244`), "#5E93B8", 2.5)
        + Draw.rect(236, -1500, 15, 1765, K.ghost) + Draw.rect(246, -1500, 5, 1765, K.tin)
        + pane(-250, -40, 150, 170)
        + Draw.rect(-2000, -136, 2256, 14, K.ghost) + Draw.rect(-2000, -122, 2256, 5, K.tin)
        // the window upstairs
        + Draw.rect(46, -376, 140, 176, K.ghost) + Draw.rect(178, -376, 8, 176, K.tin) + Draw.rect(56, -366, 120, 156, "{wn}")
        + curtains(56, -366, 120, 156) + Draw.rect(113, -366, 6, 156, K.ghost) + Draw.rect(56, -296, 120, 6, K.ghost)
        + Draw.rect(36, -200, 160, 10, K.ghost) + box
        // the door, its wreath and the lamp
        + Draw.rect(44, -76, 144, 346, K.ghost) + Draw.rect(180, -76, 8, 346, K.tin) + Draw.rect(56, -64, 120, 334, K.coral)
        + Draw.rect(140, -64, 36, 334, K.coralD) + Draw.rect(70, -48, 92, 104, K.coralD) + Draw.rect(76, -42, 80, 92, "{wn}")
        + Draw.line("M116-42v92M76 4h80", K.coralD, 5) + Draw.rect(70, 78, 40, 170, K.coralD) + Draw.rect(122, 78, 40, 170, "#A8452F")
        + wreath(season)
        + Draw.line("M214-46v14h-8", K.ink, 4) + Draw.shape("M190-32h28l-4 32h-20z", "{lt}") + Draw.line("M190-32h28l-4 32h-20zM204-32v32", K.ink, 2.5)
        + Draw.shape("M186-32 204-44 222-32z", K.ink)
        // the boards underfoot, and the ground beyond them
        + Draw.rect(-2000, 264, 2262, 900, K.woodD) + Draw.rect(-2000, 264, 2262, 8, K.wood)
        + Draw.line([-300, -230, -160, -90, -20, 50, 120, 190].map(x => `M${x} 272l-30 60`).join(""), K.woodX, 2)
        + Draw.shape("M262 264H3000V1000H262z", "{gn}") + Draw.shape("M262 264h16l-6 60h-10z", K.woodX)
        + yard(season)
}

const GLOW = Draw.dot(204, -16, 86, K.sun, 'opacity="0.13"') + Draw.dot(204, -16, 53, K.sun, 'opacity="0.16"')

// One parcel, standing on its own bottom edge at 0, 0.
function parcel(w, h, band) {
    const q = Math.min(1, h / 66), x = 0, y = -h
    return Draw.rect(x, y, w, h, K.wood) + Draw.rect(x + w * 0.74, y, w * 0.26, h, K.woodD) + Draw.rect(x, y, w, 7 * q, K.woodL)
        + Draw.rect(x + w * 0.74, y, w * 0.26, 7 * q, K.wood)
        + Draw.shape(`M${w * 0.42} ${y}h${w * 0.14}v${h * 0.4 - 3 * q}l${-w * 0.035} ${4 * q} ${-w * 0.035} ${-4 * q} ${-w * 0.035} ${4 * q} ${-w * 0.035} ${-4 * q}z`, K.sun)
        + Draw.rect(x, y + h * 0.5, w, 6 * q, band) + Draw.rect(x + w * 0.74, y + h * 0.5, w * 0.26, 6 * q, K.ink, 0, 'opacity="0.18"')
        + `<g transform="translate(${7 * q} ${-34 * q}) scale(${q})">` + Draw.rect(0, 4, 34, 20, K.ghost, 3) + Draw.rect(5, 10, 8, 8, band, 2) + Draw.line("M18 12h10M18 17h7", K.tinD, 2) + "</g>"
        + Draw.line(`M${w * 0.86} ${-10 * q}v${-13 * q}m${-4 * q} ${4 * q} ${4 * q} ${-4 * q} ${4 * q} ${4 * q}`, K.woodZ, 2 * q, 'opacity="0.7"')
}
