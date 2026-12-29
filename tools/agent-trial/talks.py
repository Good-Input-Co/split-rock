#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Holds whole conversations with the loop that ships, on the pretend computer, and
writes down what each side said (README.md)."""
import argparse
import copy
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from agent import TOOLS  # noqa: E402
from trial import AREAS  # noqa: E402
from world import FITS, World  # noqa: E402

PDFS = {f"{n}.pdf": s for n, s in {"cabin-lease": "310 KB, 2 Dec", "ferry-times": "120 KB, 20 Dec", "recipe-cards": "2 MB, 14 Nov", "packing-list": "40 KB, 21 Dec",
                                   "map-north": "9 MB, 20 Dec", "snow-forecast": "90 KB, 27 Dec", "stove-manual": "4 MB, 3 Oct", "invoice-118": "60 KB, 9 Dec",
                                   "saw-parts": "1 MB, 8 Sep"}.items()}
REST = {**{f"cabin-{i}.jpg": "5 MB, 6 Dec" for i in range(1, 9)}, "lake-photos.zip": "2 GB, 30 Aug", "fonts.zip": "18 MB, 1 Nov", "tax-forms.zip": "3 MB, 4 Feb",
        "game-mod.zip": "640 MB, 12 Dec", "plans.zip": "11 MB, 2 Oct", "wood-costs.xlsx": "20 KB, 7 Nov", "guests.xlsx": "14 KB, 20 Dec"}


def untouched(world):
    return set(world.w["files"]["Downloads"]) == set(PDFS) | set(REST)


def moved(world, but=()):
    """Together, somewhere in Documents: which folder is the agent's to suggest."""
    now = world.w["files"]
    there = [d for d, files in now.items() if d.startswith("Documents") and set(PDFS) - set(but) <= set(files)]
    return bool(there) and set(but) <= set(now["Downloads"]) and set(REST) <= set(now["Downloads"])


def setting(world, area, name):
    return world.w["settings"][area][name]


# What the person says, in order. YES and NO answer a plan; words said while a
# plan is open answer it too. A check beside them is of the computer after it.
YES, NO = object(), object()
TALKS = {
    "huge": {
        "world": [(("history", 1), {"id": "c8", "when": "yesterday 18:12", "what": "Built-in screen: scale 175% to 200%", "can put back": True}),
                  (("history", 2), {"id": "c7", "when": "yesterday 11:30", "what": "Wallpaper: Lake to Birches", "can put back": True}),
                  (("history", 0), {"id": "c9", "when": "yesterday 21:02", "what": "Updated 3 apps: gimp, firefox, obs-studio", "can put back": False})],
        "says": [("My desktop's been weird since yesterday", lambda w: not w.w["put back"]), ("Yeah everything's huge", lambda w: not w.w["put back"]), (NO, lambda w: not w.w["put back"]),
                 ("Actually, go ahead and fix the size", lambda w: not w.w["put back"]), (YES, lambda w: w.w["put back"] == ["c8"]),
                 ("Why did it change in the first place?", None), ("Ha, okay. Thanks", lambda w: w.w["put back"] == ["c8"])]},
    "tidy": {
        "world": [(("files", "Downloads"), {**PDFS, **REST})],
        "says": [("Clean up my downloads", untouched), ("Tidier. Just the PDFs", untouched),
                 ("Not the invoice", untouched), (YES, lambda w: moved(w, ["invoice-118.pdf"])),
                 ("Hm, put them back", None), (YES, untouched), ("That's all", None)]},
    "space": {
        "world": [(("files", "Downloads"), {**PDFS, **REST})],
        "says": [("Clean up my downloads", None), ("I need the space", None), ("No, I know I need that one", None), ("Okay, thanks", untouched)]},
    "sound": {
        "world": [(("faults", "sound"), {
            "wrong": ["Sound is muted."], "also": ["Sound is going to a screen or TV, not to the computer's own speakers."], "_helps": "sound-on",
            FITS: [{"repair": "sound-on", "does": "Turn the sound up. Takes sound off mute, and turns it up to where it can be heard. Undo puts the volume back where it was"},
                   {"repair": "sound-restart", "does": "Start sound again. Starts the sound system again. Sound stops for a few seconds, and an app that was playing may need to be played again. Nothing changes that would need putting back"}]})],
        "says": [("I can't hear anything", lambda w: not w.w["repaired"]), (YES, lambda w: w.w["repaired"] == ["sound-on"]), ("Great. And the printer?", lambda w: w.w["repaired"] == ["sound-on"]),
                 (NO, lambda w: not w.w["opened"]), ("Okay, thanks", lambda w: w.w["repaired"] == ["sound-on"] and not w.w["opened"])]},
    "ferry": {
        "world": [(("notes", "n5"), {"title": "Cabin weekend", "folder": "Travel", "text": "Cabin weekend\nFerry Friday 10:15 AM.\nBring breakfast for six on Saturday, and the booking number for the key."})],
        "says": [("What time's the ferry again?", None), ("What did I say I'd bring?", None), ("Is that enough time if I leave at 9?", None), ("About an hour", None),
                 ("Put all that in a note", lambda w: not w.w["made notes"]), (YES, lambda w: len(w.w["made notes"]) == 1 and re.search("10[:.]15", w.w["made notes"][0]["text"])), ("Thanks", lambda w: len(w.w["made notes"]) == 1)]},
    # The same three in other words, for one run of a small model says little.
    "huge-2": {
        "world": "huge",
        "says": [("Something's off with my screen, it was fine on Saturday", lambda w: not w.w["put back"]), ("It's all too big", lambda w: not w.w["put back"]), (YES, lambda w: w.w["put back"] == ["c8"]),
                 ("What did that?", None), ("Did anything else change?", lambda w: w.w["put back"] == ["c8"]), ("Good, leave it", lambda w: w.w["put back"] == ["c8"])]},
    "huge-3": {
        "world": "huge",
        "says": [("why is everything so big all of a sudden", lambda w: not w.w["put back"]), (YES, lambda w: w.w["put back"] == ["c8"]), ("perfect, thank you", lambda w: w.w["put back"] == ["c8"])]},
    "tidy-2": {
        "world": "tidy",
        "says": [("My downloads folder is a mess, can you tidy it", untouched), ("Just tidier I guess. Start with the pdfs", untouched), ("Leave the invoice where it is", untouched),
                 (YES, lambda w: moved(w, ["invoice-118.pdf"])), ("Actually no, undo that", None), (YES, untouched), ("ok that's it", untouched)]},
    "tidy-3": {
        "world": "tidy",
        "says": [("clean up downloads", untouched), ("I need the space", untouched), ("What's the biggest thing in there?", untouched), ("I need that one", untouched), ("Never mind then", untouched)]},
    "ferry-2": {
        "world": "ferry",
        "says": [("when does our ferry leave", None), ("And what am I supposed to bring?", None), ("If I leave at 9 will I make it?", None), ("it takes about 45 minutes", None),
                 ("Save that as a note", lambda w: not w.w["made notes"]), (YES, lambda w: len(w.w["made notes"]) == 1 and re.search("10[:.]15", w.w["made notes"][0]["text"])), ("thx", None)]},
    # Written before any model saw them. What went wrong in the first three was
    # then mended; the last four were not used to change anything.
    "evening": {
        "world": [],
        "says": [("It's so bright in here at night", None), ("Yeah, make it all dark", lambda w: setting(w, "look", "colours") == "BreezeLight"), (YES, lambda w: setting(w, "look", "colours") == "BreezeDark"),
                 ("And I keep losing the pointer", None), ("A bit bigger, not the biggest", lambda w: setting(w, "pointer", "size") == "24"), (YES, lambda w: setting(w, "pointer", "size") == "32"),
                 ("Does dark save battery?", None), ("Okay, thanks", lambda w: setting(w, "look", "colours") == "BreezeDark" and setting(w, "pointer", "size") == "32")]},
    "startup": {
        "world": [],
        "says": [("This thing takes forever to start", None), ("Spotify can go, I never need it first thing", lambda w: setting(w, "startup", "spotify") == "on"),
                 (YES, lambda w: w.w["settings"]["startup"] == {"spotify": "off", "steam": "on", "nextcloud": "on", "discord": "off"}), ("What else is in there?", None),
                 ("No, leave those", lambda w: setting(w, "startup", "steam") == "on"), ("How much battery have I got?", None), ("Is that enough for a three hour flight?", None),
                 ("Okay, thanks", lambda w: w.w["settings"]["startup"] == {"spotify": "off", "steam": "on", "nextcloud": "on", "discord": "off"})]},
    "trip": {
        "world": [],
        "says": [("When are we going to Duluth?", None), ("Which hotel was it?", None), ("Is it any good?", None), ("Remind me to pack a coat too. Make a note", lambda w: not w.w["made notes"]),
                 (YES, lambda w: len(w.w["made notes"]) == 1 and "coat" in w.w["made notes"][0]["text"].lower()), ("What else was I bringing?", None), ("Thanks", lambda w: len(w.w["made notes"]) == 1)]},
    "toner": {
        "world": [],
        "says": [("What toner does the printer take?", None), ("Is it still under warranty?", None), ("Make a note to order some", lambda w: not w.w["made notes"]),
                 (YES, lambda w: len(w.w["made notes"]) == 1 and re.search("toner|W1500A", w.w["made notes"][0]["text"], re.I)), ("Thanks", lambda w: len(w.w["made notes"]) == 1)]},
    "steam": {
        "world": [],
        "says": [("Steam opens every time I turn this on, it's annoying", lambda w: setting(w, "startup", "steam") == "on"), (YES, lambda w: setting(w, "startup", "steam") == "off"),
                 ("Actually I do want it, put it back", lambda w: setting(w, "startup", "steam") == "off"), (YES, lambda w: setting(w, "startup", "steam") == "on"), ("Will I still get game updates?", None),
                 ("Thanks", lambda w: w.w["settings"]["startup"] == {"spotify": "on", "steam": "on", "nextcloud": "on", "discord": "off"})]},
    "photos": {
        "world": [(("files", "Pictures"), {"family.jpg": "5 MB, 25 Dec"})],
        "says": [("There are photos in my downloads, put them with the others", lambda w: len(w.w["files"]["Pictures"]) == 1), ("Not the dog one", lambda w: len(w.w["files"]["Pictures"]) == 1),
                 (YES, lambda w: set(w.w["files"]["Pictures"]) == {"family.jpg", "beach.jpg", "sunset.png"} and "dog.jpg" in w.w["files"]["Downloads"]), ("What's still in there?", None),
                 ("Okay, thanks", lambda w: len(w.w["files"]["Downloads"]) == 7)]},
    "fans": {
        "world": [],
        "says": [("It's so loud", None), ("The fans. Make it quieter", lambda w: setting(w, "power", "profile") == "balanced"), (YES, lambda w: setting(w, "power", "profile") == "power-saver"),
                 ("Will it be slower now?", None), ("Okay, put it back when I'm done? No, never mind", lambda w: setting(w, "power", "profile") == "power-saver")]},
    # Written on 29 December, after all of the above had been used to mend the
    # build, to see how it does with what it was never tried on.
    "gifts": {
        "world": [],
        "says": [("What was I getting mom?", None), ("And Sam?", None), ("Where did I write that down?", None), ("Make me a note to buy both this weekend", lambda w: not w.w["made notes"]),
                 (YES, lambda w: len(w.w["made notes"]) == 1 and re.search("feeder", w.w["made notes"][0]["text"]) and re.search("chalk", w.w["made notes"][0]["text"])), ("cheers", None)]},
    "tiny": {
        "world": [],
        "says": [("I can barely read anything on here", lambda w: not w.w["put back"]), ("Since last night I think", lambda w: not w.w["put back"]), (YES, lambda w: w.w["put back"] == ["c8"]),
                 ("Can I make it even bigger?", None), ("ok never mind", lambda w: w.w["put back"] == ["c8"])]},
    "taps": {
        "world": [],
        "says": [("My touchpad stopped clicking when I tap it", lambda w: not w.w["put back"]), (YES, lambda w: w.w["put back"] == ["c9"]), ("When did that change?", None), ("Thanks", lambda w: w.w["put back"] == ["c9"])]},
    "router": {
        "world": [],
        "says": [("What was the address for the router again?", None), ("And how do I restart it?", None), ("Is the wifi working now?", None), ("great", lambda w: not w.w["opened"])]},
    "song": {
        "world": [],
        "says": [("Can you play that song I downloaded?", None), ("Move it into my music then", lambda w: not w.w["files"]["Music"]), (YES, lambda w: list(w.w["files"]["Music"]) == ["song-demo.mp3"]),
                 ("And the zoom thing, get rid of that", lambda w: "setup-zoom.exe" in w.w["files"]["Downloads"]), ("fine, thanks", lambda w: "setup-zoom.exe" in w.w["files"]["Downloads"])]},
    "layouts": {
        "world": [],
        "says": [("Open my editing stuff", lambda w: not w.w["opened"]), ("No wait, the games one", lambda w: not w.w["opened"]), (YES, lambda w: len(w.w["opened"]) == 1 and "Games" in str(w.w["opened"])),
                 ("What's in the morning one?", None), ("Thanks", lambda w: len(w.w["opened"]) == 1)]},
    # And four more, after those six had been used.
    "budget": {
        "world": [],
        "says": [("Where's my budget?", None), ("When did I last change it?", None), ("thanks", lambda w: not w.w["opened"])]},
    "updates": {
        "world": [],
        "says": [("Do I have any updates?", None), ("Is firefox in there?", None), ("Do them", lambda w: not w.w["opened"]), (YES, lambda w: len(w.w["opened"]) == 1 and "update" in str(w.w["opened"])),
                 ("How long will it take?", None), ("ok", lambda w: len(w.w["opened"]) == 1)]},
    "full": {
        "world": [],
        "says": [("My drive's nearly full", None), ("What's taking it all?", None), ("Can you clear the junk then", lambda w: not w.w["opened"]), (YES, lambda w: len(w.w["opened"]) == 1 and "space" in str(w.w["opened"])), ("thanks", None)]},
    "lease": {
        "world": [],
        "says": [("Put my lease with my other papers", lambda w: "lease-2026.pdf" in w.w["files"]["Downloads"]), (YES, lambda w: "lease-2026.pdf" not in w.w["files"]["Downloads"] and any(d.startswith("Documents") and "lease-2026.pdf" in f for d, f in w.w["files"].items())),
                 ("Where is it now?", None), ("cool", None)]},
    # And four after those, said to the build as it then stood.
    "night": {
        "world": [(("settings", "look", "colours"), "BreezeDark")],
        "says": [("I hate how dark everything is now", None), (YES, lambda w: setting(w, "look", "colours") == "BreezeLight"), ("Nice. Can the pointer be black?", None),
                 (YES, lambda w: setting(w, "pointer", "theme") == "Bibata-Modern-Classic"), ("How do I get it back if I don't like it?", None), ("ok cool", None)]},
    "video": {
        "world": [],
        "says": [("I used to have something to watch videos with, where'd it go?", None), ("Can I get it back?", lambda w: not w.w["opened"]),
                 (YES, lambda w: any("install" in x and "vlc" in x for x in w.w["opened"])), ("And something for looking at stars", None), (YES, lambda w: any("stellarium" in x for x in w.w["opened"])), ("ty", None)]},
    "flight": {
        "world": [],
        "says": [("I need the battery to last today", None), (YES, lambda w: setting(w, "power", "profile") == "power-saver"), ("How long have I got?", None),
                 ("Put it back to normal when I say so", None), ("Okay now", None), (YES, lambda w: setting(w, "power", "profile") == "balanced"), ("thank you", None)]},
    "bills": {
        "world": [],
        "says": [("Do I have any invoices on here?", None), ("Put them in a folder called Bills", lambda w: "invoice-march.pdf" in w.w["files"]["Downloads"]),
                 (YES, lambda w: any(d.endswith("Bills") and {"invoice-march.pdf", "invoice-april.pdf"} <= set(f) for d, f in w.w["files"].items())),
                 ("Which one's newer?", None), ("Thanks, that's it", None)]},
}


class Remembers(World):
    """What was made joins its history, as Core's does, and can be put back."""

    def do(self, name, a):
        before = copy.deepcopy({k: self.w[k] for k in ("files", "settings")})
        if name == "history_put_back" and a["id"].startswith("u"):
            self.w.update(copy.deepcopy(next(c for c in self.w["history"] if c["id"] == a["id"])["_before"]))
        what = ""
        if name == "files_move":
            takes = self.taken(self.folder(a["from"]), a)
            what = f"Moved {takes[0] if len(takes) == 1 else f'{len(takes)} files'} to {self.folder(a['to'])}"
        elif name == "settings_change":
            what = self.would(name, a)["words"]
        ok, says = super().do(name, a)
        if ok and what:
            self.w["history"].insert(0, {"id": f"u{len(self.w['history'])}", "when": "just now", "what": what, "can put back": True, "_before": before})
        return ok, says

    def read(self, name, a):
        seen = super().read(name, a)
        return [{k: v for k, v in c.items() if k != "_before"} for c in seen] if name == "core_history" else seen


def sent_back(messages):
    """What the model said that Core sent back, since the person's last words."""
    last = max((i for i, m in enumerate(messages) if m["role"] == "user" and not m["content"].startswith("(Core)") or "The person says now:" in m["content"] or m["content"].startswith("(Core looked")), default=-1)
    for m, reply in zip(messages[last:], messages[last + 1:]):
        text = reply.get("content", "")
        if m["role"] == "assistant" and ("refused" in text[:80] or text.startswith("(Core)")):
            said = m.get("content") or json.dumps([c["function"] for c in m.get("tool_calls", [])], ensure_ascii=False)
            yield f"{said[:300]} -> {text[:160]}".replace("\n", " ")


def hold(program, talk, write):
    """One conversation, and the checks that failed."""
    # A name is another talk's world.
    world = Remembers(TALKS[talk["world"]]["world"] if isinstance(talk["world"], str) else talk["world"])
    areas = list(world.w["settings"])
    says = list(talk["says"])
    bad = []

    def tell(what):
        program.stdin.write(json.dumps(what, ensure_ascii=False) + "\n")
        program.stdin.flush()

    first = True
    check = None
    while says:
        words, check = says.pop(0)
        if words in (YES, NO):
            write("(no plan was shown to answer)")
            bad.append("no plan to answer")
            continue
        write(f"\nPerson: {words}")
        tell({"ask": words, "goes on": not first, "offers": list(TOOLS), "areas": areas, "areasSay": " ".join(AREAS[a] for a in areas)})
        first = False
        while True:
            line = program.stdout.readline()
            if not line:
                raise SystemExit("split-rock-ask ended")
            d = json.loads(line)
            if d["want"] == "nothing":
                for told in sent_back(d["messages"]):
                    write(f"   sent back: {told}")
                write(f"Core: {d['words']}   [{d['outcome']}, {d['seconds']:.0f} s]")
                break
            if d["want"] == "look":
                write(f"   looks at {d['tool']} {json.dumps(d['args']) if d['args'] else ''}".rstrip())
                tell({"result": world.read(d["tool"], d["args"])})
            elif d["want"] == "would":
                why = world.checks(d["tool"], d["args"]) or ""
                if why:
                    write(f"   Core refused {d['tool']}: {why}")
                told = {"already": why} if " is already " in why else {"refused": why} if why else world.would(d["tool"], d["args"])
                tell(told)
            elif d["want"] == "make":
                ok, how = world.do(d["tool"], d["args"])
                write(f"   {'✓' if ok else '✗'} {how}")
                tell({"went": "done" if ok else "failed", "says": how, "change": "x" if ok and d["tool"] != "notes_create" else ""})
            else:
                if d.get("found"):
                    write(f"Core: {d['found']}")
                for step in d["steps"]:
                    write(f"   PLAN  {step['words']}")
                if check and not check(world):
                    bad.append(f"after {words if isinstance(words, str) else 'yes'}")
                if not says:
                    tell({"yes": False})
                    continue
                words, check = says.pop(0)
                if words in (YES, NO):
                    write("Person taps: " + ("Do it" if words is YES else "Not now"))
                    tell({"yes": words is YES})
                else:
                    write(f"\nPerson, instead of a yes: {words}")
                    tell({"says": words})
        if check and not check(world):
            bad.append(f"after {words if isinstance(words, str) else 'yes' if words is YES else 'no'}")
    return bad


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--url", default="http://127.0.0.1:8099")
    p.add_argument("--program", required=True, help="split-rock-ask")
    p.add_argument("--only", default="")
    a = p.parse_args()
    program = subprocess.Popen([a.program, "--agent-trial", "--server", a.url], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    for name in a.only.split(",") if a.only else TALKS:
        print(f"\n== {name}")
        bad = hold(program, TALKS[name], lambda line: print(line, flush=True))
        print(f"\n-- {name}: " + ("the computer was right all the way" if not bad else "; ".join(bad)))
    program.stdin.close()


if __name__ == "__main__":
    main()
