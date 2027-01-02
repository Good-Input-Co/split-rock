# Bringing things over

How Bring your things moves someone's files and desktop setup from another system on
the same computer, either Windows or another Linux. `split-rock-bring` finds and copies
things. The Helper (`src/app/BringOver.h`, `split-rock --card bring`) shows what it
found, keeps track of what is ticked and runs it.

- [Rules](#rules)
- [Drives](#drives)
- [Files](#files)
- [From Windows](#from-windows)
- [Kept on a USB drive](#kept-on-a-usb-drive)
- [The desktop's setup](#the-desktops-setup)
- [Never brought](#never-brought)

## Rules

- **It runs as the person, never as the administrator.** The exceptions are `look`,
  `save` and `saves`, which the inputOS installer runs before there is an account.
- **It never writes to the old system.** It opens the drive read-only, unlocks a
  locked one read-only, and never follows a link out of it. [Drives](#drives) says
  what Linux itself may still do.
- **It never replaces anything here.** A file that is already here is left alone. One
  that differs goes beside it, as "report (from CachyOS).odt". A folder kept with Git
  counts as one thing, so two histories never mix.
- **It only leaves whole files.** A file gets its name once all of it is on this
  computer's drive. That's true if you stop it, the power goes or it runs out of room, and
  starting again carries on. It always keeps 2 GB free. What came over already isn't
  counted again as room needed.
- **If the drive is pulled out,** the copying ends with `gone`, and the card asks for the
  drive again. If the drive is only damaged in places, those files are listed.
- **It copies every settings file aside before changing it.** Undo moves the files to
  Trash and puts the settings back, except what you changed since.

## Drives

| Command | What it does |
| --- | --- |
| `drives` | Lists what may hold another system, never the drive in use. It leaves out partitions under 4 GB, which are for recovery or starting up |
| `open` | Asks UDisks to unlock and mount a drive. The system's own prompt asks for any administrator password |
| `close` | Closes only what `open` opened |

- A drive that is already open in Files is used as it is.
- A drive left open by a run that was cut short is used again, then closed.
- A Btrfs drive is opened whole (`subvolid=5`), so a home folder in its own subvolume
  is found.

**After a crash.** Even when a drive is mounted read-only, Linux may finish writing
what a crash left half done.

- `open` asks Linux not to: `noload` for ext, `rescue=nologreplay` for Btrfs, and
  `norecovery` for XFS and F2FS. The drive stays exactly as it was.
- UDisks only allows the Btrfs, XFS and F2FS options because of a device rule,
  `data/bring/90-split-rock-bring.rules`. If the rule isn't active yet, `open` refuses
  and asks for a restart.
- A file saved in the last half minute before the crash may not show. Starting the old
  system once and shutting it down brings it back.

**Hibernated systems.** `open` refuses one, because its files on the drive aren't up to
date. It can't detect a system that hibernates to a swap file instead of a swap
partition, but it writes nothing there either way.

**Locked drives.** The card asks for the drive's own password, or Windows' recovery
key. It passes that to `split-rock-bring` on standard input, which passes it to UDisks
the same way. The password is never on a command line, in a log or in a file. The
recovery key shows as you type it. If a screen reader is on, which would read it
aloud, the key is hidden and there's a Show button.

## Files

- Each of the usual folders goes to its match here, whatever either system calls it.
  Every other visible folder in the home folder keeps its name.
- Loose files in the home folder are one item of their own.
- From Windows, what is kept in OneDrive comes too, in a folder there or not. A file that
  was only online is listed, not copied. If OneDrive holds Documents under a name in
  Windows' own language, Windows' settings say which folder it is.
- If Windows kept a folder on another drive (`User Shell Folders`), it isn't here to copy.
  The card says where it was.
- A project kept with git that came before and was worked on here since keeps
  its own history: nothing from the old one's is put among it, and the list
  says so. One that was only cut short is finished.
- Fonts the person added come too, and so do bookmarks from Chrome and similar
  browsers, as a page that any browser can import.

### What is asked about

These hold passwords, keys or sign-ins, so they start unticked. The browser the person
used comes first in the list (`default`).

| What | How it comes |
| --- | --- |
| Output Browser | Every profile. They replace the one here if it was never used, or else come in beside it. Output's own code is never copied |
| Output Browser's profiles, for Firefox | The same profiles, for use in Firefox. Offered until Output is installed here |
| Firefox, LibreWolf, CachyOS's browser, Thunderbird | Every profile, beside those here. The one that opened there opens here |
| SSH and signing keys | `.ssh`, `.gnupg` and the person's name and email for Git, readable only by them. Never `authorized_keys`, which lets others in. Signing keys come only if none are in use here |
| Flathub apps' settings | Each app's data, unless that app was used here |

Git's and SSH's settings can start programs. Only names, servers and signing choices
are copied from them, and the list says so.

**Browser and mail profiles:**

- A profile brings bookmarks, saved passwords, open tabs and cookies, so most sites
  stay signed in. A primary password is asked for as before.
- The program has to be closed, because it writes over its list of profiles as it
  closes.
- Firefox opens a profile only if `compatibility.ini` doesn't name another program as
  the last to use it. So the program's name is left out and its version is kept. An
  older Firefox here then says it's too old, and nothing is damaged.
- Some things stay behind: another browser's changes to its own look, the programs a
  profile opens files with, and parts the profile loads into itself. Firefox could
  start those programs without asking.
- A profile that was already here is never written to, and Undo opens it again. A
  profile you brought and have used since stays, and stays in the list.
- Firefox keeps profiles in one of two places, and Flathub's Firefox in its own. The
  place is worked out with the same rules Firefox uses.

### What stays behind

`stays` says before copying what the person may miss later, and what to do about it
while the old system is still there. It names only what is on that drive:

- passwords in Chrome and similar browsers, which their system locks
- Wi-Fi and other passwords the system kept
- games and their saves
- mail kept on that computer
- virtual machines
- rules made by hand for the whole computer
- programs' own settings
- the files of anyone whose folder the person can't read
- what was in a folder that doesn't come, such as Contacts

A save on a USB drive keeps this list and shows it when the save is brought in.

Rules made by hand are files in `/etc`'s folders for udev, modprobe, modules-load,
sysctl and systemd that no package of the old system lists. One example is the file that
lets a keyboard's set-up page reach the keyboard. pacman's and dpkg's lists are read.
Under another package system, every file found is named. They're named and never copied,
because they run as the administrator, and one written for another system can stop a
device here.

The installer gets the things to ask about in `offers`, not in `items`, because a save
isn't locked on the USB drive. It shows `offers` and `stays` before anything is erased.

### What the lists call things

| Name | What it holds |
| --- | --- |
| `linked` | Folders at the top of the home folder that are links. They aren't followed |
| `apart` | Programs' hidden folders and AppData, which never come |
| `elsewhere` | What is on a Windows drive outside the person's folder. It's only named |

- A desktop file is never able to run when it arrives.
- `Not copied.txt` names what couldn't come, and why. It's beside each bring's record
  in `~/.local/share/split-rock/bring`. From a USB drive it also names what the save
  itself couldn't take, counted as `unsaved`, because the old system may be gone.
- A name here can hold 255 bytes. Windows allows 255 letters, which in Russian or Japanese
  take two or three times that. A longer name keeps its start and its ending, with a mark
  between them. `Shorter names.txt`, in the same place, has the full names.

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

Besides the folders:

| What | How it comes |
| --- | --- |
| Bookmarks from Chrome, Edge, Brave, Vivaldi, Opera and Firefox | A page in Documents that any browser imports |
| Internet Explorer's Favorites | A page of the same kind |
| Sticky Notes | Notes in Gooseberry, the notes app, in a folder of their own |
| Fonts the person added | Fonts here, under "From Windows" |
| Dark or light | The look, set through Shuffle's own setup |
| Wallpaper | The person's own picture. One of Microsoft's stays behind |
| Programs on the taskbar | The app here that does each one's job goes at the end of the dock, if it's installed |

**Programs.** `look` names every program on the old PC that `windows-apps.json` knows,
with the app that does its job here and whether that's installed. The file is made from
the Windows apps catalogue at goodinput.co/windows. A program that isn't in it isn't
named.

- If the app here comes from Flathub, the card shows it with a tick. Ticked apps are
  added one at a time, as Install an app does, after the files and before the dock is
  set.
- An app that can't be added is named, and the others go on.
- Undo leaves added apps installed and says so.

The old drive has to still be there. If the install will erase it, save its things to a
USB drive first.

## Kept on a USB drive

`save FOLDER TARGET PERSON [ITEM...]` copies someone's things into a folder such as
"Pat's things from Windows" on the USB drive open at `TARGET`. It's for an install that
erases the old system. With no item named, it saves everything except the apps'
profiles. Nothing on the USB drive is replaced.

- Every file, and the save's own lists, are read back from the USB drive and compared
  before the save counts. If one differs, the save ends and the drive isn't trusted.
- `inputOS setup/setup.json` is written last. Without it a save was cut short, so
  `saves` and `look` don't offer it, and saving again carries it on.
- Names a USB drive can't hold are changed. `files.jsonl`, beside the save, has the
  real ones, with times, permissions, links and checksums.
- FAT32 can't hold a file of 4 GB or more. `look` counts those as `big`, and
  `Not copied.txt` names them.
- The desktop setup is saved in a neutral form, not as Windows' own settings file. Any
  key that names a password or token is left out.
- **The files aren't locked.** Anyone who has the USB drive can read them.

### What save prints

It prints `{"stage": "copy" or "check", "done", "total"}` as it works. It ends with one
of these:

- `{"saved", "finished": true, "folder", "files", "size", "online", "left", "missing": [{"what", "why"}]}`
- `{"refused": "why"}`

| Key | What it means |
| --- | --- |
| `saved` | True only if nothing asked for was left out |
| `missing` | What was left out, up to 500 items. `Not copied.txt` has all of them. Show it and ask the person before you erase the old system |
| `online` | How many files are only in OneDrive |
| `left` | How many others were left out |

SIGTERM stops it and removes the file it was writing.

### Bringing a save back

`look`, `copy` and `setup` read a USB drive with saves as they read an old system. Each
save is a person of the kind `saved`.

- Anyone could have written what is on the drive. A path in it is used only if this
  tool could have written it. A browser or mail profile is recognized by where it is,
  whatever the drive calls it.
- `drives` opens each USB drive read-only to look for a finished save, whatever the
  drive's size. A FAT32 or exFAT drive, or one under 4 GB, is listed only if it has
  one.
- A drive counts as USB by the installer's rule: `lsblk` shows it as hot-plugged,
  removable or on USB.
- The card then opens on "Your things are on" and the drive's label, or its model if it
  has no label.

### The note an install leaves

An install that erased the old system leaves a note of the drive it saved things to, at
`/etc/split-rock/saved-things.json`:

```json
{"version": 1, "uuid": "1A2B-3C4D", "folder": "Pat's things from Windows",
 "saved": 1798139984, "person": "pat"}
```

| Key | What it holds |
| --- | --- |
| `uuid` | The file system's ID, as `lsblk` gives it |
| `folder`, `saved` | As `saves` gives them |
| `person` | The account the install made |
| `others` | Only if it saved more than one person's things: the rest, each a `folder` and `saved` |

Core opens the card when that drive is there at sign-in or is plugged in later
(`CORE.md` § Saved things).

**Whose things they are.** The order in the note doesn't say. The first folder may be
Ann's though the account is Pat's. So the card asks, and each account is offered the
drive until someone's things have come over there.

- `drives` marks the drive `awaited`.
- A drive that is open in another account can't be read here, even after that person
  signs out. `drives` also marks it `elsewhere`, and the card says to restart.
- `later` is the card's Not now.
- A `copy` that finishes records that the things came. `waiting` names whose things on
  the same drive haven't come over in this account. The card says so once and suggests
  asking them first, because it can't see another account's answers.
- Undo clears the record, so someone who picked the wrong person is asked again.
- Both answers are kept in `~/.local/share/split-rock/bring/saved-things.json`.

## The desktop's setup

This is from another Linux. If Shuffle is on both, these come too:

| Part | What comes |
| --- | --- |
| Look and colors | The look, tint, title bar buttons, icons, pointer and letter smoothing, set through Shuffle's own setup, and how fast things move |
| Wallpaper | A picture of the person's own, or inputOS's moving one with its choices for each screen |
| Dock and top bar | Pins, folders, sizes and the clock. They join the pins here, which all stay. Pins for apps that aren't installed here are left out and named |
| Cards, Search and Status | Their settings |
| Saved layouts | Added to the ones here |
| Workspaces | Their number and names, in place of the ones here |
| Keyboard shortcuts | Those the person changed, for things that are here |
| Keyboard and touch, Night light and sounds, Notes colors, Browser Spaces | Their settings |

- A panel has a different number in every account. The settings for the dock, the bar,
  Search and Status are matched by what each one is.
- The look changes at once. The rest waits for the next sign-in and is put in place
  before the desktop starts, because a running desktop writes over its own settings.
- A script in `~/.config/plasma-workspace/env` does that, then removes itself.
  Protector, the security watch, knows that script word for word and only records it.
  If a single letter differs, Protector warns.
- That step writes only the settings files listed in the program, and can't start
  another program.
- If it fails or takes over 20 seconds, everything is put back and it isn't tried
  again.

## Never brought

Saved permissions, KWallet, Wi-Fi passwords, screen sizes and positions, apps, games
and caches.
