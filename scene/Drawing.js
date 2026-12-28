// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library

// The pen the pictures are drawn with: flat shapes as SVG, in the house's own
// colours. A colour that follows the day is written {name}, as Day.js names
// it, and painted when the picture is asked for.
const INK = {
    pine: "#2C6A47", pineD: "#1D4D32", pineL: "#418A60", pineT: "#5BA67B",
    wood: "#C98B4E", woodL: "#DDA567", woodD: "#A06A35", woodX: "#744A24", woodZ: "#56351A",
    blue: "#5491CC", blueD: "#3B70A6", blueL: "#7DB2E2", sun: "#FFE1A1", gold: "#E9B44C", goldD: "#C48F2C",
    coral: "#E8755A", coralD: "#C2553D", coralL: "#F39A83", ghost: "#F8F8FF", paper: "#E4E4EE",
    cream: "#F6EBD6", creamD: "#E4D3B4", ink: "#141414", tin: "#C6CAD6", tinD: "#9BA1B1",
    violet: "#9982BD", violetD: "#7A639F", blossom: "#F2B6C6", blossomD: "#DB8FA6", blossomL: "#F7D3DC",
    leaf: "#E28A3C", leafD: "#D9742B"
}

function rect(x, y, w, h, fill, radius, more) {
    return `<rect x="${x}" y="${y}" width="${w}" height="${h}" fill="${fill}"${radius ? ` rx="${radius}"` : ""} ${more || ""}/>`
}

function shape(d, fill, more) {
    return `<path d="${d}" fill="${fill}" ${more || ""}/>`
}

function line(d, stroke, width, more) {
    return `<path d="${d}" fill="none" stroke="${stroke}" stroke-width="${width}" stroke-linecap="round" stroke-linejoin="round" ${more || ""}/>`
}

function dot(x, y, r, fill, more) {
    return `<circle cx="${x}" cy="${y}" r="${r}" fill="${fill}" ${more || ""}/>`
}

function oval(x, y, rx, ry, fill, turn) {
    return `<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="${fill}"${turn ? ` transform="rotate(${turn} ${x} ${y})"` : ""}/>`
}

// Where something stands: every thing on a floor, a table or the ground has one.
function shadow(x, y, rx, ry) {
    return `<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="#0B1022" opacity="0.3"/>`
}

// The picture's day colours put in, and the whole made into an image's source.
// box is the part of the drawing the image shows.
function source(drawing, box, day) {
    const painted = drawing.replace(/\{(\w+)\}/g, (whole, name) => day[name])
    return "data:image/svg+xml," + encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" width="${box.width}" height="${box.height}" viewBox="${box.x} ${box.y} ${box.width} ${box.height}">${painted}</svg>`)
}
