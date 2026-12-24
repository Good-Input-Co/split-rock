#!/usr/bin/env python3
"""split-rock-bring on made-up systems: a Linux one with Shuffle, laid out as
CachyOS lays out its drive, and a Windows one. Everything happens in folders of
the test's own; no drive is opened."""
import base64
import gzip
import json
import os
import re
import shutil
import signal
import sqlite3
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

BRING = Path(__file__).resolve().parents[1] / "src" / "bring" / "split-rock-bring"
APPLETS = "plasma-org.kde.plasma.desktop-appletsrc"

OLD_APPLETS = """[Containments][1]
lastScreen=0
plugin=org.kde.desktopcontainment
wallpaperplugin=org.kde.image

[Containments][1][Wallpaper][org.kde.image][General]
Image=file:///home/test/Pictures/lake.jpg

[Containments][70]
plugin=co.goodinput.shuffle.bottomsurface

[Containments][70][Applets][71]
plugin=co.goodinput.tettegouche

[Containments][70][Applets][71][Configuration][General]
launcherPlacement=end
showNotesPill=false

[Containments][70][Applets][72]
plugin=co.goodinput.tettegouche

[Containments][70][Applets][72][Configuration][General]
ambientShows=media
launcherPlacement=none

[Containments][70][General]
iconSize=56
launchers=applications:here.desktop,applications:gone.desktop,file:///home/test/Documents

[Containments][80]
plugin=co.goodinput.shuffle.contextbar

[Containments][80][Applets][81]
plugin=co.goodinput.temperance

[Containments][80][Applets][81][General]
knownItems=old
showDate=true

[Containments][80][General]
clockSeconds=true

[Containments][90]
plugin=co.goodinput.shuffle.contextbar
"""
NEW_APPLETS = """[Containments][1]
lastScreen=0
plugin=org.kde.desktopcontainment
wallpaperplugin=org.kde.image

[Containments][23]
plugin=co.goodinput.shuffle.bottomsurface

[Containments][23][Applets][24]
plugin=co.goodinput.tettegouche

[Containments][23][Applets][24][Configuration][General]
launcherPlacement=end
showNotesPill=true

[Containments][23][Applets][25]
plugin=co.goodinput.tettegouche

[Containments][23][Applets][25][Configuration][General]
ambientShows=others
launcherPlacement=none

[Containments][23][General]
launchers=applications:here.desktop

[Containments][26]
plugin=co.goodinput.shuffle.contextbar

[Containments][26][Applets][27]
plugin=co.goodinput.temperance

[Containments][26][Applets][27][General]
knownItems=new
showDate=false
"""

# A real settings file, made with hivexsh: AppsUseLightTheme 1, and the
# wallpaper C:\Users\Pat\Pictures\Lake house.jpg.
HIVE = """
H4sIAAAAAAAC/+2aTWgTQRTHX2pjbdpqmgSp0sNqq16k9iheak2VqrENmn4ccjDGaXZNuht2NxYENUfBSw9eBCsFPXjssR5EL0IQhd7sUTxIBQ
+epHjo+t5+NImdQL0VfL/wdt7MvJn/zOwQmGFNUZgLhQDIvjxaW+p5+YFcCIMH+Qp4D/KzMIK/LEzBBCQxtcEEDfJQdP15KGM6BhfhEoxiTAoy
wOxV3mpnf/MqMAzDMAzDMAzD/B+otzTddaL1suAegPxlx3H04mlQTl14GpS96wBo82PH4wAY4pBPadVPj0q0utEGBwfT1yczk0Pjl6eprLblOF
YRgNqRdaL1030EtD+hC4doyGubANL8ARE31wdHMBfyBhGm+4lj5Ef6KF/dUS6JH2gRP+DHj8ChpnilHh/dUY6jc+O9sYZj9IwkvNjGspb9NsXu
o8ffMc394Lof5L3LMAzDMAzDMAzD/OP5P9p8/m/EO/8rTed/OpP6x3L4GZWf/2OSvg6g3TDm7IWcKYIyki2pIVDQySe2vkv1onW92V65nuw4TH
cJ17S8aVgoGowXY0lvEfs8+QkevpLoLTbo1Vro9Uv0OtBmNP22sWBt6wC2f/zt/hnZvKgu0BmOyXW6JTo012TFNIVuTwvT0gy9Pi8V+1z6deKB
bF5qg95yC73DEr39aBlVzAurrrOOfU18NPOyeVFdgONDFSsx744n0CWOo7X7fhdaGidk6LmSdk80va/z2DYz/KKyiflV9NcwvVvspbbVkN8Hpa
PlsjVliZRWUG13zLvcx6vx3e+rHlp/Q7dNo6Skc7ooYX7DHWcbbODYXn9+9ibYz7L3sBGTr08tvnN9KPRKw/4aE1bRNsrb63IT2zy/+vU9rcsa
+uvuunS6bTbj3vzIZnKlUjpXFqbf1wrGJeGc+yWPBQJMfGYhDTmw3ZS+6bGhguXCrUlhTRF9BVQwsJzaDMEdKEPBW78u/i9lGIZhGIZhmL3OHy
24zk0AMAAA
"""


GB = 1024 ** 3


def put(path, text="x", when=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if when:
        os.utime(path, (when, when))


def tree(folder):
    return {str(p.relative_to(folder)): (p.is_symlink(), p.read_bytes() if p.is_file() else None, p.lstat().st_mtime_ns)
            for p in sorted(folder.rglob("*"))}


class Bring(unittest.TestCase):
    def setUp(self):
        self.base = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.base, True)
        self.home, self.root, self.share = self.base / "new", self.base / "drive", self.base / "share"
        self.home.mkdir()
        self.old = self.root / "@home" / "test"
        self.old.mkdir(parents=True)
        (self.root / "@" / "home").mkdir(parents=True)
        put(self.root / "@/usr/lib/os-release", 'NAME="CachyOS Linux"\n')
        (self.root / "@/etc").mkdir()
        (self.root / "@/etc/os-release").symlink_to("../usr/lib/os-release")
        put(self.root / "@/etc/passwd", "root:x:0:0::/root:/bin/bash\ntest:x:1000:1000:Pat Test,,:/home/test:/bin/bash\n")
        put(self.root / "@/usr/share/applications/gone.desktop", "[Desktop Entry]\nName=Gone App\n")
        put(self.share / "applications/here.desktop", "[Desktop Entry]\nName=Here\n")

    def shuffle(self):
        setup = self.share / "shuffle/setup/shuffle-setup"
        put(setup, '#!/bin/sh\necho "$@" >> "$HOME/asked"\n')
        setup.chmod(0o755)

    def env(self):
        return {"HOME": str(self.home), "PATH": os.environ["PATH"], "XDG_DATA_DIRS": str(self.share),
                "SPLIT_ROCK_BRING_TEST": "1"}

    def bring(self, *arguments, fails=False):
        done = subprocess.run([str(BRING), *arguments], capture_output=True, text=True, env=self.env())
        self.assertEqual(done.returncode, 1 if fails else 0, done.stderr + done.stdout)
        return json.loads(done.stdout.strip().split("\n")[-1])

    def person(self):
        found = self.bring("look", str(self.root))["people"]
        self.assertEqual(len(found), 1)
        return found[0]

    def ids(self, person):
        return [i["id"] for i in person["items"]]

    # ---- finding

    def test_finds_the_person_and_their_things(self):
        put(self.old / "Documents/a.txt")
        put(self.old / "Projects/b.txt")
        put(self.old / ".cache/c")
        put(self.old / ".local/share/Trash/files/d")
        person = self.person()
        self.assertEqual((person["name"], person["system"], person["kind"]), ("Pat Test", "CachyOS", "linux"))
        self.assertEqual(self.ids(person), ["documents", "folder/Projects"])

    def test_folders_in_another_language_go_to_theirs_here(self):
        put(self.old / ".config/user-dirs.dirs", 'XDG_DOCUMENTS_DIR="$HOME/Dokumente"\nXDG_MUSIC_DIR="$HOME/../../etc"\n')
        put(self.old / "Dokumente/a.txt")
        put(self.home / ".config/user-dirs.dirs", 'XDG_DOCUMENTS_DIR="$HOME/Papers"\n')
        self.assertEqual(self.ids(self.person()), ["documents"])
        self.bring("copy", str(self.root), "test")
        self.assertTrue((self.home / "Papers/a.txt").is_file())

    def test_windows(self):
        shutil.rmtree(self.root)
        user = self.root / "Users/Pat"
        (self.root / "Windows").mkdir(parents=True)
        put(user / "documents/cv.docx")
        put(user / "Documents2/desktop.ini")
        put(user / "OneDrive/Documents/plan.docx")
        put(user / "OneDrive/Trips/map.txt")
        put(user / "AppData/Local/secret")
        with open(user / "documents/online.docx", "wb") as file:
            file.truncate(100000)
        put(self.root / "Users/Public/Documents/no.txt")
        person = self.person()
        self.assertEqual(self.ids(person), ["documents", "documents-onedrive", "onedrive/Trips"])
        self.assertEqual(person["items"][0]["online"], 1)
        self.assertEqual(person["setup"], [])
        done = self.bring("copy", str(self.root), "Pat")
        self.assertEqual((done["copied"], done["left"]), (3, 1))
        self.assertIn("online.docx", Path(done["list"]).read_text())
        self.assertFalse((self.home / "Documents/online.docx").exists())
        self.assertEqual((self.home / "Documents/cv.docx").stat().st_mode & 0o777, 0o644)

    # ---- copying

    def test_never_replaces_and_leaves_the_old_system_alone(self):
        put(self.old / "Documents/same.txt", "one", 1000)
        put(self.old / "Documents/differs.txt", "old words", 1000)
        put(self.old / "Documents/deep/new.sh", "run", 1000)
        (self.old / "Documents/deep/new.sh").chmod(0o4755)
        put(self.home / "Documents/same.txt", "one", 5000)
        put(self.home / "Documents/differs.txt", "mine", 5000)
        before = tree(self.root)
        done = self.bring("copy", str(self.root), "test")
        self.assertEqual((done["result"], done["copied"], done["already"], done["beside"]), ("done", 2, 1, 1))
        here = self.home / "Documents"
        self.assertEqual((here / "differs.txt").read_text(), "mine")
        self.assertEqual((here / "differs (from CachyOS).txt").read_text(), "old words")
        self.assertEqual((here / "deep/new.sh").stat().st_mode & 0o7777, 0o755)
        self.assertEqual((here / "deep/new.sh").stat().st_mtime, 1000)
        self.assertEqual(tree(self.root), before)
        again = self.bring("copy", str(self.root), "test")
        self.assertEqual((again["copied"], again["already"]), (0, 3))

    def test_links_never_lead_out(self):
        put(self.root / "outside.txt", "secret")
        put(self.old / "Documents/a.txt")
        (self.old / "Documents/in").symlink_to("a.txt")
        (self.old / "Documents/out").symlink_to("../../../outside.txt")
        (self.old / "Documents/far").symlink_to("/etc/passwd")
        (self.old / "Pictures").symlink_to("/etc")
        self.assertEqual(self.ids(self.person()), ["documents"])
        done = self.bring("copy", str(self.root), "test")
        self.assertEqual(done["left"], 2)
        self.assertEqual(os.readlink(self.home / "Documents/in"), "a.txt")
        self.assertFalse(os.path.lexists(self.home / "Documents/out"))
        self.assertFalse(os.path.lexists(self.home / "Documents/far"))

    def test_a_git_project_is_never_mixed_with_another(self):
        put(self.old / "Projects/app/.git/HEAD", "old")
        put(self.old / "Projects/app/src/a.c", "old")
        put(self.home / "Projects/app/.git/HEAD", "new")
        self.bring("copy", str(self.root), "test")
        self.assertEqual((self.home / "Projects/app/.git/HEAD").read_text(), "new")
        self.assertFalse((self.home / "Projects/app/src").exists())
        beside = self.home / "Projects/app (from CachyOS)"
        self.assertEqual((beside / "src/a.c").read_text(), "old")
        self.bring("copy", str(self.root), "test")
        self.assertEqual(sorted(p.name for p in (self.home / "Projects").iterdir()), ["app", "app (from CachyOS)"])

    def test_stopping_leaves_nothing_half_made_and_carries_on(self):
        for n in range(6):
            path = self.old / "Videos/{}.bin".format(n)
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(os.urandom(60 * 1024 * 1024))
        work = subprocess.Popen([str(BRING), "copy", str(self.root), "test"], stdout=subprocess.PIPE, text=True, env=self.env())
        work.stdout.readline()
        work.send_signal(signal.SIGTERM)
        last = json.loads(work.communicate()[0].strip().split("\n")[-1])
        self.assertEqual(last["result"], "stopped")
        self.assertFalse([p for p in self.home.rglob("*part")])
        for path in (self.home / "Videos").glob("*.bin"):
            self.assertEqual(path.read_bytes(), (self.old / "Videos" / path.name).read_bytes())
        self.assertEqual(self.bring("copy", str(self.root), "test")["result"], "done")
        self.assertEqual(len(list((self.home / "Videos").iterdir())), 6)

    def test_a_browser_comes_only_where_it_is_unused(self):
        put(self.old / ".mozilla/firefox/profiles.ini")
        self.assertFalse(next(i for i in self.person()["items"] if i["id"] == "app/firefox")["taken"])
        self.bring("copy", str(self.root), "test")
        self.assertFalse((self.home / ".mozilla").exists())
        self.bring("copy", str(self.root), "test", "app/firefox")
        self.assertTrue((self.home / ".mozilla/firefox/profiles.ini").is_file())
        self.assertIn("already been used", self.bring("copy", str(self.root), "test", "app/firefox", fails=True)["refused"])

    def test_undo_keeps_what_was_worked_on(self):
        put(self.old / "Documents/a.txt")
        put(self.old / "Documents/b.txt")
        put(self.home / "Documents/mine.txt")
        done = self.bring("copy", str(self.root), "test")
        put(self.home / "Documents/b.txt", "worked on")
        self.assertEqual(self.bring("brought")["brought"], [
            {"id": done["id"], "kind": "files", "system": "CachyOS", "items": ["Documents"], "waiting": False}])
        undone = self.bring("undo", done["id"])
        self.assertEqual((undone["trashed"], undone["kept"]), (1, 1))
        self.assertEqual(self.bring("brought")["brought"], [])
        self.assertEqual(sorted(p.name for p in (self.home / "Documents").iterdir()), ["b.txt", "mine.txt"])

    # ---- the setup

    def old_setup(self):
        self.shuffle()
        config = self.old / ".config"
        put(self.old / "Pictures/lake.jpg", "picture")
        put(config / APPLETS, OLD_APPLETS)
        put(config / "kaduncerc", "[Spread]\nGap=24\n")
        put(config / "shufflekeyboardrc", "[General]\nkeyRowHeight=60\nprecisionRestoreToken=secret-token\n")
        put(config / "kwinrc", "[Desktops]\nId_1=a\nId_2=b\nName_1=Home\nName_2=Games\nNumber=2\n\n[Xwayland]\nScale=2\n")
        put(config / "split-rock-corerc", "[Layout%201]\nName=Writing\nGroups=[]\n\n[Core]\nSeen=1\n")
        put(config / "kglobalshortcutsrc", "[kwin]\nExpose=Meta+W,Ctrl+F9,Old words\nSame=Meta+Q,Meta+Q,Same\nNotHere=F1,none,Not here\n\n"
            "[services][here.desktop]\n_launch=Meta+H\n\n[services][gone.desktop]\n_launch=Meta+G\n")
        put(self.old / ".local/state/shuffle/appearance/choices.json", json.dumps(
            {"look": "dark", "tint": {"primary": "#3E2E55", "strength": 60, "highlight": "#0A7065"}, "windows": "on; rm"}))
        new = self.home / ".config"
        put(new / APPLETS, NEW_APPLETS)
        put(new / "kwinrc", "[Desktops]\nId_1=z\nName_1=Home\nNumber=1\nRows=1\n\n[Xwayland]\nScale=1\n")
        put(new / "split-rock-corerc", "[Layout%201]\nName=Mine\n")
        put(new / "kglobalshortcutsrc", "[kwin]\nExpose=Ctrl+F9,Ctrl+F9,New words\nSame=Meta+Q,Meta+Q,Same\n")

    def read(self, file):
        return (self.home / ".config" / file).read_text()

    def test_setup_waits_for_the_sign_in_then_is_in_place(self):
        self.old_setup()
        person = self.person()
        self.assertEqual([p["id"] for p in person["setup"]],
                         ["look", "wallpaper", "dock", "cards", "layouts", "workspaces", "status", "keys", "keyboard"])
        self.assertEqual(person["missing"], [{"id": "gone.desktop", "name": "Gone App"}])
        before = {p.name: p.read_text() for p in (self.home / ".config").iterdir() if p.is_file()}
        done = self.bring("setup", str(self.root), "test")
        self.assertEqual({n: self.read(n) for n in before}, before)
        self.assertEqual((self.home / "asked").read_text(), "look dark\ntint #3E2E55 60 #0A7065\n")
        # The old drive can be gone by then.
        shutil.rmtree(self.root)
        script = self.home / ".config/plasma-workspace/env/split-rock-bring.sh"
        subprocess.run(["sh", "-c", ". " + str(script)], env=self.env(), check=True)
        self.assertFalse(script.exists())

        applets = self.read(APPLETS)
        dock = applets.split("[Containments][23][General]\n")[1].split("\n\n")[0]
        self.assertIn("iconSize=56", dock)
        self.assertIn("launchers=applications:here.desktop,file://{}/Documents".format(self.home), dock)
        self.assertNotIn("gone.desktop", applets)
        self.assertIn("[Containments][23][Applets][24][Configuration][General]\nlauncherPlacement=end\nshowNotesPill=false", applets)
        self.assertIn("ambientShows=media\nlauncherPlacement=none", applets)
        self.assertIn("knownItems=new\nshowDate=true", applets)
        self.assertIn("clockSeconds=true", applets)
        self.assertNotIn("[70]", applets)
        self.assertIn("Image=file://{}/.local/share/wallpapers/lake.jpg".format(self.home), applets)
        self.assertEqual((self.home / ".local/share/wallpapers/lake.jpg").read_text(), "picture")
        self.assertIn("Gap=24", self.read("kaduncerc"))
        self.assertNotIn("token", self.read("shufflekeyboardrc").lower())
        self.assertIn("Name_2=Games", self.read("kwinrc"))
        self.assertIn("[Xwayland]\nScale=1", self.read("kwinrc"))
        layouts = self.read("split-rock-corerc")
        self.assertIn("[Layout%201]\nName=Mine", layouts)
        self.assertIn("[Layout%202]\nName=Writing", layouts)
        self.assertNotIn("Seen", layouts)
        keys = self.read("kglobalshortcutsrc")
        self.assertIn("Expose=Meta+W,Ctrl+F9,New words", keys)
        self.assertIn("[services][here.desktop]\n_launch=Meta+H", keys)
        self.assertNotIn("Meta+G", keys)
        self.assertNotIn("NotHere", keys)

        # Undo, at the next sign-in, keeps what the person changed since.
        (self.home / ".config/kaduncerc").write_text("[Spread]\nGap=30\n")
        self.assertEqual(self.bring("undo", done["id"])["result"], "waiting")
        self.bring("apply")
        self.assertIn("Gap=30", self.read("kaduncerc"))
        for name in before:
            self.assertEqual(sorted(filter(None, self.read(name).split("\n"))),
                             sorted(filter(None, before[name].split("\n"))), name)

    def test_a_setup_that_fails_is_put_back(self):
        self.old_setup()
        done = self.bring("setup", str(self.root), "test")
        record = self.home / ".local/share/split-rock/bring" / done["id"]
        plan = json.loads((record / "plan.json").read_text())
        plan["layouts"] = 7
        (record / "plan.json").write_text(json.dumps(plan))
        before = self.read("kwinrc")
        self.assertEqual(self.bring("apply")["applied"][0]["ok"], False)
        self.assertEqual(self.read("kwinrc"), before)
        self.assertFalse((self.home / ".config/kaduncerc").exists())
        self.assertEqual(self.bring("apply")["applied"], [])

    def test_undo_before_the_sign_in(self):
        self.old_setup()
        done = self.bring("setup", str(self.root), "test", "cards")
        self.assertIn("already waiting", self.bring("setup", str(self.root), "test", fails=True)["refused"])
        self.assertEqual(self.bring("undo", done["id"])["result"], "undone")
        self.assertEqual(self.bring("apply")["applied"], [])
        self.assertFalse((self.home / ".config/kaduncerc").exists())

    # ---- a Windows desktop

    def windows(self):
        self.shuffle()
        shutil.rmtree(self.root)
        user = self.root / "Users/Pat"
        roaming, local = user / "AppData/Roaming", user / "AppData/Local"
        (self.root / "Windows").mkdir(parents=True)
        (user / "AppData").mkdir(parents=True)
        (user / "NTUSER.DAT").write_bytes(gzip.decompress(base64.b64decode(HIVE)))
        put(roaming / "Microsoft/Windows/Themes/TranscodedWallpaper", "\x7f picture")
        bar = roaming / "Microsoft/Internet Explorer/Quick Launch/User Pinned/TaskBar"
        starts = self.root / "ProgramData/Microsoft/Windows/Start Menu/Programs"
        for name in ("Google Chrome", "Photos", "Word"):
            put(bar / (name + ".lnk"))
        for name in ("Google Chrome", "Adobe Photoshop 2026", "Paint 3D", "Games/Valorant", "Uninstall Zoom"):
            put(starts / (name + ".lnk"))
        put(local / "Packages/SpotifyAB.SpotifyMusic_zpdnekdrzrea0/x")
        put(local / "Packages/Microsoft.WindowsCalculator_8wekyb3d8bbwe/x")
        put(local / "Microsoft/Windows/Fonts/Hand.ttf", "font")
        put(local / "Google/Chrome/User Data/Default/Bookmarks", json.dumps({"roots": {"bookmark_bar": {"children": [
            {"type": "folder", "name": "Food & drink", "children": [
                {"type": "url", "name": "Pie <best>", "url": "https://pie.example/?a=1&b=2"}]}]}, "other": {}}}), 1000)
        put(local / "Google/Chrome/User Data/Default/Login Data", "locked")
        plum = local / "Packages/Microsoft.MicrosoftStickyNotes_8wekyb3d8bbwe/LocalState/plum.sqlite"
        plum.parent.mkdir(parents=True)
        with sqlite3.connect(plum) as base:
            base.execute("CREATE TABLE Note (Text TEXT, Id TEXT)")
            base.execute("INSERT INTO Note VALUES (?, 'a')", (
                "\\id=0f0e0d0c-1111-2222-3333-444455556666 \\b Milk\\b0\n\\id=0f0e0d0c-1111-2222-3333-444455556667 and eggs",))
        places = roaming / "Mozilla/Firefox/Profiles/ab.default/places.sqlite"
        places.parent.mkdir(parents=True)
        with sqlite3.connect(places) as base:
            base.execute("CREATE TABLE moz_places (id INTEGER, url TEXT)")
            base.execute("CREATE TABLE moz_bookmarks (id INTEGER, type INTEGER, fk INTEGER, parent INTEGER, position INTEGER, title TEXT)")
            base.executemany("INSERT INTO moz_places VALUES (?, ?)", [(1, "https://bank.example"), (2, "place:sort=8")])
            base.executemany("INSERT INTO moz_bookmarks VALUES (?, ?, ?, ?, ?, ?)", [
                (2, 2, None, 1, 0, "menu"), (3, 2, None, 1, 1, "toolbar"), (4, 2, None, 1, 2, "tags"),
                (7, 2, None, 3, 0, "Money"), (8, 1, 1, 7, 0, "Bank"), (9, 1, 2, 3, 1, "Most visited"), (10, 1, 1, 4, 0, "tag")])
        put(self.share / "applications/google-chrome.desktop")
        put(self.share / "applications/org.kde.gwenview.desktop")
        put(self.home / ".config" / APPLETS, NEW_APPLETS)
        put(self.home / ".config/shuffledockrc", "[Pins]\nlaunchers=applications:here.desktop\n")
        put(self.home / "Documents/here.txt")
        return user

    def test_what_a_windows_pc_holds(self):
        self.windows()
        before = tree(self.root)
        person = self.person()
        self.assertEqual(self.ids(person), ["fonts", "bookmarks/chrome", "bookmarks/firefox", "notes"])
        self.assertEqual([p["id"] for p in person["setup"]], ["look", "wallpaper", "dock"])
        self.assertEqual(person["missing"], [{"id": "word", "name": "Word"}])
        found = {p["id"]: p for p in person["programs"]}
        self.assertEqual(sorted(found), ["chrome", "photos", "photoshop", "spotify", "valorant", "word"])
        self.assertEqual((found["chrome"]["pinned"], found["chrome"]["instead"]["app"]), (True, "google-chrome.desktop"))
        self.assertEqual(found["photoshop"]["instead"]["name"], "Krita")
        self.assertIsNone(found["valorant"]["instead"])
        self.assertEqual(tree(self.root), before)

    def test_bookmarks_and_sticky_notes_become_files(self):
        self.windows()
        done = self.bring("copy", str(self.root), "Pat")
        self.assertEqual(done["copied"], 4)
        page = (self.home / "Documents/Bookmarks from Chrome.html").read_text()
        self.assertIn("<H3>Food &amp; drink</H3>", page)
        self.assertIn('<A HREF="https://pie.example/?a=1&amp;b=2">Pie &lt;best&gt;</A>', page)
        fox = (self.home / "Documents/Bookmarks from Firefox.html").read_text()
        self.assertEqual((fox.count("bank.example"), fox.count("place:")), (1, 0))
        self.assertEqual((self.home / "Documents/Gooseberry/Sticky Notes/Sticky note 1.md").read_text(), "Milk\nand eggs\n")
        self.assertTrue((self.home / ".local/share/fonts/From Windows/Hand.ttf").is_file())
        again = self.bring("copy", str(self.root), "Pat")
        self.assertEqual((again["copied"], again["already"]), (0, 4))
        self.bring("undo", done["id"])
        self.assertEqual([p.name for p in (self.home / "Documents").iterdir()], ["here.txt"])

    def test_the_windows_look_picture_and_taskbar(self):
        self.windows()
        before = {n: self.read(n) for n in (APPLETS, "shuffledockrc")}
        done = self.bring("setup", str(self.root), "Pat")
        self.assertEqual((self.home / "asked").read_text(), "look light\n")
        self.bring("apply")
        applets = self.read(APPLETS)
        kept = "applications:here.desktop,applications:google-chrome.desktop,applications:org.kde.gwenview.desktop"
        self.assertIn("launchers=" + kept, applets)
        self.assertIn("launchers=" + kept, self.read("shuffledockrc"))
        self.assertIn("Image=file://{}/.local/share/wallpapers/Lake house.jpg".format(self.home), applets)
        self.bring("undo", done["id"])
        self.bring("apply")
        for name, text in before.items():
            self.assertEqual(sorted(filter(None, self.read(name).split("\n"))), sorted(filter(None, text.split("\n"))))

    def test_a_damaged_windows_only_says_less(self):
        user = self.windows()
        whole = (user / "NTUSER.DAT").read_bytes()
        for damaged in (b"", b"regf", whole[:4200], whole[:4100] + b"\xff" * (len(whole) - 4100),
                        whole.replace(b"nk", b"zz"), whole[:36] + b"\xf0\xff\xff\xff" + whole[40:]):
            (user / "NTUSER.DAT").write_bytes(damaged)
            self.assertEqual([p["id"] for p in self.person()["setup"]], ["dock"])
        (user / "AppData/Local/Google/Chrome/User Data/Default/Bookmarks").write_text('{"roots": [1]}')
        (user / "AppData/Roaming/Mozilla/Firefox/Profiles/ab.default/places.sqlite").write_text("not one")
        self.assertEqual(self.ids(self.person()), ["fonts", "notes"])

    def test_without_shuffle_only_what_any_desktop_has(self):
        self.old_setup()
        shutil.rmtree(self.share / "shuffle")
        self.assertEqual([p["id"] for p in self.person()["setup"]],
                         ["wallpaper", "workspaces", "keys", "keyboard"])


class Drives(unittest.TestCase):
    """Opening a drive, with stand-ins for lsblk and udisksctl."""

    def setUp(self):
        self.base = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.base, True)
        (self.base / "bin").mkdir()
        self.disks = {"blockdevices": [{"path": "/dev/n", "type": "disk", "children": [
            {"path": "/dev/n1", "fstype": "vfat", "size": 1},
            {"path": "/dev/n3", "fstype": "ntfs", "size": 300 * GB, "label": "Windows", "mountpoints": [None]},
            {"path": "/dev/n4", "fstype": "ntfs", "size": GB, "label": "Recovery", "mountpoints": [None]},
            {"path": "/dev/n8", "fstype": "btrfs", "size": 300 * GB, "mountpoints": ["/home", "/"]},
            {"path": "/dev/n10", "fstype": "crypto_LUKS", "size": 300 * GB, "mountpoints": [None]}]}]}
        self.write()
        self.tool("lsblk", 'cat "{}/disks.json"'.format(self.base))
        self.tool("udevadm", "true")
        self.tool("udisksctl", """echo "$@" >> "{0}/asked"
case "$1" in
unlock) [ "$(cat)" = right ] || exit 1; cp "{0}/unlocked.json" "{0}/disks.json" ;;
mount) cp "{0}/mounted.json" "{0}/disks.json" ;;
esac""".format(self.base))
        for name, where in (("unlocked", None), ("mounted", "/run/media/test/old")):
            disks = json.loads(json.dumps(self.disks))
            disks["blockdevices"][0]["children"][4]["children"] = [
                {"path": "/dev/mapper/luks", "fstype": "btrfs", "mountpoints": [where]}]
            (self.base / (name + ".json")).write_text(json.dumps(disks))

    def write(self):
        (self.base / "disks.json").write_text(json.dumps(self.disks))

    def tool(self, name, body):
        put(self.base / "bin" / name, "#!/bin/sh\n" + body + "\n")
        (self.base / "bin" / name).chmod(0o755)

    def bring(self, *arguments, text=""):
        env = {"HOME": str(self.base), "PATH": "{}/bin:{}".format(self.base, os.environ["PATH"]),
               "XDG_RUNTIME_DIR": str(self.base), "SPLIT_ROCK_BRING_TEST": "1"}
        done = subprocess.run([str(BRING), *arguments], input=text, capture_output=True, text=True, env=env)
        return json.loads(done.stdout.strip().split("\n")[-1])

    def test_offers_other_systems_not_this_one(self):
        self.assertEqual([(d["device"], d["locked"]) for d in self.bring("drives")["drives"]],
                         [("/dev/n3", False), ("/dev/n10", True)])
        self.assertIn("refused", self.bring("open", "/dev/n8"))

    def test_opens_a_locked_drive_read_only_and_locks_it_again(self):
        self.assertIn("didn't open", self.bring("open", "/dev/n10", text="wrong\n")["refused"])
        self.assertEqual(self.bring("open", "/dev/n10", text="right\n")["folder"], "/run/media/test/old")
        # Cut short before it was closed: the same drive again, still ours.
        self.assertEqual(self.bring("open", "/dev/n10"), {"folder": "/run/media/test/old"})
        self.assertEqual(self.bring("close", "/dev/n10"), {"closed": True})
        asked = (self.base / "asked").read_text()
        self.assertIn("mount -b /dev/mapper/luks -o ro,subvolid=5", asked)
        self.assertNotIn("right", asked)
        self.assertTrue(asked.endswith("unmount -b /dev/mapper/luks\nlock -b /dev/n10\n"))
        for line in asked.split("\n"):
            if line.startswith("unlock"):
                self.assertIn("--read-only", line)


if __name__ == "__main__":
    unittest.main()
