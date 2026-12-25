#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Keeps the words in Split Rock's windows translatable.

  python3 tools/messages.py                  check (tests/verify.sh runs it)
  python3 tools/messages.py --templates DIR  write split-rock.pot to DIR

The check fails when a window's QML shows words without asking for them with
qsTr(), when a translation lost a %1, and when a template can't be made. A
phrase with no translation is shown in English, and is not a fault.

A translation is po/<language>/split-rock.po, made from the template and built
into the program (src/app/Words.h).

A line that shows words in English on purpose carries `// not translated:` and
why. What the Helpers write themselves (src/) is English still.

Needs xgettext (gettext).
"""
import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STRING = re.compile(r'(qsTr\()?"((?:[^"\\\n]|\\.)*)"')
# Two words, or one that starts with a capital.
SHOWN = re.compile(r"[A-Za-z]{2}.* .*[A-Za-z]{2}|^[A-Z][a-z]+[.…]?$")
# Names, and what isn't shown.
SAME = {"Codex", "Discover", "Flathub", "Btrfs Assistant"}
DATA = re.compile(r"(objectName|rowName|font\.family|query|source|headingObjectName|barObjectName|listName): *$"
                  r"|(case|===|!==|[=!]=|\[|indexOf\(|startsWith\(|split\(|toLocaleTimeString\(Qt\.locale\(\),"
                  r"|toLocaleDateString\(Qt\.locale\(\),) *$")


def windows():
    return sorted((ROOT / "qml").glob("*.qml"))


def loose_words():
    problems = []
    for path in windows():
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            stripped = line.strip()
            if stripped.startswith(("//", "import ", "pragma ")) or "// not translated:" in line:
                continue
            for match in STRING.finditer(re.split(r"\s//", line)[0]):
                before = line[:match.start()]
                if match[1] or match[2] in SAME or match[2].startswith("<") or not SHOWN.search(match[2]):
                    continue
                if DATA.search(before) or re.search(r'qsTr\("[^"]*", *$', before):
                    continue
                problems.append(f"{path.relative_to(ROOT)}:{number}: {stripped}")
                break
    return problems


def write_template(out):
    names = [str(p.relative_to(ROOT)) for p in windows()]
    subprocess.run(["xgettext", "--from-code=UTF-8", "-L", "JavaScript", "-k", "-kqsTr:1,1t", "-kqsTr:1,2c,2t",
                    "--add-location=file", "--sort-by-file", "--force-po", "--package-name=split-rock",
                    "--msgid-bugs-address=https://github.com/Good-Input-Co/split-rock/issues",
                    "-o", str(out)] + names, cwd=ROOT, check=True)


def phrases(path):
    """English to translated, from a catalog."""
    found, english, field = {}, "", None
    for line in path.read_text(encoding="utf-8").splitlines():
        match = re.match(r'(msgid|msgstr|msgctxt) (".*")$', line)
        if match:
            field = match[1]
            if field == "msgid":
                english = eval(match[2])
            elif field == "msgstr":
                found[english] = eval(match[2])
        elif line.startswith('"') and field == "msgid":
            english += eval(line)
        elif line.startswith('"') and field == "msgstr":
            found[english] += eval(line)
    found.pop("", None)
    return found


def lost_places():
    problems = []
    places = lambda words: sorted(re.findall(r"%\d", words))
    for path in sorted(ROOT.glob("po/*/split-rock.po")):
        for english, translated in phrases(path).items():
            if translated and places(english) != places(translated):
                problems.append(f"{path.relative_to(ROOT)}: “{english}” and “{translated}” don't have the same %1")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--templates", metavar="DIR", type=Path, help="write split-rock.pot to DIR")
    args = parser.parse_args()
    if not shutil.which("xgettext"):
        sys.exit("messages: xgettext is missing (install gettext)")
    problems = lost_places()
    loose = loose_words()
    if loose:
        problems.append("these show words without asking for them; use qsTr(), "
                        "or mark the line `// not translated: <reason>`:")
        problems += ["  " + p for p in loose]
    with tempfile.TemporaryDirectory() as scratch:
        out = args.templates or Path(scratch)
        out.mkdir(parents=True, exist_ok=True)
        write_template(out / "split-rock.pot")
        count = len(phrases(out / "split-rock.pot"))
    if problems:
        print("\n".join(p if p.startswith("  ") else "messages: " + p for p in problems), file=sys.stderr)
        return 1
    print(f"messages: every word in a window asks for a translation ({count} phrases)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
