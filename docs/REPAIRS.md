# Repairs

What Core can put right on a computer running Arch Linux and KDE Plasma, with
or without Shuffle: the everyday faults. `src/repair/Repairs.h` is the list and
the way to use it, and the Fix a problem Helper shows it. Nothing in it runs by
itself: a caller looks, tells the person what a repair would do, and calls
`make()` only after a yes.

## Fix a problem

The Helper (`src/app/FixProblem.h`, `qml/FixCard.qml`) asks what has gone wrong,
or opens at it: `split-rock --card fix --query AREA`, with one of the areas
below, or `part:NAME` for one package. Other words are matched to an area, and
where none fits it asks. The query never picks a repair.

It then shows what the look saw, the likeliest repair with what it does, its way
back and whether it asks for a password, and the others that fit beside it, so
the person picks. After a repair it says which of the four it was, names the next
one where that didn't help, and gives Undo where there is one. Where no repair
fits or none is left, it opens What changed, Restore points, Ask, or Report a
problem, whichever this computer has.

One app or part lists what an update brought in the last fourteen days whose
version before is still here, read by `package-changed`, which changes nothing.

## What holds

- **A repair is a name.** A caller gives one of the ids below. Two take a
  package's name as well, and one of those a version, one takes a package
  alone, and one the name of an entry that starts at sign-in; each must be one the
  look just gave. No command, path, setting or free text is taken, whoever asks.
- **Look, mend, look again.** `make()` looks first and refuses a repair that
  doesn't fit what it saw. After, it looks until the fault is gone or the time it
  may take is up, and says which of these is true: it helped, it helped in part,
  it didn't help, or nothing looked wrong before or after, so only the person can
  tell. A look that didn't get to its end is never good news.
- **Going back is said before the yes.** Each repair undoes, or says why there
  is nothing to undo, or says plainly that it can't be undone.
- **As the person, unless it can't be.** The person's own repairs are
  `split-rock-mend`, run by the change runner inside its guard, so none can reach
  the administrator, and each is in What changed. The rest are named jobs of
  `split-rock-admin`, each behind the system's password prompt.
- **Nothing is unloaded that couldn't be loaded again.** After an update has
  replaced the running kernel's drivers, no driver is touched; the answer is to
  restart.

## The looks

`look()` takes an area: `sound`, `network`, `bluetooth`, `printing`, `screens`,
`desktop`, `files`, `cards`, `updates`, `apps`, `starts`, or `part` with a package's name.
Each gives what is wrong, in words, what a person can do where no repair can,
and the repairs that fit, the likeliest first. A look changes nothing and asks no
password.

## The repairs

| Id | What it does | Way back | Password |
| --- | --- | --- | --- |
| `sound-on` | Unmutes, and turns a quiet output up to 40 per cent | The volume before | No |
| `sound-restart` | Starts PipeWire and WirePlumber again | Nothing changes | No |
| `sound-fresh` | Sets aside what WirePlumber remembers | Brought back | No |
| `wifi-reset` | Wi-Fi and networking on, NetworkManager again | Leaves Wi-Fi on | Yes |
| `wifi-driver` | Unloads the Wi-Fi driver and loads it again | Nothing changes | Yes |
| `bluetooth-reset` | Bluetooth on, its service again, and its driver where the adapter is missing or silent | Leaves Bluetooth on | Yes |
| `printing-restart` | The print service again, and stopped printers go on | Pages can't be unprinted | Yes |
| `printing-clear` | Throws away every waiting job | None, and it says so | Yes |
| `screens-on` | Turns on the connected screens that are off, beside the others | The arrangement before | No |
| `screens-reset` | Every connected screen on, upright, at its own size, side by side | The arrangement before | No |
| `desktop-restart` | The panels and desktop again; apps stay open | Nothing changes | No |
| `desktop-caches` | Clears icons, menus and compiled pages, which are made again | Nothing is lost | No |
| `desktop-drawing` | The way windows are drawn back to automatic | The choice before | No |
| `desktop-fresh` | Sets the panels and widgets aside for new ones; not under Shuffle, which sets them up itself | Brought back | No |
| `portal-restart` | What shows Open and Save windows and shares the screen | Nothing changes | No |
| `file-index` | KDE's file search index made again | None, and it says so | No |
| `cards-on` | Shuffle's cards on and loaded | The switch before | No |
| `clock-on` | The clock sets itself | Off again | Yes |
| `servers-first` | The download servers that don't answer, or are days behind, last in pacman's lists | The order before | Yes |
| `package-keys` | The signing keys read in again and renewed | Restore point | Yes |
| `package-back` | One package, with those built together with it, back to a version kept here | Restore point | Yes |
| `package-again` | One package again at the version it has | Restore point | Yes |
| `app-clean` | One app's own settings set aside, so it opens as if new | Brought back | No |
| `apps-mend` | `flatpak repair` for the person's own apps | Only damaged files change | No |
| `apps-mend-all` | The same for the apps installed for everyone | Only damaged files change | Yes |
| `start-off` | One entry of the person's own that starts a program which is gone: off, its error cleared | On again, as it was | No |

## What starts at sign-in

A program that was removed can leave behind the entry that starts it, which then
fails at every sign-in. `starts` finds those among the person's own services
(`~/.config/systemd/user`) and Autostart entries (`~/.config/autostart`), by what
the entry starts. Each is a problem, `gone:` and the entry's file name, and that
file name is what `start-off` takes.

It turns off nothing whose program is here, and nothing that came with a package
or the system. A program counts as gone only in a place programs are installed
to, since another may be a drive that isn't here now, and never while an update
runs. The entry's file stays: a service loses only the link that turns it on, and
an Autostart entry is marked `Hidden`. It isn't on Fix a problem's first page;
`--query starts` opens it.

## One part back a version

Arch doesn't support a system half updated, so most of it only goes back whole,
with a restore point. `package-back` takes a part back only when all of this
holds, and otherwise refuses before anything changes:

1. It doesn't serve the system. What a package holds decides, not its name: one
   goes back only whole when it, what is built with it, or the older copy has a
   program that runs as someone other than whoever starts it, a system service
   or timer, a system bus service, a polkit or PAM file, or a file for starting
   the computer, its drivers or the package manager. So does everything the base
   system, pacman and systemd need, directly or through another. The kernel, Qt,
   KDE's frameworks, Plasma and the suite's own parts are named besides
   (`stays_with_the_rest`). The look says so, and never offers one.
2. The copy is one pacman kept here, with its signature, and a key this computer
   trusts made it. pacman itself doesn't ask that of a file it is handed.
3. Every installed package built from the same source goes with it, at the same
   version.
4. pacman's own plan names those packages and nothing else.
5. Unpacked to one side, it has every library by name that the newer one gives,
   and the system's loader finds nothing missing, either in it or in the programs
   that use it. Nothing of it runs.

The next update brings the newer version again, and the person is told so. The
password window shows the command, so whoever types the password sees which part
and version it is for.

## The download servers

pacman asks the servers of a list in order, and one that answers with an old
catalogue hides newer updates without an error. The look asks the first eight of
each list for their catalogue's date. A server is behind when another of the same
list is three days newer or more. A date that hasn't come yet
counts for nothing, or one server could put itself first. `servers-first` moves those before the first
good one to the end of the list. It never adds a server, not even a well-known
one: which servers to trust is the system's or the person's choice. Where no
server of any list answers, the internet connection is the likelier fault, and
nothing is offered.

## One app with clean settings

`app-clean` is for an app that misbehaves where others don't. It takes a package
with a launcher, and sets aside what in `~/.config` goes by the name of the
package, of its launcher or of the program that opens, alone or with KDE's `rc`,
and KDE's own window state for it. An app that keeps its settings elsewhere, as
Firefox does, has none known here, and it isn't offered. It refuses while the app
is open, which would write the old settings back as it closed. For some apps, as
browsers built on Chromium, those are also bookmarks, history and passwords, and
it says so. Undo sets what the
app made since to one side and brings the old ones back; both stay in
`~/.local/state/split-rock/mend`.

## The signing keys

`package-keys` reads in the keys that came with the system, and brings the
packages that carry them up to date, never anything else: when newer ones need
other parts too, it leaves them to the next update. It lets no unsigned package
pass. It does renew trust as well as keys, as `pacman-key --populate` does, so a
key of the distribution's that someone stopped trusting by hand is trusted
again.

## Never here

- Deleting pacman's keys, or letting an unsigned package through. The first
  drops keys the person or a desktop added; the second lets anyone in.
- Deleting the saved screen arrangement while signed in: the desktop holds it in
  memory and writes it back.
- Starting the program that draws the windows again: every app would close.
