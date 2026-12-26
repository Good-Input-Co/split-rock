#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# desk.sh BUILD COMMAND... : runs a command beside Split Rock's Core, broker and
# hands, in a home folder and on a session bus of its own, so the prototype can
# be tried without touching the signed-in account. BUILD: a build made with
# -DSPLIT_ROCK_HANDS=ON. AGENT_HOME keeps the home folder; otherwise it is made
# new and thrown away.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
source=$(cd "$here/../.." && pwd)
build=$(cd "$1" && pwd)
shift
if [ -z "${AGENT_HOME:-}" ]; then
    AGENT_HOME=$(mktemp -d)
    trap 'rm -rf -- "$AGENT_HOME"' EXIT
fi
export HOME=$AGENT_HOME XDG_RUNTIME_DIR=$AGENT_HOME/.run XDG_CURRENT_DESKTOP=KDE QT_QPA_PLATFORM=offscreen
unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME WAYLAND_DISPLAY DISPLAY
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
if [ ! -d "$HOME/Downloads" ]; then
    mkdir -p "$HOME"/{Downloads,Documents/Taxes,Pictures,Music,Desktop} "$HOME/.config/autostart"
    for f in invoice-march.pdf invoice-april.pdf lease-2026.pdf beach.jpg dog.jpg sunset.png setup-zoom.exe song-demo.mp3 notes-meeting.txt; do
        head -c $((RANDOM + 9000)) /dev/zero > "$HOME/Downloads/$f"
    done
    for a in Spotify Steam; do
        printf '[Desktop Entry]\nType=Application\nName=%s\nExec=%s\n' "$a" "${a,,}" > "$HOME/.config/autostart/${a,,}.desktop"
    done
fi
mkdir -p "$HOME/.local/share/good-input"
ln -sfn "$source/data/capabilities" "$HOME/.local/share/good-input/capabilities"
dbus-run-session --config-file="$source/tests/bus/private-bus.conf" -- bash -c '
    build=$1 source=$2; shift 2
    log=$HOME/.run/log
    "$build/split-rock-core" >>"$log" 2>&1 & "$build/split-rock-broker" >>"$log" 2>&1 & "$build/split-rock-hands" --skills "$source/skills/plasma" >>"$log" 2>&1 &
    for _ in $(seq 50); do busctl --user list --no-legend 2>/dev/null | grep -c "splitrock\.\(Core\|Broker\|Hands\)" | grep -q 3 && break; sleep 0.1; done
    "$@"; code=$?
    kill $(jobs -p) 2>/dev/null
    exit $code' desk "$build" "$source" "$@"
