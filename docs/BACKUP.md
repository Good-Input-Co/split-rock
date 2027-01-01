# Backups on another drive

`split-rock-backup` backs a person's files up to another drive and gets them
back, on this computer or a new, empty one. It is a program with no window, run
as the person and never as the administrator. It answers in JSON, one line at a
time, and lists its commands when run with none.

The Backup card runs it: Search finds it, and `split-rock --card backup` opens
it. The card sets a backup up, shows how the last one went and what the drive
holds, brings files back, and puts right a full or damaged drive. Core says
when a backup is overdue or needs the person (`CORE.md` § Backup).

restic does the copying, the locking and the reading back. The rulings are in
`docs/DECISIONS.md`, and what it does not do is in `docs/LIMITATIONS.md`.

## What is on the drive

`Backups/NAME on COMPUTER/` holds everything, and nothing outside it is
touched. The drive keeps what it had and is never formatted.

| In it | What it is for |
| --- | --- |
| `files/` | restic's own store, locked |
| `about.json` | Whose backup it is and when it last ran, readable before a password is asked |
| `spare/` | A second copy of the two small things nothing opens without: the store's `config` and its keys |
| `broken/` | Only after damage: dates, keys and lists that no longer hold what their name says, set aside so the others open; and what a mend replaced, as it was, until a week's tidying has gone well |
| `How to get these files back.txt` | The way back on any computer, without this program |

Two keys open it: the password the person picked, on any computer, and this
computer's own, in `~/.local/share/split-rock/backup/`, for its account alone to
read. Passwords go to restic through pipes, never on a command line, in a file
or in a variable. On a new computer the card holds the password in memory from
when it is typed until the files are back or the card closes.

Moving to another drive, from the card, starts a new backup there. The old one
is left as it is and still opens, with this computer's key for it kept.

## What goes in

The whole home folder, with apps' settings. Left out are caches, the Trash,
Flathub's apps themselves (their settings go in), Steam's downloaded games,
Ask's models, and anything else mounted inside the home, such as another drive.
A file that can't be read is named in the answer, and the rest goes in.

Every date is whole by itself, though only what changed is copied. Every day is
kept for a month, every week for three months and every month for two years.
The newest three always stay.

## While it runs

Copying, and checking every file, can take hours, so neither holds the window.
Its page can be closed, or another Helper opened in its place, and the work goes
on, with the computer kept from sleeping. The menu of Helpers shows how far it
is, and Backup opened again shows it whole. A Helper that offers a restart says
that it would stop the backup. Making room, changing the password, and bringing files back
still hold the window until they end.

## Every day

`split-rock-backup.timer`, one of the person's own systemd timers, looks every
ten minutes. When 20 hours have passed since the last backup and the drive is
in, it backs up. A drive that is in but not open is opened for it and let go of
again after, so it can be unplugged. A disk inside the computer stays
open instead: the daily run can't open it again without an administrator. It waits while a battery is under 30%.

A backup cut short by the drive coming out is tried again when the drive is
back. One that needs the person, such as a full drive, is tried once a day.
Whatever stops one is written down, even before the first file is copied, so
`status` can tell the card how the last one went and why it stopped. Until a backup is set up
the timer starts nothing.

A person stops it with "Stop backing up here". The note and this computer's key
go, so the timer has nothing to do whatever is plugged in. The backup on the drive
stays and opens with its password, or is deleted if they pick that. Then only its own
folder goes, and only when it says it is this computer's backup.

## What holds

- **A backup cut short costs nothing that was finished.** Pulling the drive,
  losing power, a full drive or stopping by hand leaves every finished date
  whole. The next backup looks the drive over, mends the index and carries on.
- **The drive is never filled.** 256 MB stay free, since a full drive can't
  even take an old date out. A first backup that can't fit is refused before
  anything is copied, and one that runs out of room later takes its unfinished
  part away again.
- **Nothing that is here is replaced.** Files come back into a folder of their
  own and are checked against the backup, then each takes its place only where
  nothing is. The same file is left alone. One that differs goes beside it, as
  `letter (from backup 26 Dec 2026).odt`. An app's settings come back only when
  asked for by name, and go to `Settings from backup 26 Dec 2026/` where the app
  has some already.
- **A restore cut short replaces nothing**, and starting it again carries on.
- **A restore can be undone**, all of it, even one finished in two goes. What it
  brought goes to the Trash as one folder.
  A file changed since stays.
- **Damage is said.** `check` reads the store's structure and `check all` every
  byte. The daily backup reads a sixteenth of it once a week. A restore names
  each file and folder that didn't come whole and brings the rest.
- **One bad spot costs what is in it, and no more.** Where the drive can't read
  a spot, the rest is read around it at once.
- **What can be mended is.** The next backup puts in again what a check found
  broken. Files that are gone from the computer too are named; after two
  backups in a row the older dates go on without them, never in a run where
  the drive itself failed to answer. Nothing is tidied away for a week after.
- **A password that no longer opens it is said**, while this computer still
  does and a new one can be set.
- **"Done" means it is on the drive.** Everything is written out before a job
  says so. On FAT, where a new file can be empty after a power cut, old pieces
  are never packed together again, so old dates give back less room there.

When something stops a job, the answer has `error`, a short name for the
program to act on, and `words` for the person to read.

## Checking it

`tests/test_backup.py` runs the real restic on made-up homes and drives: pulled
out during a backup and during a restore, power lost, full, read-only, damaged,
wrong and forgotten passwords, and a restore onto another computer.
`tests/real-backup.sh` pulls a drive out halfway on ext4, btrfs and NTFS disk
images. It runs by hand, as root.

What neither can show is a whole system: its own `lsblk` and `udisksctl`, the
session, the timer and a USB port. A change to how a drive is found, opened or
let go of is tried in a virtual computer with an emulated USB stick that is
pulled out, filled, put to sleep with the computer and left without power, and
then on another with nothing but the stick and its password. That is how
`lsblk` was found to list no partition as part of its drive unless it is asked
for names, which every stand-in had answered as if it had been.
