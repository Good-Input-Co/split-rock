#!/usr/bin/env python3
"""split-rock-bring on made-up systems: a Linux one with Shuffle, laid out as
CachyOS lays out its drive, and a Windows one. Everything happens in folders of
the test's own; no drive is opened."""
import json
import os
import re
import shutil
import signal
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
        undone = self.bring("undo", done["id"])
        self.assertEqual((undone["trashed"], undone["kept"]), (1, 1))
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
            {"path": "/dev/n3", "fstype": "ntfs", "size": 3, "label": "Windows", "mountpoints": [None]},
            {"path": "/dev/n8", "fstype": "btrfs", "size": 8, "mountpoints": ["/home", "/"]},
            {"path": "/dev/n10", "fstype": "crypto_LUKS", "size": 10, "mountpoints": [None]}]}]}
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
            disks["blockdevices"][0]["children"][3]["children"] = [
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
