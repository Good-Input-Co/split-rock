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
- A Helper's window is the card. Its rows sit on it, with a wash under the
  pointer.
- Each card has at most one main button, filled in the ink with the ground as
  its label; every other action is a second button, a raised pill. Buttons are
  40 px tall with 14 Medium labels. The Update card's stay along the window's
  bottom edge while the card runs on past it. A row's button keeps its step
  above the row's wash when the pointer raises both.
- State is shown in green (good), amber (worth a look) or red (a problem), and
  always with a word or an icon beside it. Nothing else takes a color.
- A small dot before a button's words marks something Core
  noticed, in its signal colour.
- Keyboard focus is a 2 px ring of the ink, 3 px outside the pill.
- The lighthouse mark and the app icon keep their own drawing.
