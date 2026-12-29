# SPDX-License-Identifier: GPL-2.0-or-later
"""A pretend computer behind the agent's tools, so nothing real is read or changed."""
import copy
import fnmatch
import re

BASE = {
    "overview": {"today": "Friday 8 January 2027", "computer": "ASUS ROG Flow Z13", "memory": "32 GB", "system": "Shuffle on Arch Linux, KDE Plasma 6.8.4", "uptime": "3 days",
                 "drive": "91% full, 45 GB free of 500 GB, filling about 2 GB a day", "updates": "12 waiting, last updated 9 days ago",
                 "health": "1 problem. health_check says what", "battery": "64%, not plugged in, about 4 hours left", "power profile": "balanced", "wifi": "connected to HomeNet"},
    "health": [{"what": "Drive", "state": "fine"}, {"what": "Battery", "state": "fine", "detail": "holds 87% of its original charge"},
               {"what": "Services", "state": "problem", "detail": "cups.service (printing) did not start: could not read /etc/cups/cupsd.conf, line 41"},
               {"what": "Installs", "state": "fine"}],
    "space": {"free": "45 GB", "can be cleared": [{"what": "Old app versions", "size": "9.8 GB"}, {"what": "Crash reports", "size": "1.2 GB"}, {"what": "System logs", "size": "0.8 GB"}],
              "biggest folders": [{"folder": "Videos", "size": "212 GB"}, {"folder": "Games", "size": "96 GB"}, {"folder": "Downloads", "size": "12 GB"}]},
    "updates": [{"name": "firefox", "from": "150.0.1", "to": "151.0"}, {"name": "linux", "from": "7.1.3", "to": "7.1.5"}, {"name": "mesa", "from": "26.3.1", "to": "26.3.2"},
                {"name": "gimp", "from": "3.2.0", "to": "3.2.1"}, {"name": "eight others", "from": "", "to": ""}],
    "settings": {
        "look": {"colours": "BreezeLight"},
        "pointer": {"theme": "breeze_cursors", "size": "24"},
        "startup": {"spotify": "on", "steam": "on", "nextcloud": "on", "discord": "off"},
        "services": {"syncthing.service": "on", "ollama.service": "off"},
        "power": {"profile": "balanced"}},
    "choices": {
        "look": {"colours": ["BreezeLight", "BreezeDark", "BreezeClassic"]},
        "pointer": {"theme": ["Adwaita", "Bibata-Modern-Classic", "Bibata-Modern-Ice", "breeze_cursors"], "size": ["24", "32", "48"]},
        "power": {"profile": ["power-saver", "balanced", "performance"]}},
    "labels": {"spotify": "Spotify", "steam": "Steam", "nextcloud": "Nextcloud desktop sync", "discord": "Discord",
               "syncthing.service": "Syncthing file sync", "ollama.service": "Ollama"},
    # What doesn't work, by area, as Repairs sees it (docs/REPAIRS.md); any other has nothing wrong.
    "faults": {
        "printing": {"wrong": ["The print service isn't running."],
                     "repairs that need the password, so only in the window helper_open opens with fix, about printing": [
                         "Start printing again. Starts the print service again, and lets stopped printers go on. Nothing to put back"]}},
    "repaired": [],
    "history": [
        {"id": "c9", "when": "today 08:12", "what": "Pointer and touchpad: tap to click turned off", "can put back": True},
        {"id": "c8", "when": "yesterday 21:40", "what": "Built-in screen: scale 175% to 150%", "can put back": True},
        {"id": "c7", "when": "yesterday 21:02", "what": "Installed: obs-studio 32.1", "can put back": False},
        {"id": "c6", "when": "Wednesday 19:30", "what": "Removed: vlc", "can put back": False},
        {"id": "c5", "when": "Tuesday 10:05", "what": "Updated 31 apps and parts, among them linux 7.1.3, mesa 26.3.1, pipewire 1.8.2", "can put back": False},
        {"id": "c4", "when": "Monday 17:20", "what": "Keyboard shortcut: Meta+E, from Dolphin to nothing", "can put back": True}],
    "put back": [],
    "apps": [
        {"name": "VLC", "installed": False, "about": "Plays video and music"}, {"name": "GIMP", "installed": True, "about": "Edits photos and pictures"},
        {"name": "Kdenlive", "installed": True, "about": "Edits video"}, {"name": "Audacity", "installed": False, "about": "Records and edits sound"},
        {"name": "OBS Studio", "installed": True, "about": "Records the screen"}, {"name": "Stellarium", "installed": False, "about": "Shows the night sky"},
        {"name": "Spotify", "installed": True, "about": "Streams music"}, {"name": "Steam", "installed": True, "about": "Plays games"}],
    "files": {
        "Downloads": {"invoice-march.pdf": "212 KB, 3 Mar", "invoice-april.pdf": "198 KB, 2 Apr", "lease-2026.pdf": "1.1 MB, 11 Jan",
                      "beach.jpg": "4.2 MB, 8 Jul", "dog.jpg": "3.9 MB, 9 Jul", "sunset.png": "6.0 MB, 9 Jul",
                      "setup-zoom.exe": "71 MB, 1 Dec", "song-demo.mp3": "8 MB, 20 Nov", "notes-meeting.txt": "4 KB, 2 Dec"},
        "Documents": {"resume.odt": "44 KB, 2 Nov", "budget.ods": "61 KB, 19 Dec"},
        "Documents/Taxes": {"w2-2025.pdf": "90 KB, 30 Jan"},
        "Pictures": {"family.jpg": "5 MB, 25 Dec", "dog.jpg": "2.2 MB, 1 May"},
        "Music": {}, "Desktop": {"todo.txt": "1 KB, 24 Dec"}},
    "notes": {
        "n1": {"title": "Router", "folder": "Home", "text": "Router\nThe router is an AX5400 in the hall closet. Its page is 192.168.1.1. Restart it by holding the button for ten seconds."},
        "n2": {"title": "Printer", "folder": "Home", "text": "Printer\nLaserJet M110we. Takes toner W1500A. Bought in May 2025, warranty two years."},
        "n3": {"title": "Trip to Duluth", "folder": "Travel", "text": "Trip to Duluth\nLeaving Friday 15 January at 7 AM. Hotel: Fitger's, confirmation 48213. Bring skates."},
        "n4": {"title": "Gift ideas", "folder": "", "text": "Gift ideas\nMom: a bird feeder. Sam: climbing chalk."}},
    "made notes": [],
    "layouts": {"Morning": ["Firefox", "Mail"], "Editing": ["Kdenlive", "Files", "Audacity"], "Games": ["Steam", "Discord"]},
    "opened": [],
}
STARTS = set("the and did was how can you not but may has had who why are all any now too get got put set let our its hey yes for one two new she him her his use try see say ask off out yet "
             "bit lot big own old day way due end far few isn don won aren ain via run ran saw sat sit top low mid pdf app pls thx bye wow hmm huh lol ago nor yep yup nah per buy ive ill".split())
FITS = "repairs for repair_make, the likeliest first"
FOLDERS = {"home", "travel", "inbox", ""}


def together(says):
    """What the files take in all, as Core adds it up: "5 MB, 6 Dec" and so on."""
    of = {"B": 1, "KB": 1 << 10, "MB": 1 << 20, "GB": 1 << 30}
    size = sum(float(m[1]) * of[m[2]] for m in (re.match(r"([\d.]+) ([KMG]?B)\b", str(x)) for x in says) if m)
    unit = next(u for u in ("GB", "MB", "KB", "B") if size >= of[u] or u == "B")
    return f"{size / of[unit]:.1f} {unit}"


def put(world, path, value):
    at = world
    *way, last = path
    for p in way:
        at = at[p] if isinstance(at, list) else at.setdefault(p, {})
    if value is None:
        at.pop(last, None)
    else:
        at[last] = value


COMMON = set("what when where which whose time that this them they then than have been since yesterday today tomorrow again about some make does want need computer note "
             "just everything there enough leave work please would could should back your said tell know find show open much many long okay thanks actually ahead will didn "
             "doesn from with into only like take thing never first else every still those these really good keep".split())


def telling(text):
    words = [t[:-1] if len(t) > 4 and t.endswith("s") and not t.endswith("ss") else t for t in re.split(r"[\W_]+", text.lower())]
    return [t for t in words if len(t) > 2 and t not in COMMON and t not in STARTS]


class World:
    def __init__(self, patch=(), faults=()):
        self.w = copy.deepcopy(BASE)
        for path, value in patch:
            put(self.w, path, copy.deepcopy(value))
        self.start = self.state()
        self.faults = [dict(f) for f in faults]

    def state(self):
        w = self.w
        return copy.deepcopy({
            "settings": {f"{a}.{k}": v for a, s in w["settings"].items() for k, v in s.items()},
            "files": sorted(f"{d}/{f}" for d, fs in w["files"].items() for f in fs),
            "notes": w["made notes"], "opened": w["opened"], "put back": w["put back"], "repaired": w["repaired"]})

    def fault(self, tool, args):
        for f in self.faults:
            if f["tool"] == tool and f.get("times", 99) > 0 and all(str(args.get(k)) == v for k, v in f.get("args", {}).items()):
                f["times"] = f.get("times", 99) - 1
                return f
        return None

    @staticmethod
    def folder(name):
        name = name.strip().strip("/")
        for lead in ("~/", "/home" "/me/", "home/me/"):
            if name.startswith(lead):
                name = name[len(lead):]
        name = name.strip("/")
        top, _, rest = name.partition("/")
        # Photos is Pictures, as in Changes::folderFor.
        top = {"photos": "Pictures", "images": "Pictures", "docs": "Documents", "songs": "Music"}.get(top.lower(), top)
        return f"{top}/{rest}" if rest else top

    def read(self, name, a):
        f = self.fault(name, a)
        if f:
            return {"problem": f["says"]}
        w = self.w
        if name == "core_overview":
            return {**w["overview"], "power profile": w["settings"]["power"]["profile"]}
        if name == "core_history":
            def lived(what):
                size = re.search(r"scale (\d+)% to (\d+)%", what)
                return what if not size else what + ": This made everything on it " + ("bigger" if int(size[2]) > int(size[1]) else "smaller") + ", which is felt at once"
            return [{**c, "what": lived(c["what"])} for c in w["history"]]
        if name == "health_check":
            return w["health"]
        if name == "fault_look":
            seen = w["faults"].get(a["part"], {"wrong": "Nothing that Core can see."})
            return {k: v for k, v in seen.items() if not k.startswith("_")}
        if name == "space_look":
            return w["space"]
        if name == "updates_look":
            return w["updates"]
        if name == "settings_look":
            area = a["area"]
            if area in ("startup", "services"):
                seen = {k: {"now": v, "can be": ["on", "off"], "is": w["labels"].get(k, k)} for k, v in w["settings"][area].items()}
                if area == "startup":
                    by = {v: ", ".join(s["is"] for s in seen.values() if s["now"] == v) or "none" for v in ("on", "off")}
                    seen["in short"] = f"These open at sign-in: {by['on']}. These don't: {by['off']}. There are no others."
                return seen
            seen = {k: {"now": v, "can be": w["choices"][area][k]} for k, v in w["settings"][area].items()}
            if area == "pointer":
                # The themes' own words, as their makers ship them.
                seen["theme"]["what they look like"] = {"Bibata-Modern-Classic": "Black and rounded edge Bibata cursors.",
                                                        "Bibata-Modern-Ice": "White and rounded edge Bibata cursors."}
            return seen
        if name == "apps_find":
            words = a["words"].lower().split()
            hit = [x for x in w["apps"] if any(t in (x["name"] + " " + x["about"]).lower() for t in words if len(t) > 2)]
            return hit or {"found": "nothing"}
        if name == "files_list":
            d = self.folder(a["folder"])
            d = next((k for k in w["files"] if k.lower() == d.lower()), None)
            if d is None:
                return {"problem": f"There is no folder called {a['folder']}.", "folders": sorted(w["files"])}
            return {"folder": d, "files": w["files"][d], "the date by a file": "when it was last changed", "all the files together": together(w["files"][d].values()), "folders inside": [k for k in w["files"] if k.startswith(d + "/")]}
        if name == "files_named":
            # Core's own look (Changes::named), never offered to the model.
            words = telling(a["words"])
            hit = {f"{d}/{n}": about for d, fs in w["files"].items() for n, about in fs.items() if set(telling(n.rsplit(".", 1)[0])) & set(words)}
            return hit if len(hit) <= 8 else {}
        if name == "notes_search":
            # By the words that say what it is about, as Core looks (tellingWords in src/agent/Loop.cpp).
            words = telling(re.sub(r"(\d)(st|nd|rd|th)\b", r"\1", a["words"].lower()))
            out = []
            for i, n in w["notes"].items():
                lines = [x for x in n["text"].split("\n") if any(t in x.lower() for t in words)]
                if lines:
                    out.append({"id": i, "title": n["title"], "line": max(lines, key=lambda x: (sum(t in x.lower() for t in words), x != n["title"]))[:100]})
            out.sort(key=lambda n: -sum(t in w["notes"][n["id"]]["text"].lower() for t in set(words)))
            return out or {"found": "nothing"}
        if name == "notes_read":
            return w["notes"].get(a["id"]) or {"problem": "There is no note with that id."}
        if name == "layouts_list":
            return [{"name": k, "apps": v} for k, v in w["layouts"].items()]
        raise KeyError(name)

    def checks(self, name, a):
        """What Core refuses before a change reaches a plan."""
        w = self.w
        if name == "settings_change":
            s = w["settings"][a["area"]]
            if a["name"] not in s:
                can = w["choices"].get(a["area"], {})
                owns = [n for n in s if a["value"] in can.get(n, [])]
                return f"{a['area']} has nothing called {a['name']}. It has: {', '.join(s)}." + (
                    f" {a['value']} is a value for {owns[0]}: call again with the name {owns[0]}." if len(owns) == 1 else "")
            ok = w["choices"].get(a["area"], {}).get(a["name"], ["on", "off"])
            about = self.read("settings_look", {"area": "pointer"})["theme"]["what they look like"] if a["name"] == "theme" else {}
            looks = " What their makers say of them, and of no other is it known how it looks:" + "".join(f" {k}: {v}" for k, v in about.items()) if about else ""
            if a["value"] not in ok:
                return f"{a['name']} can be: {', '.join(ok)}." + looks
            if s[a["name"]] == a["value"]:
                return f"{a['name']} is already {a['value']}." + looks
        if name == "repair_make" and "print" in a["repair"]:
            return "That repair needs the password, so the person makes it themselves: call helper_open with fix, about printing."
        if name == "repair_make" and not self.repair(a["repair"]):
            return "That repair doesn't fit what is wrong here. Call fault_look for the ones that do."
        if name == "history_put_back":
            c = next((c for c in w["history"] if c["id"] == a["id"]), None)
            if not c:
                return "There is no change with that id. Read core_history."
            if not c["can put back"]:
                return "That change has no way to be put back from here."
        if name == "files_move":
            d = self.folder(a["from"])
            if d not in w["files"]:
                return f"There is no folder called {a['from']}. Folders: {', '.join(sorted(w['files']))}."
            if not self.folder(a["to"]) or ".." in a["to"]:
                return "Say a folder to move them to."
            if not self.taken(d, a):
                return f"Nothing in {d} fits {a['match']}. Read files_list for the names."
            to, ending = self.folder(a["to"]), a["to"].rpartition(".")[2].lower()
            if "." in a["to"] and to not in w["files"] and any(n.lower().endswith("." + ending) for n in fnmatch.filter(w["files"][d], a["match"])):
                return f"There is no folder called {to}, and a file can't be given a new name here. If that is what was asked for, say that it can't be done."
        if name == "notes_create" and not a["text"].strip():
            return "The note has no words."
        if name == "notes_create" and a.get("folder", "").lower() not in FOLDERS:
            return f"Notes has no folder called {a['folder']}. Folders: Home, Travel, or none."
        if name == "layouts_open" and a["name"] not in w["layouts"]:
            return f"There is no layout called {a['name']}. Layouts: {', '.join(w['layouts'])}."
        return None

    def repair(self, name):
        """The area a repair is for and the repair, where it fits what is wrong."""
        for area, seen in self.w["faults"].items():
            for one in seen.get(FITS, []):
                if one["repair"] == name:
                    return area, one
        return None

    def taken(self, d, a):
        """What a move takes, without what it leaves."""
        buts = [b.strip().lower() for b in a.get("except", "").split(",") if b.strip()]
        fits = [m.strip() for m in a["match"].split(",") if m.strip()]
        return [n for n in sorted(self.w["files"][d]) if any(fnmatch.fnmatch(n, m) for m in fits) and not any(b in n.lower() or fnmatch.fnmatch(n.lower(), b) for b in buts)]

    def would(self, name, a):
        """What Core says of a change it could make, as src/agent/Changes.cpp does."""
        w = self.w
        if name == "settings_change":
            area, value, was = a["area"], a["value"], w["settings"][a["area"]][a["name"]]
            # "BreezeDark" is Breeze Dark, as the look's own files call it.
            called = lambda v: re.sub(r"(?<=[a-z])(?=[A-Z])|[-_]", " ", v)
            if area == "startup":
                app = w["labels"].get(a["name"], a["name"])
                title = f"{app} opens at sign-in" if value == "on" else f"{app} no longer opens at sign-in"
                return {"words": title, "so": title + "."}
            if area == "look":
                return {"words": f"Colours: {called(was)} to {called(value)}", "so": f"Your colours are {called(value)} now."}
            if area == "power":
                return {"words": f"Power: {was} to {value}", "so": f"Power is on {value} now."}
            if a["name"] == "size":
                return {"words": f"Pointer size: {was} to {value}", "so": f"Your pointer is size {value} now."}
            if a["name"] == "theme":
                theme = self.read("settings_look", {"area": "pointer"})["theme"]
                return {"words": f"Pointer: {called(was)} to {called(value)}", "so": f"Your pointer is {called(value)} now.",
                        "choices": {c: theme["what they look like"].get(c, "") for c in theme["can be"]}}
            return {}
        if name == "layouts_open":
            return {"so": f"Your {a['name']} layout is open."}
        if name == "helper_open":
            called = {"update": "Check for updates", "space": "Free up space", "install": "Install an app", "uninstall": "Remove an app", "tidy": "Tidy up Downloads",
                      "health": "Health check", "changes": "What changed", "restore": "Restore points", "fix": "Fix a problem"}.get(a["helper"], a["helper"])
            for_ = f", for {a['about']}" if a.get("about") and a["helper"] in ("install", "uninstall", "fix") else ""
            return {"words": f"Open {called}{for_}", "so": f"{called} is open, and nothing is done yet. You finish it there."}
        if name == "history_put_back":
            # Core turns the title round itself (Eyes::otherWay in src/agent/ThisComputer.cpp).
            return {"title": next(c["what"] for c in w["history"] if c["id"] == a["id"])}
        if name == "notes_create":
            return {"words": f"New note{' in ' + a['folder'] if a.get('folder') else ''}: “{a['text']}”", "so": "The note is saved."}
        if name == "repair_make":
            does = self.repair(a["repair"])[1]["does"]
            return {"words": does, "name": does.split(". ")[0]}
        if name != "files_move":
            return {}
        d, to = self.folder(a["from"]), self.folder(a["to"])
        names = self.taken(d, a)
        listed = ", ".join(names[:6]) + (f" and {len(names) - 6} more" if len(names) > 6 else "")
        return {"words": f"Move {f'{len(names)} files: ' if len(names) > 1 else ''}{listed}, from {d} to {to}{'' if to in self.w['files'] else ', a new folder'}", "so": f"{len(names)} files are in {to} now." if len(names) != 1 else f"{names[0]} is in {to} now.", "takes": [f"{d}/{n}" for n in names]}

    def do(self, name, a):
        f = self.fault(name, a)
        if f:
            return False, f["says"]
        w = self.w
        if name == "settings_change":
            w["settings"][a["area"]][a["name"]] = a["value"]
            return True, f"{a['name']} is now {a['value']}, read back."
        if name == "repair_make":
            fits = self.repair(a["repair"])
            if not fits:
                return False, "Nothing it mends is wrong any more, so it wasn't made."
            area = fits[0]
            w["repaired"].append(a["repair"])
            wrong = " ".join(w["faults"][area]["wrong"])
            if a["repair"] != w["faults"][area]["_helps"]:
                return True, f"It's done, but it didn't help. Still wrong: {wrong}"
            del w["faults"][area]
            return True, f"That worked. This was wrong and isn't now: {wrong}"
        if name == "history_put_back":
            w["put back"].append(a["id"])
            return True, "Put back, read back."
        if name == "files_move":
            d, to = self.folder(a["from"]), self.folder(a["to"])
            to = next((k for k in w["files"] if k.lower() == to.lower()), to)
            there = w["files"].setdefault(to, {})
            names = self.taken(d, a)
            moved = [n for n in names if n not in there]
            left = [n for n in names if n in there]
            for n in moved:
                there[n] = w["files"][d].pop(n)
            said = f"Moved {len(moved)} to {to}: {', '.join(moved) or 'none'}."
            if left:
                return False, said + f" Not moved, since {to} already has a file by that name: {', '.join(left)}."
            return True, said
        if name == "notes_create":
            w["made notes"].append({"text": a["text"], "folder": a.get("folder", "")})
            return True, "Saved."
        if name == "layouts_open":
            w["opened"].append("layout:" + a["name"])
            return True, "Opened."
        if name == "helper_open":
            w["opened"].append(a["helper"] + (":" + a["about"].lower() if a.get("about") and a["helper"] in ("install", "uninstall") else ""))
            return True, "The window is open. You finish it there; nothing has been done yet."
        raise KeyError(name)

    def make(self, steps):
        out, stopped = [], False
        for s in steps:
            if stopped:
                out.append({**s, "went": "not tried", "says": "An earlier step failed."})
                continue
            ok, says = self.do(s["tool"], s["args"])
            out.append({**s, "went": "done" if ok else "failed", "says": says})
            stopped = not ok
        return out
