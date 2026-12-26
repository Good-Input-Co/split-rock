// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library

// Where a small repeated motion has got to, from the picture's one clock. A
// turn of it lasts `period` seconds; `stops` are moments of the turn, from 0
// to 1, each with its value, and it eases from one to the next.
function at(time, period, stops) {
    const now = (time / period) % 1
    for (let i = 1; i < stops.length; ++i) {
        const from = stops[i - 1], to = stops[i]
        if (now > to[0])
            continue
        const k = to[0] > from[0] ? (now - from[0]) / (to[0] - from[0]) : 1
        return from[1] + (to[1] - from[1]) * k * k * (3 - 2 * k)
    }
    return stops[stops.length - 1][1]
}
