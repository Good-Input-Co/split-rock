#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""No wheel or drag is kept for a mouse alone.

On Wayland, Qt names the pointer a touchpad whenever the desktop offers
touchpad gestures, as Plasma always does. A real mouse's wheel, presses and
drags then arrive as a TouchPad, so a handler for PointerDevice.Mouse alone
never runs, and a WheelHandler is one unless it says otherwise. A notch of the
wheel also brings a small pixelDelta beside its angleDelta: only the event's
phase, Qt.NoScrollPhase, tells it from a touchpad's gesture.

Qt's own tests make a real mouse, so an ordinary test can't see this.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NOT_SHIPPED = re.compile(r"(^|/)(tests?|autotests|docs|tools|preview|design)/")
WHEEL = re.compile(r"(?<![\w.])WheelHandler\s*\{")
DEVICES = re.compile(r"\bacceptedDevices\s*:\s*((?:[\w.]+\s*\|\s*)*[\w.]+)")
ANGLE_FIRST = re.compile(r"angleDelta\.\w\s*!==?\s*0\s*\?[^;]*$")


def without_comments(source):
    """The same lines, with comments blanked."""
    return re.sub(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/',
                  lambda m: m.group() if m.group()[0] == '"' else re.sub(r"[^\n]", " ", m.group()),
                  source, flags=re.S)


def element(source, start):
    depth = 1
    for i in range(start, len(source)):
        depth += (source[i] == "{") - (source[i] == "}")
        if not depth:
            return source[start:i]
    return source[start:]


def problems(source):
    source = without_comments(source)

    def line(at):
        return source.count("\n", 0, at) + 1

    for wheel in WHEEL.finditer(source):
        if not DEVICES.search(element(source, wheel.end())):
            yield line(wheel.start()), "this wheel is for a mouse alone; name acceptedDevices with TouchPad too"
    for devices in DEVICES.finditer(source):
        named = devices.group(1)
        if "PointerDevice.Mouse" in named and "TouchPad" not in named:
            yield line(devices.start()), "a mouse alone never arrives; add PointerDevice.TouchPad"
    for pixels in re.finditer(r"\bpixelDelta\b", source):
        handler = source[max(0, source.rfind("onWheel", 0, pixels.start())):pixels.start()]
        if not re.search(r"\bphase\b", handler) and not ANGLE_FIRST.search(handler):
            yield line(pixels.start()), "a mouse's notch has a pixelDelta too; ask event.phase before using it"


def main():
    failed = False
    files = subprocess.run(["git", "-C", str(ROOT), "ls-files", "*.qml"], capture_output=True, text=True, check=True)
    for name in files.stdout.splitlines():
        path = ROOT / name
        if NOT_SHIPPED.search(name) or not path.is_file():
            continue
        for at, why in sorted(set(problems(path.read_text(encoding="utf-8")))):
            failed = True
            print(f"{name}:{at}: {why}")
    if failed:
        sys.exit(1)
    print("Every wheel and drag works with a mouse.")


if __name__ == "__main__":
    main()
