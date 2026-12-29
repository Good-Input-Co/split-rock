# Look

How Split Rock's windows look. Colors, type, spacing, corners, depth, icons and
motion come from
[Itasca](https://github.com/Good-Input-Co/kadunce/blob/main/docs/ITASCA-VISUAL-LANGUAGE.md),
the visual language all our projects share. This page covers only what is Split
Rock's own. The values are in `qml/Theme.qml`.

Two of Itasca's words are used below. The **ink** is the text color, and the
**ground** is the window's background.

- The ink and the ground are the desktop's own text and window colors, so Split
  Rock fits any Plasma theme. Every wash, line and raised fill is the ink laid
  thinly over the ground.
- A Helper's window is the card. Its rows get a wash under the pointer.
- Each card has at most one main button, filled in the ink with the ground as its
  label. Every other action is a raised pill. Buttons are 40 px tall with 14 Medium
  labels. When the pointer is on a row, the row's button stays a step above it.
- State is shown in green (good), amber (worth a look) or red (a problem), and
  always with a word or an icon beside it. A switch that is on is green too. Pictures
  have their own colors.
- A small dot before a button's words marks something Core noticed, in the color of
  its state.
- Keyboard focus is a 2 px ring of the ink, 3 px outside a button. A row as wide as its
  list has the ring on its own edge.
- The lighthouse mark and the app icon keep their own drawing.

## The page

Every Helper is a page (`qml/HelperPage.qml`): a picture across the top, the headline under
it, then the tiles. The layout is the same in every shape of window. When you scroll, the
picture goes and the headline stays.

| Window | What changes |
| --- | --- |
| Up to a tablet's width | The page fills the window, up to 1260 px |
| Wider, as on a monitor | The page narrows to 1156 px, about a web page's width, and the picture is shorter |
| 760 px wide or more | The buttons are at the right of the headline, if they fit. Otherwise they're along the bottom edge |
| 1500 px wide or more | Type and buttons are a step larger |
| Too short for a picture | There's no picture |

- **The menu of Helpers.** The Helper's name in the window's bar opens it
  (`qml/HelperMenu.qml`), and choosing one changes the window to it. It lists what Search
  lists, so Protector and Report a problem show only where they're set up. While a Helper is
  changing something, the others can't be chosen, and the menu says so. A backup is the
  exception: it goes on behind the others.
- **The background** is the system's base color (`Theme.page`). In a light theme the tiles
  look gray on white, and raised buttons are white.
- **A page is never empty.** With nothing to do, it says when it last looked or what would
  show here. If something failed, it says why and what to try, and keeps the exact words
  folded or ready to copy. A finished step gets a tick on its own row.
- **A row you press,** such as "Check every file", is a raised button with room around it
  (`TileRow.raised`, drawn by `KeyFace.qml`). A row you choose from a list keeps its tick and
  lies flat, as does one you only read.
- **A button says what it does.** "Open" is only on an app that is already installed, and
  the row says that it is.

The parts of a page:

| File | What it is |
| --- | --- |
| `Tile.qml` | A group with a name. It holds rows or cells |
| `CardRow.qml` | One row |
| `TileGrid.qml`, `GridCell.qml` | Cells side by side |
| `FactTile.qml` | One fact |
| `StepTile.qml` | Numbered steps |
| `NoteTile.qml` | A line to read. It's quiet unless its tone says it matters |
| `GuardTile.qml` | Something that watches, with its switch |
| `PhotoTile.qml` | A restore point, drawn as a photograph |

## Pictures

Each picture is a place in one house by a lake. The shapes are flat, in two or three tones,
with light from the top left.

- **It shows the computer's real state.** Every amount in a picture uses one scale, in every
  state and while it moves (`qml/Amounts.js`, `qml/SpacePicture.qml`). Nothing changes size
  unless its own amount did, and nothing is enlarged to be easier to see. An unknown amount is
  one small thing with no size.
- **Things that stand on something** have a shadow where they touch it.
- **The drawings** are in `assets/scenes`, one file for each room, with its parts named by
  their ids. They're 360 units wide and stand on the bottom edge. A larger window shows more
  of the room. `qml/ScenePicture.qml` draws the room, and `qml/SceneLayer.qml` draws one part
  that moves in front of it.
- **The lake, sky, hour, season and weather** come from `scene/` (`scene/README.md`), which
  other programs copy whole. In a drawing, `var(--name)` is a color that changes with the
  season. The room gets darker in the evening, and what the picture is about stays lit.
- **Movement** only happens while the window is in use. It stops a minute after the last
  touch, and doesn't start if the desktop's animations are off.
- While a window is resized, the last drawing stays until the next is ready, so the picture
  never goes blank (`scene/Drawn.qml`).
