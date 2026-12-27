// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library
.import "Drawing.js" as Draw

// The lake shore, in parts, so that what moves can move by itself. It is
// drawn on a 400 by 300 sheet whose sky, water and ground run on to every
// side, so any window onto it can be wider or taller.
const K = Draw.INK
const LEFT = -900, RIGHT = 1300

function pine(x, y, h, winter) {
    const w = h * 0.3
    const tier = (k, a, b) => Draw.shape(`M${x} ${y - h * b}L${x + w * k} ${y - h * a}H${x - w * k}z`, "{pn}")
        + Draw.shape(`M${x} ${y - h * b}L${x + w * k} ${y - h * a}H${x + w * k * 0.12}z`, "{pd}")
    const snow = (k, a, b) => {
        const part = 0.36, X = w * k * part, Y = y - h * (b - (b - a) * part)
        return winter ? Draw.shape(`M${x} ${y - h * b}L${x + X} ${Y}l${-X * 0.55} ${-h * 0.018} ${-X * 0.45} ${h * 0.03} ${-X * 0.5} ${-h * 0.03}L${x - X} ${Y}z`, "{sw}") : ""
    }
    return Draw.rect(x - h * 0.028, y - h * 0.14, h * 0.056, h * 0.14, K.woodZ)
        + [[1, 0.1, 0.52], [0.78, 0.34, 0.76], [0.56, 0.58, 1]].map(t => tier(t[0], t[1], t[2]) + snow(t[0], t[1], t[2])).join("")
}

// Bare in winter, blossom in spring, full in summer, gold in autumn.
function birch(x, y, h, winter) {
    const u = h / 100
    const crown = winter ? "" : Draw.dot(x - 14 * u, y - 62 * u, 15 * u, "{lf}") + Draw.dot(x + 14 * u, y - 66 * u, 16 * u, "{l2}")
        + Draw.dot(x, y - 82 * u, 19 * u, "{lf}")
        + Draw.shape(`M${x + 4 * u} ${y - 100.57 * u}a${19 * u} ${19 * u} 0 0 1 ${14.6 * u} ${22.45 * u}l${1.4 * u} ${4.12 * u} ${-7 * u} ${11 * u} ${-3 * u} ${-2.84 * u}q${6 * u} ${-20 * u} ${-6 * u} ${-34.73 * u}z`, "{l2}")
    // The trunk leans a little, so its branches and marks start on its middle.
    return Draw.line(`M${x} ${y}q${2 * u} ${-40 * u} 0 ${-78 * u}M${x + u} ${y - 44 * u}l${16 * u} ${-22 * u}M${x + u} ${y - 34 * u}l${-17 * u} ${-22 * u}M${x + 0.7 * u} ${y - 60 * u}l${9.3 * u} ${-20 * u}M${x + 0.6 * u} ${y - 64 * u}l${-9.6 * u} ${-18 * u}`, "{bk}", 3.4 * u)
        + Draw.line(`M${x - 0.37 * u} ${y - 14 * u}h${1.9 * u}M${x - 0.07 * u} ${y - 26 * u}h${1.9 * u}M${x + 0.05 * u} ${y - 40 * u}h${1.9 * u}`, K.woodZ, 1.5 * u)
        + crown
}

function tree(kind, x, y, h, winter) {
    return kind === "pine" ? pine(x, y, h, winter) : birch(x, y, h, winter)
}

const STARS = [[30, 20], [72, 44], [104, 12], [160, 34], [196, 14], [232, 52], [262, 22], [300, 40], [340, 16], [14, 70], [-40, 30],
    [-90, 56], [-150, 18], [-210, 44], [-280, 22], [430, 30], [500, 50], [580, 20], [660, 46], [60, -30], [140, -50], [220, -24],
    [300, -60], [-60, -40], [-160, -60], [390, -40], [480, -20], [560, -60]]

function sky(day) {
    return Draw.rect(LEFT, -900, RIGHT - LEFT, 1300, "{s1}")
        + Draw.shape("M-900 124Q-500 96-200 118T200 106 600 116 1300 100V400H-900z", "{s2}")
        + (day.st > 0.02 ? `<g fill="${K.ghost}" opacity="${day.st}">` + STARS.map((s, i) => `<circle cx="${s[0]}" cy="${s[1]}" r="${1.1 + i % 3 * 0.4}"/>`).join("") + "</g>" : "")
}

const LIGHTS = Draw.shape("M-980 60Q-600 10-300 52T140 30 520 62 1380 20V70Q800 100 520 104T140 76-300 96-980 110z", "#5BE0A8", 'opacity="0.32"')
    + Draw.shape("M-980 30Q-500-10-200 24T260 2 700 30 1380-6V24Q900 60 700 62T260 36-200 58-980 66z", "#8C7BE0", 'opacity="0.34"')

const SUN = Draw.dot(0, 0, 19, "{sun}")
// The shaded side lies under the lit one, and each has its own part of the rim.
const MOON = Draw.shape("M3 -15.716A16 16 0 0 1 3 15.716z", "#D8D2BC") + Draw.shape("M3 -15.716A16 16 0 1 0 3 15.716A20.4 20.4 0 0 0 3 -15.716z", "#F4EFDC")

function cloud(x, y, k) {
    return Draw.shape(`M${x} ${y}a${9 * k} ${9 * k} 0 0 1 ${10 * k} ${-12 * k}a${15 * k} ${15 * k} 0 0 1 ${28 * k} ${-2 * k}a${10 * k} ${10 * k} 0 0 1 ${14 * k} ${14 * k}z`, "{cl}")
}

function clouds(list) {
    return list.map(c => cloud(c[0], c[1], c[2])).join("")
}

const HIGH = clouds([[170, 60, 1.1], [-190, 70, 1.3], [-520, 54, 1], [620, 48, 1.2]])
const LOW = clouds([[20, 104, 0.8], [-380, 96, 0.9], [780, 86, 1]])
const COVER = clouds([[-40, 40, 2.2], [90, 26, 2.6], [230, 46, 2.3], [-240, 30, 2.7], [-460, 44, 2.4], [400, 20, 2.8], [580, 40, 2.4],
    [-700, 30, 2.6], [780, 26, 2.6], [30, -20, 2.8], [-130, -14, 2.6], [260, -26, 2.7]])

function gull(x, y, k) {
    return Draw.line(`M${x} ${y}q${4 * k} ${-5 * k} ${8 * k} 0 ${4 * k} ${-5 * k} ${8 * k} 0`, K.ghost, 1.8 * k)
}

const GULLS = gull(70, 84, 1) + gull(94, 74, 0.8) + gull(-120, 60, 1) + gull(520, 60, 0.9)

const WATER = Draw.shape("M-900 182V166L-500 150-260 164-90 146 40 160 130 150 240 168 330 160V182z", "{hl}")
    + Draw.rect(LEFT, 180, RIGHT - LEFT, 300, "{lk}")
const RIPPLES = Draw.line("M40 200h50M120 212h34M-60 214h60M170 196h26M70 230h44M-190 200h50M-330 218h70M-520 204h60", "{rp}", 2.5)
// In winter they keep clear of the ice, however far they sway.
const RIPPLES_BY_ICE = Draw.line("M40 200h50M112 212h34M-70 202h60M170 196h26M170 226h40M-190 200h50M-330 218h70M-520 204h60", "{rp}", 2.5)
const BOAT = Draw.shape("M99.2 193v-36.6q16.8 12 17.8 36.6z", K.ghost) + Draw.shape("M97.8 193v-30.6q-11 12-12.8 30.6z", K.coralL)
    + Draw.rect(97.2, 154, 2.6, 39, K.woodX) + Draw.shape("M84 192h34l-6 8H90z", K.woodX)
const ICE = ["M20 206h44l8 5-10 4H12z", "M100 222h36l10 5-14 5H92z", "M-120 212h70l10 6-20 5h-70z", "M170 206h24l6 4-8 3h-26z"].map(d => Draw.shape(d, "{sw}")).join("")

// Where the lighthouse's lamp is, for its beam.
const LAMP = Qt.point(384, 75)
// As wide as the beam ever reaches; it turns about its right end.
const BEAM = `<defs><linearGradient id="fade" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="-1096" y2="0"><stop offset="0.25" stop-color="${K.sun}"/><stop offset="1" stop-color="${K.sun}" stop-opacity="0"/></linearGradient></defs>`
    + Draw.shape("M0 0L-1096 -133V115z", "url(#fade)")

function lighthouse(winter) {
    return '<g transform="translate(384 138)">' + Draw.rect(-52, -24, 34, 24, "#D9A15F") + Draw.rect(-29, -42, 7, 14, "#A8452F")
        + Draw.shape("M-56-24-35-38-14-24z", K.coralD) + (winter ? Draw.shape("M-56-24-35-38-14-24l-6-1-15-8-14 8z", "{sw}") : "")
        + Draw.rect(-42, -16, 8, 9, "{wn}") + Draw.shape("M-17 0-13-50H13L17 0z", "#E9C27C") + Draw.shape("M4 0 3-50H13L17 0z", "#C99A52")
        + Draw.rect(-5, -38, 7, 10, "{wn}") + Draw.rect(-5, -18, 7, 9, "{wn}") + Draw.rect(-17, -55, 34, 6, K.ink)
        + Draw.rect(-10, -71, 20, 16, "{lt}") + Draw.line("M-3-71v16M4-71v16", K.ink, 1.6) + Draw.shape("M-14-71Q0-88 14-71z", K.ink)
        + Draw.rect(-1.5, -86, 3, 8, K.ink) + "</g>"
}

// The cliff with the lighthouse on it, and what grows there.
function cliff(winter) {
    return Draw.shape("M268 300l8-52 16-14 4-48 20-10 2-30 4-8H1300V300z", "{rk}")
        + Draw.shape("M322 300l-6-40 18-22-8-36 20-22-4-42h20L1300 138V300z", "{rd}")
        + Draw.shape("M290 300l4-44 14-18-2 40-8 22zM336 300l10-54 24-30 4 40-16 44zM400 300l-6-70 26-60 14 50-10 80zM470 300l14-90 30-40 6 70-20 60z", "{rf}")
        + birch(530, 142, 78, winter) + pine(446, 142, 66, winter) + pine(474, 142, 88, winter) + pine(502, 142, 58, winter)
        + (winter ? Draw.shape("M312 149l10-13H1300v12l-900-2-26 6-20-5-16 6z", "{sw}")
                  : Draw.shape("M313 148q10-9 38-10H1300v11l-900-3-24 7-18-5-14 6z", "{gn}"))
        + lighthouse(winter)
}

// What falls: a sheet of it, 400 by 230, that joins itself above and below.
const SHEET = Qt.size(400, 230)
function sheet(kind, near) {
    const count = kind === "leaves" || kind === "petals" ? 5 : near ? 13 : 11
    let drawing = ""
    for (let i = 0; i < count; ++i) {
        const x = 8 + (i * 61 + 17 + (near ? 29 : 58)) % 384, y = 14 + (i * 97 + 31 + (near ? 43 : 86)) % 200
        switch (kind) {
        case "snow":
            drawing += Draw.dot(x, y, near ? 1.7 + i % 3 * 0.5 : 1.3, "#EEF2FA", `opacity="${near ? 0.9 : 0.63}"`)
            break
        case "rain":
            drawing += Draw.line(near ? `M${x} ${y}l-3 13` : `M${x} ${y}l-2 8`, "#D6E6F4", 1.5, `opacity="${near ? 0.7 : 0.45}"`)
            break
        case "leaves":
            drawing += `<g transform="translate(${x} ${y}) rotate(${i * 67 % 360})">` + Draw.shape("M0-5q6 2 0 10-6-8 0-10z", [K.gold, K.coral, K.leaf][i % 3]) + "</g>"
            break
        case "petals":
            drawing += Draw.oval(x, y, 3.2, 1.9, i % 2 ? K.blossomL : K.blossom, i * 50 + 1)
        }
    }
    return drawing
}

// What falls on that day, or nothing.
function falling(day) {
    if (day.wet)
        return day.season === "winter" ? "snow" : "rain"
    return day.season === "autumn" ? "leaves" : day.season === "spring" ? "petals" : ""
}

// What grows by a doorstep or a path.
function tulip(x, y, colour, shade, h) {
    return Draw.line(`M${x} ${y}v${-h}`, K.pineL, 2.5) + Draw.shape(`M${x} ${y - 2}q-11-4-10-17 10 5 10 17z`, K.pineT)
        + Draw.shape(`M${x - 7} ${y - h - 12}l4 4 3-6 3 6 4-4v8a7 8 0 0 1-14 0z`, colour)
        + Draw.shape(`M${x + 2} ${y - h - 11}l1 3 4-4v8a7 8 0 0 1-6 8q4-7 1-15z`, shade)
}

function daisy(x, y, colour) {
    return [0, 72, 144, 216, 288].map(a => `<ellipse cx="${x}" cy="${y - 4}" rx="2.3" ry="3.6" transform="rotate(${a} ${x} ${y})" fill="${colour || K.ghost}"/>`).join("")
        + Draw.dot(x, y, 2.2, K.gold)
}

function sunflower(x, y, h) {
    let petals = ""
    for (let i = 0; i < 12; ++i)
        petals += `<ellipse cx="${x}" cy="${y - h - 14}" rx="4.5" ry="9" transform="rotate(${i * 30} ${x} ${y - h})" fill="${K.gold}"/>`
    return Draw.line(`M${x} ${y}V${y - h}`, K.pine, 4) + Draw.shape(`M${x} ${y - h * 0.4}q22-4 24-20-20-2-24 20z`, K.pineL)
        + Draw.shape(`M${x} ${y - h * 0.25}q-20-4-22-18 18-2 22 18z`, K.pineT) + petals + Draw.dot(x, y - h, 9.5, K.woodX)
}

function pumpkin(x, y, k) {
    return `<g transform="translate(${x} ${y}) scale(${k})">` + Draw.oval(0, -13, 21, 14, K.leafD) + Draw.oval(-8, -13, 12, 14, "#E8893A")
        + Draw.oval(9, -13, 11, 14, "#C9642A") + Draw.oval(0, -13, 8, 14.5, "#E8893A") + Draw.line("M0-26q0-6 5-8", K.pine, 4) + "</g>"
}
