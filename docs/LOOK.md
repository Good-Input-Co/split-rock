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
  40 px tall with 14 Medium labels. The Update card's stay along the window's
  bottom edge while the card runs on past it. A row's button keeps its step
  above the row's wash when the pointer raises both.
- Signals are the core sheet's green, yellow and red, each with its word or
  icon beside it; a small dot before a button's words is something Core
  noticed, in its signal colour.
- Keyboard focus is a 2 px ring of the ink, 3 px outside the pill.
- The lighthouse mark and the app icon keep their own drawing.
- A Helper laid out as a page (`qml/HelperPage.qml`) has its picture, headline
  and buttons in one panel, a third of the width, and its tiles beside it.
  Under 760 wide it is one column with the buttons along the window's bottom
  edge; from 1500 wide its type and buttons are a step larger. It is made of
  `Tile.qml` and `PartRow.qml`.

## Pictures

- Each picture is a spot in one house by the lake: flat shapes in two or three
  tones, light from the top left. It carries the computer's real state, and
  anything in it that shows an amount is true to that amount.
- `qml/ScenePicture.qml` draws the room; `qml/SceneLayer.qml` is one part that
  moves in front of it. Drawings are in `assets/scenes`, 360 units wide and
  standing on the bottom edge. A larger window shows more of the room.
- The room follows the hour (day, evening from 17:00, night from 20:00 to
  7:00) and the season. A drawing names a colour that changes as `var(--name)`;
  `src/desktop/Scenes.cpp` holds the values. The room darkens behind; what the
  picture is about stays lit.
- Small motions rest while the window isn't in use.
