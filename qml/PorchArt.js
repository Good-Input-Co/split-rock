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

// A clipped evergreen with berries, to stand in the pot through the winter.
function clipped(x, y) {
    return Draw.dot(x, y, 20, K.pineL) + Draw.shape(`M${x + 6} ${y - 19}a20 20 0 0 1 2 37q12-18-2-37z`, K.pine)
        + [[-10, -4], [-2, 6], [2, -8], [-12, 7], [11, 2]].map(b => Draw.dot(x + b[0], y + b[1], 2.6, K.coral)).join("")
}

function mums() {
    return [[-18, -4, 9], [-7, -12, 10], [7, -13, 10], [18, -4, 9], [-9, -1, 9], [9, -1, 9], [0, -22, 9]]
        .map((m, i) => Draw.dot(m[0], m[1], m[2], i % 2 ? K.gold : K.leaf) + Draw.dot(m[0], m[1], 3, K.coralD)).join("")
}

// Leaves raked together, with a few that got away.
function heap(x, y, size) {
    const fallen = (at, up, turn, d, colour) => `<path transform="translate(${at} ${up}) rotate(${turn})" d="${d}" fill="${colour}"/>`
    return `<g transform="translate(${x} ${y}) scale(${size})">` + Draw.shadow(0, 2, 34, 4) + many(34, i => {
        const across = (i * 37 % 34) / 33 * 2 - 1
        const high = (1 - across * across) * 16 * (i * 13 % 10) / 10
        return fallen(across * 30, -2 - high, i * 47 % 360, "M0-6q7 3 0 12-7-9 0-12z", [K.gold, K.leafD, K.coralD, K.leaf, K.goldD][i % 5])
    }) + [[-46, 1, 20], [43, 3, 110], [55, -1, 200]].map(l => fallen(l[0], l[1], l[2], "M0-5q6 2 0 10-6-8 0-10z", K.goldD)).join("") + "</g>"
}

function flowerpot(season) {
    let grows = ""
    switch (season) {
    case "winter": grows = clipped(-12, 244); break
    case "spring": grows = Shore.tulip(-20, 264, K.coral, K.coralD, 26) + Shore.tulip(-4, 264, K.blossom, K.blossomD, 24) + Shore.tulip(-12, 264, K.sun, K.gold, 34); break
    case "summer": grows = Shore.sunflower(-12, 264, 52); break
    case "autumn": grows = '<g transform="translate(-12 262) scale(0.72)">' + mums() + "</g>"; break
    }
    return Draw.shadow(-12, 288, 18, 3) + Draw.shape("M-28 262h32l-4 26h-24z", K.blue) + Draw.shape("M-8 262h12l-4 26h-12z", K.blueD) + grows
}

function yard(season) {
    switch (season) {
    case "winter": return Draw.shape("M-2000 264H290v8q-35 5-70 0" + many(14, () => "t-70 0") + "H-2000z", "{sw}")
    case "spring": return [312, 326, 344, 362, 386, 410, 452].map((x, i) => Shore.tulip(x, 292 + i % 2 * 8, [K.coral, K.sun, K.blossom][i % 3], [K.coralD, K.gold, K.blossomD][i % 3], 18)).join("")
    case "summer": return [314, 332, 352, 386, 420, 476].map((x, i) => Shore.daisy(x, 286 + i % 3 * 9)).join("")
    }
    return Shore.pumpkin(342, 304, 0.9) + Shore.pumpkin(316, 300, 0.55) + heap(406, 300, 0.95)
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
        + Draw.rect(-2000, 264, 2290, 900, K.woodD) + Draw.rect(-2000, 264, 2290, 8, K.wood)
        + Draw.line([-300, -230, -160, -90, -20, 50, 120, 190].map(x => `M${x} 272l-30 60`).join(""), K.woodX, 2)
        + Draw.shape("M290 264H3000V1000H290z", "{gn}") + Draw.shape("M290 264h12v700h-12z", K.woodX)
        + yard(season)
}

const GLOW = Draw.dot(204, -16, 86, K.sun, 'opacity="0.13"') + Draw.dot(204, -16, 53, K.sun, 'opacity="0.16"')

// One parcel, standing on its own bottom edge at 0, 0; on the boards it has a
// shadow, on another box none.
function parcel(w, h, band, grounded) {
    const q = Math.min(1, h / 66), x = 0, y = -h
    return (grounded ? Draw.shadow(w / 2, 2, w / 2 + 4, 4) : "") + Draw.rect(x, y, w, h, K.wood) + Draw.rect(x + w * 0.74, y, w * 0.26, h, K.woodD) + Draw.rect(x, y, w, 7 * q, K.woodL)
        + Draw.rect(x + w * 0.74, y, w * 0.26, 7 * q, K.wood)
        + Draw.shape(`M${w * 0.42} ${y}h${w * 0.14}v${h * 0.4 - 3 * q}l${-w * 0.035} ${4 * q} ${-w * 0.035} ${-4 * q} ${-w * 0.035} ${4 * q} ${-w * 0.035} ${-4 * q}z`, K.sun)
        + Draw.rect(x, y + h * 0.5, w, 6 * q, band) + Draw.rect(x + w * 0.74, y + h * 0.5, w * 0.26, 6 * q, K.ink, 0, 'opacity="0.18"')
        + `<g transform="translate(${7 * q} ${-34 * q}) scale(${q})">` + Draw.rect(0, 4, 34, 20, K.ghost, 3) + Draw.rect(5, 10, 8, 8, band, 2) + Draw.line("M18 12h10M18 17h7", K.tinD, 2) + "</g>"
        + Draw.line(`M${w * 0.86} ${-10 * q}v${-13 * q}m${-4 * q} ${4 * q} ${4 * q} ${-4 * q} ${4 * q} ${4 * q}`, K.woodZ, 2 * q, 'opacity="0.7"')
}
