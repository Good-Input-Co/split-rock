# Bringing things over

`split-rock-bring` moves a person's files, and the way they set their desktop
up, from another system on the same computer: Windows, or another Linux. It is
the part that finds and copies. The Bring your things card
(`src/app/BringOver.h`, `split-rock --card bring`) shows what it found, holds
what is ticked and runs it.

## What holds

- It runs as the person, never as the administrator. The installer runs
  `look`, `save` and `saves` before there is a person; nothing else accepts it.
- Nothing is ever written to the old system by this. Its drive is opened
  read-only, a locked one is unlocked read-only, and a link in it is never
  followed out of it. [Drives](#drives) says what Linux itself may still do.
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

Read-only by itself still lets Linux finish what a crash left half written on
a Btrfs, XFS or F2FS drive. So `open` also asks for that to be left alone
(`rescue=nologreplay`, `norecovery`), and the drive stays as it was to the last
byte. UDisks allows those words only by
`data/bring/90-split-rock-bring.rules`, a rule for the device manager; where it
isn't in force yet, `open` refuses and asks for a restart. After a crash, a
file saved in the last half minute before it may not show; starting the old
system once and shutting it down brings it back. A system that was
hibernated is refused, since what it holds on the drive isn't settled; one that
sleeps into a swap file, not a swap part, can't be told, but nothing is written
under it. A drive already open in Files is used as it is.

The card asks for a locked drive's own password, or Windows' recovery key, and
writes it to `split-rock-bring`'s input, which hands it to UDisks the same way.
It is on no command line, in no log and in no file. The recovery key shows as it
is typed, except while a screen reader is on, which would say it aloud: then it
is hidden, with Show beside it.

## Files

Each of the usual folders goes to its match here, whatever either system calls
it, and every other folder the person can see in their home keeps its name.
From Windows, what is kept in OneDrive comes too, whether in a folder there or
not; a file that was only online is listed, not copied. A folder that Windows was
told to keep on another drive (`User Shell Folders`) isn't here to copy, so the
card says where it was. Fonts the person added come too, and each Chrome-like
browser's bookmarks as a page that any browser imports.

A project kept with git that came before and was worked on here since keeps its
own history: nothing from the old one's is put among it, and the list says so.
One that was only cut short is finished.

### What is asked about

These hold passwords, keys or sign-ins, so none comes unless it is ticked, and
the browser the person used comes first in the list (`default`).

| What | How it comes |
| --- | --- |
| Output Browser | Every profile. In the place of the one here if that wasn't used, else as profiles of their own. Output's own code never comes with it |
| Output Browser, opened in Firefox | The same, for Firefox, offered until Output is here |
| Firefox, LibreWolf, CachyOS's browser, Thunderbird | Every profile, beside those here; the one that opened there opens here |
| SSH and signing keys | `.ssh`, `.gnupg` and who the person is to Git, for the person alone to read. Never what lets someone else in (`authorized_keys`), and signing keys only where none are in use. Git's and SSH's settings can start programs, so only names, servers and signing choices come out of them, and the list says so |
| Flathub apps' settings | Each app's data, unless that app was used here |

A profile brings bookmarks, saved passwords, open tabs and cookies, so most
sites stay signed in; its key is inside it, and a primary password is asked for
as before. Firefox opens a profile only if no other program is written down as
its last (`compatibility.ini`), so the program is left out and its version
kept: an older Firefox here then says that it is too old, and nothing is
damaged. What another browser changed about its own look isn't
given to Firefox. The programs a profile has files opened with stay behind,
since Firefox can start one without asking, as do parts it loads into itself. A profile already here is never written into, and Undo opens
it again; an old one that was used since stays, and stays in the list. Firefox
keeps its profiles in one of two places, and Flathub's in its own: the one the
Firefox here uses is found by the rules in its source.

The program has to be closed, since it writes over its list as it closes.

### What stays behind

`stays` says, before anything is copied, what the person may look for later
and won't find, and what to do about it while the old system is still there:
passwords in Chrome-like browsers, which their system locks, Wi-Fi and other
passwords the system kept, games and their saves, mail kept on that computer,
virtual machines, rules made by hand for the whole computer, programs' own
settings, and the files of anyone whose
folder the person can't read. Only what is on that drive is named. A save on a
USB drive keeps the names, and shows them when it is brought in.

Rules made by hand are files in `/etc`'s folders for udev, modprobe,
modules-load, sysctl and systemd that no package of the old system lists, such
as the one that lets a keyboard's set-up page reach the keyboard. pacman's and
dpkg's lists are read; under another package system every one found is named.
They are named and never copied: they run as the administrator, and one written
for another system can stop a device here.

The installer gets what is asked about in `offers`, not in `items`, since a
save isn't locked on the USB drive. It shows both `offers` and `stays` before
anything is erased.

### The rest

Files lying loose in the home folder, outside any other, are an item of their
own. A folder at its top that is a link isn't followed: `look` names it under
`linked`. Programs' own hidden folders and AppData never come (`apart`), and
what is on a Windows drive outside the person's folder is only named
(`elsewhere`). What someone kept in a folder that stays,
such as Contacts, is said in `stays` too. Where OneDrive keeps Documents under
Windows' own language, Windows' settings say which folder it is. A desktop file
never comes able to run.

A file gets its name only once all of it is on this computer's drive, many at a
time, and nothing is called done before that. A power cut leaves no empty file
under a real name, and what it left half made goes at the next try. A drive that
is pulled out ends the copying with `gone`, and the card asks for it again; one
that is only damaged in places has those files listed.

What an earlier try brought already (`same`) isn't counted as room needed again.
A little room is kept aside while copying, so a drive that fills up still gets
its record and its lists.

A name here holds 255 bytes, and Windows allows 255 letters, which in Russian or
Japanese is two or three times that. A longer name keeps its start and its
ending, with a mark of its own between; `Shorter names.txt`, beside each bring's
record, has the old ones.

`Not copied.txt`, beside each bring's record in
`~/.local/share/split-rock/bring`, names what couldn't come and why. From a USB
drive it also names what the save itself couldn't take, counted as `unsaved`:
the old system may be erased by then.

## Apps from another Linux

`look` names in `programs` the apps the old system had from Flathub, and those its own
packages brought that Flathub has too (`ON_FLATHUB`). The card shows them after the files,
ticked, and adds them the way it adds a Windows PC's.

- An app that was in the dock and isn't on Flathub is named there, to add by hand.
- They are added before the setup comes, so the dock finds them. A pin of a packaged
  app becomes a pin of the same app from Flathub, or the other way round.
- An app this system brought itself is never added again, also where its launcher has
  another name than Flathub's (VLC and Resources on inputOS). It is shown as already here.
- A Linux home kept on a USB drive doesn't carry the list yet.

## From Windows

Windows is the main case. Besides the folders:

| What | How it comes |
| --- | --- |
| Bookmarks from Chrome, Edge, Brave, Vivaldi, Opera and Firefox | A page in Documents that any browser imports |
| Internet Explorer's Favorites | The same kind of page |
| Sticky Notes | Notes in Gooseberry's own folder |
| Fonts the person added | Their fonts here, under "From Windows" |
| Dark or light | The look, asked of Shuffle's own setup |
| Wallpaper | The person's own picture. One of Microsoft's stays behind |
| The taskbar's programs | The app here that does each one's job goes at the end of the dock, if it is installed |

`look` also names every program on the old PC that `windows-apps.json` knows,
with what does its job here and whether that is installed. The file is made
from the Windows apps catalogue behind goodinput.co/windows, and each line in
it is the catalogue's own. A program the catalogue doesn't know isn't named.

The card shows each with a tick where its app here comes from Flathub, and
adds the ticked ones after the files and before the dock is set, one at a
time, the way Install an app does. An app that can't be added is named and
leaves the others be. Undo leaves added apps in place and says so.

The old drive has to still be there, or its things saved to a USB drive
before the install replaces it.

## Kept on a USB drive

`save FOLDER TARGET PERSON [ITEM...]` copies a person's things into
"Pat's things from Windows" on a USB drive open at `TARGET`, for an install
that erases the old system. No item named means all but the apps' profiles.
Nothing on the USB drive is replaced.

- Every file, and the save's own lists, are read back from the USB drive and compared before the save
  counts. One that differs ends it, and the drive isn't trusted.
- `inputOS setup/setup.json` is written last. A save without it was cut short:
  it isn't offered by `saves` or `look`, and saving again carries it on.
- Names a USB drive can't hold are changed, and `files.jsonl` beside it holds
  the real ones, with times, permissions, links and checksums. FAT32 can't
  hold a file of 4 GB; `look` counts those as `big`, and `Not copied.txt`
  names them.
- The desktop comes as what it was, not as Windows' own settings file, and
  without any key that names a password or token.
- The files aren't locked on the USB drive. Whoever holds it can read them.

It answers with lines of `{"stage": "copy" or "check", "done", "total"}`, then
`{"saved", "finished": true, "folder", "files", "size", "online", "left",
"missing": [{"what", "why"}]}`, or `{"refused": "why"}`. `saved` is true only
when nothing asked for was left out. Otherwise `missing` names what was (the
first 500; `Not copied.txt` has all), and whoever erases the old system next
shows it and asks the person first. `online` files are only in OneDrive;
`left` counts the rest. SIGTERM stops it and removes the half-written file.

`look`, `copy` and `setup` read a USB drive with saves on it as they do an old
system, each save a person of the kind `saved`. What is on it may have been
written by anyone, so a place it names is used only if this tool could have
written it, and a browser's or mail program's profile is known by its place,
whatever the drive calls it.

`drives` opens each USB drive read-only to see whether it holds a finished
save, whatever its size. A FAT32 or exFAT one, and one under 4 GB, is listed
only then. What counts as a USB drive is the installer's own rule: `lsblk`
shows it as hot-plugged, as removable or as on USB, any one of the three, on
the drive itself. The card then opens on "Your things are on" and the drive's
label, or its model where it has none, as the installer names it.

An install that erased the old system leaves a note of the drive it saved
things to, `/etc/split-rock/saved-things.json`, for the new system's own copy:

    {"version": 1, "uuid": "1A2B-3C4D", "folder": "Pat's things from Windows",
     "saved": 1798139984, "person": "pat"}

`uuid` is the file system's own number as `lsblk` says it, `folder` and `saved`
are as `saves` gives them, and `person` is the account the install made. Where
it saved more than one person's things, `others` lists the rest, each a
`folder` and `saved`. The order says nothing of whose is whose: the first may be
Ann's though the account is Pat's. So the card asks, and every account is
offered it until any of them came over there. Core opens the card when that drive is there at sign-in or goes in later (`CORE.md`
§ Saved things). `drives` marks such a drive `awaited`. One still open in another account can't
be read, and stays so after they sign out: it is marked `elsewhere` too, by its
`uuid`, and the card says to restart. `later` is the card's
Not now; a `copy` that finished says they came, and names under `waiting` whose
things on the same drive haven't come over in this account. The card says it
once done, and to ask them first: another account's answers can't be seen. Undo
takes the answer back, so whoever picked the wrong person is asked again.
Both answers are kept in
`~/.local/share/split-rock/bring/saved-things.json`.

## The desktop's setup

From another Linux. Where Shuffle is on both, its own parts come:

| Part | What comes |
| --- | --- |
| Look and colors | The look, tint and title bar buttons, asked of Shuffle's own setup |
| Wallpaper | A picture of the person's own |
| Dock and top bar | Pins, folders, sizes and the clock. Only pins for apps that are here come, and for folders; the rest are left out and named |
| Cards, Search and Status | Their settings |
| Saved layouts | Added to the ones here |
| Workspaces | Their number and names, in place of the ones here |
| Keyboard shortcuts | Those the person changed, for things that are here |
| Keyboard and touch, Night light and sounds, Notes colors, Browser Spaces | Their settings |

A panel's number differs in every account, so the dock's, the bar's, Search's
and Status's choices are matched by what they are. The look changes at once.
The rest waits for the next sign-in and is put in place before the desktop
starts, because a running desktop writes over its own settings. The script
that does it, in `~/.config/plasma-workspace/env`, removes itself. Protector
knows that script word for word and only records it; with one letter changed it
warns, as for any other. The step writes only
the settings files listed in the program itself, and can't start another program. A setup that
fails part way, or takes over 20 seconds, is put back whole, and isn't tried
again.

## Never brought

Saved permissions, KWallet, Wi-Fi passwords, screen sizes and positions, apps,
games and caches.
