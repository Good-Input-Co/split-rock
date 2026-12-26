// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library
.import "qrc:/goodinput/scene/Drawing.js" as Draw
.import "qrc:/goodinput/scene/Shore.js" as Shore

// The jetty, the boat and what goes into its chest, in parts, on a sheet of
// 360 by 340 from -30, -20 whose lake and jetty run on to every side
// (BackupPicture.qml).
const K = Draw.INK
const WIDE = [-2000, 3000]

function many(count, make) {
    return Array.from({ length: count }, (_, i) => make(i)).join("")
}

// The lighthouse's point is the lake's own; here is a small island in front
// of it, for a drive that is away.
function island(season) {
    const top = "M-26 108q10-16 34-18 40-4 62 18l-14-7-14 3-16-5-14 5-12-3z"
    const winter = season === "winter"
    return Draw.rect(WIDE[0], 238, WIDE[1] - WIDE[0], 900, "{lk}") + '<g transform="translate(-6 0)">'
        + Draw.shape("M-26 108q10-16 34-18 40-4 62 18z", "{rk}") + Draw.shape("M22 90q32 0 48 18H34z", "{rd}") + Draw.shape(top, "{gn}")
        + Shore.pine(8, 96, 50, winter) + Shore.pine(26, 94, 38, winter) + Shore.pine(-8, 101, 32, winter)
        + (winter ? Draw.shape(top, "{sw}") : "") + "</g>"
        + Draw.shape("M160 138q9-6 19-5t18-2 20 2 20-2 22 2H760V140H160z", "{rp}") + Draw.shape("M170 139q30-5 60 0t60 0 60 0 460 0V146H170z", "{lk}")
        + Draw.line("M-420 128h70M-250 150h54M-30 126h44M86 122h30M140 146h54M330 150h70M470 132h60M-160 186h80M-330 212h90M300 190h60M420 214h90M40 168h36", "{rp}", 2.6)
}

// What goes in, each about 42 across from its own top left.
const THINGS = [
    Draw.rect(0, 2, 44, 38, K.woodD, 2) + Draw.rect(4, 6, 36, 30, K.ghost) + Draw.rect(7, 9, 30, 24, "#8FC4E4") + Draw.dot(29, 16, 3.5, K.sun)
        + Draw.shape("M7 27l8-9 7 7 5-5 10 9v4H7z", K.pineL) + Draw.shape("M7 29h30v4H7z", K.blueD),
    Draw.shape("M0 6h16l5 6h25v28a3 3 0 0 1-3 3H3a3 3 0 0 1-3-3z", K.blueD) + Draw.shape("M0 17h46v23a3 3 0 0 1-3 3H3a3 3 0 0 1-3-3z", K.blue)
        + Draw.shape("M34 17h12v23a3 3 0 0 1-3 3h-9z", K.blueD) + Draw.rect(6, 23, 16, 4, K.ghost, 2, 'opacity="0.8"'),
    Draw.shape("M6 0h24l12 12v31H6z", K.ghost) + Draw.shape("M30 0l12 12H30z", K.tin) + Draw.line("M13 16h20M13 23h22M13 30h14", K.tinD, 2.6)
        + Draw.shape("M0 8h6v35h30v0H0z", K.paper),
    Draw.dot(22, 21, 22, K.ink) + Draw.dot(22, 21, 15.5, "none", 'stroke="#3a3a3a" stroke-width="1.5"') + Draw.dot(22, 21, 9, K.coral) + Draw.dot(22, 21, 2, K.ghost)
        + Draw.shape("M22 21 38 6a22 22 0 0 1 5 9z", "#4a4a4a"),
    Draw.rect(0, 14, 46, 29, K.ink, 3) + Draw.shape("M0 12 44 1l2 8L2 20z", K.ghost) + Draw.shape("M8 10l8-2 3 6-8 2zM24 6l8-2 3 6-8 2z", K.ink)
        + Draw.shape("M18 22l12 7-12 7z", K.gold),
    Draw.rect(1, 1, 42, 42, K.violet, 9) + Draw.shape("M32 1h2a9 9 0 0 1 9 9v24a9 9 0 0 1-9 9h-2z", K.violetD)
        + Draw.line("M10 14h24M10 23h24M10 32h24", K.ghost, 3) + Draw.dot(17, 14, 4, K.sun) + Draw.dot(28, 23, 4, K.sun) + Draw.dot(15, 32, 4, K.sun)
]
// Where each waits on the jetty, and where its top shows in the chest: x, y
// and how it leans.
const WAITING = [[-30, 216, 0], [13, 215, 0], [56, 215, 0], [12, 173, -3], [-33, 172, 2], [52, 173, 0]]
const PACKED = [[172, 136, -7], [203, 130, 4], [234, 136, 8], [180, 148, -4], [222, 150, 6], [202, 144, 2]]

const HULL = Draw.shape("M112 224Q222 204 336 212Q222 252 112 224z", K.woodX) + Draw.shape("M118 224Q222 209 328 213Q222 226 118 224z", K.woodZ)
const LID_OPEN = Draw.shape("M160 176 150 118q0-14 14-14h112q14 0 14 14l-10 58z", K.woodD) + Draw.shape("M166 174 158 122q0-9 9-9h106q9 0 9 9l-8 52z", K.woodZ)
    + Draw.line("M178 113l5 61M262 113l-5 61", K.tinD, 5) + Draw.rect(163, 170, 114, 16, K.woodZ)
const CHEST = Draw.rect(162, 178, 116, 72, K.wood) + Draw.rect(252, 178, 26, 72, K.woodD) + Draw.line("M162 202h116M162 226h116", K.woodD, 2)
    + Draw.rect(176, 178, 12, 72, K.tin) + Draw.rect(250, 178, 12, 72, K.tinD) + Draw.rect(158, 172, 124, 9, K.woodL) + Draw.rect(252, 172, 30, 9, K.wood)
const HOLE = '<g transform="translate(42 -10)">' + Draw.shape("M196 196l14-6 10 9 14-7 8 14-7 12-16 3-12 8-10-9-7-10z", K.woodZ)
    + Draw.line("M194 192l-10-8M240 200l10-7M212 226l-4 10", K.woodZ, 2.6) + "</g>"
const LID_SHUT = Draw.shape("M158 176v-22q0-24 24-24h76q24 0 24 24v22z", K.woodL) + Draw.shape("M250 130h8q24 0 24 24v22h-26v-22q0-18-6-24z", K.wood)
    + Draw.rect(158, 168, 124, 9, K.woodD) + Draw.shape("M176 176v-45h12v45z", K.tin) + Draw.shape("M250 176v-46h9l3 1v45z", K.tinD)
const LOCK = Draw.line("M211 178v-9a9 9 0 0 1 18 0v9", "#E6E8F0", 5) + Draw.rect(204, 177, 32, 27, K.gold, 4)
    + Draw.shape("M226 177h6a4 4 0 0 1 4 4v19a4 4 0 0 1-4 4h-6z", K.goldD) + Draw.dot(220, 188, 3.6, K.ink) + Draw.line("M220 189v7", K.ink, 3.4)
const SIDE = Draw.shape("M110 222Q222 254 338 208 328 288 286 294H158Q126 290 110 222z", K.coral) + Draw.shape("M338 208Q328 288 286 294H238Q300 276 306 224z", K.coralD)
    + Draw.line("M119 246Q222 276 328 238", K.coralD, 2.4) + Draw.line("M110 222Q222 254 338 208", K.ghost, 8) + Draw.line("M306 224 338 208", K.tin, 8)

const TIED = Draw.line("M104 246q4 18 14-12", K.cream, 4)
const LOOSE = Draw.line("M104 246q-2 22 8 40", K.cream, 4)

const NEAR = Draw.shape("M-2000 282q40-6 80 0" + many(38, () => "t80 0") + "V1200H-2000z", "{lk}")
    + Draw.line("M126 292h70M232 298h60M320 288h50M170 312h54M400 304h60M300 316h40M520 290h70M150 340h90M300 352h70", "{rp}", 2.6)

function planter() {
    return Draw.shape("M-126 238h36l-5 20h-26z", K.coral) + Draw.shape("M-100 238h10l-5 20h-9z", K.coralD) + Draw.rect(-128, 234, 40, 6, K.coralL)
}

function jetty(season) {
    return Draw.rect(-90, 262, 14, 400, K.woodX) + Draw.rect(20, 262, 14, 400, K.woodX) + Draw.rect(-2000, 258, 2112, 11, K.woodL)
        + Draw.rect(-2000, 269, 2112, 15, K.wood) + Draw.rect(-2000, 280, 2112, 4, K.woodD)
        + Draw.line([-300, -250, -200, -150, -100, -52, -6, 40, 84].map(x => `M${x} 259v9`).join(""), K.woodD, 2)
        + (season === "winter" ? Draw.shape("M-2000 258H112v7q-20 4-40 0" + many(20, () => "t-40 0") + "H-2000z", "{sw}") : "")
        + Draw.rect(96, 232, 15, 420, K.woodD) + Draw.rect(106, 232, 5, 420, K.woodX) + Draw.rect(93, 227, 21, 8, K.woodL)
        + Draw.line("M96 244h15M96 249h15", K.cream, 3)
        + (season === "spring" ? Shore.tulip(-118, 240, K.coral, K.coralD, 24) + Shore.tulip(-108, 240, K.sun, K.gold, 24)
                                 + Shore.tulip(-98, 240, K.blossom, K.blossomD, 24) + planter()
           : season === "summer" ? Shore.sunflower(-108, 242, 58) + planter()
           : season === "autumn" ? Shore.pumpkin(-66, 258, 0.9) + Shore.pumpkin(-44, 258, 0.55) : "")
}

const LANTERN = Draw.shape("M92 198h23l4 26H88z", "{lt}") + Draw.line("M92 198h23l4 26H88zM103.5 198v26", K.ink, 2.6)
    + Draw.shape("M87 198 103.5 187l17 11z", K.ink) + Draw.line("M99 187a4.5 4.5 0 0 1 9 0", K.ink, 2.4)
const GLOW = Draw.dot(103, 212, 70, K.sun, 'opacity="0.13"') + Draw.dot(103, 212, 43, K.sun, 'opacity="0.16"')

// The cat of the house, lying down, its paws at 0, 0.
const CAT = Draw.line("M84-9q22 5 18 19-3 9-12 7", K.goldD, 8) + Draw.shape("M4 0q-4-36 34-38 46 0 52 38z", K.gold)
    + Draw.shape("M60-36q28 6 30 36H66q6-20-6-36z", K.goldD) + Draw.line("M50-36l-2 9M62-34l-1 9M73-28l-2 8", K.goldD, 3.5)
    + Draw.shape("M-6-26l0-22 14 9h14l14-9 0 22q0 20-21 20T-6-26z", K.gold) + Draw.shape("M36-48l0 22q0 20-21 20 14-6 12-32z", K.goldD)
    + Draw.shape("M-2-42l1 9 7-5zM32-42l-1 9-7-5z", K.coralL) + Draw.line("M2-23q4 4 8 0M20-23q4 4 8 0", K.ink, 2.2) + Draw.shape("M12-17h6l-3 3.5z", K.coralD)
