# Command line and desktop files

How to start Split Rock's windows from a command line or a script, what
`install.sh` puts on the computer, and how the windows behave. The Helpers work
on any Plasma desktop. What Shuffle adds turns on only when Shuffle is
installed.

## Commands

The program is `split-rock`.

| Option | What it does |
| --- | --- |
| `--card NAME` | Opens one Helper in a window: `update`, `space`, `tidy`, `install`, `uninstall`, `apps` (Your apps), `health`, `protector`, `fix` (Fix a problem), `changes`, `restore`, `backup`, `bring` (Bring your things), `pc` (Check this PC), `report` (Report a problem) or `appstore` |
| `--query TEXT` | With `--card install`, what to look for. With `--card uninstall`, the desktop file id of the app to remove. With `--card fix`, what has gone wrong ([REPAIRS.md](REPAIRS.md)) |
| `--notebook DIR` | The notebook folder, `~/Documents/Notebook` by default (`MEMORY.md`) |
| `--codex` | Opens Ask Codex. Add `--question TEXT` to ask it something; without it, the window only signs in |
| `--settings` | Opens Split Rock Settings |
| `--turn-off ENTRY` | With `--card health`: turns off that one entry, if the look finds that it starts a program that is gone. Core uses it for the button in its corner |
| `--health-report` | Prints what Health check finds, for a person to read |
| `--health-facts` | Prints the same for a program: one line an item, with its state (`good`, `look` or `problem`), id, title and detail, separated by tabs. If Health check can turn off an entry whose program is gone, the entry comes last. Core uses it, and Health check keeps it as its last look |
| `--look update`, `--look space` | Prints what Check for updates or Free up space finds, as one line of JSON |
| `--set-shortcut COMPONENT ACTION KEYS [NAME]` | Sets a KDE shortcut. Split Rock uses it to put a changed shortcut back |

With no option, `split-rock` says how to open a Helper and ends with code 2.

**Health report and facts.** They need no desktop and change nothing, not even
the time Health check keeps for its last look. They end with 1 only when the
look couldn't finish. The Security check row isn't in them.

**`--look`.** It asks for no password and changes nothing. The line is
`{"look": ..., "version": 1, "found": {...}}`, where `found` is the Helper's own
plan or list.

| Exit code | Meaning |
| --- | --- |
| 0 | It printed the line |
| 1 | The look didn't finish, or the lists of updates couldn't be fetched |
| 2 | The name isn't `update` or `space` |

## Desktop files

| File, in `data/` | What it is for |
| --- | --- |
| `io.github.carlsonjm.SplitRock.desktop.in` | Gives the Helpers' windows and Core's notices their name and icon. It's also the one launcher entry, Helpers, for desktops without Search. It opens Health check, and the name in that window opens the menu of all the Helpers. It leaves out words such as update, because Search already lists each Helper by those |
| `io.github.carlsonjm.SplitRock.Settings.desktop.in` | Split Rock Settings, which is in the app launcher |

`io.github.carlsonjm.SplitRock` is every window's application id. A window tool
such as Kadunce, the card workspace, knows a Helper by it.

## What is installed

`install.sh` builds from this checkout and installs for every account:

- `split-rock`, its desktop files and its icon
- Core, Ask, the broker, the register and `split-rock-tools-mcp`, with their
  D-Bus and systemd files
- `split-rock-admin` and the password prompts' words (polkit)
- the settings skills, the guide, the tour, the model list and Protector's
  settings files

`uninstall.sh` removes them, using the list the build kept in
`build/install/install_manifest.txt`. If that list is gone, a few files are left
behind (`LIMITATIONS.md`).

## One window at a time

Only one Split Rock runs at a time. A second start hands its options to the one running and
ends. So a second Helper opens in the same window and closes the first:

- A Helper that is changing something is never closed for another. One that is only looking
  closes at once.
- Split Rock ends a moment after the window closes. That way one Helper can hand over to
  another in the same window, as Health check does to Free up space.

To receive those options it holds `io.github.carlsonjm.splitrock` on the session
bus while it runs, with the object `/Application` and the call
`CommandLine(as)` on `io.github.carlsonjm.SplitRock.Application`. That name is
internal, and nothing starts it.
