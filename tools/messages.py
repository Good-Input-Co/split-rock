#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Keeps the words in Split Rock's windows translatable.

  python3 tools/messages.py                  check (tests/verify.sh runs it)
  python3 tools/messages.py --templates DIR  write split-rock.pot to DIR

The check fails when a window's QML shows words without asking for them with
qsTr(), when a translation lost a %1, when a file in src/ no longer has the
words of a phrase in src/app/said.txt, and when a template can't be made. A
phrase with no translation is shown in English, and is not a fault.

A translation is po/<language>/split-rock.po, made from the template and built
into the program (src/app/Words.h).

A line that shows words in English on purpose carries `// not translated:` and
why. What the Helpers write themselves (src/) is in src/app/said.txt, which says
how; the window shows it through language.say().

Needs xgettext (gettext).
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# The languages people see. Another joins them once someone who speaks it has
# read its words; until then its translations stay out of here.
LANGUAGES = {"de", "es", "fr", "pt_BR"}
STRING = re.compile(r'(qsTr\()?"((?:[^"\\\n]|\\.)*)"')
# Two words, one after a number, or one that starts with a capital.
SHOWN = re.compile(r"[A-Za-z]{2}.* .*[A-Za-z]{2}|^\d+ [a-z]{2}|^[A-Z][a-z]+[.…]?$")
# Names, and what isn't shown.
SAME = {"Codex", "Discover", "Flathub", "Btrfs Assistant"}
DATA = re.compile(r"(objectName|rowName|font\.family|query|source|headingObjectName|barObjectName|listName): *$"
                  r"|(case|===|!==|[=!]=|\[|indexOf\(|startsWith\(|split\(|toLocaleTimeString\(Qt\.locale\(\),"
                  r"|toLocaleDateString\(Qt\.locale\(\),) *$")


# The notes src/app/Said.h looks for.
SENTENCE = "said by a Helper"
WORD = "a word in what a Helper says"
FORMAT = "how a date, a time or a size is written"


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


def said():
    """src/app/said.txt: (file, note, phrase, what the file has, held back)."""
    path, found = "", []
    for line in (ROOT / "src/app/said.txt").read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        if re.fullmatch(r"\[\S+\]", line):
            path = line[1:-1]
            continue
        marks, words = re.match(r"(!?~? ?)(.*)", line).groups()
        phrase, _, form = words.partition(" <-")
        note = FORMAT if path == "formats" else WORD if "~" in marks else SENTENCE
        found.append((path, note, phrase, form.strip() or phrase, "!" in marks))
    return found


def written(path):
    """The strings of a C++ file, those that follow each other joined."""
    text = (ROOT / path).read_text(encoding="utf-8")
    text = re.sub(r"^\s*//.*$", "", text, flags=re.M)
    text = re.sub(r'"\s*\n\s*"', "", text)
    return [json.loads(m[0], strict=False) if "\\x" not in m[0] else "" for m in re.finditer(r'"(?:[^"\\\n]|\\.)*"', text)
            if not re.search(r"\\[^\"\\nrtu/bf]", m[0])]


def gone():
    """Phrases whose words their file doesn't have any more."""
    problems, files, twice = [], {}, set()
    for path, note, phrase, form, _ in said():
        if (note, phrase) in twice:
            problems.append(f"src/app/said.txt has “{phrase}” twice")
        twice.add((note, phrase))
        elsewhere = re.match(r"\[(\S+)\] ", form)
        if elsewhere:
            path, form = elsewhere[1], form[elsewhere.end():]
        if note == FORMAT or form == "-":
            continue
        if path not in files:
            files[path] = written(path) if (ROOT / path).exists() else []
        if not any(form.strip() in words for words in files[path]):
            problems.append(f"{path} no longer writes “{form}”, which src/app/said.txt has: change it there and in po/")
    return problems


def write_template(out):
    names = [str(p.relative_to(ROOT)) for p in windows()]
    subprocess.run(["xgettext", "--from-code=UTF-8", "-L", "JavaScript", "-k", "-kqsTr:1,1t", "-kqsTr:1,2c,2t",
                    "--add-location=file", "--sort-by-file", "--force-po", "--package-name=split-rock",
                    "--msgid-bugs-address=https://github.com/Good-Input-Co/split-rock/issues",
                    "-o", str(out)] + names, cwd=ROOT, check=True)
    quoted = lambda words: json.dumps(words, ensure_ascii=False)
    with out.open("a", encoding="utf-8") as template:
        for _, note, phrase, _, held in said():
            if not held:
                template.write(f"\n#: src/app/said.txt\nmsgctxt {quoted(note)}\nmsgid {quoted(phrase)}\nmsgstr \"\"\n")


def phrases(path):
    """Each phrase, with its note, to its translation, from a catalog."""
    found, english, field, note = {}, "", None, ""
    for line in path.read_text(encoding="utf-8").splitlines():
        match = re.match(r'(msgid|msgstr|msgctxt) (".*")$', line)
        if match:
            field = match[1]
            if field == "msgctxt":
                note = eval(match[2]) + "\4"
            elif field == "msgid":
                english, note = note + eval(match[2]), ""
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
                english = english.rpartition("\4")[2]
                problems.append(f"{path.relative_to(ROOT)}: “{english}” and “{translated}” don't have the same %1")
    return problems


def unread():
    """Translations and names in a language that isn't to show yet: whatever is
    here is built and installed, and Plasma picks it by itself."""
    tracked = subprocess.run(["git", "ls-files"], cwd=ROOT, check=True,
                             capture_output=True, text=True).stdout.splitlines()
    found = []
    for name in tracked:
        language = re.search(r"(?:^|/)po/([^/]+)/", name)
        if language and language.group(1) not in LANGUAGES and (ROOT / name).exists():
            found.append(name)
        if name.endswith((".desktop", ".desktop.in", ".json")) and (ROOT / name).is_file():
            text = (ROOT / name).read_text(encoding="utf-8")
            others = set(re.findall(r'(?m)^\s*"?[A-Za-z-]+\[([A-Za-z_@]+)\]"?\s*[=:]', text)) - LANGUAGES
            found += [f"{name}: a name in {language}" for language in sorted(others)]
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--templates", metavar="DIR", type=Path, help="write split-rock.pot to DIR")
    args = parser.parse_args()
    if not shutil.which("xgettext"):
        sys.exit("messages: xgettext is missing (install gettext)")
    problems = lost_places() + gone()
    waiting = unread()
    if waiting:
        problems.append("these are in a language that isn't in LANGUAGES:")
        problems += ["  " + p for p in waiting]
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
