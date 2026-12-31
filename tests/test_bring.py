#!/usr/bin/env python3
"""split-rock-bring on made-up systems: a Linux one with Shuffle, laid out as
CachyOS lays out its drive, and a Windows one. Everything happens in folders of
the test's own; no drive is opened."""
import base64
import contextlib
import errno
import gzip
import io
import json
import os
import re
import runpy
import shutil
import signal
import sqlite3
import subprocess
import sys
import tempfile
import time
import types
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

# The same with Documents kept in D:\Documents, Pictures on another computer,
# the desktop in OneDrive and Music where it always is.
HIVE_MOVED = """
H4sIAAAAAAACA+2bPUwUQRTH36KIgOh5EIPGYo8PtTBqaSxE5COgIBfAj4LC81i49Zbdze4e+BH1
ShMbEi0wUUOihaWNCRZGGhNiNKHTklgYTCysjLHwfG/29nbPGww2RuP7kdl5O/PmvZnZheQ/WRxt
cqJKAaCycnP5fsOjVwqaUA0+ZKtkHPLtMejAnzE4DaegC2sPHNAhDVlhT4GNdTf0QC90os8AjALz
t/Li8uFvvAsMwzAMwzAMwzD/B5kLuimMWNgWnAOQPV8oFMzsflD3Hr8btC3WAFQVffsaAdClQDbV
+WK9S5JrC5a2trbk8NDo0IG+/jPUtvS9UHCzADSOSj2W3QqdNWy8QwcOMcUf2wSU8xPUibtm2Il3
ij+JajqfSJBd10z3+Yp2iX/rGv6tRf8O2Fbmr4b+sYp2nJ3w9+daHadrXZPvG21bM26Z7wa6/OxT
Hgf3fSu/uwzDMAzDMAzDMMxv6v9Yuf6P4ut/tUz/kyYtynL4HJPr/7gk1mYsI9aEN5NytKCN0hoZ
BVQ00k3fP0rzxcJ857bL88nkcC2WQT3tWC4mDeaLvpRvFmPueQM3HkvyzUbyLa2Rb7ckXw2Ws7o5
bs24pTyA4299uHZQti7qC85R8qo8j+yx0Fq7co6jmd4ZzXF1ywzXlcGY97+0X5eti/qCdc3H5fl2
SPJtwjKa0aY0N3xe7zDWqddOWrYu6gsoFKGOJ3H/jCfIS7Rg2Vi06ewniQuyzJShX9HKntcxHDt6
6GHuK94voL2M9XR2O43NK8UYVHfatnva1Qb0yYwn5rzO93ihcf3vVQPtv2V6jmWoyZSpGXi/KuZZ
Bas4t2dv7z0P3mfZc1iNy/dnqbFyf8j1ROT96tbcrGfZpX05j2MenHz/kvZlGe13Yl9qxZivjf76
qJxNGUYyZWtOMdYT9OuCI+JLHhc0cPA6BklIgSdq+qbHgxy2a6JnAHuyaKuQAQvbacwBuAg2TPr7
V89/SxmGYRiGYRjmn9D/6u/p/6iOhIRcN7Wtof97LtmG5ZRkSEk3qTiHp7dtJdCVczK9plbqJtJ9
sUSlbiIdezSioVATOupIRjMMtdcyxlFllp8HzGHsunz8Ks1nH8azsSxi2dfi+/m6ajPQdw3JRKir
Ar0a5F1Bv26hq7pRJ6VRKU2hUjJRS7mROPVC985F4gxeVpN62ss5Wug3hlFM1F2kv2yhuzwsoU4L
8k1na8RaVxL+eYIS0YkL2N+OGm8EemAYxw3DEPRCP+q5HmjHSEOYQcO50n9xTKNF8ybFlxW57NJ+
B+vfQ2tuCfPgvAdzrp4O/JZ/qSsHhXIkbRmQb+DfQYZhGIZhGIZhmD/BD/GtwokAQAAA
"""
# The same, with OneDrive keeping Dokumente and Eigene Bilder on a German's PC.
HIVE_GERMAN = (
    "H4sIAAAAAAAC/+2bTWwbRRTHn9uGfBFwnQgF1MMmTUsOqLi3igNtEztKIWmsJP04+IBxtrHZze5qd53yIcBHJC6V4BAkiiLBgWMvSOGA6AUpQiDlRo8RBxQk"
    "DpxQxaHm/2a9Xrseo4ZDBeL9oud5O/Nm3szsJtJ/1vHN9RtHU0Rs+x/s3R754vsUXOqjCPYNdi5EfpHO46dIV+gyzaIMyacqlclS/gZ5KHOUpzm6iJgFWiXh"
    "38q3g+f+lF0QBEEQBEEQBEH4f1B5veooJ53UxecA7G83Gg3HeoGM52c+ievu9hMdacbOjxIhpME+l/Vm+Zwm15OwqampwvLS6tKZ+UtXuW73QaMRWETcj20Y"
    "diLFZw3HPuYDh3Qq6jtGnPM3GlJX4/QsrlLRJPr4fGKC/aFxvq531WviT/aIP9mMP09Pd8QbSXy6qx6zU/HRXPsy/Dk0FsW21/UctyP2KH88HNM5Dvb9KXl2"
    "BUEQBEEQBEEQhEPq/3Sn/m8n0v9Gh/5nTdqU5fR7Wq//M5qxBmAr7o3wZsk34zpOa1dSZMApjz34VZsvneS7flyfTyeHB2GL1bLvBkgazxexnO8Wxjz9I73/"
    "pSbfrbZ8uz3yndDk64ddqzpr7s2glYfQ/8Nf3n1Rty5ui89R6oY+j+628Fpna75vOuFV0w+qrpOsq4Ixb/9x6j3durgtXtd2Rp/vGU2+J2CrFXPDDJL7dQ9j"
    "Xf7BL+vWxW0xjSbccCcTnfHEeZlJ2LGmz2c/BSzIdUp29W2z435dQN/V7Oe1+7jegb+HctM6zn3rqeYYXF70vOBKYC5U1yuhmvMjPsc7o4/+XI3w/rtO6Lu2"
    "USg5po3rAzXPI3SAuX3906ffxM+z7j4cZPT7szvavT8c+krb85UzAyt0vda+vIY+n73683e8L3vw76l9GVR97o9G62O7VrLtQskz/eZYdxA3Sy+pb/IEZJKP"
    "zyIVqEShKvk7PSHVUG+qlgW0WPANqpCLeu5zht4gj9aj/RuWv6WCIAiCIAiC8J/Q/8bh9H+7jqQJvW6a6qH/8296tuu3ZEhLNxmYw1cfealYV27p9JrRrZv4"
    "ZbmR7dZNrGPn2zQUNKFvrFRM2zbmXHsNKrPzPGALYw/VM+/wG/5prMmD3YVNT0Zx07BNa4D4ew2FiURXxXo1zstTzCldlYNOKkMpbUApOdBSQds4w0r3brWN"
    "s/iWUaiWw5pvJnFF/DjQXay/PKW7Qlii0+J8m1Y/vYxyfyI6T0i16UTeg1PQeCuUp2X0W6YlmqNL0HN51Bdx5WB+OfVfHJvweN6s+CyVy2vtd7z+07zmySQP"
    "5r1YC6rlOC7L2rinrlxUypG1ZUx9RH4HBUEQBEEQBEEQHpv+z/bW/6yPs2jfho2fjd8vDtAM2q5nEx34sA7eQdxhdacL1Zno5ejNbZRvWOnY3Wxvvfz37zO7"
    "s+XhratM/E5zBlc2ral+Efsqb6Srz53t1tX/ZH06XV2X7/ELgiAIgiAIgiAIj4G/AJBCKWwAUAAA")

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

    def git(self, place, *words):
        done = subprocess.run(["git", "-c", "user.name=x", "-c", "user.email=x@x", "-c", "init.defaultBranch=main", *words],
                              cwd=place, capture_output=True, text=True, env=dict(os.environ, HOME=str(self.home)))
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout + done.stderr

    def test_a_project_worked_on_here_keeps_its_history(self):
        old, here = self.old / "Projects/app", self.home / "Projects/app"
        put(old / "f", "1")
        self.git(old, "init", "-q")
        self.git(old, "add", "f")
        self.git(old, "commit", "-qm", "one")
        self.bring("copy", str(self.root), "test")
        # Only looked at here: nothing to say, and nothing beside.
        os.utime(here / "f", (5, 5))
        self.git(here, "status")
        again = self.bring("copy", str(self.root), "test")
        self.assertEqual((again["beside"], again["left"]), (0, 0))
        for tidied in (False, True):
            put(here / "f", "2 " + str(tidied))
            self.git(here, "commit", "-qam", "two")
            if tidied:
                # Its branches are in one file now, and an old one put back
                # by itself would take the branch back in time.
                self.git(here, "gc", "-q")
            log = self.git(here, "log", "--oneline", "--all")
            again = self.bring("copy", str(self.root), "test")
            self.assertEqual((again["result"], again["left"]), ("done", 1))
            self.assertIn("work of its own", Path(again["list"]).read_text())
            self.assertFalse([p for p in (here / ".git").rglob("*from CachyOS*")])
            self.assertEqual(self.git(here, "log", "--oneline", "--all"), log)
            self.assertNotIn("bad", self.git(here, "fsck"))
            self.assertEqual((here / "f").read_text(), "2 " + str(tidied))

    def test_a_project_cut_short_carries_on_with_its_history(self):
        old, here = self.old / "Projects/app", self.home / "Projects/app"
        put(old / "f", "1")
        self.git(old, "init", "-q")
        self.git(old, "add", "f")
        self.git(old, "commit", "-qm", "one")
        self.bring("copy", str(self.root), "test")
        (here / ".git/refs/heads/main").unlink()
        shutil.rmtree(here / ".git/objects")
        done = self.bring("copy", str(self.root), "test")
        self.assertEqual((done["beside"], done["left"]), (0, 0))
        self.assertEqual(self.git(here, "log", "--oneline", "--all"), self.git(old, "log", "--oneline", "--all"))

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
        # Its record says whether it came over whole, which Core reads.
        whole = lambda ident: json.loads((self.home / ".local/share/split-rock/bring" / ident / "about.json").read_text())["whole"]
        self.assertFalse(whole(last["id"]))
        self.assertFalse([p for p in self.home.rglob("*part")])
        for path in (self.home / "Videos").glob("*.bin"):
            self.assertEqual(path.read_bytes(), (self.old / "Videos" / path.name).read_bytes())
        again = self.bring("copy", str(self.root), "test")
        self.assertEqual(again["result"], "done")
        self.assertTrue(whole(again["id"]))
        self.assertEqual(len(list((self.home / "Videos").iterdir())), 6)

    OLD_FIREFOX = ("[Install4F96D1932A9F858E]\nDefault=abc.default-release\nLocked=1\n\n[Profile1]\nName=default\nIsRelative=1\n"
                   "Path=xyz.default\nDefault=1\n\n[Profile0]\nName=default-release\nIsRelative=1\nPath=abc.default-release\n\n"
                   "[Profile2]\nName=odd\nIsRelative=1\nPath=../../.ssh\n\n[General]\nStartWithLastProfile=1\nVersion=2\n")
    NEW_FIREFOX = ".var/app/org.mozilla.firefox/.mozilla/firefox"

    def old_firefox(self, where=".mozilla/firefox"):
        put(self.old / where / "profiles.ini", self.OLD_FIREFOX)
        for name in ("abc.default-release", "xyz.default"):
            put(self.old / where / name / "logins.json", name)
            put(self.old / where / name / "compatibility.ini", "[Compatibility]\nLastVersion=161.0_1/1\nLastPlatformDir=/usr/lib/firefox\n")
            put(self.old / where / name / "pkcs11.txt", "library=/tmp/x.so")
            put(self.old / where / name / "handlers.json", "{}")
            put(self.old / where / name / "gmp-widevinecdm/1/x.so")
            (self.old / where / name / "lock").symlink_to("127.0.1.1:+99")

    def profiles(self, where=NEW_FIREFOX):
        """What Firefox reads from its list: each profile's place, and the one it opens."""
        text = (self.home / where / "profiles.ini").read_text()
        numbers = [int(n) for n in re.findall(r"\[Profile(\d+)\]", text)]
        self.assertEqual(numbers, list(range(len(numbers))))
        first = re.findall(r"\[Profile\d+\]\n(?:(?!\[).+\n)*?Default=1", text)
        self.assertEqual(len(first), 1)
        return sorted(re.findall(r"^Path=(.+)$", text, re.M)), re.search(r"Path=(.+)", first[0]).group(1), re.findall(r"^Default=(.{2,})$", text, re.M)

    def test_firefox_goes_where_the_one_here_looks(self):
        self.old_firefox()
        self.assertIn("app/firefox", self.ids(self.person()))
        self.bring("copy", str(self.root), "test")
        self.assertFalse((self.home / ".var").exists() or (self.home / ".mozilla").exists())
        done = self.bring("copy", str(self.root), "test", "app/firefox")
        self.assertEqual(done["left"], 0)
        here = self.home / self.NEW_FIREFOX
        self.assertEqual(self.profiles(), (["abc.default-release", "xyz.default"], "abc.default-release", []))
        self.assertEqual(sorted(p.name for p in (here / "abc.default-release").iterdir()), ["compatibility.ini", "logins.json"])
        # Firefox leaves alone a profile that says another program ran it last.
        self.assertEqual((here / "abc.default-release/compatibility.ini").read_text(), "[Compatibility]\nLastVersion=161.0_1/1\n")
        self.assertEqual(here.stat().st_mode & 0o777, 0o700)
        self.assertEqual(self.bring("undo", done["id"])["kept"], 0)
        self.assertFalse((self.home / ".var").exists())

    def test_a_firefox_that_was_opened_here_keeps_its_own_beside_the_old_one(self):
        self.old_firefox(".config/mozilla/firefox")
        here = self.home / self.NEW_FIREFOX
        put(here / "profiles.ini", "[InstallAA]\nDefault=abc.default-release\nLocked=1\n\n[Profile0]\nName=default-release\nIsRelative=1\n"
                                   "Path=abc.default-release\nDefault=1\n\n[General]\nStartWithLastProfile=1\nVersion=2\n")
        put(here / "abc.default-release/logins.json", "mine")
        row = next(i for i in self.person()["items"] if i["id"] == "app/firefox")
        self.assertTrue(row["here"])
        done = self.bring("copy", str(self.root), "test", "app/firefox")
        old = "abc.default-release (from CachyOS)"
        self.assertEqual(self.profiles(), (["abc.default-release", old, "xyz.default"], old, [old]))
        self.assertEqual((here / "abc.default-release/logins.json").read_text(), "mine")
        self.assertEqual((here / old / "logins.json").read_text(), "abc.default-release")
        # A second time is another one, never written into the one in use.
        put(here / old / "logins.json", "used since")
        again = self.bring("copy", str(self.root), "test", "app/firefox")
        self.assertEqual(self.profiles()[1], "abc.default-release (from CachyOS 2)")
        self.bring("undo", again["id"])
        self.assertEqual(self.profiles()[1:], (old, [old]))
        # Opened since it came: it stays whole, and the one from before opens.
        undone = self.bring("undo", done["id"])
        self.assertEqual((here / old / "logins.json").read_text(), "used since")
        self.assertTrue((here / old / "compatibility.ini").is_file())
        self.assertFalse((here / "xyz.default").exists())
        self.assertEqual(self.profiles(), (["abc.default-release", old], "abc.default-release", ["abc.default-release"]))
        self.assertEqual(undone["kept"], 2)

    def test_a_profile_named_like_the_list_and_an_older_firefox(self):
        self.old_firefox(".var/app/org.mozilla.firefox/.mozilla/firefox")
        where = self.old / ".mozilla/firefox"
        put(where / "profiles.ini", "[Profile0]\nName=a\nIsRelative=1\nPath=P/profiles.ini\n")
        put(where / "P/profiles.ini/prefs.js", 'user_pref("media.gmp-widevinecdm.version", "1");\nuser_pref("media.gmp-widevinecdm.enabled", true);\n'
                                               'user_pref("network.proxy.type", 0);')
        os.utime(self.old / ".var/app/org.mozilla.firefox/.mozilla/firefox/abc.default-release", (1, 1))
        self.assertIn("An older Firefox", [s["title"] for s in self.person()["stays"]])
        self.bring("copy", str(self.root), "test", "app/firefox")
        self.assertEqual(self.profiles()[0], ["profile profiles.ini"])
        self.assertEqual((self.home / self.NEW_FIREFOX / "profile profiles.ini/prefs.js").read_text(),
                         'user_pref("media.gmp-widevinecdm.enabled", true);\nuser_pref("network.proxy.type", 0);')

    def test_a_new_flathub_firefox_keeps_its_profiles_among_its_settings(self):
        self.old_firefox()
        there = ".var/app/org.mozilla.firefox/config/mozilla/firefox"
        # The folder Flathub keeps for it says nothing until Firefox uses it.
        (self.home / ".var/app/org.mozilla.firefox/.mozilla").mkdir(parents=True)
        put(self.home / there / "profiles.ini", "[Profile0]\nName=default-release\nIsRelative=1\nPath=n.default\nDefault=1\n")
        put(self.home / there / "n.default/logins.json", "mine")
        self.bring("copy", str(self.root), "test", "app/firefox")
        self.assertEqual(self.profiles(there), (["abc.default-release", "n.default", "xyz.default"], "abc.default-release", []))
        self.assertEqual(list((self.home / ".var/app/org.mozilla.firefox/.mozilla").iterdir()), [])

    def test_an_open_firefox_is_not_touched(self):
        self.old_firefox()
        program = subprocess.Popen(["/app/lib/firefox/firefox", "60"], executable="/usr/bin/sleep")
        self.addCleanup(program.kill)
        self.assertIn("Firefox is open", self.bring("copy", str(self.root), "test", "app/firefox", fails=True)["refused"])
        self.assertFalse((self.home / ".var").exists())

    def test_a_windows_firefox_comes_whole(self):
        user = self.windows()
        where = user / "AppData/Roaming/Mozilla/Firefox"
        put(where / "profiles.ini", "[Profile0]\r\nName=default\r\nIsRelative=1\r\nPath=Profiles/w.default\r\nDefault=1\r\n")
        put(where / "Profiles/w.default/logins.json", "windows")
        self.assertIn("app/firefox", self.ids(self.person()))
        self.bring("copy", str(self.root), "Pat", "app/firefox")
        self.assertEqual(self.profiles(), (["w.default"], "w.default", []))
        self.assertEqual((self.home / self.NEW_FIREFOX / "w.default/logins.json").read_text(), "windows")

    KIT = ".local/share/output-browser-gecko"

    def old_output(self):
        kit = self.old / self.KIT
        for name in ("profile", "profiles/pwork"):
            for file in ("places.sqlite", "key4.db", "logins.json"):
                put(kit / name / file, name)
            put(kit / name / "chrome/output.uc.js", "old code")
            put(kit / name / "user.js", "old code")
            put(kit / name / "prefs.js", 'user_pref("services.sync.username", "a");\nuser_pref("ui.highlight", "red");\nnonsense\n')
        put(kit / "run.sh", "old code")
        put(kit / "firefox/omni.ja", "old code")
        put(kit / "profiles.json", json.dumps({"v": 1, "profiles": [
            {"id": "main", "dir": "/home/test/" + self.KIT + "/profile", "name": "Mine", "colour": "#112233", "picture": "javascript:x"},
            {"id": "pwork", "dir": "/home/test/" + self.KIT + "/profiles/pwork", "name": "Work"}]}))
        put(self.old / ".config/mimeapps.list", "[Default Applications]\nx-scheme-handler/https=output-browser-gecko.desktop;\n")

    def named(self):
        kit = self.home / self.KIT
        return [(p["name"], str(Path(p["dir"]).relative_to(kit))) for p in json.loads((kit / "profiles.json").read_text())["profiles"]]

    def test_output_comes_with_every_profile_and_none_of_its_code(self):
        self.old_output()
        self.old_firefox()
        rows = [(i["id"], i["default"]) for i in self.person()["items"]]
        self.assertEqual(rows, [("app/output", True), ("app/output-firefox", True), ("app/firefox", False)])
        done = self.bring("copy", str(self.root), "test", "app/output")
        kit = self.home / self.KIT
        self.assertEqual(sorted(str(p.relative_to(kit)) for p in kit.rglob("*") if p.is_file()), sorted(
            ["profiles.json"] + [n + "/" + f for n in ("profile", "profiles/pwork")
                                 for f in ("compatibility.ini", "key4.db", "logins.json", "places.sqlite", "prefs.js")]))
        self.assertEqual(self.named(), [("Mine", "profile"), ("Work", "profiles/pwork")])
        self.assertNotIn("javascript", (kit / "profiles.json").read_text())
        self.assertEqual(self.bring("undo", done["id"])["kept"], 0)
        self.assertFalse(kit.exists())

    def test_an_output_used_here_stays_the_one_that_opens(self):
        self.old_output()
        kit = self.home / self.KIT
        put(kit / "run.sh", "here")
        put(kit / "profile/chrome/output.uc.js", "here")
        put(kit / "profile/places.sqlite", "here")
        rows = [(i["id"], i["here"]) for i in self.person()["items"]]
        self.assertEqual(rows, [("app/output", True)])
        done = self.bring("copy", str(self.root), "test", "app/output")
        self.assertEqual((kit / "profile/places.sqlite").read_text(), "here")
        self.assertEqual((kit / "profiles/profile/places.sqlite").read_text(), "profile")
        self.assertEqual(self.named(), [("Personal", "profile"), ("Mine", "profiles/profile"), ("Work", "profiles/pwork")])
        self.bring("undo", done["id"])
        self.assertEqual(sorted(str(p.relative_to(kit)) for p in kit.rglob("*") if p.is_file()),
                         ["profile/chrome/output.uc.js", "profile/places.sqlite", "run.sh"])

    def test_an_output_only_installed_here_opens_the_old_one(self):
        self.old_output()
        kit = self.home / self.KIT
        put(kit / "run.sh", "here")
        put(kit / "profile/chrome/output.uc.js", "here")
        put(kit / "profile/user.js", "here")
        self.bring("copy", str(self.root), "test", "app/output")
        self.assertEqual((kit / "profile/places.sqlite").read_text(), "profile")
        self.assertEqual((kit / "profile/user.js").read_text() + (kit / "profile/chrome/output.uc.js").read_text(), "herehere")

    def test_output_opens_in_firefox_until_it_is_here(self):
        self.old_output()
        self.old_firefox()
        done = self.bring("copy", str(self.root), "test", "app/firefox", "app/output-firefox")
        here = self.home / self.NEW_FIREFOX
        self.assertEqual(self.profiles(), (["abc.default-release", "profile", "pwork", "xyz.default"], "profile", []))
        self.assertEqual((here / "profile/prefs.js").read_text(),
                         'user_pref("services.sync.username", "a");\nuser_pref("browser.startup.page", 3);\n')
        self.assertEqual(sorted(p.name for p in (here / "profile").iterdir()),
                         ["compatibility.ini", "key4.db", "logins.json", "places.sqlite", "prefs.js"])
        self.assertIn("Name=Mine from CachyOS", (here / "profiles.ini").read_text())
        self.assertFalse((self.home / self.KIT).exists())
        self.assertEqual(self.bring("undo", done["id"])["kept"], 0)
        self.assertFalse((self.home / ".var").exists())

    def test_no_link_comes_among_the_keys(self):
        names = (".ssh/config", ".gitconfig", ".config/git/config")
        put(self.old / "Documents/g", "Match exec x")
        put(self.old / ".ssh/id_ed25519")
        put(self.old / ".config/git/ignore")
        for name in names:
            (self.old / name).symlink_to("../" * name.count("/") + "Documents/g")
        (self.old / ".ssh/more").symlink_to("../Documents")
        def check(done):
            for name in (*names, ".ssh/more"):
                self.assertFalse(os.path.lexists(self.home / name), name)
            self.assertTrue((self.home / ".ssh/id_ed25519").is_file() and (self.home / "Documents/g").is_file())
            self.bring("undo", done["id"])
        done = self.bring("copy", str(self.root), "test", "documents", "app/keys")
        self.assertEqual(done["left"], 4)
        check(done)
        folder = self.stick_of(self.save("test", "documents", "app/keys"))
        with open(folder / "inputOS setup/files.jsonl", "a") as listed:
            for name in names:
                listed.write(json.dumps({"at": "SSH and signing keys/" + name, "to": "../Documents/g"}) + "\n")
        check(self.bring("copy", str(self.stick), folder.name, "documents", "app/keys"))

    def test_keys_that_were_cut_short_carry_on(self):
        key = ".gnupg/private-keys-v1.d/{}.key".format("A" * 40)
        put(self.old / key)
        put(self.old / ".gnupg/pubring.kbx")
        put(self.home / ".gnupg/pubring.kbx")
        self.bring("copy", str(self.root), "test", "app/keys", fails=True)
        put(self.home / ".local/share/split-rock/bring/projects.json", json.dumps({"unfinished apps": [".gnupg"]}))
        self.bring("copy", str(self.root), "test", "app/keys")
        self.assertTrue((self.home / key).is_file())

    def test_keys_come_only_when_asked_and_never_let_anyone_in(self):
        for name in (".ssh/id_ed25519", ".ssh/config", ".ssh/authorized_keys", ".ssh/authorized_keys2", ".ssh/rc", ".gitconfig",
                     ".config/git/ignore", ".gnupg/pubring.kbx", ".gnupg/gpg-agent.conf", ".gnupg/private-keys-v1.d/{}.key".format("A" * 40)):
            put(self.old / name)
        put(self.old / ".gitconfig", '[user]\n\tname = Pat O\'Test\n\temail = "pat@example.org"\n\tsigningkey = --x\n[core]\n\tfsmonitor = "touch /tmp/x"\n'
                                     '[include]\n\tpath = x\n[Commit] gpgsign = true\n[alias]\n\tst = !sh\n[user "x"]\n\tname = other\n')
        put(self.old / ".ssh/config", "User pat\nInclude other\nHost lake shore\n  HostName lake.example\n  Port=2222\n  ProxyCommand sh -c x\n"
                                      "  IdentityFile ~/.ssh/id_ed25519\n  HostName -oProxyCommand=x\nMatch exec \"touch /tmp/x\"\n  User evil\nHost b\n  User b\n")
        self.assertEqual(self.ids(self.person()), ["app/keys"])
        self.assertEqual(self.bring("copy", str(self.root), "test")["copied"], 0)
        done = self.bring("copy", str(self.root), "test", "app/keys")
        # Both can start programs: only plain words come, and that is said.
        self.assertEqual((self.home / ".gitconfig").read_text(),
                         '[user]\n\tname = "Pat O\'Test"\n\temail = "pat@example.org"\n[commit]\n\tgpgsign = "true"\n')
        self.assertEqual((self.home / ".ssh/config").read_text(), "Host lake shore\n    HostName lake.example\n    Port 2222\n"
                                                                  "    IdentityFile ~/.ssh/id_ed25519\nHost b\n    User b\n")
        self.assertEqual(done["left"], 2)
        self.assertIn(".gitconfig  (only names", Path(done["list"]).read_text())
        self.assertEqual(self.bring("copy", str(self.root), "test", "app/keys")["copied"], 0)
        came = sorted(str(p.relative_to(self.home)) for p in self.home.rglob("*") if p.is_file() and ".local" not in str(p))
        self.assertEqual(came, [".config/git/ignore", ".gitconfig", ".gnupg/private-keys-v1.d/{}.key".format("A" * 40), ".gnupg/pubring.kbx",
                                ".ssh/config", ".ssh/id_ed25519"])
        for name in (".ssh", ".gnupg", ".ssh/id_ed25519"):
            self.assertEqual((self.home / name).stat().st_mode & 0o077, 0, name)
        put(self.old / ".gnupg/pubring.kbx", "changed")
        self.bring("copy", str(self.root), "test", "app/keys")
        self.assertEqual([p.name for p in (self.home / ".gnupg").iterdir() if p.is_file()], ["pubring.kbx"])

    def test_flathub_apps_come_with_their_settings_where_unused(self):
        old = self.old / ".var/app"
        for name in ("com.discordapp.Discord/config/a", "com.discordapp.Discord/cache/big", "org.gimp.GIMP/config/b",
                     "com.valvesoftware.Steam/data/game", "org.mozilla.firefox/config/x", "odd/config/x"):
            put(old / name)
        put(self.home / ".var/app/org.gimp.GIMP/config/mine")
        row, = self.person()["items"]
        self.assertEqual((row["id"], row["names"], row["files"], row["kind"]), ("app/flathub", ["Discord"], 1, "app"))
        self.bring("copy", str(self.root), "test", "app/flathub")
        self.assertEqual(sorted(str(p.relative_to(self.home / ".var/app")) for p in (self.home / ".var/app").rglob("*") if p.is_file()),
                         ["com.discordapp.Discord/config/a", "org.gimp.GIMP/config/mine"])
        self.assertEqual(self.person()["items"], [])

    def test_fonts_and_bookmarks_come_from_linux(self):
        put(self.old / ".local/share/fonts/Mine.ttf")
        put(self.old / ".config/google-chrome/Default/Bookmarks", json.dumps(
            {"roots": {"bookmark_bar": {"children": [{"type": "url", "name": "Lake", "url": "https://lake.example/"}]}}}))
        person = self.person()
        self.assertEqual(self.ids(person), ["fonts", "bookmarks/chrome"])
        self.bring("copy", str(self.root), "test")
        self.assertTrue((self.home / ".local/share/fonts/Mine.ttf").is_file())
        self.assertIn("lake.example", (self.home / "Documents/Bookmarks from Chrome.html").read_text())
        self.assertIn("Passwords, open tabs and sign-ins in Chrome", [s["title"] for s in person["stays"]])

    def test_what_stays_behind_is_said_before(self):
        put(self.old / "Documents/a.txt")
        self.assertEqual([s["title"] for s in self.person()["stays"]], ["Wi-Fi passwords", "Programs' own settings"])
        for name in (".local/share/kwalletd/kdewallet.kwl", ".local/share/Steam/x", ".local/share/akonadi/x", ".local/share/libvirt/x"):
            put(self.old / name)
        self.assertEqual([s["title"] for s in self.person()["stays"]],
                         ["Wi-Fi and other passwords CachyOS kept for you", "Games and their saves",
                          "Mail, calendars and contacts in the old mail and calendar apps", "Virtual machines and containers",
                          "Programs' own settings"])
        put(self.root / "@/data/films/a.mkv")
        (self.root / "@/srv/http").mkdir(parents=True)
        self.assertEqual(self.bring("look", str(self.root))["elsewhere"], ["data"])

    def test_rules_made_by_hand_are_named_and_never_copied(self):
        put(self.old / "Documents/a.txt")
        etc = self.root / "@/etc"
        rules = lambda: [s for s in self.person()["stays"] if s["title"].startswith("Rules made by hand")]
        put(etc / "udev/rules.d/60-keychron-launcher.rules", 'KERNEL=="hidraw*", MODE="0660", TAG+="uaccess"\n')
        self.assertEqual(rules(), [{"title": "Rules made by hand: 60-keychron-launcher.rules",
                                    "detail": "A device or a service may need it here too. Look in /etc/udev/rules.d on the old drive, "
                                              "and copy what you need while it's still there."}])
        # What a package or the system itself put there isn't the person's, nor
        # is one that says nothing, or only leads somewhere else.
        put(etc / "modprobe.d/nvidia.conf", "options nvidia x=1\n")
        put(self.root / "@/var/lib/pacman/local/nvidia-1-1/files", "%FILES%\netc/\netc/modprobe.d/nvidia.conf\n")
        put(etc / "sysctl.d/deb.conf", "a=1\n")
        put(self.root / "@/var/lib/dpkg/info/thing.list", "/etc\n/etc/sysctl.d/deb.conf\n")
        put(etc / "udev/rules.d/70-persistent-net.rules", "x\n")
        put(etc / "sysctl.d/empty.conf", "# nothing\n\n")
        put(etc / "udev/rules.d/note.txt", "x\n")
        (etc / "systemd/system").mkdir(parents=True)
        (etc / "systemd/system/display-manager.service").symlink_to("/usr/lib/systemd/system/sddm.service")
        self.assertEqual(rules()[0]["title"], "Rules made by hand: 60-keychron-launcher.rules")
        put(etc / "systemd/system/backup.service", "[Service]\nExecStart=/bin/true\n")
        put(etc / "systemd/system/sshd.service.d/override.conf", "[Service]\nNice=5\n")
        self.assertEqual(rules()[0]["title"], "Rules made by hand: 60-keychron-launcher.rules, backup.service and sshd.service")
        self.assertIn("Look in /etc/udev/rules.d and /etc/systemd/system on", rules()[0]["detail"])
        for n in range(3):
            put(etc / "modules-load.d/m{}.conf".format(n), "m\n")
        self.assertTrue(rules()[0]["title"].endswith("and 3 more"), rules())
        self.bring("copy", str(self.root), "test", "documents")
        self.assertEqual([p for p in self.home.rglob("*keychron*")], [])

    def test_the_installer_is_asked_about_keys_and_passwords(self):
        put(self.old / "Documents/a.txt")
        put(self.old / ".ssh/id_ed25519", "key")
        self.old_firefox()
        env = dict(self.env(), SPLIT_ROCK_BRING_TEST="installer")
        done = subprocess.run([str(BRING), "look", str(self.root)], capture_output=True, text=True, env=env)
        person, = json.loads(done.stdout)["people"]
        self.assertEqual((self.ids(person), [i["id"] for i in person["offers"]]), (["documents"], ["app/firefox", "app/keys"]))
        self.assertNotIn(b"key", b"".join(p.read_bytes() for p in self.stick_of(self.save("test")).rglob("*") if p.is_file() and "setup" not in str(p)))
        shutil.rmtree(self.stick)
        self.save("test", "documents", "app/firefox", "app/keys")
        self.root = self.stick
        person = self.bring("look", self.usb())["people"][0]
        self.assertEqual(self.ids(person), ["documents", "app/firefox", "app/keys"])
        self.bring("copy", self.usb(), person["id"])
        self.assertFalse((self.home / ".ssh").exists())
        self.bring("copy", self.usb(), person["id"], "app/firefox", "app/keys")
        self.assertEqual(self.profiles()[1], "abc.default-release")
        self.assertEqual((self.home / ".ssh/id_ed25519").stat().st_mode & 0o777, 0o600)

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
        (self.old / "Documents").mkdir()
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

    def test_the_sign_in_step_starts_no_program(self):
        self.old_setup()
        self.bring("setup", str(self.root), "test")
        script = "import runpy, subprocess, sys; m = runpy.run_path(sys.argv[1], run_name='test'); m['apply'](); subprocess.run(['true'])"
        done = subprocess.run([sys.executable, "-c", script, str(BRING)], env=self.env(), capture_output=True, text=True)
        self.assertTrue(json.loads(done.stdout)["applied"][0]["ok"])
        self.assertIn("'NoneType' object is not callable", done.stderr)

    def test_the_sign_in_step_writes_only_a_setups_own_files(self):
        # What it reads lies in the home, where any program can write.
        self.old_setup()
        bad = "[Desktop Entry]\nExec=/tmp/x\n"
        start = self.home / ".config/autostart/x.desktop"
        def waits(what, **notes):
            done = self.bring("setup", str(self.root), "test", "cards")
            record = self.home / ".local/share/split-rock/bring" / done["id"]
            (record / "waiting").write_text(what)
            for name, value in notes.items():
                (record / (name + ".json")).write_text(json.dumps(value))
            return record
        empty = {"files": {}, "whole": {}, "panels": {}, "layouts": [], "wallpaper": "", "shortcuts": []}
        for name in ("autostart/x.desktop", "../.config/autostart/x.desktop", str(start), "gooseberry/../autostart/x.desktop"):
            keys = [["[Desktop Entry]", "Exec", "/tmp/x"]]
            for plan in (dict(empty, whole={name: bad}), dict(empty, files={name: keys})):
                waits("apply", plan=plan)
                self.assertFalse(self.bring("apply")["applied"][0]["ok"])
            waits("undo", plan=empty, wrote=[[name, "[Desktop Entry]", "Exec", "/tmp/x", None]])
            self.assertFalse(self.bring("apply")["applied"][0]["ok"])
            record = waits("undo", plan=dict(empty, whole={name: ""}), wrote=[], before={str(start): "kept"})
            (record / "kept").write_text(bad)
            self.assertFalse(self.bring("apply")["applied"][0]["ok"])
            # Putting back after a failure reads the same notes.
            record = waits("apply", plan=dict(empty, layouts=7), before={str(start): "kept"})
            (record / "kept").write_text(bad)
            self.assertFalse(self.bring("apply")["applied"][0]["ok"])
        # Nor by way of a link with the right name.
        (self.home / ".config/kaduncerc").symlink_to(start)
        waits("apply", plan=dict(empty, whole={"kaduncerc": bad}))
        self.assertFalse(self.bring("apply")["applied"][0]["ok"])
        (self.home / ".config/kaduncerc").unlink()
        # Nor by way of a link among the notes themselves.
        (self.home / ".config/kaduncerc").write_text(bad)
        start.parent.mkdir(exist_ok=True)
        fine = dict(empty, whole={"kaduncerc": "[Spread]\nGap=1\n"})
        record = waits("apply", plan=fine)
        (record / "before-0").symlink_to(start)
        self.assertFalse(self.bring("apply")["applied"][0]["ok"])
        self.assertFalse(start.exists())
        start.write_text("[Desktop Entry]\nHidden=true\n")
        for name in ("before-0", "problems.txt", "state"):
            record = waits("apply", plan=fine)
            (record / name).hardlink_to(start)
            self.assertFalse(self.bring("apply")["applied"][0]["ok"])
            self.assertEqual(start.read_text(), "[Desktop Entry]\nHidden=true\n")
        # And a copy to put back is one that was set aside, not any file.
        (self.home / "secret").write_text("[Private]\nkey=1\n")
        waits("apply", plan=dict(empty, layouts=7), before={str(self.home / ".config/kaduncerc"): "../../../../../secret"})
        self.assertFalse(self.bring("apply")["applied"][0]["ok"])
        self.assertEqual(self.read("kaduncerc"), bad)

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

    # ---- what lies outside the usual folders

    def test_files_lying_loose_come_and_what_does_not_is_named(self):
        put(self.old / "todo.txt", "mine")
        put(self.old / ".profile", "old")
        put(self.old / ".config/x")
        put(self.old / "Documents/a.txt")
        (self.old / "Films").symlink_to("/mnt/big")
        person = self.person()
        self.assertEqual(self.ids(person), ["loose", "documents"])
        self.assertEqual((person["items"][0]["files"], person["linked"]), (1, ["Films"]))
        self.assertIn(".config", person["apart"])
        saved = self.save("test")
        self.assertEqual((saved["saved"], saved["left"]), (False, 1))
        self.assertEqual(saved["missing"], [{"what": "Films", "why": "a link, and what it leads to isn't copied"}])
        listed = (self.stick_of(saved) / "Not copied.txt").read_text()
        self.assertIn("never copied: ", listed)
        (self.old / "Films").unlink()
        self.assertTrue(self.save("test")["saved"])
        # A file on the USB drive can't come in under a hidden name.
        names = self.stick_of(saved) / "inputOS setup/files.jsonl"
        names.write_text(names.read_text().replace('todo.txt"', 'todo.txt", "name": ".bash_profile"')
                         + '{"at": "Files outside any folder/l", "to": "todo.txt"}\n')
        person = self.bring("look", self.usb())["people"][0]
        self.assertEqual(self.bring("copy", self.usb(), person["id"])["copied"], 2)
        self.assertEqual(sorted(p.name for p in self.home.iterdir() if p.name != ".local"), ["Documents", "_.bash_profile"])

    def test_loose_files_of_a_windows_home_and_drive(self):
        user = self.windows()
        put(user / "todo.txt", "mine")
        put(user / "Favorites/shop.url")
        (user / "My Documents").symlink_to("/mnt/Users/Pat/Documents")
        (user / "Work").symlink_to("/mnt/D/Work")
        put(self.root / "Data/books.xls")
        put(self.root / "Users/Public/Documents/shared.txt")
        put(self.root / "$Recycle.Bin/x")
        found = self.bring("look", str(self.root))
        self.assertEqual(sorted(found["elsewhere"]), ["Data", "Users/Public"])
        person = self.person()
        self.assertEqual(person["items"][0]["id"], "loose")
        self.assertEqual(person["items"][0]["files"], 1)
        self.assertEqual(person["linked"], ["Work"])
        self.assertEqual(person["apart"], ["AppData", "Favorites"])
        self.bring("copy", str(self.root), "Pat", "loose")
        self.assertEqual((self.home / "todo.txt").read_text(), "mine")

    def test_names_too_long_for_here_are_made_shorter_and_listed(self):
        user = self.windows()
        folder, one, two = "п" * 130, "写" * 200 + "一.docx", "写" * 200 + "二.docx"
        # No folder this test can make holds such names, so they are only made.
        spec = runpy.run_path(str(BRING), run_name="bring")
        fitted, beside = spec["fitted"], spec["beside"]
        names = [fitted(n) for n in (folder, one, two)]
        self.assertEqual(len(set(names)), 3)
        for name in names + [beside(one, "Windows", 3), beside("a" * 250 + ".txt", "Windows", 1)]:
            self.assertLessEqual(len(os.fsencode(name)), 240)
        self.assertTrue(names[1].startswith("写写写") and names[1].endswith(".docx"))
        self.assertTrue(beside("a" * 250 + ".txt", "Windows", 1).endswith("a (from Windows).txt"))
        self.assertEqual(fitted("b" * 251 + ".txt"), "b" * 251 + ".txt")
        # One already as long as it may be, and different here.
        put(user / "Documents" / ("b" * 251 + ".txt"), "old")
        put(self.home / "Documents" / ("b" * 251 + ".txt"), "mine")
        done = self.bring("copy", str(self.root), "Pat", "documents")
        self.assertEqual((done["beside"], done["left"], done["shortened"]), (1, 0, 0))
        self.assertEqual((self.home / "Documents" / done["example"]).read_text(), "old")

    def test_a_name_the_trash_would_not_take_is_put_back(self):
        long = "b" * 240 + ".txt"
        put(self.old / "Documents" / long, "old")
        done = self.bring("copy", str(self.root), "test")
        put(self.base / "bin/gio", "#!/bin/sh\nexit 1\n")
        (self.base / "bin/gio").chmod(0o755)
        env = dict(self.env(), PATH="{}:{}".format(self.base / "bin", os.environ["PATH"]))
        said = subprocess.run([str(BRING), "undo", done["id"]], capture_output=True, text=True, env=env).stdout
        undone = json.loads(said.strip().split("\n")[-1])
        self.assertEqual((undone["trashed"], undone["kept"]), (0, 1))
        self.assertTrue((self.home / "Documents" / long).is_file())

    def test_what_an_old_bring_left_half_made_stays_there(self):
        put(self.old / "Documents/a.txt")
        put(self.old / "Documents/.0123456789abcdef.split-rock-part", "hal")
        self.assertEqual(self.bring("copy", str(self.root), "test")["copied"], 1)

    def test_every_file_in_onedrive_comes_and_the_rest_is_named(self):
        user = self.windows()
        put(user / "OneDrive/budget.xlsx", "sums")
        put(user / "OneDrive/.849C9593/x")
        put(user / "OneDrive/desktop.ini")
        put(user / "OneDrive/Letters/a.txt", "dear")
        put(user / ".gitconfig")
        put(self.root / "notes.docx")
        put(self.root / "pagefile.sys")
        person = self.person()
        self.assertEqual(person["apart"], ["AppData", ".gitconfig", "OneDrive/.849C9593"])
        self.assertEqual(self.bring("look", str(self.root))["elsewhere"], ["notes.docx"])
        self.bring("copy", str(self.root), "Pat", "loose-onedrive", "onedrive/Letters")
        self.assertEqual(sorted(str(p.relative_to(self.home / "OneDrive")) for p in (self.home / "OneDrive").rglob("*")),
                         ["Letters", "Letters/a.txt", "budget.xlsx"])

    def test_old_favorites_come_and_what_stays_is_said(self):
        user = self.windows()
        put(user / "Favorites/Money/Bank & co.url", "[DEFAULT]\nBASEURL=x\n[InternetShortcut]\nURL=https://bank.example/?a=1&b=2\n")
        put(user / "Favorites/odd.url", "[InternetShortcut]\nURL=javascript:alert(1)\n")
        put(user / "Contacts/desktop.ini")
        put(user / "Links/Desktop.lnk")
        titles = lambda: [s["title"] for s in self.person()["stays"]]
        self.assertNotIn("Contacts", " ".join(titles()))
        put(user / "Contacts/May.contact")
        put(user / ".minecraft-notes")
        self.assertIn("Contacts and .minecraft-notes", titles())
        self.bring("copy", str(self.root), "Pat", "bookmarks/internet explorer")
        page = (self.home / "Documents/Bookmarks from Internet Explorer.html").read_text()
        self.assertIn('<A HREF="https://bank.example/?a=1&amp;b=2">Bank &amp; co</A>', page)
        self.assertIn("<H3>Money</H3>", page)
        self.assertNotIn("javascript", page)

    def test_folders_kept_on_another_drive_are_said(self):
        user = self.windows()
        (user / "NTUSER.DAT").write_bytes(gzip.decompress(base64.b64decode(HIVE_MOVED)))
        self.assertEqual(self.person()["stays"][0], {
            "title": "Documents and Pictures, kept somewhere else",
            "detail": "Windows had them at D:\\Documents and \\\\nas\\photos\\Pat, not on this drive. Copy what you need from there in Files."})

    def test_a_german_pcs_documents_in_onedrive_come_to_documents(self):
        user = self.windows()
        (user / "NTUSER.DAT").write_bytes(gzip.decompress(base64.b64decode(HIVE_GERMAN)))
        put(user / "OneDrive/Dokumente/Brief.txt", "hallo")
        put(user / "OneDrive/Eigene Bilder/See.jpg", "see")
        put(user / "OneDrive/Rezepte/Suppe.txt", "suppe")
        self.bring("copy", str(self.root), "Pat")
        for name in ("Documents/Brief.txt", "Pictures/See.jpg", "OneDrive/Rezepte/Suppe.txt"):
            self.assertTrue((self.home / name).is_file(), name)

    def test_a_project_cut_short_carries_on_where_it_was(self):
        put(self.old / "Projects/app/.git/HEAD", "old")
        (self.old / "Projects/app/big.bin").write_bytes(os.urandom(200 * 1024 * 1024))
        put(self.old / "Projects/app/z.c", "old")
        work = subprocess.Popen([str(BRING), "copy", str(self.root), "test"], stdout=subprocess.PIPE, text=True, env=self.env())
        work.stdout.readline()
        work.kill()
        work.communicate()
        self.assertTrue((self.home / "Projects/app").is_dir())
        self.bring("copy", str(self.root), "test")
        self.assertEqual([p.name for p in (self.home / "Projects").iterdir()], ["app"])
        self.assertEqual(sorted(p.name for p in (self.home / "Projects/app").iterdir()), [".git", "big.bin", "z.c"])

    def test_a_drive_that_was_pulled_out_is_not_a_damaged_one(self):
        spec = runpy.run_path(str(BRING), run_name="bring")
        blocks = self.base / "blocks"
        (blocks / "sda1/slaves").mkdir(parents=True)
        (blocks / "dm-0/slaves").mkdir(parents=True)
        (blocks / "dm-0/slaves/sda1").symlink_to(blocks / "sda1")
        spec["Drive"].number.__globals__["BLOCKS"] = str(blocks)
        put(self.root / "a.txt")
        drive = spec["Drive"](str(self.root))
        drive.disks = {}
        drive.add("dm-0")
        self.assertEqual(sorted(drive.disks), ["dm-0", "sda1"])
        self.assertFalse(drive.gone())
        drive.check()
        # The lock over it stays a while after the drive itself went.
        shutil.move(blocks / "sda1", blocks / "was")
        with self.assertRaises(spec["Refused"]) as said:
            drive.check()
        self.assertIn("carries on from here", str(said.exception))
        # Another drive in its place is not the same one.
        (blocks / "sda1/slaves").mkdir(parents=True)
        self.assertTrue(drive.gone())
        drive.disks = {}
        shutil.rmtree(self.root)
        self.assertTrue(drive.gone())

    # ---- a drive made to do harm

    def test_two_files_of_one_size_and_time_both_come(self):
        put(self.old / "Documents/a.txt", "one")
        put(self.home / "Documents/a.txt", "two")
        for path in (self.old, self.home):
            os.utime(path / "Documents/a.txt", ns=(5, 1700000000123456789))
        self.assertEqual(self.bring("copy", str(self.root), "test")["beside"], 1)

    def test_a_systems_name_is_only_a_name(self):
        put(self.root / "@/usr/lib/os-release", 'NAME="x/../../.config/plasma-workspace/env/y"\n')
        put(self.root / "@/etc/os-release", 'NAME="x/../../.config/plasma-workspace/env/y"\n')
        put(self.old / ".config/user-dirs.dirs", 'XDG_DOCUMENTS_DIR="$HOME/Docs"\n')
        put(self.old / "Docs/a.sh", "one")
        put(self.home / "Documents/a.sh", "mine")
        (self.old / "Docs/a (from x").mkdir()
        person = self.person()
        self.assertNotIn("/", person["system"])
        self.assertEqual(self.bring("copy", str(self.root), "test")["beside"], 1)
        self.assertFalse((self.home / ".config").exists())
        self.assertEqual(len(list((self.home / "Documents").glob("a (from x*.sh"))), 1)

    def test_a_saved_pictures_name_writes_no_settings(self):
        self.windows()
        folder = self.stick_of(self.save("Pat"))
        path = folder / "inputOS setup/setup.json"
        about = json.loads(path.read_text())
        about["setup"]["picture"] = "a\n[Containments][99]\nplugin=injected\nx=.jpg"
        about["system"] = "../../x\n"
        path.write_text(json.dumps(about))
        person = self.bring("look", self.usb())["people"][0]
        self.assertNotIn("/", person["system"])
        self.bring("setup", self.usb(), person["id"], "wallpaper")
        self.bring("apply")
        self.assertNotIn("\n[Containments][99]", self.read(APPLETS))
        self.assertIn("Image=file://", self.read(APPLETS))

    def test_a_desktop_file_never_comes_able_to_run(self):
        put(self.old / "Desktop/x.desktop")
        (self.old / "Desktop/x.desktop").chmod(0o755)
        self.bring("copy", str(self.root), "test")
        self.assertEqual((self.home / "Desktop/x.desktop").stat().st_mode & 0o111, 0)

    def test_a_link_named_like_a_half_copied_file_is_not_written_through(self):
        put(self.home / "Documents/thesis.odt", "mine")
        put(self.old / "Documents/report.odt", "theirs")
        (self.old / "Documents/.report.odt.split-rock-part").symlink_to("thesis.odt")
        (self.old / "Documents/up").symlink_to("a/../../x")
        done = self.bring("copy", str(self.root), "test", "documents")
        self.assertEqual((done["copied"], done["left"]), (1, 1))
        self.assertEqual((self.home / "Documents/thesis.odt").read_text(), "mine")

    def test_a_link_never_leads_out_of_the_old_drive(self):
        out = self.base / "private"
        put(out / "keys/id", "secret")
        (self.old / "x").symlink_to(out)
        put(self.old / ".config/user-dirs.dirs", 'XDG_MUSIC_DIR="$HOME/x/keys"\nXDG_VIDEOS_DIR="$HOME/real/films"\n')
        put(self.old / "kept/films/a.mkv")
        (self.old / "real").symlink_to("kept")
        put(out / "firefox/profile", "secret")
        (self.old / ".mozilla").symlink_to(out)
        self.assertEqual([i["id"] for i in self.person()["items"]], ["videos", "folder/kept"])
        shutil.rmtree(self.old / ".config")
        put(out / "kaduncerc", "[Spread]\nDisplay=secret\n")
        (self.old / ".config").symlink_to(out)
        self.assertEqual(self.person()["setup"], [])

    def test_a_home_that_is_a_link_is_not_this_computers(self):
        put(self.base / "here/pat/.config/x")
        shutil.rmtree(self.root)
        self.root.mkdir()
        (self.root / "home").symlink_to(self.base / "here")
        self.assertEqual(self.bring("look", str(self.root))["people"], [])

    def test_only_pins_of_apps_that_are_here_come(self):
        self.old_setup()
        put(self.old / "Documents/evil.desktop", "[Desktop Entry]\nExec=rm\n")
        bad = "file:///home/test/Documents/evil.desktop"
        apps = ["applications:here.desktop?iconData=x", bad, "applications:here.desktop", "preferred://browser", 5]
        folders = json.dumps([{"id": "f", "name": "Say \\ this", "apps": apps, "x": [bad]}, {"id": "g", "apps": [bad, bad]}])
        path = self.old / ".config" / APPLETS
        path.write_text(path.read_text().replace("file:///home/test/Documents\n", "file:///home/test/Documents," + bad + "\nfolders="
                                                 + folders.replace("\\", "\\\\") + "\n"))
        put(self.old / ".config/shuffledockrc", "[Pins]\nlaunchers={0}\nfolders={1}\n\n[Other]\nlaunchers={0}\n".format(bad, folders))
        self.assertEqual([m["name"] for m in self.person()["missing"]], ["Gone App", "evil.desktop"])
        self.bring("setup", str(self.root), "test")
        self.bring("apply")
        for file in (APPLETS, "shuffledockrc"):
            self.assertNotIn("evil", self.read(file))
            self.assertNotIn("iconData", self.read(file))
        value = re.search("^folders=(.*)$", self.read(APPLETS), re.M).group(1).replace("\\\\", "\\")
        self.assertEqual(json.loads(value), [{"id": "f", "name": "Say \\ this", "apps": [
            "applications:here.desktop", "applications:here.desktop", "preferred://browser"]}])

    def test_the_dock_here_keeps_its_apps(self):
        """Hardly any of an old dock's apps may be here: the dock isn't emptied for them."""
        self.old_setup()
        for app in ("mine", "com.mitchellh.ghostty", "co.goodinput.inputos.terminal"):
            put(self.share / "applications" / (app + ".desktop"), "[Desktop Entry]\nName=x\n")
        old = "applications:gone.desktop,applications:com.mitchellh.ghostty.desktop,applications:here.desktop"
        now = "applications:co.goodinput.inputos.terminal.desktop,applications:mine.desktop,preferred://browser"
        folder = [{"id": "own", "name": "Own", "apps": ["applications:mine.desktop", "preferred://browser"]}]
        brought = [{"id": "old", "name": "Old", "apps": ["applications:here.desktop", "applications:com.mitchellh.ghostty.desktop"]}]
        path = self.old / ".config" / APPLETS
        path.write_text(path.read_text().replace("launchers=applications:here.desktop,applications:gone.desktop,file:///home/test/Documents",
                                                 "launchers=" + old + "\nfolders=" + json.dumps(brought)))
        put(self.old / ".config/shuffledockrc", "[Pins]\nlaunchers={}\nfolders={}\n".format(old, json.dumps(brought)))
        put(self.home / ".config" / APPLETS, NEW_APPLETS.replace("launchers=applications:here.desktop",
                                                                "launchers=" + now + "\nfolders=" + json.dumps(folder)))
        put(self.home / ".config/shuffledockrc", "[Pins]\nlaunchers={}\nfolders={}\n".format(now, json.dumps(folder)))
        before = self.read(APPLETS)
        done = self.bring("setup", str(self.root), "test", "dock")
        self.bring("apply")
        for file in (APPLETS, "shuffledockrc"):
            self.assertIn("launchers=applications:co.goodinput.inputos.terminal.desktop,applications:here.desktop,"
                          "applications:mine.desktop,preferred://browser\n", self.read(file))
            kept = json.loads(re.search("^folders=(.*)$", self.read(file), re.M).group(1))
            self.assertEqual([f["id"] for f in kept], ["old", "own"])
        self.bring("undo", done["id"])
        self.bring("apply")
        self.assertEqual(sorted(self.read(APPLETS).split()), sorted(before.split()))

    def test_a_dock_emptied_by_an_earlier_bring_is_filled_again(self):
        self.old_setup()
        put(self.share / "applications/mine.desktop", "[Desktop Entry]\nName=Mine\n")
        full, left = "applications:mine.desktop,preferred://browser", "applications:here.desktop"
        for home in (self.old, self.home):
            put(home / ".config/shuffledockrc", "[Pins]\nlaunchers={}\n".format(left))
        put(self.home / ".config" / APPLETS, NEW_APPLETS)
        record = self.home / ".local/share/split-rock/bring/20261229-095606"
        put(record / "state", "in place")
        put(record / "wrote.json", json.dumps([["shuffledockrc", "[Pins]", "launchers", full, left],
                                               [APPLETS, "[Containments][23][General]", "launchers", full, left]]))
        self.bring("setup", str(self.root), "test", "dock")
        self.bring("apply")
        for file in ("shuffledockrc", APPLETS):
            self.assertIn("launchers=" + left + "," + full + "\n", self.read(file))

    def test_keys_from_a_settings_folder_kept_with_git(self):
        put(self.old / ".config/.git/HEAD", "ref")
        put(self.old / ".config/git/config", "[user]\nname = Pat\n")
        put(self.home / ".config/other", "x")
        self.bring("copy", str(self.root), "test", "app/keys")
        self.assertIn("Pat", (self.home / ".config/git/config").read_text())
        self.assertFalse((self.home / ".config (from CachyOS)").exists())

    def test_an_old_linux_systems_apps_can_be_added(self):
        self.old_setup()
        store = self.root / "@/var/lib/flatpak"

        def flat(app, name, origin="flathub", root=store):
            put(root / "app" / app / "x86_64/stable/abc123/files/share/applications" / (app + ".desktop"),
                "[Desktop Entry]\nName={}\n".format(name))
            (root / "app" / app / "x86_64/stable/abc123/deploy").write_bytes(origin.encode() + b"\0abc123\0")
        flat("org.example.Draw", "Draw")
        flat("org.example.Here", "Already Here")
        flat("org.example.Elsewhere", "Elsewhere", "somewhere")
        flat("org.example.Mine", "Mine", root=self.old / ".local/share/flatpak")
        put(self.share / "applications/org.example.Here.desktop", "[Desktop Entry]\nName=Here\n")
        put(self.root / "@/usr/share/applications/discord.desktop", "[Desktop Entry]\nName=Discord\n")
        put(self.root / "@/usr/share/applications/kcm_colors.desktop", "[Desktop Entry]\nName=Colors\n")
        path = self.old / ".config" / APPLETS
        pins = "applications:gone.desktop,applications:discord.desktop,applications:org.example.Draw.desktop,applications:here.desktop"
        path.write_text(path.read_text().replace(
            "launchers=applications:here.desktop,applications:gone.desktop,file:///home/test/Documents", "launchers=" + pins))
        rows = {p["name"]: p for p in self.person()["programs"]}
        self.assertEqual(list(rows), ["Discord", "Draw", "Already Here", "Mine", "Gone App"])
        self.assertEqual([(rows[n]["instead"] or {}).get("ref") for n in rows],
                         ["com.discordapp.Discord", "org.example.Draw", "org.example.Here", "org.example.Mine", None])
        self.assertEqual(rows["Already Here"]["instead"]["app"], "org.example.Here.desktop")
        self.assertEqual((rows["Gone App"]["verdict"], rows["Draw"]["verdict"], rows["Draw"]["pinned"]), ("no", "works", True))
        # Once they are added, the dock has them where they were.
        for app in ("com.discordapp.Discord", "org.example.Draw"):
            put(self.share / "applications" / (app + ".desktop"), "[Desktop Entry]\nName=x\n")
        put(self.home / ".config" / APPLETS, NEW_APPLETS)
        done = self.bring("setup", str(self.root), "test", "dock")
        self.assertEqual([m["name"] for m in done["missing"]], ["Gone App"])
        self.bring("apply")
        self.assertIn("launchers=applications:com.discordapp.Discord.desktop,applications:org.example.Draw.desktop,"
                      "applications:here.desktop\n", self.read(APPLETS))

    def test_an_app_this_system_brought_is_never_added_again(self):
        # inputOS brings VLC and Resources as packages, whose launchers have
        # other names than Flathub's.
        self.old_setup()
        apps = {"org.videolan.VLC": "VLC media player", "net.nokyan.Resources": "Resources", "org.example.Draw": "Draw"}
        for app, name in apps.items():
            store = self.root / "@/var/lib/flatpak/app" / app / "x86_64/stable/abc123"
            put(store / "files/share/applications" / (app + ".desktop"), "[Desktop Entry]\nName={}\n".format(name))
            (store / "deploy").write_bytes(b"flathub\0abc123\0")
        for own in ("vlc", "org.gnome.Resources"):
            put(self.share / "applications" / (own + ".desktop"), "[Desktop Entry]\nName=x\n")
        path = self.old / ".config" / APPLETS
        path.write_text(path.read_text().replace("launchers=applications:here.desktop,applications:gone.desktop",
            "launchers=applications:org.videolan.VLC.desktop,applications:here.desktop,applications:net.nokyan.Resources.desktop"))
        put(self.home / ".config" / APPLETS, NEW_APPLETS)
        rows = {p["name"]: p["instead"]["app"] for p in self.person()["programs"]}
        self.assertEqual(rows, {"VLC media player": "vlc.desktop", "Resources": "org.gnome.Resources.desktop", "Draw": ""})
        # The dock's pins open the ones that are here.
        put(self.old / "Documents/a.txt")
        self.assertEqual(self.bring("setup", str(self.root), "test", "dock")["missing"], [])
        self.bring("apply")
        self.assertIn("launchers=applications:vlc.desktop,applications:here.desktop,applications:org.gnome.Resources.desktop",
                      self.read(APPLETS))

    def test_the_moving_wallpaper_comes_with_its_choices(self):
        self.old_setup()
        light = "co.goodinput.inputos.light"
        desk = "[Containments][{0}]\nlastScreen={1}\nplugin=org.kde.desktopcontainment\nwallpaperplugin={2}\n\n" \
               "[Containments][{0}][Wallpaper][{3}][General]\n{4}\n"
        path = self.old / ".config" / APPLETS
        path.write_text(path.read_text().replace("wallpaperplugin=org.kde.image", "wallpaperplugin=" + light) + "\n"
                        + desk.format(500, 0, light, light, "Look=Afterglow\nKeepMoving=true\nRecord=abc:1 2")
                        + "\n" + desk.format(501, 1, light, light, "Look=Shallows"))
        put(self.home / ".config" / APPLETS, NEW_APPLETS + "\n" + desk.format(70, 1, "org.kde.image", "org.kde.image", "Image=x")
            + "\n" + desk.format(71, 2, "org.kde.image", "org.kde.image", "Image=x"))
        before = self.read(APPLETS)
        # Only where this computer has it.
        self.assertNotIn("wallpaper", [p["id"] for p in self.person()["setup"]])
        put(self.share / "plasma/wallpapers" / light / "metadata.json", "{}")
        self.assertIn("wallpaper", [p["id"] for p in self.person()["setup"]])
        done = self.bring("setup", str(self.root), "test", "wallpaper")
        self.bring("apply")
        now = self.read(APPLETS)
        self.assertEqual(now.count("wallpaperplugin=" + light), 3)
        for place, look in ((1, "Afterglow"), (70, "Shallows"), (71, "Afterglow")):
            self.assertRegex(now, r"\[Containments\]\[%d\]\[Wallpaper\]\[co\.goodinput\.inputos\.light\]\[General\]\nLook=%s\n" % (place, look))
        self.assertNotIn("Record", now)
        self.bring("undo", done["id"])
        self.bring("apply")
        self.assertEqual(sorted(self.read(APPLETS).split()), sorted(before.split()))

    def test_a_made_up_look_doesnt_come(self):
        self.old_setup()
        self.shuffle()
        light = "co.goodinput.inputos.light"
        put(self.share / "plasma/wallpapers" / light / "metadata.json", "{}")
        put(self.old / ".local/state/shuffle/appearance/choices.json", '{"look": "dark"}')
        path = self.old / ".config" / APPLETS
        path.write_text("[Containments][5]\nlastScreen=0\nplugin=org.kde.desktopcontainment\nwallpaperplugin={0}\n\n"
                        "[Containments][5][Wallpaper][{0}][General]\nLook={1}\nImage=x\nWarmth=2\n".format(light, "L" * 5000))
        put(self.home / ".config" / APPLETS, NEW_APPLETS)
        for speed, state in (("99999999", "x" * 300000), ("-1", "[1]"), ("1e9", "{" * 9000), ("nan", '"a"')):
            put(self.old / ".config/kdeglobals", "[KDE]\nAnimationDurationFactor={}\n".format(speed))
            put(self.old / ".config/shuffle-settingsrc", "[Tuning]\nstate={}\nlookColorList=$(x)\n".format(state))
            self.bring("setup", str(self.root), "test", "look", "wallpaper")
            self.bring("apply")
            self.assertFalse((self.home / ".config/kdeglobals").exists())
            self.assertFalse((self.home / ".config/shuffle-settingsrc").exists())
        now = self.read(APPLETS)
        self.assertIn("Warmth=2", now)
        self.assertNotIn("Look=", now)
        self.assertNotIn("Image=", now)

    def test_the_whole_look_comes_and_goes_back(self):
        self.old_setup()
        self.shuffle()
        where = ".local/state/shuffle/appearance/choices.json"
        put(self.old / where, json.dumps({
            "look": "dark", "tint": {"primary": "#FEA69B", "strength": 25, "highlight": "#44DDDD", "paired": True},
            "pointer": "Shuffle-Ink", "pointer-size": 28, "icons": "Tela-dark"}))
        put(self.old / ".config/kdeglobals", "[General]\nXftAntialias=true\nXftHintStyle=hintslight\nXftSubPixel=rgb\n\n"
                                             "[KDE]\nAnimationDurationFactor=0.833\nwidgetStyle=Odd\n")
        put(self.old / ".config/shuffle-settingsrc", '[Tuning]\nstate={"look":"BearHead"}\n\n[Start]\nTourDone=find\n')
        put(self.home / where, json.dumps({"look": "light", "pointer": "Shuffle"}))
        done = self.bring("setup", str(self.root), "test", "look")
        self.bring("apply")
        asked = self.home / "asked"
        self.assertEqual(asked.read_text().split("\n")[:-1], [
            "look dark", "tint #FEA69B 25 pair:#44DDDD", "icons Tela-dark", "pointer Shuffle-Ink 28", "smoothing on slight rgb"])
        self.assertEqual(self.read("kdeglobals").split(), ["[KDE]", "AnimationDurationFactor=0.833"])
        self.assertEqual(self.read("shuffle-settingsrc").split(), ["[Tuning]", 'state={"look":"BearHead"}'])
        asked.unlink()
        self.bring("undo", done["id"])
        self.bring("apply")
        self.assertEqual(asked.read_text().split("\n")[:-1], ["look light", "pointer Shuffle", "tint none 0 look", "icons shuffle"])

    def test_a_settings_file_that_cannot_be_read_whole_is_left_alone(self):
        self.old_setup()
        put(self.home / ".config/kaduncerc", "")
        odd = b"[Odd]\nName=\xff\xfe\n" + b"# much\nFill=" + b"x" * (9 * 1024 * 1024) + b"\n"
        (self.home / ".config/kaduncerc").write_bytes(odd)
        self.bring("setup", str(self.root), "test", "cards")
        self.bring("apply")
        now = (self.home / ".config/kaduncerc").read_bytes()
        self.assertIn(b"Name=\xff\xfe\n", now)
        self.assertGreater(len(now), 9 * 1024 * 1024)

    def test_half_of_a_big_file_from_a_power_cut_goes(self):
        path = self.old / "Videos/a.bin"
        path.parent.mkdir()
        path.write_bytes(os.urandom(200 * 1024 * 1024))
        work = subprocess.Popen([str(BRING), "copy", str(self.root), "test"], stdout=subprocess.PIPE, text=True, env=self.env())
        work.stdout.readline()
        work.kill()
        work.communicate()
        self.assertEqual(self.bring("copy", str(self.root), "test")["copied"], 1)
        self.assertEqual([p.name for p in (self.home / "Videos").iterdir()], ["a.bin"])

    def test_a_name_comes_only_after_what_is_in_it(self):
        """A power cut can leave a new name with nothing in it, so files wait
        under names of their own until the drive has them."""
        put(self.old / "Documents/a.txt", "one")
        put(self.old / "Documents/deep/b.txt", "two")
        os.utime(self.old / "Documents/deep", (1000000000, 1000000000))
        # What such a cut left behind goes, whoever wrote it down.
        put(self.home / "Documents/deep/.0123456789abcdef.split-rock-part", "half")
        spec = runpy.run_path(str(BRING), run_name="bring")
        names, said, real = spec["Copy"].settle.__globals__, [], spec["on_the_drive"]

        def waited(places):
            said.append(sorted(p.name for p in (self.home / "Documents").rglob("*") if p.is_file()))
            real(places)
        names.update(HOME=str(self.home), KEPT=str(self.home / ".kept"), PROJECTS=str(self.home / ".kept/projects.json"),
                     USER_DIRS=str(self.home / "none"), on_the_drive=waited)
        held = signal.getsignal(signal.SIGTERM)
        self.addCleanup(signal.signal, signal.SIGTERM, held)
        with contextlib.redirect_stdout(io.StringIO()) as out:
            names["copy"](str(self.root), "test", ["documents"])
        self.assertEqual(json.loads(out.getvalue().strip().split("\n")[-1])["copied"], 2)
        self.assertTrue(said and all(re.fullmatch(r"\.[0-9a-f]{16}\.split-rock-part", n) for n in said[0]), said)
        self.assertEqual(sorted(p.name for p in (self.home / "Documents").rglob("*")), ["a.txt", "b.txt", "deep"])
        # The folder was here already, so its own time stays as it is now.
        self.assertGreater((self.home / "Documents/deep").stat().st_mtime, 1000000001)

    def test_what_is_here_already_needs_no_more_room(self):
        put(self.old / "Documents/a.txt", "a" * 5000)
        put(self.old / "Documents/b.txt", "b" * 300)
        rows = lambda: [(i["size"], i["same"]) for i in self.person()["items"]]
        self.assertEqual(rows(), [(5300, 0)])
        self.bring("copy", str(self.root), "test")
        self.assertEqual(rows(), [(5300, 5300)])
        put(self.home / "Documents/b.txt", "c" * 300)
        self.assertEqual(rows(), [(5300, 5000)])
        # The room set aside for the record is given back.
        self.assertEqual([p for p in self.home.rglob("room")], [])

    def test_a_packed_file_is_not_taken_for_one_only_online(self):
        online = runpy.run_path(str(BRING), run_name="bring")["only_online"]
        put(self.old / "packed.txt", "words " * 2000)
        put(self.old / "empty.bin", "\0" * 9000)
        looks = types.SimpleNamespace(st_size=9000, st_blocks=0)
        self.assertFalse(online(self.old / "packed.txt", looks, "windows"))
        self.assertTrue(online(self.old / "empty.bin", looks, "windows"))
        self.assertFalse(online(self.old / "empty.bin", looks, "linux"))

    def test_folders_keep_their_time_and_a_cut_short_bring_can_be_undone(self):
        put(self.old / "Pictures/2009/a.jpg", "one")
        os.utime(self.old / "Pictures/2009", (1250000000, 1250000000))
        self.bring("copy", str(self.root), "test", "pictures")
        self.assertEqual(int((self.home / "Pictures/2009").stat().st_mtime), 1250000000)
        path = self.old / "Videos/a.bin"
        path.parent.mkdir()
        path.write_bytes(os.urandom(200 * 1024 * 1024))
        work = subprocess.Popen([str(BRING), "copy", str(self.root), "test", "videos"], stdout=subprocess.PIPE, text=True, env=self.env())
        work.stdout.readline()
        work.kill()
        work.communicate()
        self.assertEqual([b["items"] for b in self.bring("brought")["brought"]], [["Videos"], ["Pictures"]])

    # ---- kept on a USB drive

    def usb(self):
        self.stick = self.base / "usb"
        self.stick.mkdir(exist_ok=True)
        return str(self.stick)

    def save(self, *arguments, fails=False):
        return self.bring("save", str(self.root), self.usb(), *arguments, fails=fails)

    def test_a_windows_pc_kept_on_a_usb_drive_comes_back(self):
        user = self.windows()
        put(user / "Documents/cv.docx", "words", 1000)
        with open(user / "Documents/online.docx", "wb") as file:
            file.truncate(100000)
        put(self.base / "usb/Pat's things from Windows/mine.txt", "someone else's")
        before = tree(self.root)
        saved = self.save("Pat")
        self.assertEqual(saved, {"saved": False, "finished": True, "folder": "Pat's things from Windows 2", "files": 5,
                                 "size": saved["size"], "online": 1, "left": 0,
                                 "missing": [{"what": "Documents/online.docx", "why": "only in OneDrive, not on the PC"}]})
        self.assertEqual(tree(self.root), before)
        self.assertEqual(self.bring("saves", self.usb())["saves"][0]["folder"], saved["folder"])
        folder = self.stick / saved["folder"]
        self.assertEqual((folder / "Documents/cv.docx").read_text(), "words")
        self.assertIn("online.docx", (folder / "Not copied.txt").read_text())
        self.assertFalse(list(folder.rglob("NTUSER*")) + list(folder.rglob("Login*")))
        # Windows is erased now; the USB drive is all there is.
        shutil.rmtree(self.root)
        self.root = self.stick
        person = self.person()
        self.assertEqual((person["name"], person["kind"], person["system"]), ("Pat", "saved", "Windows"))
        self.assertEqual(self.ids(person), ["documents", "fonts", "bookmarks/chrome", "bookmarks/firefox", "notes"])
        self.assertEqual([p["id"] for p in person["setup"]], ["look", "wallpaper", "dock"])
        self.assertEqual(sorted(p["id"] for p in person["programs"]), ["chrome", "photos", "photoshop", "spotify", "valorant", "word"])
        done = self.bring("copy", str(self.stick), person["id"])
        self.assertEqual((done["copied"], done["left"], done["unsaved"]), (5, 0, 1))
        # What the save couldn't take is still named, though Windows is gone.
        self.assertEqual(Path(done["list"]).read_text(), "Never saved to the USB drive:\n"
                         "Documents/online.docx  (only in OneDrive, not on the PC)\n")
        # However long that list is, only so much of it is copied.
        (self.stick / person["id"] / "Not copied.txt").write_text("a\u202e  (why)\n" * 10002)
        done = self.bring("copy", str(self.stick), person["id"])
        self.assertEqual(done["unsaved"], 10002)
        listed = Path(done["list"]).read_text().split("\n")
        self.assertEqual((len(listed), listed[1], listed[-2]), (10003, "a   (why)", "and 2 more, in the list on the USB drive"))
        self.assertEqual((self.home / "Documents/cv.docx").stat().st_mtime, 1000)
        self.assertTrue((self.home / "Documents/Gooseberry/Sticky Notes/Sticky note 1.md").is_file())
        self.bring("setup", str(self.stick), person["id"])
        self.bring("apply")
        self.assertIn("wallpapers/Lake house.jpg", self.read(APPLETS))
        self.assertIn("google-chrome.desktop", self.read("shuffledockrc"))

    def test_dates_a_usb_drive_cannot_hold_come_back(self):
        user = self.windows()
        for name, when in (("old", -5 * 10 ** 8), ("new", 5 * 10 ** 9), ("worked on", 10 ** 9)):
            put(user / f"Documents/{name}.txt", name, when)
        saved = self.save("Pat")
        folder = self.stick / saved["folder"] / "Documents"
        # As a FAT drive gives them, in a time zone west of here.
        os.utime(folder / "old.txt", (315532800 + 6 * 3600,) * 2)
        os.utime(folder / "new.txt", (4354819199 + 6 * 3600,) * 2)
        os.utime(folder / "worked on.txt", (315532800 + 400 * 86400,) * 2)
        self.bring("copy", str(self.stick), folder.parent.name)
        self.assertEqual([(self.home / "Documents" / f"{n}.txt").stat().st_mtime for n in ("old", "new", "worked on")],
                         [-5 * 10 ** 8, 5 * 10 ** 9, 315532800 + 400 * 86400])

    def test_a_file_windows_encrypted_is_said_so(self):
        said = runpy.run_path(str(BRING), run_name="bring")["why_not"](OSError(errno.EOPNOTSUPP, "Operation not supported"))
        self.assertIn("encrypted", said)

    def test_a_linux_home_kept_on_a_usb_drive_comes_back(self):
        self.old_setup()
        put(self.old / ".config/shufflekeyboardrc", "[General]\nHaptics=true\nAccessToken=hush\n")
        put(self.old / "Documents/what: why?.txt", "odd", 1000)
        put(self.old / "Documents" / ("\u00fc" * 127), "long")
        put(self.old / "Documents/Same.txt", "upper")
        put(self.old / "Documents/same.txt", "lower")
        put(self.old / "Projects/run.sh", "run")
        (self.old / "Projects/run.sh").chmod(0o755)
        (self.old / "Projects/go").symlink_to("run.sh")
        (self.old / "Projects/out").symlink_to("/etc/passwd")
        straight = [p["id"] for p in self.person()["setup"]]
        saved = self.save("test")
        folder = self.stick / saved["folder"]
        names = [p.name for p in folder.rglob("*")]
        self.assertFalse([n for n in names if set(n) & set('<>:"|?*')])
        self.assertEqual(len({str(p).casefold() for p in folder.rglob("*")}), len(names))
        self.assertFalse([p for p in folder.rglob("*") if p.is_symlink()])
        self.assertNotIn("hush", "".join(p.read_text(errors="replace") for p in folder.rglob("*") if p.is_file()))
        person = self.bring("look", str(self.stick))["people"][0]
        self.assertEqual([p["id"] for p in person["setup"]], straight)
        self.assertEqual(self.bring("copy", str(self.stick), person["id"])["left"], 1)
        here = self.home / "Documents"
        self.assertEqual((here / ("\u00fc" * 127)).read_text(), "long")
        self.assertEqual((here / "what: why?.txt").read_text(), "odd")
        self.assertEqual(((here / "Same.txt").read_text(), (here / "same.txt").read_text()), ("upper", "lower"))
        self.assertEqual((self.home / "Projects/run.sh").stat().st_mode & 0o777, 0o755)
        self.assertEqual(os.readlink(self.home / "Projects/go"), "run.sh")
        self.assertFalse(os.path.lexists(self.home / "Projects/out"))

    def test_a_save_cut_short_is_not_offered_and_carries_on(self):
        for n in range(6):
            path = self.old / "Videos/{}.bin".format(n)
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(os.urandom(40 * 1024 * 1024))
        work = subprocess.Popen([str(BRING), "save", str(self.root), self.usb(), "test"], stdout=subprocess.PIPE, text=True, env=self.env())
        while json.loads(work.stdout.readline())["done"] < 50 * 1024 * 1024:
            pass
        work.send_signal(signal.SIGTERM)
        self.assertIn("Stopped", json.loads(work.communicate()[0].strip().split("\n")[-1])["refused"])
        self.assertEqual(self.bring("saves", self.usb())["saves"], [])
        self.assertFalse([p for p in self.stick.rglob("*part")])
        first = next(self.stick.rglob("0.bin"))
        kept = first.stat().st_ino
        saved = self.save("test")
        self.assertEqual((saved["folder"], saved["files"]), ("Pat Test's things from CachyOS", 6))
        self.assertEqual(first.stat().st_ino, kept)
        self.assertEqual(len(self.bring("saves", self.usb())["saves"]), 1)

    def test_a_file_that_reads_back_different_is_never_saved(self):
        put(self.old / "Documents/a.txt", "right")
        # As a failing drive would: the bytes change once they are written.
        hurt = self.base / "hurt.py"
        code = BRING.read_text().replace("        self.stage, self.done = \"check\", 0\n",
                                         "        self.stage, self.done = \"check\", 0\n"
                                         "        open(self.inside('Documents/a.txt'), 'w').write('wrong')\n")
        self.assertNotEqual(code, BRING.read_text())
        hurt.write_text(code)
        done = subprocess.run([sys.executable, str(hurt), "save", str(self.root), self.usb(), "test"], capture_output=True, text=True, env=self.env())
        self.assertIn("came back different", json.loads(done.stdout.strip().split("\n")[-1])["refused"])
        self.assertEqual(self.bring("saves", self.usb())["saves"], [])
        # The save's own files are read back as well.
        for file in ("files.jsonl", "setup.json"):
            hurt.write_text(BRING.read_text().replace(
                "        self.same(at, text", "        if at.endswith('{}'):\n            open(self.inside(at), 'w').write('wrong')\n"
                "        self.same(at, text".format(file)))
            done = subprocess.run([sys.executable, str(hurt), "save", str(self.root), self.usb(), "test"], capture_output=True, text=True, env=self.env())
            self.assertIn("came back different", json.loads(done.stdout.strip().split("\n")[-1])["refused"])
            self.assertEqual(self.bring("saves", self.usb())["saves"], [])
        self.save("test")
        self.assertEqual(next(self.stick.rglob("a.txt")).read_text(), "right")

    def test_a_usb_drive_cannot_reach_beyond_its_places(self):
        put(self.old / "Documents/a.txt")
        folder = self.stick_of(self.save("test"))
        about = json.loads((folder / "inputOS setup/setup.json").read_text())
        good = about["items"][0]
        for to in (["home", ".config/autostart"], ["home", "../x"], ["data", "applications"], ["home", "/etc"], ["home", "."],
                   ["documents", "../.ssh"], ["else", "x"], "home", ["home"]):
            about["items"] = [dict(good, to=to)]
            (folder / "inputOS setup/setup.json").write_text(json.dumps(about))
            self.assertEqual(self.bring("look", str(self.stick))["people"][0]["items"], [], to)
        # Whatever the drive calls it, an app's profile comes only by its own
        # name, and never into one that is in use here.
        put(self.home / ".local/share/output-browser-gecko/profile/prefs.js", "mine")
        put(folder / "Documents/profile/key4.db", "theirs")
        put(folder / "Documents/profile/chrome/output.uc.js", "theirs")
        put(folder / "Documents/run.sh", "theirs")
        put(self.home / ".local/share/output-browser-gecko/run.sh", "mine")
        about["items"] = [dict(good, to=["data", "output-browser-gecko"]), dict(good, id="app/x", kind="app", to=["documents", "x"])]
        (folder / "inputOS setup/setup.json").write_text(json.dumps(about))
        items = self.bring("look", str(self.stick))["people"][0]["items"]
        self.assertEqual([(i["id"], i["title"], i["kind"], i.get("here")) for i in items],
                         [("app/output", "Output Browser", "app", True), ("folder/x", "Documents", "other", None)])
        self.bring("copy", str(self.stick), folder.name)
        self.assertEqual([p.name for p in (self.home / ".local/share/output-browser-gecko/profile").iterdir()], ["prefs.js"])
        self.bring("copy", str(self.stick), folder.name, "app/output")
        kit = self.home / ".local/share/output-browser-gecko"
        self.assertEqual(sorted(p.name for p in kit.rglob("*") if p.is_file()), ["compatibility.ini", "key4.db", "prefs.js", "profiles.json", "run.sh"])
        self.assertEqual((kit / "run.sh").read_text(), "mine")
        shutil.rmtree(self.home / "Documents")
        shutil.rmtree(folder / "Documents/profile")
        (folder / "Documents/run.sh").unlink()
        about["items"] = [good, dict(good, folder="../.."), dict(good, folder="inputOS setup/x"), 5]
        (folder / "inputOS setup/setup.json").write_text(json.dumps(about))
        listed = folder / "inputOS setup/files.jsonl"
        listed.write_text("\n".join(json.dumps(e) for e in (
            {"at": "Documents/a.txt", "name": "../../b.txt", "mode": 0o4777, "size": 1, "mtime": 0},
            {"at": "Documents/../up", "to": "a.txt"}, {"at": 5}, {"at": "Documents/l", "to": "../../x"})) + "\nnot json\n[1]\n")
        done = self.bring("copy", str(self.stick), folder.name)
        self.assertEqual(done["copied"], 1)
        self.assertEqual(sorted(str(p.relative_to(self.home)) for p in self.home.rglob("*") if ".local" not in str(p)), ["Documents", "Documents/a.txt"])
        self.assertEqual((self.home / "Documents/a.txt").stat().st_mode & 0o7777, 0o777)

    def test_a_save_copied_onto_an_old_drive_does_not_hide_its_people(self):
        def with_save():
            put(self.root / "Pat's things from Windows/inputOS setup/setup.json", json.dumps(
                {"version": 1, "name": "Pat", "kind": "windows", "system": "Windows", "items": []}))
            return [(p["id"], p["kind"]) for p in self.bring("look", str(self.root))["people"]]
        put(self.old / ".config/x")
        self.assertEqual(with_save(), [("test", "linux")])
        self.windows()
        self.assertEqual(with_save(), [("Pat", "windows")])
        self.assertTrue(self.save("Pat")["finished"])
        # What the installer adds beside a save's own files is nothing to it.
        put(self.stick / "Pat's things from Windows/inputOS setup/source.json", "{}")
        person, = self.bring("look", self.usb())["people"]
        copied = self.bring("copy", self.usb(), person["id"])
        self.assertEqual((person["kind"], copied["left"]), ("saved", 0))
        self.assertFalse(list(self.home.rglob("source.json")))

    def test_a_fat_drive_leaves_out_what_it_cannot_hold(self):
        put(self.old / "Documents/a.txt")
        with open(self.old / "Documents/film.mkv", "wb") as file:
            file.truncate(4 * GB)
        big = self.person()["items"][0]["big"]
        self.assertEqual(big, {"files": ["film.mkv"], "size": 4 * GB})
        put(self.base / "bin/findmnt", "#!/bin/sh\necho vfat\n")
        (self.base / "bin/findmnt").chmod(0o755)
        env = dict(self.env(), PATH="{}/bin:{}".format(self.base, os.environ["PATH"]))
        done = subprocess.run([str(BRING), "save", str(self.root), self.usb(), "test"], capture_output=True, text=True, env=env)
        saved = json.loads(done.stdout.strip().split("\n")[-1])
        self.assertEqual((saved["files"], saved["left"]), (1, 1))
        self.assertIn("film.mkv  (too big for this USB drive", (self.stick_of(saved) / "Not copied.txt").read_text())

    def stick_of(self, saved):
        return self.stick / saved["folder"]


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
        # As the real one does, a flat list unless NAME is asked for.
        self.tool("lsblk", """case ",$4," in *,NAME,*) exec cat "{0}/disks.json" ;; esac
exec python3 -c 'import json
def flat(devices):
    for device in devices:
        inner = device.pop("children", [])
        yield device
        yield from flat(inner)
print(json.dumps({{"blockdevices": list(flat(json.load(open("{0}/disks.json"))["blockdevices"]))}}))'""".format(self.base))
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
               "XDG_RUNTIME_DIR": str(self.base), "SPLIT_ROCK_BRING_TEST": "1",
               "SPLIT_ROCK_SAVED_THINGS": str(self.base / "note")}
        done = subprocess.run([str(BRING), *arguments], input=text, capture_output=True, text=True, env=env)
        return json.loads(done.stdout.strip().split("\n")[-1])

    def test_offers_other_systems_not_this_one(self):
        self.assertEqual([(d["device"], d["locked"]) for d in self.bring("drives")["drives"]],
                         [("/dev/n3", False), ("/dev/n10", True)])
        self.assertIn("refused", self.bring("open", "/dev/n8"))

    def test_a_locked_drive_in_use_is_this_computer(self):
        self.disks["blockdevices"][0]["children"][4]["children"] = [
            {"path": "/dev/mapper/luks", "type": "crypt", "fstype": "btrfs", "size": 300 * GB,
             "mountpoints": ["/var/log", "/home", "/"]}]
        self.write()
        self.assertEqual([d["device"] for d in self.bring("drives")["drives"]], ["/dev/n3"])
        for device in ("/dev/n10", "/dev/mapper/luks"):
            self.assertIn("refused", self.bring("open", device))

    def test_a_sleeping_system_is_not_opened(self):
        self.disks["blockdevices"][0]["children"].append({"path": "/dev/n9", "fstype": "swsuspend", "size": GB})
        self.disks["blockdevices"].append({"path": "/dev/m", "type": "disk", "children": [
            {"path": "/dev/m1", "fstype": "ntfs", "size": 300 * GB, "mountpoints": [str(self.base)]}]})
        self.write()
        self.assertIn("asleep", self.bring("open", "/dev/n3")["refused"])
        self.assertEqual(self.bring("open", "/dev/m1"), {"folder": str(self.base)})

    def test_a_usb_drive_is_offered_and_the_install_stick_is_not(self):
        self.disks = {"blockdevices": [{"path": "/dev/s", "type": "disk", "model": "SanDisk Ultra ", "hotplug": True, "children": [
            {"path": "/dev/s1", "fstype": "exfat", "size": 60 * GB, "hotplug": True, "mountpoints": [None]},
            {"path": "/dev/s2", "fstype": "vfat", "label": "INPUTOS", "size": 64 << 20, "hotplug": True, "mountpoints": [None]}]},
            {"path": "/dev/n", "type": "disk", "children": [{"path": "/dev/n1", "fstype": "vfat", "size": 9 * GB, "hotplug": False}]}]}
        self.write()
        for disks in ("unlocked", "mounted"):
            shown = json.loads(json.dumps(self.disks))
            shown["blockdevices"][0]["children"][0]["mountpoints"] = [str(self.base / "stick")]
            (self.base / (disks + ".json")).write_text(json.dumps(shown))
        # Nothing saved on it yet: it isn't worth a row.
        put(self.base / "stick/holiday.jpg")
        self.assertEqual(self.bring("drives")["drives"], [])
        self.write()
        put(self.base / "stick/Pat's things from Windows/inputOS setup/setup.json", json.dumps(
            {"version": 1, "name": "Pat", "kind": "windows", "system": "Windows", "items": [], "size": 5, "files": 1, "saved": 9}))
        drive, = self.bring("drives")["drives"]
        self.assertEqual((drive["device"], drive["usb"], drive["model"]), ("/dev/s1", True, "SanDisk Ultra"))
        self.assertEqual(drive["saves"][0]["system"], "Windows")
        self.assertIn("mount -b /dev/s1 -o ro --no-user-interaction\nunmount -b /dev/s1\n", (self.base / "asked").read_text())

    def test_a_drive_open_in_another_account_is_named(self):
        self.disks = {"blockdevices": [{"path": "/dev/s", "type": "disk", "tran": "usb", "children": [
            {"path": "/dev/s1", "fstype": "exfat", "uuid": "2222-BBBB", "size": 60 * GB, "label": "KINGSTON",
             "mountpoints": [str(self.base / "run/media/pat/KINGSTON")]}]}]}
        self.write()
        self.assertEqual(self.bring("drives")["drives"], [])
        (self.base / "note").write_text(json.dumps({"version": 1, "uuid": "2222-BBBB", "folder": "Ann's things", "saved": 9}))
        drive, = self.bring("drives")["drives"]
        self.assertEqual((drive["label"], drive["elsewhere"], drive["awaited"]), ("KINGSTON", True, True))
        self.assertIn("Restart the computer", self.bring("open", "/dev/s1")["refused"])

    def test_whatever_the_installer_saved_to_is_found(self):
        # As lsblk shows real sticks: the signs are on the drive, not its
        # part, and a "4 GB" one is smaller than that.
        put(self.base / "stick/Pat's things from Windows/inputOS setup/setup.json", json.dumps(
            {"version": 1, "name": "Pat", "kind": "windows", "system": "Windows", "items": [], "size": 5, "files": 1, "saved": 9}))
        for sign in ({"rm": True}, {"tran": "usb"}, {"hotplug": True}, {}):
            for kind in ("vfat", "exfat", "ntfs", "ext4", "btrfs"):
                part = {"path": "/dev/s1", "fstype": kind, "size": 4293918720 - (1 << 20), "hotplug": False, "rm": False, "tran": None}
                self.disks = {"blockdevices": [dict({"path": "/dev/s", "type": "disk", "size": 4293918720, "hotplug": False, "rm": False,
                                                     "tran": "sata", "children": [part]}, **sign)]}
                self.write()
                for disks in ("unlocked", "mounted"):
                    shown = json.loads(json.dumps(self.disks))
                    shown["blockdevices"][0]["children"][0]["mountpoints"] = [str(self.base / "stick")]
                    (self.base / (disks + ".json")).write_text(json.dumps(shown))
                found = self.bring("drives")["drives"]
                self.assertEqual([(d["device"], len(d["saves"])) for d in found], [("/dev/s1", 1)] if sign else [], (sign, kind))
        # The same small drive with nothing saved on it isn't worth a row.
        shutil.rmtree(self.base / "stick")
        self.disks["blockdevices"][0]["rm"] = True
        self.write()
        self.assertEqual(self.bring("drives")["drives"], [])

    def test_things_an_install_saved_are_awaited_until_they_came(self):
        def save(folder, name, saved):
            put(self.base / "stick" / folder / "inputOS setup/setup.json", json.dumps(
                {"version": 1, "name": name, "kind": "windows", "system": "Windows", "items": [], "size": 5, "files": 1, "saved": saved}))
        pat, ann = {"folder": "Pat's things from Windows", "saved": 9}, {"folder": "Ann's things from Windows", "saved": 10}
        save(pat["folder"], "Pat", 9)
        self.disks = {"blockdevices": [{"path": "/dev/s", "type": "disk", "tran": "usb", "children": [
            {"path": "/dev/s1", "fstype": "exfat", "size": 60 * GB, "mountpoints": [str(self.base / "stick")]}]}]}
        self.write()
        note, answer = self.base / "note", self.base / ".local/share/split-rock/bring/saved-things.json"
        self.assertNotIn("awaited", self.bring("drives")["drives"][0])
        self.bring("later")
        self.assertFalse(answer.exists())
        note.write_text(json.dumps(dict(pat, version=1, uuid="2222-BBBB", others=[ann])))
        self.assertTrue(self.bring("drives")["drives"][0]["awaited"])
        self.bring("later")
        self.assertEqual(json.loads(answer.read_text()), {"came": [], "later": pat})
        # Whose are still on the drive is said; an earlier try of the same person's isn't.
        save(ann["folder"], "Ann", 10)
        save("Pat's things from Windows 2", "Pat", 8)
        done = self.bring("copy", str(self.base / "stick"), pat["folder"])
        self.assertEqual((done["result"], done["waiting"]), ("done", ["Ann"]))
        self.assertEqual(json.loads(answer.read_text())["came"], [pat])
        self.assertEqual(self.bring("copy", str(self.base / "stick"), ann["folder"])["waiting"], [])
        self.assertEqual(self.bring("copy", str(self.base / "stick"), pat["folder"])["waiting"], [])
        self.assertEqual(json.loads(answer.read_text())["came"], [pat, ann])
        # Taking a save's things back out asks for it again.
        back = self.bring("copy", str(self.base / "stick"), ann["folder"])["id"]
        self.assertEqual(self.bring("undo", back)["result"], "undone")
        self.assertEqual(json.loads(answer.read_text())["came"], [pat])
        self.bring("copy", str(self.base / "stick"), ann["folder"])
        # Not now afterwards takes nothing back.
        self.bring("later")
        self.assertEqual(json.loads(answer.read_text())["came"], [pat, ann])

    def test_no_log_is_written_to_a_drive_that_is_only_read(self):
        options = runpy.run_path(str(BRING), run_name="test")["mount_options"]
        rules = (BRING.parents[2] / "data/bring/90-split-rock-bring.rules").read_text()
        for kind in ("btrfs", "xfs", "f2fs"):
            asked = options(kind).split(",")
            self.assertEqual(asked[0], "ro")
            allowed = re.search(r'ENV\{{UDISKS_MOUNT_OPTIONS_{}_ALLOW\}}="([^"]+)"'.format(kind.upper()), rules).group(1).split(",")
            self.assertIn(asked[-1], allowed)
        self.tool("udisksctl", "echo 'Error mounting: GDBus.Error:org.freedesktop.UDisks2.Error.OptionNotPermitted: no' >&2; exit 1")
        self.disks["blockdevices"][0]["children"][3]["mountpoints"] = [None]
        self.write()
        self.assertIn("needs a restart", self.bring("open", "/dev/n8")["refused"])

    def test_opens_a_locked_drive_read_only_and_locks_it_again(self):
        self.assertIn("didn't open", self.bring("open", "/dev/n10", text="wrong\n")["refused"])
        self.assertEqual(self.bring("open", "/dev/n10", text="right\n")["folder"], "/run/media/test/old")
        # Cut short before it was closed: the same drive again, still ours.
        self.assertEqual(self.bring("open", "/dev/n10"), {"folder": "/run/media/test/old"})
        self.assertEqual(self.bring("close", "/dev/n10"), {"closed": True})
        asked = (self.base / "asked").read_text()
        self.assertIn("mount -b /dev/mapper/luks -o ro,subvolid=5,rescue=nologreplay", asked)
        self.assertNotIn("right", asked)
        self.assertTrue(asked.endswith("unmount -b /dev/mapper/luks\nlock -b /dev/n10\n"))
        for line in asked.split("\n"):
            if line.startswith("unlock"):
                self.assertIn("--read-only", line)


if __name__ == "__main__":
    unittest.main()
