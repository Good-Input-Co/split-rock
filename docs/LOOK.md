# Look

Split Rock draws with the suite's visual language, Itasca, whose one core
sheet is Kadunce's `docs/ITASCA-VISUAL-LANGUAGE.md`: colour, type, space,
shape, depth, states, motion and icons are set there and not repeated here.
This page names only Split Rock's own parts, each a pick from those layers.
`qml/Theme.qml` holds the values.

- Split Rock runs on any Plasma, so its grounds and ink are the system's own
  window and text colours, and every wash, line and raised fill is that ink
  laid over the ground in the core sheet's steps.
- The Helpers' window lays each Helper as a card: paper on the sheet, rows
  inside it as paper too, with the core sheet's row washes.
- Each card has at most one main button, filled in the ink with the ground as
  its label; every other action is a second button, a raised pill. Buttons are
  40 px tall with 14 Medium labels.  A row's button keeps its step
  above the row's wash when the pointer raises both.
- Signals are the core sheet's green, yellow and red, each with its word or
  icon beside it; a small dot before a button's words is something Core
  noticed, in its signal colour.
- Keyboard focus is a 2 px ring of the ink, 3 px outside the pill; a row
  as wide as its list wears it on its own edge.
- The lighthouse mark and the app icon keep their own drawing.
- Every Helper is a page (`qml/HelperPage.qml`): its picture across the top,
  its headline under it and then its tiles, the same in every shape a window
  takes. The picture scrolls away and the headline stays. The page is at most
  1260 wide, a tablet's own, and 1156 on a monitor, as wide as a web page,
  where the picture takes less of the height. From 760 wide the buttons stand
  at the headline's right, where they leave it room, and otherwise along the
  window's bottom edge; from 1500 wide type and buttons are a step larger. A
  window too short for a picture has none.
- The Helper's name in its window's bar opens the menu of them all
  (`qml/HelperMenu.qml`), which changes the window to the one picked. It lists
  what Search lists: Protector and Report a problem only where they are set up.
  While the Helper there is changing something the others wait, and the menu
  says so.
- A picture shows its last drawing until the next is ready, so it never goes
  blank while its window is sized (`scene/Drawn.qml`).
- A page is made of `Tile.qml`, a group with a name, holding `CardRow.qml` rows
  or, side by side in a `TileGrid.qml`, `GridCell.qml` cells; `FactTile.qml` is
  one thing to know, `StepTile.qml` numbered steps and `NoteTile.qml` a line to
  read. A note is quiet unless its tone says it matters. `GuardTile.qml` is a
  thing that watches, with its switch, and `PhotoTile.qml` a restore point as a
  photograph.
- A page stands on the system's base colour (`Theme.page`), so its tiles read as
  grey on white in the light and its raised buttons are white; a switch that is
  on is green.
- No page is bare. With nothing to do it says when it last looked or what would
  show here; when something failed, it says why and what to try, and keeps the
  exact words folded or ready to copy. What has finished gets a tick on its own
  row.
- A row that is only there to be pressed, such as "Check every file", is a
  raised button with room around it (`TileRow.raised`, drawn by `KeyFace.qml`).
  A row that is picked from a list keeps its tick and lies flat, and so does
  what is only read.
- A button's words say what pressing it does. "Open" is only on an app that is
  already here, which says so.

## Pictures

- Each picture is a spot in one house by the lake: flat shapes in two or three
  tones, light from the top left. It carries the computer's real state.
- What shows an amount is to scale: one scale for the whole picture, the same
  in every state and while it moves. Nothing changes size unless its own amount
  did, and nothing is made bigger to be seen (`qml/Amounts.js`,
  `qml/SpacePicture.qml`). An amount nobody knows is one small thing that claims
  no size.
- What stands on something has a shadow where it touches.
- `qml/ScenePicture.qml` draws the room and `qml/SceneLayer.qml` one part that
  moves in front of it. Drawings are in `assets/scenes`, one file for a room,
  its parts by their ids, 360 units wide and standing on the bottom edge. A
  larger window shows more of the room; a shorter one, less.
- The lake, the sky, the hour, the season and the weather come from `scene/`
  (`scene/README.md`), which other programs copy whole. A drawing names a colour
  that changes with the season as `var(--name)`. The room darkens in the
  evening; what the picture is about stays lit.
- Pictures move only while their window is in use, and stand still a minute
  after the last touch or where the desktop's animations are off.
