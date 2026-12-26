// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library

// The day outside: the hour, the season and the weather as one set of named
// colours and amounts that blend into each other. A picture asks here and
// never works out by itself what time it is (README.md).

// What the names stand for, wherever a colour is asked for by name:
//   s1 s2  the sky, high and low        cl  clouds       hl  the far shore
//   lk rp  the lake and its ripples     rk rd rf  rock: lit, in shade, its face
//   sun    the sun and its light        wn  a lit window  lt  a lamp
//   dc da  the dark laid over a room, and how much of it
//   gn g2  the ground                   pn pd  a pine, lit and in shade
//   lf l2  leaves or blossom            sw  snow          bk  bark
//   w1 w2  the wreath on the door
// and the amounts, 0 to 1: go lamps, bm the lighthouse's beam, st stars, ry
// sunlight, br how lit things are, lo leaves on the trees, dy daylight,
// ov overcast, fg fog, ff fireflies, au northern lights.

// The four turns of a day.
const TURNS = {
    night: {
        s1: "#122039", s2: "#1E335C", cl: "#2A4370", hl: "#1A2D50", lk: "#1A3156", rp: "#3A5C8E",
        rk: "#39426A", rd: "#2A3152", rf: "#323A5E", sun: "#F2A65E", wn: "#FFD98A",
        lt: "#FFEDB8", dc: "#0B1530", da: 0.4, go: 1, bm: 0.42, st: 1, ry: 0, br: 0.94
    },
    dawn: {
        s1: "#A9B8DC", s2: "#F9D3B4", cl: "#FBE3D6", hl: "#9C93B4", lk: "#8FA3C6", rp: "#F1CDB8",
        rk: "#9C8890", rd: "#7A6A78", rf: "#8B7984", sun: "#FFE0A0", wn: "#FFE3AE",
        lt: "#FFEDB8", dc: "#6A4A66", da: 0.1, go: 0.35, bm: 0.12, st: 0, ry: 0.22, br: 0.98
    },
    day: {
        s1: "#8FC4E4", s2: "#C4E1F0", cl: "#F8F8FF", hl: "#7FA9C4", lk: "#4F8FBE", rp: "#86B8DB",
        rk: "#A3989C", rd: "#82777F", rf: "#938890", sun: "#FFE1A1", wn: "#BFDDEE",
        lt: "#F6EBD6", dc: "#141414", da: 0, go: 0, bm: 0, st: 0, ry: 0.3, br: 1
    },
    evening: {
        s1: "#C77F95", s2: "#F6B48A", cl: "#F7C9AE", hl: "#8D6A97", lk: "#8A6FA3", rp: "#E8A98F",
        rk: "#8A6A7C", rd: "#6B5168", rf: "#7A5E72", sun: "#FFD37A", wn: "#FFD98A",
        lt: "#FFEDB8", dc: "#5A1F3C", da: 0.16, go: 1, bm: 0.3, st: 0, ry: 0.1, br: 0.97
    }
}

// What grows, in full daylight, and when the sun is up.
const SEASONS = {
    winter: {
        up: 7.8, dn: 16.5, gn: "#DCE6F2", g2: "#EEF3FA", pn: "#2C6A47", pd: "#1D4D32",
        lf: "#B9A48E", l2: "#A08C78", sw: "#F8F8FF", bk: "#E6E1DA", w1: "#2C6A47", w2: "#418A60",
        lo: 0, hl: "#C9D8E8", hm: 0.28
    },
    spring: {
        up: 6, dn: 19.3, gn: "#79BE86", g2: "#93CD97", pn: "#357A52", pd: "#23593A",
        lf: "#F2B6C6", l2: "#E39BB0", sw: "#F8F8FF", bk: "#F1ECE4", w1: "#5BA67B", w2: "#93CD97",
        lo: 1, hl: "#8CC79A", hm: 0.3
    },
    summer: {
        up: 5.3, dn: 21, gn: "#4F9C69", g2: "#6BB381", pn: "#2F7049", pd: "#1F5236",
        lf: "#5FAE6C", l2: "#46925A", sw: "#F8F8FF", bk: "#F1ECE4", w1: "#418A60", w2: "#6BB381",
        lo: 1, hl: "#5FA07C", hm: 0.3
    },
    autumn: {
        up: 7, dn: 18, gn: "#B79A55", g2: "#CBB06A", pn: "#35694A", pd: "#234D36", lf: "#E9A63E",
        l2: "#D9742B", sw: "#F8F8FF", bk: "#F1ECE4", w1: "#C9642A", w2: "#E9B44C", lo: 1,
        hl: "#C98A5A", hm: 0.34
    }
}

// What the hour lays over everything that grows.
const CAST = { night: ["#0B1A3C", 0.62], dawn: ["#E7A98E", 0.16], day: ["#8FC4E4", 0], evening: ["#8A3A5C", 0.3] }

function channels(colour) {
    return [1, 3, 5].map(i => parseInt(colour.slice(i, i + 2), 16))
}

function mix(a, b, amount) {
    if (typeof a === "number")
        return a + (b - a) * amount
    const from = channels(a), to = channels(b)
    return "#" + from.map((v, i) => Math.round(v + (to[i] - v) * amount).toString(16).padStart(2, "0")).join("")
}

function smooth(t) {
    return t * t * (3 - 2 * t)
}

// Everything the pictures need for one hour (0 to 24) of one season.
function at(hour, season, wet) {
    const grows = SEASONS[season], up = grows.up, down = grows.dn
    const turns = [[up - 1.4, "night"], [up + 0.2, "dawn"], [up + 1.9, "day"], [down - 2, "day"], [down - 0.2, "evening"], [down + 1.3, "night"]]
    let from = "night", to = "night", t = 0
    for (let i = 0; i < turns.length - 1; ++i) {
        if (hour >= turns[i][0] && hour < turns[i + 1][0]) {
            from = turns[i][1]
            to = turns[i + 1][1]
            t = smooth((hour - turns[i][0]) / (turns[i + 1][0] - turns[i][0]))
        }
    }
    const v = { season: season, wet: !!wet, hour: hour }
    for (const name in TURNS.day)
        v[name] = mix(TURNS[from][name], TURNS[to][name], t)
    const cast = mix(CAST[from][0], CAST[to][0], t), much = mix(CAST[from][1], CAST[to][1], t)
    v.hl = mix(v.hl, mix(grows.hl, cast, much), grows.hm)
    for (const name of ["gn", "g2", "pn", "pd", "lf", "l2", "sw", "bk"])
        v[name] = mix(grows[name], cast, much * (name === "sw" ? 0.75 : 1))
    v.w1 = grows.w1
    v.w2 = grows.w2
    v.lo = grows.lo

    // The sun comes up out of the far shore on the left and goes down behind
    // it on the right; the moon follows it through the night.
    const lit = Math.max(0, 1 - v.da / 0.4)
    const along = (hour - up) / (down - up)
    v.sunX = (along - 0.32) * 190
    v.sunY = (Math.pow((along - 0.5) * 2, 2) - 0.13) * 128
    const isNight = hour > down || hour < up
    const night = ((hour - down + 24) % 24) / ((up - down + 24) % 24)
    v.moonX = isNight ? (night - 0.4) * 170 : -90
    v.moonY = isNight ? (Math.pow((night - 0.5) * 2, 2) - 0.1) * 130 : 150
    // Sunlight on the wall, sliding and leaning the other way.
    const through = Math.max(0, Math.min(1, along))
    v.rayX = (0.5 - through) * 70
    v.lean = (through - 0.5) * -34
    v.dy = lit
    v.ff = season === "summer" && !wet ? v.st : 0
    v.au = season === "winter" && !wet ? v.st : 0
    v.fg = (season === "autumn" ? 0.5 : 0.16) * Math.max(0, 1 - Math.abs(hour - up - 0.6) / 2.4)
    v.ov = 0
    if (wet) {
        const grey = mix(season === "winter" ? "#A9B6C6" : "#8896A6", "#1A2540", 1 - lit)
        for (const name of ["s1", "s2", "lk", "hl"])
            v[name] = mix(v[name], grey, name === "s2" ? 0.6 : 0.55)
        v.cl = mix(v.cl, mix("#C3CCD8", "#33415F", 1 - lit), 0.8)
        v.ov = 0.92
        v.ry = 0
        v.st = 0
        v.da = Math.max(v.da, 0.1)
        v.go = Math.max(v.go, 0.5)
        v.wn = mix(v.wn, "#FFD98A", 0.6)
        v.dy *= 0.4
        v.fg = Math.max(v.fg, 0.24)
    }
    return v
}

// Which season a date falls in; the other half of the year south of the
// equator. A scene for a date of its own would be named here.
function season(date, south) {
    const names = ["winter", "spring", "summer", "autumn"]
    return names[(Math.floor(((date.getMonth() + 1) % 12) / 3) + (south ? 2 : 0)) % 4]
}

// Whether that date is a wet one: about one in four, the same all day long,
// and read off the date alone. Nothing looks up where the computer is.
function wet(date) {
    let n = date.getFullYear() * 372 + date.getMonth() * 31 + date.getDate()
    n = Math.imul(n ^ (n >>> 15), 0x2c1b3c6d)
    n = Math.imul(n ^ (n >>> 12), 0x297a2d39)
    return ((n ^ (n >>> 15)) >>> 0) % 100 < 26
}

// The day as it is at a moment.
function now(date, south) {
    return at(date.getHours() + date.getMinutes() / 60, season(date, south), wet(date))
}
