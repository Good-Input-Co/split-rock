# The window's own bar

Every Good Input app draws its own top bar instead of wearing the desktop's
title bar. This folder is that bar, and it is the same folder in every app that
carries one. The copy in good-input-boring-apps (`pdf/topbar`) is the one to change; the
others take it whole:

    sh pdf/topbar/seal.sh
    cp -r good-input-boring-apps/pdf/topbar/. <the app's topbar folder>/

`seal.sh` writes `topbar.sha256`, the sums of these files. A build stops where a
copy no longer matches them, and two apps carry the same bar when their
`topbar.sha256` is the same.

Mail is written in Python, so it takes the drawings only (the two `.qml` files,
the two pictures, the sums and this page), which its tests check; its own `windowmenu.py` opens the menu.

- `TopBar.qml`: the icon, the window's buttons, and what a press on the empty
  bar does. An app gives it colours, an icon and whatever stands in the middle,
  and `words`, what a screen reader says, where the app is translated: this
  folder asks no translator of its own, as each app has a different one.
- `TopBarFade.qml`: the shade on a paper that has gone under the bar.
  `make-fade.py` draws its two pictures.
- `WindowMenu.cpp`: asks the desktop for the window's menu. It needs Wayland;
  elsewhere the bar is the same and its icon opens nothing. It also has the app
  hear every move of a finger as it comes, so a quick drag carries a busy window.
- `seal.sh`, `topbar.sha256`: see above.
- `topbar.cmake`: `goodinput_topbar(<program>)`.

## Sizes

The bar is 44 px tall. The icon is 24 px, 9 px from the left and 10 px from the
top. The buttons stand 32 px apart, the last one's middle 24 px from the right.

## The shade

At rest there is none. A paper going under the bar brings it up over the first
24 px of travel, only as wide and as long as the paper itself. It is pulled in
from the paper's sides and set up behind the bar, so what shows is the far end
of a blur, which ends flat. On white it falls by one or two shades a pixel.
