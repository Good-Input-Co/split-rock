# Fix a problem

Fix a problem puts right everyday faults: no sound, no Wi-Fi, a dark screen, a frozen panel,
an app that broke after an update. It works on Arch Linux with KDE Plasma, with or without
Shuffle. It looks first, says what a repair would do, and changes nothing until the person taps
its button.

- [Using it](#using-it)
- [What you can count on](#what-you-can-count-on)
- [The repairs](#the-repairs)
- More on five of them: [what starts at sign-in](#what-starts-at-sign-in),
  [one part back a version](#one-part-back-a-version),
  [the download servers](#the-download-servers),
  [one app with clean settings](#one-app-with-clean-settings) and
  [the signing keys](#the-signing-keys)
- [What it never does](#what-it-never-does)

## Using it

1. **It asks what has gone wrong.** From Search, it opens at the fault the words name, such as
   "no sound". If no words fit, it asks.
2. **It looks.** It shows what it saw and the likeliest repair: what that does, how to undo it,
   and whether it needs a password. Other repairs that fit are beside it, and the person picks.
3. **It makes the repair and looks again.** Then it says whether the repair helped. If not, it
   names the next one. It shows Undo where there is one.
4. **When nothing is left to try,** it opens What changed, Restore points, Ask or Report a
   problem, whichever this computer has.

**One app or part** lists what updates brought in the last 14 days, if the version before is
still on the computer.

### From the command line

`split-rock --card fix --query AREA` opens it at one kind of fault. `AREA` is one of these:

| Area | What it looks at |
| --- | --- |
| `sound`, `network`, `bluetooth`, `printing`, `screens` | As named. `network` is Wi-Fi and the internet |
| `desktop` | The panels and windows |
| `files` | KDE's file search |
| `cards` | Shuffle's cards |
| `updates` | Updates and the clock |
| `apps` | Apps from Flathub |
| `starts` | What starts at sign-in. It isn't on the first page, so this is the way to it |
| `part:NAME` | One package |

Other words are matched to an area. The words never pick a repair.

## What you can count on

- **A repair is a name.** Whoever asks for a repair gives one of the names below. Some also take
  a package, a package and a version, or a sign-in entry, and only one that the look has just
  found. Nobody can pass in a command, a path, a setting or text of their own.
- **It looks before and after.** It refuses a repair that doesn't fit what it saw. Afterward it
  keeps looking until the fault is gone or the time is up. Then it says one of four things: it
  helped, it helped in part, it didn't help, or only the person can tell. It says the last when
  nothing looked wrong before or after. A look that didn't finish never counts as good news.
- **It says how to go back before you say yes.** Each repair can be undone, or has nothing to
  undo, or says plainly that it can't be undone.
- **It uses the administrator only where it must.** `split-rock-mend` makes the repairs that need
  no password. It runs as the person, in a sandbox that can't reach the administrator, and its
  repairs are listed in What changed. The rest are named jobs of `split-rock-admin`, and each
  asks for the password.
- **It never unloads a driver that it can't load again.** After an update has replaced the
  running kernel's drivers, it touches none and says to restart.

A look changes nothing and asks for no password.

## The repairs

| Name | What it does | To undo it | Password |
| --- | --- | --- | --- |
| `sound-on` | Turns off mute, and raises a quiet output to 40% | Sets the volume from before | No |
| `sound-restart` | Restarts PipeWire and WirePlumber, which play the sound | Nothing to undo | No |
| `sound-fresh` | Sets aside what WirePlumber remembers | Brings it back | No |
| `wifi-reset` | Turns on Wi-Fi and networking, and restarts NetworkManager. Not where NetworkManager is switched off and another service runs the network | Nothing to undo. Wi-Fi stays on | Yes |
| `wifi-driver` | Unloads the Wi-Fi driver and loads it again | Nothing to undo | Yes |
| `bluetooth-reset` | Turns on Bluetooth and restarts its service. Reloads its driver if the adapter is missing or silent | Nothing to undo. Bluetooth stays on | Yes |
| `printing-restart` | Restarts the print service, and starts stopped printers again | Printed pages can't be undone | Yes |
| `printing-clear` | Throws away every waiting print job | **Can't be undone,** and it says so | Yes |
| `screens-on` | Turns on connected screens that are off, beside the others | Brings back the arrangement | No |
| `screens-reset` | Turns on every connected screen, upright, at its own size, side by side | Brings back the arrangement | No |
| `desktop-restart` | Restarts the panels and desktop. Apps stay open | Nothing to undo | No |
| `desktop-caches` | Clears saved icons, menus and compiled pages. Plasma makes them again | Nothing is lost | No |
| `desktop-drawing` | Sets the way windows are drawn back to automatic | Brings back the choice | No |
| `desktop-fresh` | Sets the panels and widgets aside for new ones. Not offered with Shuffle, which sets them up itself | Brings them back | No |
| `portal-restart` | Restarts the part that shows Open and Save windows and shares the screen | Nothing to undo | No |
| `file-index` | Makes KDE's file search index again | **Can't be undone,** and it says so | No |
| `cards-on` | Turns on Shuffle's cards and loads them | Sets the switch back | No |
| `clock-on` | Lets the clock set itself | Turns that off | Yes |
| `servers-first` | Moves download servers that don't answer, or are days behind, to the end of pacman's lists | Brings back the order | Yes |
| `package-keys` | Reads in the signing keys again and renews them | Restore point | Yes |
| `package-back` | Takes one package, and those built with it, back to a version kept here | Restore point | Yes |
| `package-again` | Installs one package again, at the version it has | Restore point | Yes |
| `app-clean` | Sets one app's settings aside, so it opens as if new | Brings them back | No |
| `apps-mend` | Runs `flatpak repair` on the person's own apps | Only damaged files change | No |
| `apps-mend-all` | The same for apps installed for everyone | Only damaged files change | Yes |
| `start-off` | Turns off one of the person's sign-in entries whose program is gone, and clears its error | Turns it on again | No |

The code is in `src/repair/`, and `Repairs.h` lists the repairs. The Helper is
`src/app/FixProblem.h` and `qml/FixCard.qml`. A program that uses the list calls `make()` only
after the person has said yes.

## What starts at sign-in

A removed program can leave behind the entry that starts it, which then fails at every sign-in.
`starts` finds those among the person's own services (`~/.config/systemd/user`) and Autostart
entries (`~/.config/autostart`).

- It never turns off an entry whose program is still here, or one that came with a package or
  the system.
- A program counts as gone only from a place where programs are installed. Any other place
  could be a drive that isn't plugged in.
- It never counts a program as gone while an update is running.
- The entry's file stays. A service loses only the link that turns it on, and an Autostart entry
  is marked `Hidden`.

`start-off` takes the entry's file name. The look gives it after `gone:`.

## One part back a version

Arch doesn't support a system that is only partly updated. `package-back` therefore goes ahead
only when all five of these hold, and otherwise refuses before it changes anything:

1. **The package doesn't serve the system.** What it holds decides, not its name. It can't go
   back alone if it, a package built with it or the older copy has any of these:
   - a program that runs as someone other than the person who starts it
   - a system service, timer or bus service
   - a polkit or PAM file
   - a file for starting the computer, its drivers or the package manager

   Nor can anything that the base system, pacman or systemd needs, directly or through another
   package. The kernel, Qt, KDE's frameworks, Plasma and Shuffle's own parts are also ruled out
   by name (`stays_with_the_rest`). The look says so and doesn't offer them.
2. **The older copy is one that pacman kept here,** with its signature, made by a key this
   computer trusts. pacman itself doesn't ask that of a file it's given.
3. **Every installed package built from the same source goes back with it,** to the same version.
4. **pacman's own plan names those packages and nothing else.**
5. **Nothing would be missing.** The older copy is unpacked to one side and none of it runs. It
   must have every library that the newer one has, and the system's loader must find everything
   that it and the programs using it need.

The next update brings the newer version back, and the Helper says so. The password window shows
the command, so whoever types the password sees which package and version it's for.

`package-changed` reads what the last updates brought. It changes nothing.

## The download servers

pacman asks the servers on a list in order. If the first one has an old catalog, newer updates
stay hidden and nothing says so.

- The look asks the first eight servers on each list for their catalog's date.
- A server is behind when another on the same list is at least three days newer.
- A date in the future counts for nothing. Otherwise one server could put itself first.
- `servers-first` moves the servers ahead of the first good one to the end of the list.
- It never adds a server, not even a well-known one. Which servers to trust is the system's
  choice, or the person's.
- If no server answers at all, the internet connection is the likelier fault, and it offers
  nothing.

## One app with clean settings

`app-clean` is for an app that misbehaves when others don't. It sets aside what `~/.config` holds
under the name of the package, its launcher or its program, with or without KDE's `rc` ending. It
also sets aside what KDE remembers about the app's window.

- **For some apps, that includes bookmarks, history and passwords.** Browsers built on Chromium
  are one kind. The Helper says so first.
- It isn't offered for an app that keeps its settings elsewhere, as Firefox does.
- It refuses while the app is open, because the app would write its old settings back as it
  closed.
- Undo brings the old settings back and sets aside what the app has made since. Both stay in
  `~/.local/state/split-rock/mend`.

## The signing keys

pacman uses signing keys to check that a package is genuine. `package-keys` reads in the keys that
came with the system, and updates the packages that carry them.

- It updates nothing else. If newer key packages need other parts too, it leaves them for the
  next update.
- It never lets an unsigned package through.
- It renews trust as well, as `pacman-key --populate` does. If someone stopped trusting one of
  the distribution's keys by hand, that key is trusted again.

## What it never does

- **Delete pacman's keys, or let an unsigned package through.** The first loses keys that the
  person or a desktop added. The second lets anyone in.
- **Delete the saved screen arrangement while someone is signed in.** The desktop keeps it in
  memory and writes it back.
- **Restart the program that draws the windows.** Every app would close.
