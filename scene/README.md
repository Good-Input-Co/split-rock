# The lake shore

The pictures in Good Input's own windows look out on one place: a lake, with a
lighthouse on the far cliff, at the hour, season and weather of the person's own
day. This folder is that place, and it is the same folder in every program that
draws it. The copy in split-rock is the one to change; the others take it whole:

    sh scene/seal.sh
    cp -r split-rock/scene/. <the program's scene folder>/

`seal.sh` writes `scene.sha256`, the sums of these files, and a build stops
where a copy no longer matches them.

- `Day.js`: every colour and amount for one hour of one season, wet or dry, by
  name. A picture takes its colours from here and never asks the time itself.
- `Drawing.js`, `Shore.js`: the pen, and the shore in parts.
- `Lake.qml`: the outdoors whole, for any window onto it. `Tree.qml` and
  `Falling.qml`: a tree that sways, and snow, rain, leaves or petals.
- `SceneClock.qml`: the one thing that moves a scene.
- `SceneHost`: what the computer says: which half of the world its time zone is
  in, and whether the desktop's animations are off. `part` reads one part of a
  drawing kept as an SVG file, as the season has it.
- `scene.cmake`: `goodinput_scene(<program>)`.

## The season

December to February is winter, March to May spring, June to August summer and
September to November autumn, the other way round where the time zone's city lies
south of the equator. About one day in four is wet, by the date alone. Nothing
looks up where the computer is, and nothing goes on the internet.

`Day.season` is the one place that picks. A scene for a date of its own, such as
a holiday, is a new name there, with its colours beside the four in `SEASONS`.

## What it may cost

- Each part is drawn once, at the size it is shown, and kept as an image. It is
  drawn again when its size or the day's colours change, every five minutes.
- Everything that sways, drifts or falls is worked out from `SceneClock.time`,
  which moves 20 times a second, 30 in rain unless the window is `big`. No part runs an endless animation
  of its own, which would draw the window as often as the screen allows.
- The clock stands still while its window isn't the one in use, a minute after
  the person last touched it, and whenever the desktop's animations are off.
  A picture standing still is not drawn again at all.
