// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library

// Pictures that show an amount are drawn to scale: twice the size is twice
// the room on screen, on one scale that holds for as long as the picture is
// up. Nothing is made bigger to be seen; what would be too small to see joins
// the rest and is counted there.

const MEGABYTE = 1024 * 1024
// The most room a megabyte gets, so a small update looks small.
const ROOMIEST = 27
const SMALLEST = 10
const GAP = 5
// A box for something of no known size.
const UNSAID = 34

function together(parcels) {
    return parcels.reduce((sum, p) => ({ name: "", bytes: sum.bytes + p.bytes, count: sum.count + p.count }), { name: "", bytes: 0, count: 0 })
}

// Parcels (name, bytes, count) as the boxes that stand for them: at most six,
// the last few put together, each { name, bytes, count, column, x, y, width,
// height } within an area of that width and height, y measured up from the
// floor. Every box's area is its bytes times the same scale.
function boxes(parcels, width, height) {
    let list = parcels.filter(p => p.bytes > 0).sort((a, b) => b.bytes - a.bytes)
    const named = list.filter(p => p.name !== "")
    if (list.length === 0) {
        // Something waits but nobody said how big: one small box, which
        // claims no size.
        const unsaid = together(parcels)
        return unsaid.count > 0 ? [{ name: "", bytes: 0, count: unsaid.count, column: 0, x: 0, y: 0, width: UNSAID, height: UNSAID / 1.2 }] : []
    }
    const loose = parcels.filter(p => !(p.bytes > 0) || p.name === "").concat(named.slice(5))
    list = named.slice(0, 5)
    let rest = together(loose)
    for (let scale = ROOMIEST; scale > ROOMIEST / 5000; scale *= 0.94) {
        const side = bytes => Math.sqrt(bytes / MEGABYTE * scale * 1.2)
        const small = list.filter(p => side(p.bytes) < SMALLEST)
        const shown = list.filter(p => side(p.bytes) >= SMALLEST)
        const others = together(small.concat([rest]))
        const placed = place((others.bytes > 0 ? shown.concat([others]) : shown).sort((a, b) => b.bytes - a.bytes), side, width, height)
        if (placed) {
            // Parts too small to weigh open with the last box to go.
            if (!(others.bytes > 0))
                placed.filter(box => box.y === 0).pop().count += others.count
            return placed
        }
    }
    return []
}

function place(list, side, width, height) {
    const columns = []
    const out = []
    let taken = 0
    for (const parcel of list) {
        const w = side(parcel.bytes), h = w / 1.2
        const fits = columns.filter(c => w <= c.width && c.height + h <= height).sort((a, b) => a.height - b.height)
        let column = null
        if (columns.length < 3 && h <= height && taken + w <= width) {
            column = { index: columns.length, x: taken, width: w, height: 0 }
            columns.push(column)
            taken += w + GAP
        } else if (fits.length > 0) {
            column = fits[0]
        } else {
            return null
        }
        out.push({ name: parcel.name, bytes: parcel.bytes, count: parcel.count, column: column.index,
                   x: column.x + (column.width - w) / 2, y: column.height, width: w, height: h })
        column.height += h
    }
    return out
}

// How many of the boxes are open once so many of all the packages are in:
// one opens when everything it stands for has arrived, top ones first, so
// none is taken from under another.
function opened(list, done) {
    const order = list.map((box, i) => i).sort((a, b) => list[b].y - list[a].y || a - b)
    const open = []
    let needed = 0
    for (const i of order) {
        needed += list[i].count
        if (done < needed)
            break
        open.push(i)
    }
    return open
}
