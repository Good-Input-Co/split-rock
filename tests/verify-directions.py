#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Hold every direction Split Rock gives to a screen that exists.

A place in Shuffle's Settings is written inShuffleSettings("Page", "Part")
(src/app/ShuffleSettings.h). Each must be in tests/shuffle-screens.json, and
nothing may stay in that list once no direction uses it. In the lines Ask gives
the model, every other name, written with a capital, must be in the list, a
Helper's, or one of the few below, and so must every shortcut. Shuffle's checks
read the same list and fail when one of its screens loses a name here, so a
renamed page is caught on both sides. Split Rock's Helpers are held to the
titles their cards show.

    verify-directions.py [PROJECT_ROOT]
"""

import json
import re
import sys
from pathlib import Path

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]
listed = json.loads((root / "tests/shuffle-screens.json").read_text())
settings = listed["Shuffle Settings"]
errors: list[str] = []

STRING = r'"((?:[^"\\\n]|\\.)*)"'
CALL = re.compile(r"inShuffleSettings\(\s*(?:" + STRING + r"\s*(?:,\s*" + STRING + r"\s*)?)?([^)]?)")
# A place written by hand passes by the list. KDE's own pages, on a computer
# without Shuffle, are written so.
BY_HAND = re.compile(r"(?<!System )(?<!Split Rock )\bSettings(?: \(Meta\+I\))?, (?:under\b|then\b|[A-Z])|"
                     r"\b(?:under [\w ]+ in|page of) Settings\b")

used: dict[str, set[str]] = {}
text = {path: path.read_text() for path in sorted((root / "src").rglob("*")) if path.suffix in (".cpp", ".h")}
for path, code in text.items():
    name = path.relative_to(root)
    for call in CALL.finditer(code):
        line = code.count("\n", 0, call.start()) + 1
        page, part, rest = call.groups()
        if code[:call.start()].endswith("inline QString "):
            continue
        if page is None or rest:
            errors.append(f"{name}:{line}: name the page and part in the call itself, so they can be checked")
            continue
        used.setdefault(page, set())
        if part:
            used[page].add(part)
        if page not in settings:
            errors.append(f"{name}:{line}: Shuffle's Settings has no page {page!r} in tests/shuffle-screens.json")
        elif part and part not in settings[page]:
            errors.append(f"{name}:{line}: {page!r} has no {part!r} in tests/shuffle-screens.json")
    # Neighbouring literals are one string to the compiler.
    joined = re.sub(r'"\s*\n\s*"', "", code.replace("'\"'", ""))
    for literal in re.findall(STRING, joined):
        for hit in BY_HAND.finditer(literal):
            errors.append(f"{name}: write this place with inShuffleSettings: "
                          f"{literal[max(0, hit.start() - 30):hit.end() + 30]!r}")

for page, parts in settings.items():
    if page not in used:
        errors.append(f"tests/shuffle-screens.json: no direction names {page!r} any more")
    for part in set(parts) - used.get(page, set()):
        errors.append(f"tests/shuffle-screens.json: no direction names {page!r}, {part!r} any more")

ask = re.sub(r'"\s*\n\s*"', "", text[root / "src/ask/Ask.cpp"])
HELPERS = ["Check for updates", "Free up space", "Health check", "Install an app", "Tidy up Downloads", "What changed"]
# KDE's screens, for a computer without Shuffle, and names that are no screen.
OTHERS = ["Add Printer", "Autostart", "Desktop and Wallpaper", "Display & Monitor", "Dolphin", "Printers", "System Monitor",
          "System Settings", "Users", "Wallpaper", "Split Rock Settings", "Control Center", "Settings", "Shuffle", "Search",
          "Apps", "Files", "Documents", "Downloads", "Pictures", "Close", "File Explorer", "Start", "Windows", "KDE Plasma", "KDE",
          "AirPods", "Bluetooth", "Codex", "Discover", "Excel", "LibreOffice", "Linux", "Microsoft", "ONLYOFFICE", "Office", "PDF",
          "PowerPoint", "USB", "Wi-Fi", "Word", "A", "Helper", "Helpers",
          # Named as not there.
          "Add network", "Apply", "Updates"]
known = sorted({*HELPERS, *OTHERS, *listed["Control Center"], *listed["Keys"],
                *(word for words in listed["Shuffle words"].values() for word in words)}, key=len, reverse=True)
places = ask[ask.index("QString places("):ask.index("QString facts(")]
for literal in re.findall(STRING, places):
    if " " not in literal:
        continue
    for keys in re.findall(r"\b(?:Meta|Ctrl|Alt|Shift)(?:\+\w+)+", literal):
        if keys not in listed["Keys"]:
            errors.append(f"src/ask/Ask.cpp gives the shortcut {keys}, which tests/shuffle-screens.json doesn't have")
    rest = re.sub(r"\b(?:Meta|Ctrl|Alt|Shift)(?:\+\w+)+", "x", literal)
    for word in known:
        rest = re.sub(rf"(?<![\w]){re.escape(word)}(?![\w])", "x", rest)
    # What opens a sentence or a line has its capital from that.
    for name in re.findall(r"(?<![.:?] )(?<!^)\b[A-Z][\w-]*(?: [\w-]+){0,2}", rest):
        errors.append(f"src/ask/Ask.cpp names {name!r}, which is neither in tests/shuffle-screens.json nor a known name")
for words in [*listed["Shuffle words"].values(), listed["Control Center"], listed["Keys"]]:
    for word in words:
        if word.lower() not in ask.lower():
            errors.append(f"tests/shuffle-screens.json: src/ask/Ask.cpp doesn't say {word!r} any more")

# The Helpers, by the names Search and their own windows give them.
shown = "\n".join(path.read_text() for path in (root / "qml").rglob("*.qml")) + "\n".join(text.values())
for helper in HELPERS:
    if helper in ask and f'"{helper}"' not in shown:
        errors.append(f"src/ask/Ask.cpp sends people to {helper!r}, which no Helper is called")

if errors:
    print("\n".join(errors), file=sys.stderr)
    raise SystemExit(1)
print(f"Every direction names a screen in the list: {len(used)} pages of Shuffle's Settings.")
