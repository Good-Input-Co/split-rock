#!/usr/bin/env python3
"""split-rock-backup with the real restic, on made-up homes and drives: what
goes in comes back byte for byte, on another computer too, and nothing here is
lost when a drive is pulled out, fills up or goes bad on the way.

Each drive is a small one in memory, in a mount namespace of the test's own, so
pulling it out is taking its mount away. tests/real-backup.sh does the same on
real file systems. Needs restic and util-linux.

    test_backup.py [CLASS or CLASS.test...]
"""
import concurrent.futures
import ctypes
import hashlib
import json
import os
import random
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

BACKUP = Path(__file__).resolve().parents[1] / "src" / "backup" / "split-rock-backup"
PASSWORD = "correct horse battery"
MB = 1024 ** 2


def picture(home, dot=True):
    """Everything in a home that a person could miss: kinds, contents, times,
    permissions and links."""
    found = {}
    for at, folders, files in os.walk(os.fsencode(home)):
        below = os.path.relpath(at, os.fsencode(home))
        if below == b".":
            folders[:] = [f for f in folders if dot or not f.startswith(b".")]
            files = [f for f in files if dot or not f.startswith(b".")]
        for name in folders + files:
            path = os.path.join(at, name)
            info = os.lstat(path)
            key = os.path.normpath(os.path.join(below, name))
            if stat.S_ISLNK(info.st_mode):
                found[key] = ("link", os.readlink(path))
            elif stat.S_ISDIR(info.st_mode):
                found[key] = ("folder", stat.S_IMODE(info.st_mode), info.st_mtime_ns)
            else:
                with open(path, "rb") as file:
                    found[key] = ("file", stat.S_IMODE(info.st_mode), info.st_mtime_ns,
                                  hashlib.sha256(file.read()).hexdigest())
    return found


class Computer:
    """One made-up computer: a home, and split-rock-backup run in it."""

    def __init__(self, base, person):
        self.home = Path(base) / person
        self.home.mkdir(parents=True)

    def write(self, path, data, when=None):
        target = self.home / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data if isinstance(data, bytes) else data.encode())
        if when:
            os.utime(target, (when, when))
        return target

    def begin(self, *arguments, slow=False, **more):
        env = {"PATH": os.environ["PATH"], "HOME": str(self.home), "SPLIT_ROCK_BACKUP_MADE_UP": "1", **more}
        if slow:
            env["SPLIT_ROCK_RESTIC"] = str(slow_restic(self.home.parent))
        # As any person: without the administrator's way past permissions.
        return subprocess.Popen(["setpriv", "--bounding-set=-all", "--inh-caps=-all", "--no-new-privs",
                                 sys.executable, "-I", str(BACKUP), *map(str, arguments)],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)

    def ask(self, *arguments, password=None, **more):
        process = self.begin(*arguments, **more)
        out, err = process.communicate((password + "\n").encode() if password is not None else b"", timeout=120)
        return self.last(out, err)

    @staticmethod
    def last(out, err):
        if err.strip():
            raise AssertionError(err.decode())
        return json.loads(out.decode().strip().split("\n")[-1])

    def until_copying(self, process, step):
        """Reads its lines until files are on their way."""
        for line in process.stdout:
            found = json.loads(line)
            if found.get("step") == step and found.get("done", 0) > 0:
                return
        raise AssertionError("it ended before anything was copied")


def spoil(path):
    """A spot gone bad in the middle of a file."""
    held = bytearray(path.read_bytes())
    held[len(held) // 2:len(held) // 2 + 8] = bytes(8)
    path.chmod(0o600)
    path.write_bytes(held)


def slow_restic(folder):
    """restic at the pace of an old USB drive, so it can be stopped halfway."""
    path = Path(folder) / "slow-restic"
    if not path.exists():
        path.write_text('#!/bin/sh\nexec restic --limit-upload 12000 --limit-download 12000 "$@"\n')
        path.chmod(0o755)
    return path


class Case(unittest.TestCase):
    maxDiff = 4000

    def setUp(self):
        self.base = Path(tempfile.mkdtemp(prefix="split-rock-backup-"))
        self.addCleanup(shutil.rmtree, self.base, ignore_errors=True)
        self.pat = Computer(self.base / "old", "pat")
        self.random = random.Random(4)

    def drive(self, size=400, name="usb"):
        """A drive, plugged in. Its other mount keeps what is on it while it
        is out, as a real drive does."""
        self.held, self.usb = self.base / (name + "-itself"), self.base / name
        for path in (self.held, self.usb):
            path.mkdir()
        # Where a drive opens belongs to the system, not to the person.
        self.usb.chmod(0o555)
        subprocess.run(["mount", "-t", "tmpfs", "-o", "size={}m".format(size), "usb", self.held], check=True)
        self.addCleanup(subprocess.run, ["umount", "-l", self.held])
        self.plug()
        self.addCleanup(subprocess.run, ["umount", "-lq", self.usb])
        return self.usb

    def plug(self):
        subprocess.run(["mount", "--bind", self.held, self.usb], check=True)

    def pull(self):
        subprocess.run(["umount", "-l", self.usb], check=True)

    def started(self, who=None, size=400):
        who = who or self.pat
        answer = who.ask("start", self.drive(size), password=PASSWORD)
        self.assertTrue(answer.get("started"), answer)
        return answer["backup"]

    def well(self, answer):
        self.assertTrue(answer.get("done"), answer)
        return answer

    def noise(self, size):
        return self.random.randbytes(size)

    def comes_back(self, backup, date, was, name):
        """That a date still comes back whole, on a computer that has nothing
        but the password."""
        new = Computer(self.base / name, "someone")
        answer = self.well(new.ask("restore", backup, date, password=PASSWORD))
        self.assertEqual(answer["missing"], [])
        self.assertEqual(picture(new.home, dot=False), was)
        return new


class RoundTrip(Case):
    def fill(self):
        pat, old = self.pat, 1500000000
        pat.write("Documents/report.odt", "words", old)
        pat.write("Documents/Taxes /2025 [final]*?.pdf", self.noise(3 * MB), old + 1)
        pat.write("Documents/Übung für Zoë.txt", "ü", old + 2)
        pat.write("Documents/$HOME and !that.txt", "dollar", old + 3)
        pat.write("Pictures/empty.jpg", b"", old + 4)
        pat.write("loose.txt", "loose", old + 5)
        pat.write("Documents/run.sh", "#!/bin/sh\n").chmod(0o750)
        (pat.home / "Music" / "nothing here").mkdir(parents=True)
        (pat.home / "Documents" / "latest").symlink_to("report.odt")
        (pat.home / "Documents" / "away").symlink_to("/nowhere/at/all")
        with open(os.path.join(os.fsencode(pat.home), b"Documents", b"caf\xe9.txt"), "wb") as file:
            file.write(b"not proper text")
        pat.write(".config/app/settings", "mine")
        pat.write(".ssh/id_ed25519", "secret").chmod(0o600)
        pat.write(".cache/big", self.noise(MB))
        pat.write(".local/share/Trash/files/old.txt", "gone")
        pat.write(".var/app/org.app.App/cache/x", "again")
        pat.write(".var/app/org.app.App/data/x", "kept")

    def test_everything_comes_back_on_another_computer(self):
        self.fill()
        was = picture(self.pat.home, dot=False)
        backup = self.started()
        done = self.well(self.pat.ask("run"))
        self.assertEqual(done["missed"], [])
        new = self.comes_back(backup, "latest", was, "new")
        self.assertFalse((new.home / ".ssh").exists())
        self.assertFalse((new.home / ".local/share/split-rock/backup/coming-back").exists())
        # The settings come when they are asked for by name.
        self.well(new.ask("restore", backup, "latest", ".ssh", ".var", password=PASSWORD))
        self.assertEqual((new.home / ".ssh/id_ed25519").read_text(), "secret")
        self.assertEqual((new.home / ".ssh/id_ed25519").stat().st_mode & 0o777, 0o600)
        self.assertTrue((new.home / ".var/app/org.app.App/data/x").exists())
        self.assertFalse((new.home / ".var/app/org.app.App/cache").exists())
        # What is made again by itself never went in.
        for folder, hidden in ((".cache", "big"), (".local/share", "Trash")):
            names = [i["name"] for i in new.ask("look", backup, "latest", folder, password=PASSWORD).get("items", [])]
            self.assertNotIn(hidden, names)

    def test_one_file_from_an_older_date(self):
        self.fill()
        backup = self.started()
        first = self.well(self.pat.ask("run"))["date"]
        self.pat.write("Documents/report.odt", "ruined")
        self.well(self.pat.ask("run"))
        self.assertEqual(len(self.pat.ask("dates", backup)["dates"]), 2)
        answer = self.well(self.pat.ask("restore", backup, first, "Documents/report.odt"))
        self.assertEqual((self.pat.home / "Documents/report.odt").read_text(), "ruined")
        self.assertEqual((self.pat.home / answer["beside"][0]).read_text(), "words")
        self.assertRegex(answer["beside"][0], r"^Documents/report \(from backup \d+ \w+ \d+\)\.odt$")

    def test_another_computer_carries_on(self):
        self.fill()
        backup = self.started()
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "patricia")
        self.assertEqual(new.ask("use", backup, password="not this one")["error"], "password")
        self.assertIsNone(new.ask("status")["backup"])
        self.assertTrue(new.ask("use", backup, password=PASSWORD)["started"])
        new.write("Documents/new.txt", "new")
        self.well(new.ask("run"))
        self.assertEqual(len(new.ask("dates", backup)["dates"]), 2)
        self.assertEqual(new.ask("status")["last"]["missed"], 0)

    def test_what_cannot_be_read_is_named_and_the_rest_is_kept(self):
        self.fill()
        self.pat.write("Documents/shut.txt", "closed").chmod(0)
        backup = self.started()
        done = self.well(self.pat.ask("run"))
        self.assertEqual(done["missed"], ["Documents/shut.txt"])
        self.assertEqual(self.pat.ask("status")["missed"], ["Documents/shut.txt"])
        self.assertIn("report.odt", [i["name"] for i in self.pat.ask("look", backup, "latest", "Documents")["items"]])

    def test_another_drive_in_the_home_stays_out(self):
        self.fill()
        (self.pat.home / "Online [mine]").mkdir()
        subprocess.run(["mount", "-t", "tmpfs", "online", self.pat.home / "Online [mine]"], check=True)
        self.addCleanup(subprocess.run, ["umount", "-l", self.pat.home / "Online [mine]"])
        self.pat.write("Online [mine]/far.txt", "far away")
        files = self.pat.ask("size")["files"]
        backup = self.started()
        self.assertEqual(self.well(self.pat.ask("run"))["files"], files)
        names = [i["name"] for i in self.pat.ask("look", backup, "latest")["items"]]
        self.assertNotIn("Online [mine]", names)
        self.assertIn("Documents", names)

    def test_a_name_that_is_not_proper_text_at_the_top(self):
        self.fill()
        for name in (b"caf\xe9.odt", b"r\xe9sum\xe9s/old.odt"):
            path = os.path.join(os.fsencode(self.pat.home), name)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as file:
                file.write(b"kept")
        was = picture(self.pat.home, dot=False)
        backup = self.started()
        self.well(self.pat.ask("run"))
        self.comes_back(backup, "latest", was, "new")

    def test_a_backup_from_when_the_clock_ran_ahead(self):
        self.fill()
        backup = self.started()
        ahead = self.well(self.pat.ask("run"))["date"]
        # As restic keeps a date made then.
        key = next((self.pat.home / ".local/share/split-rock/backup").glob("*.key"))
        subprocess.run(["restic", "--repo", Path(backup, "files"), "--password-file", key, "--no-cache", "rewrite", "--forget",
                        "--new-time", "2090-01-01 00:00:00", ahead], check=True, capture_output=True)
        note = self.pat.home / ".local/share/split-rock/backup/backup.json"
        note.write_text(json.dumps(dict(json.loads(note.read_text()), thinned=3786912000)))
        self.pat.write("Documents/report.odt", "newer")
        now = self.well(self.pat.ask("run"))["date"]
        self.assertLess(json.loads(note.read_text())["thinned"], time.time() + 60)
        dates = [row["date"] for row in self.pat.ask("dates", backup)["dates"]]
        self.assertEqual(dates[0], now)
        self.comes_back(backup, "latest", picture(self.pat.home, dot=False), "new")
        self.assertEqual(self.pat.ask("remove", now)["error"], "newest")
        self.assertEqual(self.pat.ask("remove", dates[1])["removed"], 1)

    def test_about_json_gone(self):
        self.fill()
        backup = self.started()
        self.well(self.pat.ask("run"))
        was, about = picture(self.pat.home, dot=False), Path(backup, "about.json")
        for n, loss in enumerate((about.unlink, lambda: about.write_bytes(b""))):
            loss()
            self.assertIs(self.pat.ask("status")["here"], True)
            self.assertTrue(self.pat.ask("dates", backup)["dates"])
            found = Computer(self.base / "looks{}".format(n), "x").ask("find", self.usb)["backups"]
            self.assertEqual([(one["person"], one["backup"]) for one in found], [("pat", backup)])
            self.comes_back(backup, "latest", was, "new{}".format(n))
            self.well(self.pat.ask("run"))
            self.assertEqual(json.loads(about.read_text())["id"], self.pat.ask("status")["id"])
        about.unlink()
        new = Computer(self.base / "carries-on", "pat")
        self.assertTrue(new.ask("use", backup, password=PASSWORD)["started"])
        self.well(new.ask("run"))


class Passwords(Case):
    def test_wrong_password_and_a_new_one(self):
        self.pat.write("Documents/a.txt", "a")
        usb = self.drive()
        self.assertEqual(self.pat.ask("start", usb, password="short")["error"], "short")
        self.assertEqual(os.listdir(usb), [])
        # Two ways one keyboard or another may write the same letter.
        backup = self.pat.ask("start", usb, password="caf\u00e9 au lait")["backup"]
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        for wrong in ("cafe au lait", "", "Caf\u00e9 au lait"):
            self.assertEqual(new.ask("dates", backup, password=wrong)["error"], "password")
            self.assertEqual(new.ask("restore", backup, "latest", password=wrong)["error"], "password")
        self.assertFalse((new.home / "Documents").exists())
        self.assertEqual(len(new.ask("dates", backup, password="cafe\u0301 au lait")["dates"]), 1)
        # Forgotten: this computer's own key sets another, and the old one
        # stops working.
        self.assertTrue(self.pat.ask("password", password="a brand new one")["changed"])
        self.assertEqual(new.ask("dates", backup, password="caf\u00e9 au lait")["error"], "password")
        self.assertEqual(len(new.ask("dates", backup, password="a brand new one")["dates"]), 1)
        self.well(self.pat.ask("run"))
        # An old one that couldn't be taken off is said, not passed over.
        keeps = self.base / "keeps-keys"
        keeps.write_text('#!/bin/sh\ncase "$*" in *"key remove"*) exit 1;; esac\nexec restic "$@"\n')
        keeps.chmod(0o755)
        answer = self.pat.ask("password", password="and another one", SPLIT_ROCK_RESTIC=str(keeps))
        self.assertIs(answer["old_opens"], True)
        self.assertEqual(len(new.ask("dates", backup, password="a brand new one")["dates"]), 2)
        self.assertIs(self.pat.ask("password", password="and a last one")["old_opens"], False)
        for old in ("a brand new one", "and another one"):
            self.assertEqual(new.ask("dates", backup, password=old)["error"], "password")

    def test_password_is_kept_nowhere(self):
        self.pat.write("Documents/a.txt", "a")
        usb = self.drive()
        process, shown = self.pat.begin("start", usb), set()
        process.stdin.write((PASSWORD + "\n").encode())
        process.stdin.close()
        while process.poll() is None:
            for pid in filter(str.isdigit, os.listdir("/proc")):
                try:
                    if str(self.usb).encode() in Path("/proc", pid, "cmdline").read_bytes():
                        shown.update(Path("/proc", pid, part).read_bytes() for part in ("cmdline", "environ"))
                except OSError:
                    pass
        process.stdout.close()
        process.stderr.close()
        self.assertGreater(len(shown), 4)
        self.assertFalse([one for one in shown if PASSWORD.encode() in one])
        self.well(self.pat.ask("run"))
        for folder in (self.pat.home, usb):
            for at, _, names in os.walk(folder):
                for name in names:
                    self.assertNotIn(PASSWORD.encode(), Path(at, name).read_bytes())
        key = next((self.pat.home / ".local/share/split-rock/backup").glob("*.key"))
        self.assertEqual(key.stat().st_mode & 0o777, 0o600)

    def test_stop_leaves_the_drive_alone(self):
        self.pat.write("Documents/a.txt", "a")
        backup = self.started()
        self.well(self.pat.ask("run"))
        self.assertEqual(self.pat.ask("start", self.usb, password=PASSWORD)["error"], "already")
        self.assertTrue(self.pat.ask("stop")["stopped"])
        self.assertIsNone(self.pat.ask("status")["backup"])
        self.assertEqual(len(self.pat.ask("dates", backup, password=PASSWORD)["dates"]), 1)
        self.assertEqual([b["name"] for b in self.pat.ask("find", self.usb)["backups"]], [os.path.basename(backup)])

    def test_stop_and_delete_takes_only_the_backup(self):
        self.pat.write("Documents/a.txt", "a")
        games = {"SteamLibrary/steamapps/common/game.bin": self.noise(MB), "letter.txt": b"not a backup"}
        backup = Path(self.started())
        for name, data in games.items():
            path = self.usb / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        was = picture(self.pat.home, dot=False)
        self.well(self.pat.ask("run"))
        # Not while its drive is away: it says so, and backups go on.
        self.pull()
        self.assertEqual(self.pat.ask("stop", "delete")["error"], "away")
        self.plug()
        self.assertTrue(self.pat.ask("status")["here"])
        self.assertEqual(self.pat.ask("stop", "delete"), {"stopped": True})
        # Nothing of it is left, and nothing else is touched.
        self.assertFalse((self.usb / "Backups").exists())
        for name, data in games.items():
            self.assertEqual((self.usb / name).read_bytes(), data)
        self.assertEqual(picture(self.pat.home, dot=False), was)
        self.assertEqual(sorted(p.name for p in (self.pat.home / ".local/share/split-rock/backup").iterdir()), ["running"])
        # Plugged in again, day after day, nothing starts.
        self.pull()
        self.plug()
        self.assertEqual(self.pat.ask("daily"), {"skipped": "none"})
        self.assertFalse((self.usb / "Backups").exists())
        self.assertFalse(backup.exists())

    def test_what_could_not_be_deleted_is_said(self):
        self.pat.write("Documents/a.txt", "a")
        backup = Path(self.started())
        self.well(self.pat.ask("run"))
        shut = backup / "files" / "data"
        shut.chmod(0o500)
        self.assertEqual(self.pat.ask("stop", "delete"), {"stopped": True, "left": str(backup)})
        # Half of a backup is offered to nobody, and nothing runs again.
        self.assertEqual(self.pat.ask("find", self.usb)["backups"], [])
        self.assertEqual(self.pat.ask("daily"), {"skipped": "none"})
        shut.chmod(0o700)

    def test_stop_and_delete_leaves_another_backup(self):
        self.pat.write("Documents/a.txt", "a")
        self.started()
        self.well(self.pat.ask("run"))
        sam = Computer(self.base / "other", "sam")
        sam.write("Documents/b.txt", "b")
        theirs = sam.ask("start", self.usb, password=PASSWORD)["backup"]
        self.well(sam.ask("run"))
        self.assertEqual(self.pat.ask("stop", "delete"), {"stopped": True})
        self.assertEqual([b["backup"] for b in self.pat.ask("find", self.usb)["backups"]], [theirs])
        self.assertEqual(len(sam.ask("dates", theirs)["dates"]), 1)

    def test_a_link_on_the_drive_never_deletes_anything_here(self):
        self.pat.write("Documents/a.txt", "a")
        kept = [self.pat.write(".config/app/" + name, name) for name in ("config", "keys/one", "data/two")]
        backup = Path(self.started())
        self.well(self.pat.ask("run"))
        app = self.pat.home / ".config" / "app"
        for name in ("files", "spare"):
            aside = self.usb / "aside"
            (backup / name).rename(aside)
            (backup / name).symlink_to(app)
            self.assertEqual(self.pat.ask("stop", "delete")["error"], "failed")
            (backup / name).unlink()
            aside.rename(backup / name)
        # Inside it, a link goes and what it leads to stays.
        for name in ("files/config", "files/keys", "files/data", "spare/keys"):
            path = backup / name
            path.unlink() if path.is_file() else shutil.rmtree(path)
            path.symlink_to(app / name.split("/")[1])
        self.assertEqual(self.pat.ask("stop", "delete"), {"stopped": True})
        self.assertFalse((self.usb / "Backups").exists())
        self.assertTrue(all(path.exists() for path in kept))

    def test_a_folder_that_is_not_this_backup_is_never_deleted(self):
        self.pat.write("Documents/a.txt", "a")
        backup = Path(self.started())
        self.well(self.pat.ask("run"))
        # A link in its place, and then one whose own word for itself is gone.
        moved = self.usb / "elsewhere"
        backup.rename(moved)
        backup.symlink_to(moved)
        self.assertEqual(self.pat.ask("stop", "delete")["error"], "failed")
        backup.unlink()
        moved.rename(backup)
        (backup / "about.json").unlink()
        self.assertEqual(self.pat.ask("stop", "delete")["error"], "failed")
        self.assertTrue((backup / "files" / "config").exists())
        self.assertTrue(self.pat.ask("status")["here"])
        self.assertTrue(self.pat.ask("stop")["stopped"])
        self.assertEqual(self.pat.ask("daily"), {"skipped": "none"})


class ForTheCard(Case):
    def test_what_goes_in_and_what_is_in_it(self):
        self.pat.write("Documents/letter.txt", "first", when=1_700_000_000)
        self.pat.write("Pictures/one.jpg", self.noise(MB), when=1_700_000_000)
        self.pat.write(".config/app.conf", "set", when=1_700_000_000)
        parts = {p["name"]: p for p in self.pat.ask("size")["parts"]}
        self.assertEqual({n: p["files"] for n, p in parts.items()}, {"Documents": 1, "Pictures": 1, ".": 1})
        self.assertEqual(self.pat.ask("size")["parts"][0]["name"], "Pictures")
        backup = self.started()
        self.well(self.pat.ask("run"))
        self.assertEqual({p["new"] for p in self.pat.ask("size")["parts"]}, {0})
        self.pat.write("Documents/later.txt", "later", when=time.time() + 5)
        self.assertEqual({p["name"]: p["new"] for p in self.pat.ask("size")["parts"]}["Documents"], 1)
        inside = {i["name"]: i for i in self.pat.ask("weigh", backup, "latest")["items"]}
        self.assertEqual(inside["Pictures"], {"name": "Pictures", "files": 1, "size": MB})
        self.assertIn(".config", inside)
        self.assertGreater(self.pat.ask("dates", backup)["room"], MB)

    def test_another_backup_takes_its_place(self):
        self.pat.write("Documents/letter.txt", "first")
        first = self.started()
        self.well(self.pat.ask("run"))
        self.assertEqual(self.pat.ask("start", self.usb, password=PASSWORD)["error"], "already")
        # One that can't be made leaves the one there is.
        self.assertEqual(self.pat.ask("start", self.usb, "instead", password="short")["error"], "short")
        self.assertEqual(self.pat.ask("status")["backup"], str(first))
        second = self.pat.ask("start", self.usb, "instead", password=PASSWORD)["backup"]
        self.assertNotEqual(second, str(first))
        self.well(self.pat.ask("run"))
        # The first one's files are still there to get, with no password.
        self.assertEqual(len(self.pat.ask("dates", first)["dates"]), 1)
        self.assertTrue(self.pat.ask("use", first, "instead", password=PASSWORD).get("started"))
        self.assertEqual(self.pat.ask("status")["backup"], str(first))


class PulledOut(Case):
    def setUp(self):
        super().setUp()
        self.pat.write("Documents/a.txt", "first")
        self.backup = self.started()
        self.first = self.well(self.pat.ask("run"))["date"]
        self.was = picture(self.pat.home, dot=False)

    def test_halfway_through_a_backup(self):
        for n in range(12):
            self.pat.write("Videos/{}.mp4".format(n), self.noise(6 * MB))
        process = self.pat.begin("run", slow=True)
        self.pat.until_copying(process, "copy")
        self.pull()
        out, err = process.communicate(timeout=30)
        self.assertEqual(Computer.last(out, err)["error"], "unplugged")
        status = self.pat.ask("status")
        self.assertEqual((status["here"], status["failed"], status["last"]["date"]), (False, "unplugged", self.first))
        # While it is out nothing is written where it was.
        self.assertEqual(self.pat.ask("run")["error"], "away")
        self.assertEqual(os.listdir(self.usb), [])
        self.plug()
        self.comes_back(self.backup, self.first, self.was, "between")
        self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])
        self.comes_back(self.backup, "latest", picture(self.pat.home, dot=False), "after")
        self.comes_back(self.backup, self.first, self.was, "older")

    def test_halfway_through_getting_files_back(self):
        for n in range(12):
            self.pat.write("Videos/{}.mp4".format(n), self.noise(6 * MB))
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        new.write("Documents/mine.txt", "here already")
        before = picture(new.home, dot=False)
        process = new.begin("restore", self.backup, "latest", slow=True)
        process.stdin.write((PASSWORD + "\n").encode())
        process.stdin.flush()
        new.until_copying(process, "bring")
        self.pull()
        out, err = process.communicate(timeout=30)
        self.assertEqual(Computer.last(out, err)["error"], "unplugged")
        self.assertEqual(picture(new.home, dot=False), before)
        self.plug()
        self.well(new.ask("restore", self.backup, "latest", password=PASSWORD))
        after = picture(new.home, dot=False)
        self.assertEqual({k: v for k, v in after.items() if v[0] == "file" and not k.endswith(b"mine.txt")},
                         {k: v for k, v in picture(self.pat.home, dot=False).items() if v[0] == "file"})

    def test_the_power_going(self):
        for n in range(12):
            self.pat.write("Videos/{}.mp4".format(n), self.noise(6 * MB))
        # What dies under this program keeps its number, as if another program
        # had been given it after a restart (PR_SET_CHILD_SUBREAPER).
        ctypes.CDLL(None).prctl(36, 1, 0, 0, 0)
        process = self.pat.begin("run", slow=True)
        self.pat.until_copying(process, "copy")
        # Everything at once, with no chance to tidy up.
        for pid in filter(str.isdigit, os.listdir("/proc")):
            try:
                if str(self.usb).encode() in Path("/proc", pid, "cmdline").read_bytes():
                    os.kill(int(pid), signal.SIGKILL)
            except OSError:
                pass
        process.kill()
        process.communicate()
        # Nobody was left to write it down, and the card says it all the same.
        self.assertEqual(self.pat.ask("status")["failed"], "cut")
        self.comes_back(self.backup, self.first, self.was, "between")
        # What was written last can be left empty, restic's own copies too.
        copies = [path for path in (self.pat.home / ".cache/split-rock/backup").rglob("*") if path.is_file()]
        self.assertTrue([path for path in copies if path.name == "version"])
        for path in copies:
            path.chmod(0o600)
            path.write_bytes(b"")
            os.utime(path, (1, 1))
        self.assertEqual(len(self.pat.ask("dates", self.backup)["dates"]), 1)
        self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])
        self.comes_back(self.backup, "latest", picture(self.pat.home, dot=False), "after")

    def test_what_a_fat_drive_keeps_of_the_newest_files(self):
        """There a file that had just got its name is left empty when the
        power goes, and restic then opens nothing at all."""
        key = next((self.pat.home / ".local/share/split-rock/backup").glob("*.key"))
        files = Path(self.backup, "files")
        self.pat.write("Documents/new.txt", "new")
        kept = {path for kind in ("snapshots", "index") for path in (files / kind).iterdir()}
        self.well(self.pat.ask("run"))
        def cut():
            for kind in ("snapshots", "index"):
                for path in set((files / kind).iterdir()) - kept:
                    path.chmod(0o600)
                    path.write_bytes(b"")
            (files / "locks" / ("0" * 64)).write_bytes(b"")
            (files / "keys" / ("0" * 64)).write_bytes(b"")
        cut()
        # On another computer, and on this one.
        self.comes_back(self.backup, self.first, self.was, "between")
        self.assertEqual([row["date"] for row in self.pat.ask("dates", self.backup)["dates"]], [self.first])
        self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])
        self.comes_back(self.backup, "latest", picture(self.pat.home, dot=False), "after")

    def test_one_bad_date_or_key_does_not_cost_the_others(self):
        self.pat.write("Documents/new.txt", "new")
        second = self.well(self.pat.ask("run"))["date"]
        path = Path(self.backup, "files", "snapshots", second)
        whole = path.read_bytes()
        path.chmod(0o600)
        path.write_bytes(whole[:50] + b"\0" * 9 + whole[59:])
        self.comes_back(self.backup, self.first, self.was, "between")
        # The person's password still opens it when this computer's key is bad.
        listed = subprocess.run(["restic", "--repo", Path(self.backup, "files"), "--no-cache", "--json", "key", "list"],
                                env=dict(os.environ, RESTIC_PASSWORD=PASSWORD), capture_output=True, text=True)
        [other] = [key["id"] for key in json.loads(listed.stdout) if key["userName"] != "password"]
        [path] = Path(self.backup, "files", "keys").glob(other + "*")
        path.chmod(0o600)
        path.write_bytes(path.read_bytes()[:-9] + b"012345678")
        self.comes_back(self.backup, "latest", self.was, "after")

    def test_one_bad_list_of_what_is_where(self):
        """On a new computer, which has no copy of its own to go by."""
        [index] = Path(self.backup, "files", "index").iterdir()
        spoil(index)
        self.comes_back(self.backup, "latest", self.was, "after")
        self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])

    def test_the_small_files_everything_hangs_on(self):
        files = Path(self.backup, "files")
        config, keys = files / "config", files / "keys"
        whole = config.read_bytes()

        def emptied():
            config.chmod(0o600)
            config.write_bytes(b"")

        for number, harm in enumerate((config.unlink, emptied, lambda: spoil(config), lambda: shutil.rmtree(keys),
                                       lambda: [spoil(key) for key in keys.iterdir()])):
            harm()
            self.comes_back(self.backup, "latest", self.was, "after{}".format(number))
            self.assertEqual(config.read_bytes(), whole)
            self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])

    def test_a_password_that_no_longer_opens_it_is_said(self):
        for folder in ("files", "spare"):
            for key in Path(self.backup, folder, "keys").iterdir():
                if json.loads(key.read_text())["username"] == "password":
                    spoil(key)
        self.assertEqual(self.pat.ask("run")["error"], "no-password")
        status = self.pat.ask("status")
        self.assertEqual(status["failed"], "no-password")
        self.assertGreater(status["last"]["time"], status["made"])
        self.assertTrue(self.pat.ask("password", password="another long one")["changed"])
        self.assertEqual(self.pat.ask("status")["failed"], "")
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        self.well(new.ask("restore", self.backup, "latest", password="another long one"))

    def test_nothing_is_packed_again_on_fat(self):
        """Not even small pieces into one: the old ones would go before FAT has
        the new one down."""
        for number in range(12):
            self.pat.write("Documents/new.txt", "new {}".format(number))
            self.well(self.pat.ask("run"))
        data = Path(self.backup, "files", "data")
        before = {path.name for path in data.glob("*/*")}
        as_fat = ("import sys, types; engine = types.ModuleType('engine'); sys.argv[0] = sys.argv.pop(1); "
                  "exec(compile(open(sys.argv[0]).read(), sys.argv[0], 'exec'), engine.__dict__); "
                  "engine.kind_of = lambda path: 'vfat'; engine.main()")
        done = subprocess.run([sys.executable, "-c", as_fat, BACKUP, "remove", self.first], capture_output=True,
                              text=True, env={"PATH": os.environ["PATH"], "HOME": str(self.pat.home),
                                              "SPLIT_ROCK_BACKUP_MADE_UP": "1"})
        self.assertEqual(json.loads(done.stdout.strip().split("\n")[-1]).get("removed"), 1, done.stdout + done.stderr)
        self.assertLessEqual({path.name for path in data.glob("*/*")}, before)
        self.assertTrue(self.pat.ask("check", "all")["sound"])

    def test_what_was_half_written_does_not_stay(self):
        half = Path(self.backup, "files", "data", "ab", "ab" * 32 + "-tmp-123456")
        trying = Path(self.backup, ".trying-0123abcd")
        for path in (half, trying):
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(self.noise(MB))
        note = self.pat.home / ".local/share/split-rock/backup/backup.json"
        note.write_text(json.dumps(dict(json.loads(note.read_text()), unclean=True)))
        self.assertEqual(self.well(self.pat.ask("run"))["missed"], [])
        self.assertFalse(half.exists() or trying.exists())

    def test_one_spot_that_cannot_be_read(self):
        """restic tries for a quarter of an hour, then names what it is in. The
        drive itself still answers."""
        sick = self.base / "sick"
        sick.write_text("#!/bin/sh\ncase \"$*\" in *\" restore \"*) ;; *) exec restic \"$@\";; esac\nrestic \"$@\"\n"
                        "echo 'Load(<data/30bf>, 9, 0) failed: read x: input/output error' >&2\n"
                        "echo '{\"message_type\":\"error\",\"error\":{\"message\":\"input/output error\"},"
                        "\"during\":\"restore\",\"item\":\"/Documents/a.txt\"}' >&2\nexit 1\n")
        sick.chmod(0o755)
        new = Computer(self.base / "sick-new", "pat")
        answer = self.well(new.ask("restore", self.backup, "latest", password=PASSWORD, SPLIT_ROCK_RESTIC=str(sick)))
        self.assertEqual(answer["missing"], ["Documents/a.txt"])
        self.assertTrue((new.home / "Documents").exists())

    def test_a_restic_still_at_work_is_left_alone(self):
        self.pat.write("Videos/long.mp4", self.noise(60 * MB))
        key = next((self.pat.home / ".local/share/split-rock/backup").glob("*.key"))
        files = Path(self.backup) / "files"
        by_hand = subprocess.Popen([slow_restic(self.base), "--repo", files, "--password-file", key, "--no-cache",
                                    "backup", self.pat.home / "Videos"], stdout=subprocess.DEVNULL)
        self.addCleanup(by_hand.wait)
        self.addCleanup(by_hand.kill)
        for _ in range(200):
            if any((files / "locks").iterdir()):
                break
            time.sleep(0.05)
        self.assertEqual(self.pat.ask("run")["error"], "busy")
        self.assertIsNone(by_hand.poll())

    def test_asked_to_stop(self):
        for n in range(12):
            self.pat.write("Videos/{}.mp4".format(n), self.noise(6 * MB))
        process = self.pat.begin("run", slow=True)
        self.pat.until_copying(process, "copy")
        self.assertEqual(self.pat.ask("run")["error"], "busy")
        process.send_signal(signal.SIGTERM)
        out, err = process.communicate(timeout=30)
        self.assertEqual(Computer.last(out, err)["error"], "stopped")
        self.well(self.pat.ask("run"))


class Trouble(Case):
    def test_full_drive(self):
        self.pat.write("Documents/a.txt", "first")
        self.pat.write("Videos/old.mp4", self.noise(20 * MB))
        backup = self.started(size=80)
        first = self.well(self.pat.ask("run"))
        was = picture(self.pat.home, dot=False)
        os.unlink(self.pat.home / "Videos/old.mp4")
        self.pat.write("Documents/a.txt", "second")
        self.pat.write("Videos/new.mp4", self.noise(20 * MB))
        self.well(self.pat.ask("run"))
        self.pat.write("Videos/too big.mp4", self.noise(45 * MB))
        free = shutil.disk_usage(self.usb).free
        self.assertEqual(self.pat.ask("run")["error"], "full")
        self.assertEqual(self.pat.ask("status")["failed"], "full")
        self.assertEqual(self.pat.ask("status")["why"], "The drive is full.")
        # What it had copied is gone again, and both dates are whole.
        self.assertGreater(shutil.disk_usage(self.usb).free, free - 2 * MB)
        self.comes_back(backup, first["date"], was, "first")
        # Making room is the person's choice, and never the newest.
        latest = self.pat.ask("dates", backup)["dates"][0]["date"]
        self.assertEqual(self.pat.ask("remove", latest)["error"], "newest")
        self.assertGreater(self.pat.ask("remove", first["date"])["freed"], 15 * MB)
        self.well(self.pat.ask("run"))
        self.comes_back(backup, "latest", picture(self.pat.home, dot=False), "latest")

    def test_first_backup_too_big_is_said_before_copying(self):
        self.pat.write("Videos/a.mp4", self.noise(40 * MB))
        self.started(size=40)
        answer = self.pat.ask("run")
        self.assertEqual(answer["error"], "full")
        self.assertGreater(answer["needed"], answer["free"])

    def test_drive_filled_to_the_brim_by_something_else(self):
        self.pat.write("Documents/a.txt", "first")
        backup = self.started(size=60)
        date = self.well(self.pat.ask("run"))["date"]
        was = picture(self.pat.home, dot=False)
        with self.assertRaises(OSError), open(self.usb / "film", "wb", buffering=0) as film:
            while True:
                film.write(b"x" * MB)
                os.fsync(film.fileno())
        self.pat.write("Documents/b.bin", self.noise(3 * MB))
        self.assertEqual(self.pat.ask("run")["error"], "full")
        self.comes_back(backup, date, was, "new")

    def test_drive_that_can_only_be_read(self):
        self.pat.write("Documents/a.txt", "first")
        backup = self.started()
        self.well(self.pat.ask("run"))
        subprocess.run(["mount", "-o", "remount,bind,ro", self.usb], check=True)
        self.assertEqual(self.pat.ask("run")["error"], "read-only")
        self.comes_back(backup, "latest", picture(self.pat.home, dot=False), "new")

    def stopped_from_the_start(self, why, words):
        """The daily run says why it can't, leaves it for the card, and
        doesn't try again every ten minutes."""
        process = self.pat.begin("daily")
        out, err = process.communicate(timeout=120)
        self.assertEqual((Computer.last(out, err)["error"], process.returncode), (why, 0))
        status = self.pat.ask("status")
        self.assertEqual((status["failed"], status["why"]), (why, words))
        self.assertEqual(self.pat.ask("daily"), {"skipped": "tried"})

    def a_day_later(self):
        note = self.pat.home / ".local/share/split-rock/backup/backup.json"
        kept = json.loads(note.read_text())
        kept["last"]["time"] = "2026-01-02T08:00:00+00:00"
        note.write_text(json.dumps(kept))

    def test_daily_on_a_drive_that_can_only_be_read(self):
        self.pat.write("Documents/a.txt", "first")
        self.started()
        self.well(self.pat.ask("run"))
        self.a_day_later()
        subprocess.run(["mount", "-o", "remount,bind,ro", self.usb], check=True)
        self.stopped_from_the_start("read-only", "The drive can only be read, not written to.")

    def test_daily_without_this_computers_key(self):
        self.pat.write("Documents/a.txt", "first")
        self.started()
        self.well(self.pat.ask("run"))
        self.a_day_later()
        next((self.pat.home / ".local/share/split-rock/backup").glob("*.key")).unlink()
        self.stopped_from_the_start(
            "password", "This computer's own key to the backup is gone. The backup still opens with its password.")

    def test_daily_when_the_first_one_does_not_fit(self):
        self.pat.write("Videos/a.mp4", self.noise(40 * MB))
        self.started(size=40)
        self.stopped_from_the_start("full", "The drive is full.")

    def test_damaged_drive(self):
        self.pat.write("Documents/good.txt", "good")
        for n in range(6):
            self.pat.write("Pictures/{}.jpg".format(n), self.noise(17 * MB))
        backup = self.started()
        self.well(self.pat.ask("run"))
        # A few bytes go bad inside the largest piece on the drive.
        packs = sorted(Path(backup, "files", "data").rglob("*"), key=lambda p: p.stat().st_size if p.is_file() else 0)
        packs[-1].chmod(0o600)
        with open(packs[-1], "r+b") as file:
            file.seek(5 * MB)
            file.write(b"\0" * 4096)
        self.assertEqual(self.pat.ask("check", "all")["error"], "damaged")
        told = self.pat.ask("status")
        self.assertIs(told["sound"], False)
        # The files it is in are named for the person.
        self.assertTrue(told["lost"])
        for lost in told["lost"]:
            self.assertRegex(lost["path"], r"^Pictures/\d\.jpg$")
        new = Computer(self.base / "new", "pat")
        answer = self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        self.assertTrue(answer["missing"])
        was, now = picture(self.pat.home, dot=False), picture(new.home, dot=False)
        # What came is whole; what isn't whole didn't come, and is named.
        for path in answer["missing"]:
            self.assertNotIn(path.encode(), now)
        self.assertEqual({k for k in was if k not in now}, {p.encode() for p in answer["missing"]})
        self.assertEqual({k: v for k, v in was.items() if k in now and v[0] == "file"},
                         {k: v for k, v in now.items() if v[0] == "file"})

    def test_a_damaged_folder_is_named_and_the_next_backup_puts_it_right(self):
        for n in range(3):
            self.pat.write("Documents/deep/{}.txt".format(n), "deep {}".format(n))
            self.pat.write("Music/{}.ogg".format(n), "tune {}".format(n))
        backup = self.started()
        self.well(self.pat.ask("run"))
        was = picture(self.pat.home, dot=False)
        # The smaller piece holds the folders. Whichever it hits, what doesn't
        # come back is said.
        piece = min(Path(backup, "files", "data").rglob("*"), key=lambda p: p.stat().st_size if p.is_file() else 1 << 40)
        whole = piece.read_bytes()
        piece.chmod(0o600)
        named = 0
        for at in range(0, len(whole) - 100, len(whole) // 12):
            piece.write_bytes(whole[:at] + bytes(64) + whole[at + 64:])
            new = Computer(self.base / "new{}".format(at), "pat")
            answer = new.ask("restore", backup, "latest", password=PASSWORD)
            if answer.get("done"):
                now = picture(new.home, dot=False)
                gone = [os.fsdecode(path) for path in was if path not in now]
                self.assertTrue(all(any((path + "/").startswith(one + "/") for one in answer["missing"]) for path in gone),
                                (gone, answer))
                named += bool(gone)
            else:
                self.assertEqual(answer["error"], "damaged")
        self.assertTrue(named)
        self.assertEqual(self.pat.ask("check", "all")["error"], "damaged")
        self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])
        self.comes_back(backup, "latest", was, "after")

    def test_what_is_gone_for_good_is_said_and_then_let_go(self):
        """Damage in an older date, in files that aren't here any more either."""
        # Alone in its piece, so that the spot is in it.
        self.pat.write("Videos/0.mp4", self.noise(2 * MB))
        backup = self.started()
        first = self.well(self.pat.ask("run"))["date"]
        pieces = [p for p in Path(backup, "files", "data").rglob("*") if p.is_file() and p.stat().st_size > MB]
        (self.pat.home / "Videos/0.mp4").unlink()
        self.pat.write("Documents/new.txt", "new")
        self.pat.write("Videos/1.mp4", self.noise(2 * MB))
        self.well(self.pat.ask("run"))
        for piece in pieces:
            spoil(piece)
        self.assertEqual(self.pat.ask("check", "all")["error"], "damaged")
        was = self.pat.ask("status")["last"]
        said = self.pat.ask("run")
        self.assertEqual(said["error"], "damaged")
        now = self.pat.ask("status")
        self.assertGreater(now["last"]["time"], was["time"])
        self.assertEqual([one["path"] for one in now["lost"]], ["Videos/0.mp4"])
        # What is here is whole again at once.
        self.comes_back(backup, "latest", picture(self.pat.home, dot=False), "between")
        # A drive that stumbles while the old dates are changed: they are put
        # back as they were, and it is tried again another day.
        stumbles = self.base / "stumbles"
        for number, end in enumerate(("", "; kill -9 $PPID")):
            stumbles.write_text("#!/bin/sh\nrestic \"$@\" || exit\ncase \"$*\" in *' repair snapshots '*) "
                                "echo 'read x: input/output error' >&2{};; esac\n".format(end))
            stumbles.chmod(0o755)
            process = self.pat.begin("run", SPLIT_ROCK_RESTIC=str(stumbles))
            process.communicate(b"", timeout=120)
            if end:
                self.assertEqual(process.returncode, -signal.SIGKILL)
            else:
                self.assertIn(first, [row["date"] for row in self.pat.ask("dates", backup)["dates"]])
        # Then the next one is quiet.
        self.well(self.pat.ask("run"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])
        self.assertGreaterEqual(len(self.pat.ask("dates", backup)["dates"]), 4)
        self.assertNotIn(first, [row["date"] for row in self.pat.ask("dates", backup)["dates"]])
        # As it was, it is kept for a week, and nothing it holds is tidied away.
        self.assertTrue(Path(backup, "broken", "before", first).exists())
        self.assertLess(time.time() - json.loads((self.pat.home / ".local/share/split-rock/backup/backup.json").read_text())["thinned"], 300)
        self.assertEqual(self.pat.ask("status")["lost"], [])

    def test_something_else_called_backups(self):
        usb = self.drive()
        (usb / "Backups").symlink_to(self.base)
        answer = self.pat.ask("start", usb, password=PASSWORD)
        self.assertIn("called Backups", answer["words"])
        self.assertEqual(os.listdir(usb), ["Backups"])

    def test_a_pipe_where_a_backup_would_say_what_it_is(self):
        made = self.drive() / "Backups/trap"
        made.mkdir(parents=True)
        os.mkfifo(made / "about.json")
        self.assertEqual(self.pat.ask("find", self.usb)["backups"], [])

    def test_no_restic(self):
        usb = self.drive()
        answer = self.pat.ask("start", usb, password=PASSWORD, SPLIT_ROCK_RESTIC="/nowhere/restic")
        self.assertEqual(answer["error"], "no-restic")
        self.assertEqual(os.listdir(usb), [])


class SlowDrive(Case):
    def test_a_slow_drive_is_not_taken_for_one_pulled_out(self):
        slow = self.base / "restic"
        slow.write_text("#!/bin/sh\nsleep 1\nexec {} \"$@\"\n".format(shutil.which("restic")))
        slow.chmod(0o755)
        answer = self.pat.ask("start", self.drive(), password=PASSWORD, SPLIT_ROCK_RESTIC=str(slow))
        self.assertTrue(answer.get("started"), answer)


class EveryDay(Case):
    def setUp(self):
        super().setUp()
        self.pat.write("Documents/letter.txt", "first")
        self.backup = self.started()
        self.note = self.pat.home / ".local/share/split-rock/backup/backup.json"

    def later(self, **changes):
        self.note.write_text(json.dumps(dict(json.loads(self.note.read_text()), **changes)))

    def test_once_a_day(self):
        long_ago = "2026-01-02T08:00:00+00:00"
        self.well(self.pat.ask("daily"))
        self.assertEqual(self.pat.ask("daily"), {"skipped": "done"})
        last = json.loads(self.note.read_text())["last"]
        self.later(last=dict(last, time=long_ago))
        self.well(self.pat.ask("daily"))
        # What needs the person isn't tried again and again.
        now = json.loads(self.note.read_text())["last"]["time"]
        self.later(last=dict(last, time=long_ago), failed="full", tried=now)
        self.assertEqual(self.pat.ask("daily"), {"skipped": "tried"})
        # A drive that came out is, as soon as it is back.
        self.later(failed="unplugged")
        self.pull()
        self.assertEqual(self.pat.ask("daily"), {"skipped": "away"})
        self.plug()
        self.well(self.pat.ask("daily"))

    def test_a_part_is_read_through_every_week(self):
        """All of it in sixteen weeks, and what it finds is put in again."""
        long_ago = {"time": "2026-01-02T08:00:00+00:00"}
        self.pat.write("Videos/long.mp4", self.noise(MB))
        self.well(self.pat.ask("daily"))
        for piece in Path(self.backup, "files", "data").rglob("*"):
            if piece.is_file() and piece.stat().st_size > MB // 2:
                spoil(piece)
        for week in range(16):
            self.later(looked=0, last=long_ago)
            said = self.pat.ask("daily")
            if "error" in said:
                break
        self.assertEqual(said["error"], "damaged")
        self.assertIs(self.pat.ask("status")["sound"], False)
        self.later(last=long_ago, tried=long_ago["time"])
        self.well(self.pat.ask("daily"))
        self.assertTrue(self.pat.ask("check", "all")["sound"])

    def test_nothing_set_up(self):
        self.assertEqual(Computer(self.base / "new", "someone").ask("daily"), {"skipped": "none"})

    def test_a_drive_that_is_in_but_not_open(self):
        """Opened for the backup and let go of after, by stand-ins for the
        system's own lsblk and udisksctl."""
        tools, is_open, asked = self.base / "tools", self.base / "is-open", self.base / "asked"
        tools.mkdir()
        disk = {"path": "/dev/made-up1", "type": "part", "uuid": "1234", "mountpoints": []}
        # A drive's partitions are inside it only where names are asked for:
        # without them lsblk answers with one flat list.
        def inside(part):
            return json.dumps({"blockdevices": [{"path": "/dev/made-up", "type": "disk", "children": [part]}]})
        for name, text in (
                ("lsblk", 'case "$*" in *NAME,*) ;; *) echo \'{3}\'; exit;; esac\n'
                          'if [ -e {0} ]; then echo \'{1}\'; else echo \'{2}\'; fi'.format(
                              is_open, inside(dict(disk, mountpoints=[str(self.usb)])), inside(disk),
                              json.dumps({"blockdevices": []}))),
                ("udisksctl", 'echo "$1" >> {1}\ncase $1 in mount) touch {0};; *) rm {0};; esac'.format(
                    is_open, asked))):
            (tools / name).write_text("#!/bin/sh\n" + text + "\n")
            (tools / name).chmod(0o755)
        self.later(drive="1234", folder=os.path.relpath(self.backup, self.usb))
        path = "{}:{}".format(tools, os.environ["PATH"])
        # One that can't be opened is written down, and not tried every time.
        opener, works = tools / "udisksctl", (tools / "udisksctl").read_text()
        opener.write_text("#!/bin/sh\nexit 1\n")
        self.assertEqual(self.pat.ask("daily", PATH=path)["error"], "closed")
        self.assertEqual(self.pat.ask("status", PATH=path)["failed"], "closed")
        self.assertEqual(self.pat.ask("daily", PATH=path), {"skipped": "tried"})
        self.later(tried="2026-01-02T08:00:00+00:00")
        opener.write_text(works)
        self.well(self.pat.ask("daily", PATH=path))
        self.assertEqual(asked.read_text().split(), ["mount", "unmount"])
        self.assertFalse(is_open.exists())
        self.assertFalse(self.pat.ask("status", PATH=path)["here"])


class NeverReplaced(Case):
    def test_what_is_here_stays(self):
        pat = self.pat
        pat.write("Documents/same.txt", "same")
        pat.write("Documents/differs.txt", "old")
        pat.write("Documents/folder here/x.txt", "x")
        pat.write("Documents/file here", "a file")
        pat.write("Documents/only there.txt", "only")
        pat.write(".config/app/settings", "old settings")
        pat.write(".newapp/settings", "new to it")
        pat.write(".profile", "old profile")
        backup = self.started()
        self.well(pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        new.write("Documents/same.txt", "same")
        new.write("Documents/differs.txt", "mine")
        new.write("Documents/folder here", "now a file")
        new.write("Documents/file here/y.txt", "now a folder")
        new.write(".config/app/settings", "my settings")
        new.write(".profile", "my profile")
        before = {k: v for k, v in picture(new.home).items() if v[0] == "file"}
        answer = self.well(new.ask("restore", backup, "latest", "Documents", ".config/app", ".newapp", ".profile",
                                   password=PASSWORD))
        now = picture(new.home)
        self.assertEqual({k: now.get(k) for k in before}, before)
        self.assertEqual(answer["same"], 1)
        self.assertEqual(answer["missing"], [])
        names = sorted(answer["beside"])
        self.assertEqual(len(names), 3, names)
        self.assertEqual((new.home / names[0]).read_text(), "old")
        self.assertTrue(names[1].startswith("Documents/file here (from backup"))
        self.assertEqual((new.home / names[2] / "x.txt").read_text(), "x")
        aside = new.home / answer["aside"]
        self.assertEqual((aside / ".config/app/settings").read_text(), "old settings")
        self.assertEqual((aside / ".profile").read_text(), "old profile")
        self.assertEqual((new.home / ".newapp/settings").read_text(), "new to it")
        # Asked twice, nothing comes twice.
        again = self.well(new.ask("restore", backup, "latest", "Documents", password=PASSWORD))
        self.assertEqual(again["brought"], 0, again)
        # Undo takes back only what came, and not what was changed since.
        new.write("Documents/only there.txt", "worked on since")
        undone = new.ask("undo", answer["id"])
        self.assertEqual(undone["kept"], ["Documents/only there.txt"])
        now = {k: v for k, v in picture(new.home).items()
               if v[0] == "file" and not k.startswith((b".local", b".cache"))}
        self.assertEqual({k: v for k, v in now.items() if k != b"Documents/only there.txt"}, before)
        self.assertFalse(aside.exists())
        self.assertEqual(len(list((new.home / ".local/share/Trash/info").iterdir())), 1)

    def test_cut_short_while_placing_then_worked_on(self):
        """A file waits under two names while it is placed. What the person
        does to theirs is never undone by bringing the rest."""
        self.pat.write("Documents/a.txt", "old")
        self.pat.write("Pictures/b.jpg", "picture")
        backup = self.started()
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        (new.home / "Pictures").mkdir()
        # A folder with no room left, which ends it after the first file.
        subprocess.run(["mount", "-t", "tmpfs", "-o", "size=4k,nr_inodes=1", "full", new.home / "Pictures"], check=True)
        self.assertEqual(new.ask("restore", backup, "latest", password=PASSWORD)["error"], "no-room-here")
        self.assertEqual((new.home / "Documents/a.txt").read_text(), "old")
        with open(new.home / "Documents/a.txt", "r+") as file:
            file.write("new words of my own")
        subprocess.run(["umount", new.home / "Pictures"], check=True)
        answer = self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        self.assertEqual((new.home / "Documents/a.txt").read_text(), "new words of my own")
        self.assertEqual(len(answer["beside"]), 1)
        self.assertEqual((new.home / answer["beside"][0]).read_text(), "old")
        # Undo takes back what both of them brought.
        self.assertEqual(new.ask("undo", answer["id"])["kept"], ["Documents/a.txt"])
        self.assertEqual({k for k, v in picture(new.home, dot=False).items() if v[0] == "file"}, {b"Documents/a.txt"})

    def test_each_app_is_judged_by_itself(self):
        """A new computer has a few apps' settings already. Those come beside;
        every other app gets its own back."""
        pat = self.pat
        pat.write(".config/kdeglobals", "old look")
        pat.write(".config/editor/settings", "old editor")
        pat.write(".config/painter/settings", "old painter")
        pat.write(".local/share/game/save", "level 9")
        pat.write(".local/share/player/list", "old list")
        pat.write(".var/app/org.a.B/config/x", "sandboxed")
        backup = self.started()
        self.well(pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        new.write(".config/kdeglobals", "new look")
        new.write(".config/painter/other", "new painter")
        new.write(".local/share/player/list", "new list")
        answer = self.well(new.ask("restore", backup, "latest", ".config", ".local", ".var", password=PASSWORD))
        read = lambda path: (new.home / path).read_text()
        self.assertEqual(read(".config/editor/settings"), "old editor")
        self.assertEqual(read(".local/share/game/save"), "level 9")
        self.assertEqual(read(".var/app/org.a.B/config/x"), "sandboxed")
        # Never two sets in one app's folder.
        self.assertEqual(read(".config/kdeglobals"), "new look")
        self.assertEqual(sorted(os.listdir(new.home / ".config/painter")), ["other"])
        self.assertEqual(read(".local/share/player/list"), "new list")
        aside = new.home / answer["aside"]
        self.assertEqual((aside / ".config/kdeglobals").read_text(), "old look")
        self.assertEqual((aside / ".config/painter/settings").read_text(), "old painter")
        self.assertEqual((aside / ".local/share/player/list").read_text(), "old list")
        self.assertFalse((aside / ".config/editor").exists())
        self.assertEqual(answer["missing"], [])

    def test_an_apps_settings_cut_short_go_on_in_place(self):
        """The half that came the first time is its own, not an app's from here."""
        for name in "ab":
            self.pat.write(".config/app/" + name, name)
        self.pat.write(".config/zoo/c", "c")
        backup = self.started()
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        new.write(".config/mine", "mine")
        kept = new.home / ".local/share/split-rock/backup"
        # As the power would leave it: placed in part, and listed.
        self.well(new.ask("restore", backup, "latest", ".config", password=PASSWORD))
        listed = next((kept / "brought").glob("*.jsonl"))
        number = listed.stem
        (new.home / ".config/app/b").unlink()
        shutil.rmtree(new.home / ".config/zoo")
        snapshot = json.loads(subprocess.run(
            ["restic", "-r", str(Path(backup) / "files"), "snapshots", "--json", "--no-lock"], capture_output=True,
            env={**os.environ, "RESTIC_PASSWORD": PASSWORD}).stdout)[-1]["id"]
        about = json.loads((Path(backup) / "about.json").read_text())
        stage = hashlib.sha256("\n".join([about["id"], snapshot, ".config"]).encode()).hexdigest()[:16]
        (kept / "coming-back").mkdir(mode=0o700, exist_ok=True)
        (kept / "coming-back" / (stage + ".id")).write_text(number)
        answer = self.well(new.ask("restore", backup, "latest", ".config", password=PASSWORD))
        self.assertEqual(answer["id"], number)
        self.assertEqual(answer["aside"], "")
        self.assertEqual((new.home / ".config/app/b").read_text(), "b")
        self.assertEqual((new.home / ".config/zoo/c").read_text(), "c")

    def test_a_folder_that_is_locked_here_stops_nothing_else(self):
        pat = self.pat
        pat.write("Books/a.txt", "a")
        pat.write("Locked/b.txt", "b")
        pat.write("Locked/below/c.txt", "c")
        pat.write("Videos/d.txt", "d")
        backup = self.started()
        self.well(pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        (new.home / "Locked").mkdir()
        (new.home / "Locked").chmod(0o555)
        answer = self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        self.assertEqual(answer["shut"], ["Locked/b.txt", "Locked/below"])
        self.assertEqual(answer["missing"], [])
        self.assertEqual(answer["brought"], 2)
        self.assertEqual((new.home / "Videos/d.txt").read_text(), "d")
        self.assertEqual(os.listdir(new.home / "Locked"), [])
        # Unlocked and asked again, only the rest comes.
        (new.home / "Locked").chmod(0o755)
        again = self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        self.assertEqual((again["brought"], again["shut"]), (2, []))
        self.assertEqual((new.home / "Locked/below/c.txt").read_text(), "c")

    def test_folders_that_can_only_be_read_come_and_go(self):
        """As the Go tools make theirs: Undo takes them out again, and nothing
        stays behind of what waited for its place."""
        pat = self.pat
        pat.write("go/mod/deep/a.go", "a")
        pat.write("go/mod/b.go", "b")
        for folder in ("go/mod/deep", "go/mod"):
            (pat.home / folder).chmod(0o555)
        backup = self.started()
        self.well(pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        answer = self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        self.assertEqual(answer["brought"], 2)
        self.assertEqual(stat.S_IMODE((new.home / "go/mod").stat().st_mode), 0o555)
        self.assertFalse((new.home / ".local/share/split-rock/backup/coming-back").exists())
        undone = new.ask("undo", answer["id"])
        self.assertEqual((undone["undone"], undone["kept"]), (2, []))
        self.assertFalse((new.home / "go").exists())
        # A file changed since stays, in a folder as it was.
        answer = self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        (new.home / "go/mod/b.go").write_text("mine now")
        self.assertEqual(new.ask("undo", answer["id"])["kept"], ["go/mod/b.go"])
        self.assertEqual(stat.S_IMODE((new.home / "go/mod").stat().st_mode), 0o555)

    def test_holes_take_no_room(self):
        """The disk of a virtual computer is mostly holes."""
        disk = self.pat.write("Machines/disk.raw", "")
        with open(disk, "r+b") as file:
            file.write(self.noise(3 * MB))
            file.truncate(600 * MB)
            file.seek(400 * MB)
            file.write(self.noise(MB))
        backup = self.started()
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        subprocess.run(["mount", "-t", "tmpfs", "-o", "size=500m", "small", new.home], check=True)
        self.addCleanup(subprocess.run, ["umount", "-l", new.home])
        self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        came = new.home / "Machines/disk.raw"
        self.assertEqual(came.stat().st_size, 600 * MB)
        self.assertLess(came.stat().st_blocks * 512, 60 * MB)
        self.assertEqual(subprocess.run(["cmp", disk, came]).returncode, 0)

    def test_a_link_never_leads_out(self):
        """A folder that is a link here is the person's own arrangement; one
        in the backup is only ever a link."""
        pat = self.pat
        pat.write("Documents/a.txt", "a")
        (pat.home / "Out").symlink_to(self.base)
        backup = self.started()
        self.well(pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        elsewhere = self.base / "elsewhere"
        elsewhere.mkdir()
        (new.home / "Documents").symlink_to(elsewhere)
        new.write("Out/keep.txt", "keep")
        self.well(new.ask("restore", backup, "latest", password=PASSWORD))
        self.assertEqual((elsewhere / "a.txt").read_text(), "a")
        self.assertFalse((new.home / "Out").is_symlink())
        self.assertEqual((new.home / "Out/keep.txt").read_text(), "keep")

    def test_paths_that_climb_out_are_refused(self):
        self.pat.write("Documents/a.txt", "a")
        backup = self.started()
        self.well(self.pat.ask("run"))
        for path in ("../x", "/etc/passwd", "Documents/../..", "", "Documents/none.txt"):
            self.assertEqual(self.pat.ask("restore", backup, "latest", path)["error"], "no-file", path)
        self.assertEqual(self.pat.ask("restore", backup, "deadbeef", "Documents")["error"], "no-date")

    def test_not_enough_room_here(self):
        self.pat.write("Videos/a.mp4", self.noise(20 * MB))
        backup = self.started()
        self.well(self.pat.ask("run"))
        new = Computer(self.base / "new", "pat")
        subprocess.run(["mount", "-t", "tmpfs", "-o", "size=15m", "small", new.home], check=True)
        self.addCleanup(subprocess.run, ["umount", "-l", new.home])
        self.assertEqual(new.ask("restore", backup, "latest", password=PASSWORD)["error"], "no-room-here")
        self.assertFalse((new.home / "Videos").exists())


def main():
    if not shutil.which("restic"):
        sys.exit("restic isn't installed; these tests prove what it does.")
    if os.environ.get("SPLIT_ROCK_OWN_MOUNTS"):
        unittest.main()
    # Each test in a mount namespace of its own, one for each processor.
    apart = ["unshare", "--mount"] if os.geteuid() == 0 else ["unshare", "--map-root-user", "--mount"]
    names = [test.id().removeprefix("__main__.")
             for case in unittest.defaultTestLoader.loadTestsFromModule(sys.modules["__main__"]) for test in case]
    names = [name for name in names if not sys.argv[1:] or name.startswith(tuple(sys.argv[1:]))]

    def one(name):
        return name, subprocess.run([*apart, sys.executable, __file__, name], capture_output=True, text=True,
                                    env=dict(os.environ, SPLIT_ROCK_OWN_MOUNTS="1"))

    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        failed = [(name, done.stderr) for name, done in pool.map(one, names) if done.returncode]
    for name, words in failed:
        print(words, flush=True)
    print("{} of {} backup tests passed.".format(len(names) - len(failed), len(names)))
    sys.exit(bool(failed or not names))


if __name__ == "__main__":
    main()
