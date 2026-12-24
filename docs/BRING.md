# Bringing things over

`split-rock-bring` moves a person's files, and the way they set their desktop
up, from another system on the same computer: Windows, or another Linux. It is
the part that finds and copies. The Bring your things card
(`src/app/BringOver.h`, `split-rock --card bring`) shows what it found, holds
what is ticked and runs it.

## What holds

- It runs as the person, never as the administrator.
- The old system is only read. Its drive is opened read-only, a locked one is
  unlocked read-only, and a link in it is never followed out of it.
- Nothing the person has here is replaced. The same file is left as it is; one
  that differs goes beside theirs, as "report (from CachyOS).odt". A folder
  kept with git is one thing, so two copies' histories are never mixed.
- Stopping, or running out of room, leaves whole files only, and starting
  again carries on. 2 GB always stays free.
- Every settings file is copied aside before it changes. Undo puts files in
  the Trash and settings back, except what the person has changed since.

## Drives

`drives` lists what may hold another system, never the drive in use.
`open` asks UDisks to unlock and mount it, so any administrator password is
asked by the system's own prompt. A Btrfs drive is opened whole
(`subvolid=5`), to reach a home folder kept apart from the system; an ext one
with `noload`, so its journal isn't written. `close` lets go of only what
`open` opened. A drive left open by a run cut short is used again, and closed
as usual. Parts under 4 GB are left out: they are recovery or start-up parts.

The card asks for a locked drive's own password, or Windows' recovery key, and
writes it to `split-rock-bring`'s input, which hands it to UDisks the same way.
It is on no command line, in no log and in no file.

## Files

Each of the usual folders goes to its match here, whatever either system calls
it, and every other folder the person can see in their home keeps its name.
From Windows, folders kept in OneDrive come too; a file that was only online is
listed, not copied. Firefox, Output Browser and Thunderbird come whole, with
their saved passwords, only when asked for and only where that app hasn't been
used here.

`Not copied.txt`, beside each bring's record in
`~/.local/share/split-rock/bring`, names what couldn't come and why.

## From Windows

Windows is the main case. Besides the folders:

| What | How it comes |
| --- | --- |
| Bookmarks from Chrome, Edge, Brave, Vivaldi, Opera and Firefox | A page in Documents that any browser imports |
| Sticky Notes | Notes in Gooseberry's own folder |
| Fonts the person added | Their fonts here, under "From Windows" |
| Dark or light | The look, asked of Shuffle's own setup |
| Wallpaper | The person's own picture. One of Microsoft's stays behind |
| The taskbar's programs | The app here that does each one's job goes at the end of the dock, if it is installed |

`look` also names every program on the old PC that `windows-apps.json` knows,
with what does its job here and whether that is installed. The file is made
from the Windows apps catalogue behind goodinput.co/windows, and each line in
it is the catalogue's own. A program the catalogue doesn't know isn't named.

Passwords saved in Chrome or Edge are locked to that Windows account, so they
can't come: signing in to the browser, or exporting them in Windows, brings
them.

The old drive has to still be there. An install that replaces Windows leaves
nothing to bring.

## The desktop's setup

From another Linux. Where Shuffle is on both, its own parts come:

| Part | What comes |
| --- | --- |
| Look and colors | The look, tint and title bar buttons, asked of Shuffle's own setup |
| Wallpaper | A picture of the person's own |
| Dock and top bar | Pins, folders, sizes and the clock. A pin for an app that isn't here is left out and named |
| Cards, Search and Status | Their settings |
| Saved layouts | Added to the ones here |
| Workspaces | Their number and names, in place of the ones here |
| Keyboard shortcuts | Those the person changed, for things that are here |
| Keyboard and touch, Night light and sounds, Notes colors, Browser Spaces | Their settings |

A panel's number differs in every account, so the dock's, the bar's, Search's
and Status's choices are matched by what they are. The look changes at once.
The rest waits for the next sign-in and is put in place before the desktop
starts, because a running desktop writes over its own settings. The script
that does it, in `~/.config/plasma-workspace/env`, removes itself. A setup that
fails part way is put back whole, and isn't tried again.

## Never brought

Saved permissions and tokens, KWallet, Wi-Fi passwords, screen sizes and
positions, apps, games and caches.
