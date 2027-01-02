# Backups on another drive

How Backup keeps a copy of a person's files on another drive, and brings them back on
this computer or a new one.

- [How it's built](#how-its-built)
- [What is on the drive](#what-is-on-the-drive)
- [What goes in](#what-goes-in)
- [While it runs](#while-it-runs)
- [Every day](#every-day)
- [What you can count on](#what-you-can-count-on)
- [Testing it](#testing-it)

## How it's built

| Part | What it does |
| --- | --- |
| The Backup Helper | Sets a backup up, shows how the last one went and what the drive holds, brings files back, and fixes a full or damaged drive. It opens from Search or with `split-rock --card backup` |
| `split-rock-backup` | Does the work. It has no window, runs as the person and never as the administrator, and answers in JSON, one line at a time. Run it with no command to list them all |
| restic | Copies, locks and reads back the files. It's a separate open source program |
| Core | Says when a backup is overdue or needs the person (`CORE.md` § Backup) |

`DECISIONS.md` says why it works this way, and `LIMITATIONS.md` what it doesn't do.

When something stops a job, the answer has `error`, a short name for the program to act
on, and `words` for the person to read.

## What is on the drive

Everything is in one folder, `Backups/NAME on COMPUTER/`. Nothing outside it is touched.
The drive keeps what it had, and is never formatted.

| In the folder | What it's for |
| --- | --- |
| `files/` | restic's own store, locked |
| `about.json` | Whose backup it is and when it last ran. It can be read before a password is asked for |
| `spare/` | A second copy of the two small things nothing opens without: the store's `config` and its keys |
| `broken/` | Only after damage. It holds dates, keys and lists whose contents don't match their names, moved so the others open. It also holds what a repair replaced, until a week's tidying has gone well |
| `How to get these files back.txt` | How to get the files back on any computer without Split Rock |

**Two keys open it:**

- the password the person chose, on any computer
- this computer's own key, in `~/.local/share/split-rock/backup/`, which only that
  account can read

Passwords go to restic through pipes, never on a command line, in a file or in an
environment variable. On a new computer the Helper keeps the password in memory from
when it's typed until the files are back or the Helper closes.

**More than one backup** can be on a drive: another person's, or this computer's own from
before it was set up anew. The Helper lists them all, the newest first, each with its own
password. Once this computer has a backup of its own, the others on that drive are under
"Also on" the drive.

**Moving to another drive** starts a new backup there. The old one stays as it is and
still opens, because this computer keeps its key.

## What goes in

The whole home folder goes in, with apps' settings. These are left out:

- caches and the Trash
- Flathub's apps themselves. Their settings go in
- games downloaded by Steam
- Ask's models
- anything else mounted inside the home folder, such as another drive

A file that can't be read is named in the answer, and the rest goes in.

Each backup is kept under its date. Every date is complete, though only what changed is
copied.

| Kept | For how long |
| --- | --- |
| Every day | A month |
| Every week | Three months |
| Every month | Two years |
| The newest three | Always |

## While it runs

A backup, or a check of every file, can take hours. You can close its page or open
another Helper, and it goes on. The computer doesn't go to sleep meanwhile.

- The menu of Helpers shows how far it is. Opening Backup again shows it in full.
- A Helper that offers a restart says that the restart would stop the backup.
- Making room, changing the password and bringing files back do hold the window until
  they end.

## Every day

A systemd timer in the person's session, `split-rock-backup.timer`, looks every ten
minutes. If 20 hours have passed since the last backup and the drive is in, it backs up.

- It starts nothing until a backup is set up.
- It opens a drive that is plugged in but not open, and closes it again afterwards, so
  you can unplug it.
  A disk inside the computer stays open instead: the daily run can't open it again without
  an administrator.
- It waits while the battery is under 30%.
- If the drive comes out during a backup, it tries again when the drive is back.
- If the backup needs the person, as with a full drive, it tries once a day.
- It writes down what stopped a backup, even before the first file is copied. `status`
  gives that to the Helper.

**To stop it,** choose "Stop backing up here". The computer forgets the backup and its
key, so the timer has nothing to do. The backup on the drive stays, and its password
still opens it. If you choose to delete it too, only its own folder goes, and only if it
says it's this computer's backup.

## What you can count on

**Your files here**

- **Nothing here is replaced.** Files first come back into a folder of their own and are
  checked against the backup. Each then goes to its place only if nothing is there. The
  same file is left alone. One that differs goes beside it, as
  `letter (from backup 26 Dec 2026).odt`.
- **Apps' settings** come back only if you ask for them by name. Each app is judged by
  itself: one with no settings here gets its own back, and one that has some finds the old
  ones in `Settings from backup 26 Dec 2026/`. On a new computer that's mostly the
  desktop's own.
- **A folder here that can't be written to** stops nothing else. What belongs in it stays in
  the backup, and the Helper names the folder.
- **A virtual computer's disk** takes as much room as it used, not as much as it could grow
  to.
- **If bringing files back is cut short,** nothing is replaced, and starting again
  carries on.
- **You can undo it,** even if it took two goes. What came back goes to the Trash as one
  folder. A file you changed since stays.

**The backup**

- **A backup that is cut short loses nothing that was finished.** That's true if the
  drive is pulled out or fills up, the power goes, or you stop it. The next backup checks
  the drive, repairs its index and carries on.
- **The drive is never filled.** 256 MB stay free, because even removing an old date
  needs some room. A first backup that can't fit is refused before anything is copied.
  One that runs out of room later removes its unfinished part.
- **"Done" means it's on the drive.** Everything is written out before a job says so.
- **If a password stops opening it, it says so** while this computer still can, so you
  can set a new one.

**Damage**

- **It's reported.** `check` reads the store's structure and `check all` reads every
  byte. Once a week the daily backup reads a sixteenth of the store. Bringing files back
  names each file and folder that didn't come back whole, and brings the rest.
- **One bad spot costs only what is in it.** The rest is read around it at once.
- **What can be repaired is.** The next backup copies in again what a check found broken.
  If a file is gone from the computer too, it's named. After two backups in a row, the
  older dates go on without it, but never in a run where the drive itself failed to
  answer. Nothing is tidied away for a week after that.
- **On a FAT drive** a new file can be empty after a power cut. So old pieces are never
  packed together again there, and removing old dates gives back less room.

## Testing it

| Test | What it does |
| --- | --- |
| `tests/test_backup.py` | Runs the real restic on made-up homes and drives. It covers a drive pulled out, a power cut, full, read-only and damaged drives, wrong and forgotten passwords, and bringing files back on another computer |
| `tests/real-backup.sh` | Pulls a drive out halfway on ext4, btrfs and NTFS disk images. Run it by hand, as root |

Neither shows a whole system, with its own `lsblk`, `udisksctl`, session, timer and USB
port. If you change how a drive is found, opened or closed, also try it in a virtual
computer with an emulated USB stick:

1. Pull the stick out, fill it, put the computer to sleep with it in, and cut the power.
2. Bring the files back on another virtual computer with only the stick and its password.

**Why:** that is how we found that `lsblk` doesn't list a partition as part of its drive
unless you ask for names. Every stand-in in the tests had answered as if it did.
