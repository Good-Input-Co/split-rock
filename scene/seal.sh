#!/bin/sh
# Seals this folder after a change: every program's build checks its copy
# against the sums written here. Then copy the folder whole (README.md).
cd "$(dirname "$0")" && sha256sum README.md Day.js Drawing.js Shore.js Drawn.qml Falling.qml Lake.qml \
    SceneClock.qml Tree.qml SceneHost.cpp SceneHost.h scene.cmake > scene.sha256
