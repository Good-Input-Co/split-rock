#!/bin/sh
# Seals this folder after a change: every app's build checks its copy against
# the sums written here. Then copy the folder whole to each app (README.md).
cd "$(dirname "$0")" && sha256sum README.md TopBar.qml TopBarFade.qml WindowMenu.cpp WindowMenu.h \
    fade-end.png fade-middle.png make-fade.py topbar.cmake > topbar.sha256
