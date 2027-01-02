# Core

What Core watches, when it tells the person, the files it keeps, and its D-Bus
interface.

Core is a small background program with no window, `split-rock-core`, one for
each person who is signed in. It looks at the computer on a schedule, writes what
it saw in a logbook the person can read, and tells the desktop when something
needs attention. The Helpers make the changes, after the person's yes.

Core tells the person in two ways:

- **The ticker:** an ordinary desktop notification. Tapping it opens the Helper
  that fits.
- **The island:** a notice beside Search, for what shouldn't wait. Tettegouche,
  which provides Search, reads it from Core over the session bus. Without
  Tettegouche the person sees only the ticker.

Core has ten topics, and each can be switched off on its own:

| Topic | What it's about |
| --- | --- |
| [Storage](#storage) | The drive filling up |
| [Updates](#updates) | Updates that have waited too long |
| [Health](#health) | Problems the Health check finds |
| [Backup](#backup) | A backup on another drive that is overdue or needs the person |
| [Windows programs](#windows-programs) | A Windows installer arriving in Downloads |
| [Tidy up Downloads](#tidy-up-downloads) | How much has piled up there |
| [Devices](#devices) | A new printer, drive, controller or screen |
| [Saved things](#saved-things) | A USB drive that an install saved things to |
| [Focus](#focus) | What came in during Do Not Disturb |
| [Shuffle trial](#shuffle-trial) | On inputOS, the days left of Shuffle's trial |

Core also passes on [Protector](#protector)'s warnings, says when a
[restart or a sign-out](#restart-after-an-update) is needed, and keeps and opens the
person's [saved layouts](#layouts). Two older topics, Workspace Memory and Automations,
are still in the code and no longer do anything.

## Rules

- Core runs as the person, never as the administrator.
- It calls no language model, and works with none installed. Its words are fixed
  ("Storage · 91% full"). Ask, which uses a model, is a separate program
  (`ASK.md`).
- It changes nothing on the computer. The most it does is open a Helper, where
  the person decides, or open the apps in a layout the person asked for.
- Everything it keeps is a plain file in `split-rock/core` in the person's data
  folder. It keeps 90 days.

  | File | What it holds |
  | --- | --- |
  | `logbook.txt` | What it saw and said, and what the person did, one line each, by time |
  | `storage.tsv` | Its looks at the drive: time, size and free space in kilobytes |
  | `attention.ini` | What it has already said, its last looks for updates and at health, and the devices it knows |
  | `settings/` | Its copies of the desktop's settings files and what changed in them, kept 30 days (Settings copies, below) |

- `split-rock-corerc` in the person's settings folder switches off Core as a
  whole (`[General] Enabled=false`) or one topic (`[Storage] Enabled=false`,
  `[Updates] Enabled=false`, `[Health] Enabled=false`,
  `[Windows] Enabled=false`, `[Tidy] Enabled=false`,
  `[Devices] Enabled=false`, `[Focus] Enabled=false`,
  `[WorkspaceMemory] Enabled=false`, `[Automations] Enabled=false`,
  `[Backup] Enabled=false`). Core
  neither watches nor offers a topic that is switched off. Core writes only two
  things to this file: the person's saved layouts, and `[General] Enabled` when
  they close or open its eyes (What Core sees, below).
- Core starts at sign-in, from `io.github.carlsonjm.splitrock.Core.desktop` in
  the system's autostart folder, so it keeps its schedule whether or not
  anything has asked for it yet. A second start ends at once.
- In `split-rock-corerc`, `[Trial] Enabled=false` and `[Restart] Enabled=false`
  switch off the trial's and the restart notices. Switching Core off as a whole doesn't stop Protector's
  warnings. Protector has switches of its own (`REGISTER.md`).
- Where systemd runs the person's services, Core runs as
  `split-rock-core.service` inside the signed-in desktop. Signing out stops it,
  so the next sign-in starts whichever version is installed then. `install.sh`
  replaces a running Core with the one it just installed.
- Programs that show Core's notices look for it on the session bus, and carry on
  if it isn't there.

## Storage

Core looks at the drive that holds the home folder 20 seconds after it starts, and
then every 30 minutes. From the last week of looks it works out how fast the drive
is filling.

| Level | When | Where it shows |
| --- | --- | --- |
| Quiet | More than 50 GB free, or more than a quarter of a drive under 200 GB | Search only, when asked |
| Ticker | 50 GB free or less, or a quarter of a smaller drive | One ordinary notification: "Storage · 84% full", "48 GB free". Tapping it opens Free up space |
| Island | 20 GB free or less, or 40 GB and full within 14 days at the current rate. On a smaller drive, a tenth, or a fifth | Search's island. Tapping it opens Free up space |

`[Storage] WarnBelow` in `split-rock-corerc` is the free space, in GB, the person wants to be told at.
Shuffle's Settings shows it as a slider on its Helpers page. It then holds on a drive of any size, and the
island follows at two fifths of it. The Health check's Space row goes by the same number.

## Updates

Core looks for updates:

- 30 seconds after it starts, and every 3 hours after that by the clock
- within 5 minutes of the computer waking, if the last look is over an hour old
- 10 minutes after a look that failed, such as with no network
- when the Check for updates Helper has looked, or an update there ended (`UpdatesLooked`)
- two minutes after pacman's log or a Flatpak installation stops changing, so it
  sees a finished update right away

It counts the system's updates with `checkupdates`, adds Flatpak apps with
updates, and reads the time of the last full update from pacman's log. Without
`checkupdates` (from `pacman-contrib`), Core says nothing about updates. A look
that fails, such as with no network, leaves the last answer in place.

`checkupdates` fetches the package lists into `split-rock/checkup-db` in the
person's cache folder. The Check for updates Helper uses the same folder, so it
opens right away on the last list. It then fetches a new list and corrects what it
shows. Update always waits for that new list before it installs anything.

| Level | When | Where it shows |
| --- | --- | --- |
| Quiet | Nothing waiting, or updates waiting under 7 days after the last full update | Search, when asked. A desktop that shows Core's eyes marks any `waiting` there from the first look that finds them |
| Ticker | Updates waiting, 7 days or more since the last full update | "Updates · 12 waiting", "Last updated 9 days ago". Tapping it opens Check for updates |
| Island | Updates waiting, 21 days or more since the last full update | Search's island. Tapping it opens Check for updates |

After a notice, Core stays quiet about updates until another week has passed. Not
now does the same. Once everything is installed, it starts again from zero. If
there's no record of the last update, the days count from when Core first saw
updates waiting.

## Health

Core looks over the computer once a week, counted from its last look. If the
computer was off or asleep then, it looks ten minutes after Core starts. It runs
`split-rock --health-facts`, the Health check Helper's own look, which only reads. What it
finds is kept as the Health check's last look too. A look that fails leaves the last fact standing.

A look the person asks for in the Health check comes to Core as `HealthLooked` and starts the
week again, so the two always give one answer. The person has read that one, so Core never says it
on the ticker or the island.

Core's line counts everything the Health check does, "3 to look at". It says "All good" only when
there is nothing to look at. Core speaks up only for the problems. Space, updates, old copies of
updates and backups are left to Storage, Updates and Backup.

| Level | When | Where it shows |
| --- | --- | --- |
| Quiet | No problems | Search only, when asked |
| Ticker | A problem: a service that didn't start, an install that was cut off, a broken list of what's installed | "Health · 1 to look at", "Services: One didn't start: …". Tapping it opens Health check |
| Island | The drive reports it is failing, the one problem that can lose files | Search's island. Tapping it opens Health check |

After a notice, or a Not now, Core tells the person about Health again only when
there is one more problem than before. When no problems are left, it starts again
from zero. The Notice setting doesn't change this.

**Got it.** Where no Helper puts a thing right, its row has "Got it". The row then stays in the list
as seen, with Undo. It doesn't count here or in Core until it changes:

- Crashes count again after three new ones, and only those.
- A service, a warning or a worn part counts again when it is another one, when it is worse, or when
  it was put right and is back.
- Old downloads have Got it too, as they are the person's to keep.
- A failing drive and a battery that reports a fault don't. They stay until the drive or the battery
  is well.

**Crashes.** The Health check counts the crashes of the person's own session and of the system's
own services over a week.

- Three or more are worth a look if the last was today or yesterday. After that, the row says since
  when there were none.
- Another person's crashes are left out. So are those of a program on another message bus than the
  person's, such as a test desktop.
- So are those of a person's program that stopped itself because it was started with no screen, such
  as a display tool asked between two sign-ins. The compositor, which makes the screen, always counts.
  So does a background service that is the program itself, such as the sound.

**Old copies.** The row counts what Free up space would clear, never the copy it keeps of each app in
use, so clearing them settles the row.

**Updates.** The row says how many Core counted, if that count is under two days old.

**Services.** If a service starts at sign-in and its program was removed, the row says that it is
gone, not that it failed.

**Battery.** The Health check has a Battery row if the computer has a battery that
says what it holds: "Holds 87% of its original charge".

- It reads the kernel's power supply folder, and UPower if that folder says
  nothing. It leaves out the batteries of a mouse, a pen or a controller.
- Under 70% of the original charge, or with a fault the battery reports, such as
  overheating, the row is a problem with Copy for help. Core then tells the person
  once on the ticker, never on the island.

**Backup.** Once a backup is set up, the Health check has a Backup row with the same words
Core uses. It opens Backup when something is wrong.

A problem no Helper fixes says "Copy for help" on the Health check. A tap
copies the problem, written as a question, with the computer's maker and
model, its system, its Linux kernel and Plasma's version, to paste in a forum
or send to someone. Nothing is sent anywhere.

## Backup

With each look, Core reads the note that `split-rock-backup` keeps (`BACKUP.md`). The
daily backup runs without Core, and Core never starts one. It speaks when a backup hasn't
happened. If no backup is set up, it says nothing and never suggests one.

| Level | When | Where it shows |
| --- | --- | --- |
| Quiet | Backed up within the week | Nowhere |
| Ticker | 7 days without a backup. Or, the same day: the drive is full or read-only, a key or password no longer opens it, or restic is missing | "Backup · 9 days since the last one", "Plug in Samsung T7 and it catches up by itself". Tapping it opens Backup |
| Island | 14 days without a backup, and again at 28. Or a check found damage | Search's island. Tapping it opens Backup |

- If the drive was pulled out halfway, Core says nothing, because the next backup carries
  on.
- If a backup stopped for no known reason, Core waits for a second day's try.
- A finished backup clears the notice.
- The Health check counts the backup as it is now, at each look and whenever a person
  opens what Core sees.

## Protector

If Protector is running, Core asks the register, the system service, for its
warnings (`REGISTER.md` § Protector). It asks when Core starts and again whenever
the register comes back, and it reads the ones still open. It tells the person
about each warning once.

| Level | When | Where it shows |
| --- | --- | --- |
| Noted | A file it couldn't check; the weekly check ran | Only the record, in What changed |
| Ticker | Something new from an installed app will start by itself; a new person's account; an installer for Linux came from the web; a system service stopped | A notification under Protector's name. Tapping it opens Protector |
| Island | A harmful download was set aside; something unknown is set to start; a program read saved passwords or keys; a new administrator; preloading; the hourly copies or restore points stopped; the drive reports errors; an update was cut off | A notification and Search's island, unless Do Not Disturb is on. Tapping it opens Protector |

Not now closes the island. The warning stays open in Protector until the person
decides what to do.

## Windows programs

Someone new from Windows downloads a program the way they always have, and gets a
`.exe` or `.msi` that can't run here. When one arrives in the Downloads folder,
Core says so once, on the island: "ZoomInstaller.exe is for Windows", "Windows
programs don't run here. Find the Linux version of Zoom".

- Tapping it opens Install an app, searching for the name in the file's name,
  without version numbers and words such as "Installer".
- Only a file that arrives while Core runs counts. Core waits until the folder
  hasn't changed for five seconds, so the download has finished.
- Core tells the person about each installer once. A second one the same day, or
  one during Do Not Disturb, goes to the ticker.
- `never` on the bus stops these notices for good.
- Core reads only the names of the files there, never what's in them.

## Shuffle trial

This runs only where Shuffle has a trial. An inputOS computer installed without a
Shuffle key has Shuffle for 90 days, and inputOS keeps the trial's state in
`/var/lib/inputos/shuffle/status`. The file has `state=` (`trial`, `ended`,
`returned` or `keyed`), `ends=` and `seen=`, the latest day the PC
has seen. Core reads it with each look and counts the days itself, from the
later of today and `seen`, so a clock set back gains nothing; until the
network has set the clock, only `seen` counts, so a wrong clock never says the
trial is over. Without that
file, or with a key, the topic says nothing. `[Trial] Enabled=false` switches
it off.

Core speaks four times, once each on the island: 14 days left, 3 days, the last
day, and the day it ends. During Do Not Disturb it goes to the ticker.

| | While the trial runs | The day it ends |
| --- | --- | --- |
| Title | "Shuffle trial", "14 days left" | "Your trial has ended" |
| Words | "Your trial ends on Wed 23 Dec. Without a key, this PC switches to plain KDE Plasma and keeps every app and file." | "Shuffle stays on until you sign out. Then this PC opens plain KDE Plasma with all your apps and files. Add a key any time to bring Shuffle back." |
| Add key | Opens the Shuffle page in KDE System Settings (`kcm_shuffle`) | The same |
| Buy Shuffle | Opens shuffleplasma.com/buy | The same |
| Last button | Not now, which is quiet until the next notice | Switch now, which asks Plasma's Sign Out question. The next sign-in is plain Plasma |

On the last day and once it has ended, while the file's `put-off-left=` is above
0, Not now keeps Shuffle a week longer instead. Core runs `pkexec
/usr/bin/keyportal put-off`, which inputOS allows without a password and counts,
three times at most. The card says so and stays quiet until that week's last day.
It comes back if inputOS couldn't do it. Closing the card puts nothing off.
Without that line, as on Arch and CachyOS, nothing changes.

`what=licence` with `state=ending` is a licence that ended, which keeps Shuffle 30
days: the same cards, titled "Shuffle licence".

## Restart after an update

**Restart.** An update that replaces the running kernel removes its modules. A
device plugged in afterwards, such as a USB drive, then can't start until the
computer restarts. With each check Core looks whether
`/usr/lib/modules/<running kernel>` is gone. If it is, the ticker says "Restart to
finish an update", "USB drives and new devices work again after a restart".
Tapping it asks Plasma's Restart question. Core says this once for that kernel.

Core asks for no restart or sign-out while packages are being changed. It asks for
no restart either after an update that couldn't make the files the computer starts
from, as with a full start-up drive, until they have been made. Update and Health
check then say what to do.

**Sign out.** An update can also change the desktop itself: KWin, Plasma's shell,
their plugins, or Shuffle's widgets and effects. The desktop then keeps running
its old parts until the person signs out. Core compares the files' times with when
KWin started. Once a sign-in, the ticker says "Sign out to finish an update", or
"Sign out to finish the Shuffle update" if Shuffle is installed, and "Your desktop
picks up its new parts when you sign back in". Tapping it asks Plasma's Sign Out
question.

If both are true, only the restart notice shows, because a restart finishes both.
During Do Not Disturb both wait. `[Restart] Enabled` switches both.

## Tidy up Downloads

Core adds up what the Downloads folder and the Desktop hold, with the folders
inside them. It does this with each look at the drive, and when a download has
finished. It reads only the files' sizes.

A folder on a network drive is left out, and so is one a link leads to there. While a NAS is
away, even asking whether its folder exists would hold up everything Core answers. Windows
installers that arrive there aren't told of either.

Past 5 GB the ticker says "Downloads · 7.4 GB", "Tidy up Downloads". Core speaks
again only after 5 GB more. When the folders are tidied, the next notice comes at
5 GB above what is left. During Do Not Disturb it waits. Tapping it opens Tidy up
Downloads.

The Helper sorts what is directly in those two folders into five groups:

| Group | Ticked at first |
| --- | --- |
| Installers of apps already installed, and Windows programs | Yes, except an AppImage opened in the last month |
| Copies the same as their original | Yes |
| Files not opened in 30 days | No |
| Screenshots | No |
| Folders, each whole with its size | No |

What is ticked goes to the Trash, with no password, and can be put back from
there. Free up space ends with a row that opens this Helper.

## Devices

The first time the computer sees a new device, the ticker says "New printer · Set
it up", with the device's name under it, such as "LaserJet M110we". Tapping it
opens KDE's settings page for that kind of device. It never uses the island, and it
speaks during Do Not Disturb too.

| Kind | Where Core reads it | How it knows one again | Settings page |
| --- | --- | --- | --- |
| Printer | Device units that want systemd's `printer.target` | Its model | Printers |
| Drive that can be unplugged | UDisks2, on the system bus | Its id | Removable Storage |
| Bluetooth device, once paired | BlueZ, on the system bus | Its address | Bluetooth |
| Game controller | `/sys/class/input` | Its maker's and model's numbers and its serial | Game Controller |
| Screen | `/sys/class/drm` | The maker, model and serial in its EDID | Display Configuration |

- Core reads the system bus and changes nothing there.
- It lists each kind half a minute after it starts. The first time, it takes what
  is there as known and says nothing. That covers the built-in screen.
- It lists printers, drives and Bluetooth again a few seconds after the bus says
  something changed. It lists controllers and screens when a device comes or goes
  in `/dev/input`, and every half minute.
- A controller is a joystick with a controller's buttons, or a stick's or a
  wheel's axes and no mouse buttons. The kernel also calls an absolute pointer,
  such as a virtual machine's mouse, a joystick. Its mouse buttons rule it out.
- It remembers the last 200 of each kind.
- The count in what Core sees is what is connected now. A Bluetooth device that is
  paired but off or away is only saved, the computer's own screen is left out, and a
  controller on Bluetooth counts once.
- If a kind's settings page isn't installed, only the logbook records the device.

## Saved things

An install can save someone's things to a USB drive before it erases the old system, and
it notes which drive (`BRING.md` § Kept on a USB drive). Core opens Bring your things by
itself if that drive is there half a minute after sign-in, or a few seconds after it's
plugged in later.

- **It waits for a welcome to finish.** While Shuffle's Set up, the start page after it or
  Plasma's own welcome is open, Core waits. It opens the card about ten seconds after the
  last of them closes. The ticker says "Your things are here · Bring them in" meanwhile:

  | When | The ticker speaks |
  | --- | --- |
  | The drive was just plugged in, or the start page is open | Right away |
  | The drive was there at sign-in and Set up is running | After ten minutes |

  Set up becomes the start page in the same window. When it does, it leaves
  `shuffle/start-page-reached` in the person's state folder.
- **If the desktop restarts,** the card's window goes with it. The card opens again, twice
  at most. What was copied is kept, and starting again carries on.
- **Once someone's things have come over,** even in part, Core never opens the card for that
  drive again in their account. If the drive has someone else's things too, Core asks in
  their account when they sign in.
- **Not now** stops Core from asking at sign-in while the drive stays in. Plugging the drive
  in again opens the card again. Closing the window doesn't count as an answer.
- Core recognizes the drive by its file system's ID, which UDisks2 gives. Core doesn't open
  the drive.
- `[Bring] Enabled=false` switches this off. The card always opens from Search.

## Focus

When Do Not Disturb ends, the island says once what came in: "While you were
focused", "7 notifications · Updates waiting". Focus has no daily limit, so this
notice can appear every time Do Not Disturb ends.

- **The count** comes from the program that shows the desktop's notifications,
  which calls `FocusEnded`. Status, the status bar from Temperance, does. If
  nothing calls it, Focus never speaks.
- **"Waiting"** names each topic that wanted the island while Do Not Disturb kept
  it to the ticker. Core holds these for a day at most and says them once.
- If nothing came in and nothing was held, only the logbook records it.
- **See them** sends `OpenNotifications` with the name of the display the person
  tapped on. Status opens its notification history on that display alone. If no
  notifications were counted, the button is Open, and it opens the Helper of the
  first topic held.

**When the person is already looking.** If Do Not Disturb is switched off inside
the notifications, as with its switch in Status, there's no island. Status calls
`FocusEndedInView`, and Core writes it in the logbook. When the person opens the
notifications any other way, Status calls `NotificationsSeen` and the island goes.

**Sharing the screen.** Plasma can keep notifications quiet while the screen is
shared. When that ends, Status calls `SharingEnded` or `SharingEndedInView`, and
the island says "While you were sharing". The rest is the same.

## Workspace Memory

This is switched off. Plasma's own session restore reopens the apps at sign-in, and
Core offers nothing. The code and its D-Bus calls are still there, but nothing
starts them.

If it were started, Core would ask Kadunce, the card workspace, for the session it
saved. It would offer only the apps Kadunce names in `missing`, the ones not
running. It uses Kadunce's calls, version 1 (`savedSession`, `bringBack`,
`dismissSavedSession`), at `org.kde.KWin`, `/Kadunce`, `co.goodinput.Kadunce`.

## Automations

This is switched off for the same reason. Groups already written as
`[Automation N]` in `split-rock-corerc` are kept and ignored.

## Layouts

A layout is a set of apps the person saved by name from one workspace: which apps,
and which of them were in a Stack, Kadunce's pile of cards. The person saves and
opens layouts from Search. Core keeps them and opens them, with Kadunce, which Shuffle calls
Cards. Layouts have no notices.

- Each layout is a group in `split-rock-corerc`, from `[Layout 1]` on:

  | Key | What it holds |
  | --- | --- |
  | `Name` | The layout's name |
  | `Groups` | A JSON array of `{apps, stack}`: desktop file ids in Stack order, front first |
  | `AtSignIn` | Kept and ignored. No layout opens at sign-in |
  | `Added` | When it was saved |
  | `Opened` | When Kadunce last accepted it. Saving under the same name keeps it |

  Qt writes the group's space as `%20` on disk, as it does for
  `[Automation 1]`. The layout's id is its group's number.
- **Quotes in a name.** KDE's tools, such as Settings, write the whole file again for one
  change. They can write a `"` inside a value in a way that makes Qt read on over the next
  lines.
  - So no value Core keeps there has a plain `"`. `Groups` puts a backslash before each, and
    straight quotes in a name become curly.
  - A line that has one, from an older version or typed by hand, is repaired before the file
    is read. Only that line is affected (`src/settings/SettingsFile.h`).
  - Layouts that versions up to 1.2 read as part of a name come back beside those saved
    since. The old file is kept as `split-rock-corerc.before-mending`.
  - If a file can't be repaired whole, Core saves nothing to it.
  - Split Rock Settings changes only its own line.
- A group also keeps its place as Cards read it: its `display`, a pane's
  shape (`pane`, `x`, `y`, `width`, `height`), the view it's in (`run`), where it
  was drawn (`pictureX` and on), whether it was the one seen there (`shown`), and
  its display's position and size (`displayX` and on). Core gives the place back to
  Kadunce when the layout opens, and never reads it itself.
- A save that names only apps takes the places from the last `CurrentLayout`. A
  layout kept without places opens on the display in use.
- Saving under a name already used, whatever its case, replaces that layout and
  keeps its id. An id that ends in `.desktop` loses it. An app is named once for
  each of its windows. A group of one app isn't a Stack.

When the person opens a layout:

1. Core asks Kadunce to arrange it, with `arrangeLayout`, version 1.
2. Core starts each app Kadunce names, as the app menu would. If an app is open
   only on another workspace and its desktop file has a New window action, Core
   uses that. Otherwise Kadunce brings the open window over.
3. Kadunce forms the Stacks. Nothing is ever closed.
4. When Kadunce says it's done, Core tells Search which apps didn't come. It stops
   waiting 90 seconds after the last app arrived.

Only one layout opens at a time. The logbook records each layout saved, removed
and opened, with what didn't come.

## Settings copies

What changed shows a settings change as it was made, "Built-in screen: scale 175%
to 150%", and can put it back. For that, Core keeps a copy of each settings file
What changed reads:

- the screens, the look, panels and widgets, fonts, windows and effects, window
  rules
- keyboard shortcuts, keyboard layouts, pointer and touchpad
- power, screen lock, Bluetooth, notifications, default apps, file search,
  accessibility, the clock and the language

Core compares the copies five seconds after a file was last written, and on its
usual schedule.

- **A change** is a key whose value differs from the copy. Core keeps it with the
  time and both values in `settings/changes.jsonl`, then updates the copy. The
  first look only takes the copies, so an earlier change can only be named by its
  file. The list keeps 30 days and at most 2 MB, about 13,000 changes. Past that,
  the oldest go first.
- **Left out:** a file written again with the same values, window sizes and
  places, recent lists, a shortcut's name written again, and a panel's size and
  place. For panels, only adding or removing a widget or a panel, and the
  wallpaper, are changes.
- Core reads the settings and writes only its own folder. If Core is switched off
  as a whole, it keeps no copies.

**A desktop that sets itself up,** as Shuffle does, says so with `DesktopSetUp` before
and after. Core copies what the settings became, but lists no change, because putting
part of it back would leave half a desktop. The desktop's own way off is the way back.

- This covers the set-up, the minute after it, and the first minute of the next
  sign-in.
- What the person changed before the set-up is kept.
- A set-up that never says it's over ends after 15 minutes.
- Only the first four in a day are left out. After that, Core lists changes as always,
  and the logbook says so.

What changed puts changes in one place within two minutes of each other on one
row. Each row has the way back that works for it:

| Way back | For | What it does |
| --- | --- | --- |
| Put back | A screen's scale, resolution and turn; keyboard shortcuts; windows and effects; window rules; keyboard layouts; power; screen lock; notifications; default apps; the color scheme and accent; the icons; the pointer and its size; the wallpaper | After the person's yes, KDE's own tools set the values from before and the desktop is told. This is a change too, with Undo, until one of its settings is changed again. Shuffle's own colors go back with its whole look, by Shuffle's own tool |
| Open in Settings | Fonts, the mouse and touchpad, Bluetooth and the rest | Its page opens in Shuffle's Settings, or in KDE's if Shuffle's isn't installed. The row says what it was |
| Copy for help | Panels and widgets | Copies everything that changed, exactly, with what the computer is |

If a setting is already back as it was, its row says so and offers nothing.

## Notice

One setting moves Updates' and Backup's limits together: `[General] Notice` in
`split-rock-corerc`, a number from 0 (Less) to 100 (More), 50 by default. Shuffle's
Settings shows it as the Pings slider on its Helpers page. Core picks up a change
as soon as the file is saved. An earlier Settings wrote words, which still work:
`quiet` is 0, `eager` is 100, and anything else is 50.

Between the values below, each limit moves in a straight line, rounded to a whole
day. At 25, Updates' limits are 14 days and 33 days. Storage has a setting of its own (above).

| Notice | Updates: ticker, island | Backup: ticker, island |
| --- | --- | --- |
| 0, Less | 21 days, 45 days | 14 days, 30 days |
| 50, the default | 7 days, 21 days | 7 days, 14 days |
| 100, More | 3 days, 10 days | 3 days, 7 days |

## How often Core speaks

- Core speaks about something only when it gets worse, never because time passed:
  once on the ticker, once on the island, then again only when it's a step worse.
  A step is 3 points fuller (3 parts in 100 of four times the free space Core speaks at), a week further behind, or one more problem.
- Not now, or dismissing the island, keeps it quiet until it's a step worse.
- Each topic uses the island at most once a day. After that it uses the ticker.
  Focus and Protector have no daily limit.
- During Do Not Disturb, only the ticker is used.
- An island nobody touches closes after a day, and the logbook says it wasn't
  answered.
- When the drive is 2 such points clear of the ticker's limit, nothing is left to
  update, or no problem is left, Core forgets what it said. The next time it gets
  worse, Core speaks again.

The logbook records Core's first look after each start, every time it spoke, and
whether the person opened the Helper, said not now, or left it. Below the ticker's
limit it writes nothing more.

## On the bus

- **Service:** `io.github.carlsonjm.splitrock.Core`. A call before Core has started
  starts it.
- **Object:** `/Core`
- **Interface:** `io.github.carlsonjm.SplitRock.Core`
- **Version:** `ProtocolVersion()` returns `1`. Use the interface only if you know
  the number. A new method or key that you can ignore doesn't raise it; any other
  change does.

A **fact** is what Core knows now about one topic.

| Method or signal | What it does |
| --- | --- |
| `ProtocolVersion() → u` | Returns the version, `1` |
| `Facts() → aa{sv}` | Every fact Core has now. A topic that is switched off has none |
| `Act(s topic, s action) → b` | Passes on what the person chose for a fact (below). False for a topic or an action it doesn't know |
| `ActOn(s topic, s action, s screen) → b` | The same, tapped on the display named `screen` (Qt's screen name, such as `DP-1`). What opens, opens there |
| `Actions() → aa{sv}` | The Helpers Search can open, in the order to show them. Each has `id`, `title`, `sub`, `icon`, `keywords` (`as`) and `more` (`b`, behind the row's More; false for all of them now) |
| `OpenAction(s id, s query) → b` | Opens that Helper. `query` is used only by Install an app, which searches for it, or removes an app when it starts with "uninstall" or "remove", and by Fix a problem. False for an id it doesn't know. `appstore` opens even when it isn't listed |
| `RemoveApp(s desktopId) → b` | Opens Install an app at removing the app with that desktop file id, such as `org.videolan.vlc.desktop`. It finds the package or Flatpak that owns it and waits for the person's yes. False for anything not shaped like a desktop file id |
| `FocusEnded(u notifications)` | Do Not Disturb ended, and this many notifications came in meanwhile. The program that shows notifications calls it |
| `FocusEndedInView(u notifications)` | The same, ended inside the notifications. Core logs it and shows no island |
| `SharingEnded(u notifications)` | The quiet while the screen is shared ended. As `FocusEnded`, said as "While you were sharing" |
| `SharingEndedInView(u notifications)` | The same, ended inside the notifications. Core logs it and shows no island |
| `NotificationsSeen()` | The person opened the notifications, so the island about them goes |
| `FactChanged(a{sv})` | A fact changed: its words, its level or whether it wants the island |
| `OpenNotifications(s screen)` | The person asked to see what came in during Do Not Disturb. The program that keeps the notifications opens them on that display, or in its usual place if `screen` is empty |
| `Layouts() → aa{sv}` | Each saved layout: `id` (`s`), `name` (`s`), `groups` (`aa{sv}`: `apps` `as`, `names` `as`, `stack` `b`, and its place if kept), `atSignIn` (`b`) and `opened` (`s`, ISO 8601 in UTC, empty if never opened) |
| `CurrentLayout() → a{sv}` | The apps as Kadunce has them now: `workspace` and `groups`, for every display it reads, with each group's place and the apps' `names`. `available` is false if Kadunce isn't running. It answers once Kadunce has |
| `SaveLayout(s name, s groupsJson, b atSignIn) → s` | Saves the groups, a JSON array of `{apps, stack}` and any place, under that name, and returns its id. Empty for an empty name or no groups |
| `OpenLayout(s id) → b` | Opens it. False for an unknown id, while another is opening, or if Kadunce refuses. It answers once Kadunce has |
| `RemoveLayout(s id) → b` | Deletes it. False for an unknown id |
| `SetLayoutAtSignIn(s id, b on) → b` | Kept for older callers; no layout opens at sign-in. False for an unknown id |
| `LayoutsChanged()` | A layout was saved, removed or switched |
| `ActionsChanged()` | The list from `Actions` changed, as when the app store came or went. Ask for it again |
| `LayoutOpened(s id, i placed, i missed, as missedNames)` | A layout's run is over: how many apps went to their place, how many didn't, and their names |
| `Awake() → b`, `SetAwake(b)`, `AwakeChanged(b)` | Whether Core looks at all, as `[General] Enabled` says. Switching it writes that key (What Core sees, below) |
| `Looking(s topic, b begun)` | A look began or ended |
| `Sees() → aa{sv}` | Everything Core can see, one entry each: `id`, `title`, `on` (`b`), `value`, `what`, `when`, `looking` (`b`) and `at` (ISO 8601 in UTC, empty before a look), and `detail` for updates, when the last was, and for devices, how many Bluetooth devices are saved |
| `Looks() → aa{sv}` | Today's looks, the latest first: `topic`, `title`, `found` and `at` |
| `ToLookAt() → aa{sv}` | What the last look at the computer's health found to look at, problems first: `id`, `title`, `detail`, `problem` (`b`) and `helper`, the id `OpenAction` takes. `entry` is set where it is something that starts a program that is gone. Empty when all is good |
| `TurnOff(s entry) → b` | The person tapped "Turn it off" beside an item with that `entry`: Health check opens, looks again, and turns off that one and no other. False for one the last look didn't find |
| `ReadHealth()` | The person opened what Core sees: a look at the health older than 15 minutes is taken again, and is read as it comes, so it is never said |
| `HealthLooked(s facts)` | The Health check looked and the person is reading it: its lines, as `--health-facts` prints them |
| `UpdatesLooked()` | Check for updates looked, or an update ended: Core looks too |
| `History() → aa{sv}` | What changed in the last two weeks, newest first (The history, below) |
| `HistoryChanged()` | What `History` returns changed. Ask for it again |
| `OpenChange(s id) → b` | Opens What changed at that change, where the person decides. False for one not in the list |
| `PutBack(as ids) → b` | Puts settings back as they were. Each id is a change whose `action` is `putback`, or a setting inside one. False for anything else, and while another is under way |
| `UndoChange(s id) → b` | Takes back a change made here, by its `id`, where `action` is `undo` and no password is needed |
| `ChangeEnded(as ids, b ok, s said, s undo)` | A put back or an Undo is over. `said` is why it didn't work. `undo` is the `id` to give `UndoChange` to bring back what was put back |
| `DesktopSetUp(b begins)` | A desktop's own set-up is about to write its settings, or has finished (Settings copies, above). It hides nothing already in the history, and changes no setting |
| `SetSending(b on, s what)` | Only Ask Codex calls it. True means the person's words are on their way to OpenAI, and `what` goes with them. False means the answer is in. Only the caller that said true can end it, by saying false or by ending |
| `Sending() → a{sv}`, `SendingChanged(b on, s what)` | Whether words are leaving now: `on` and `what` |

`Act` takes these actions:

| Action | For | What it does |
| --- | --- | --- |
| `open` | Every topic | Opens its Helper or settings page. For `devices`, the page for the kind of device Core spoke of last. For Focus, the notifications. For a restart or a sign-out, Plasma's question |
| `not-now`, `dismiss` | Every topic but devices, Tidy up Downloads, restart and sign out | Closes the island and keeps the topic quiet. For `trial`, once it has ended, `not-now` asks Plasma's Sign Out question |
| `never` | `windows` | Stops these notices for good |
| `buy` | `trial` | Opens where to buy Shuffle |
| `always` | `memory` | Not used now (Workspace Memory) |

Each fact is a dictionary of strings to variants. Protector's warnings are facts
too, with the topic `protector` and Protector's own words.

| Key | Type | What it is |
| --- | --- | --- |
| `topic` | `s` | `storage`, `updates`, `health`, `windows`, `focus`, `memory`, `automations`, `backup`, `trial` or `protector` (`tidy` speaks only on the ticker and has no fact) |
| `title` | `s` | `Storage`, `Updates`, `Health`, `Windows programs`, `Backup` |
| `line` | `s` | `91% full`, `12 waiting`, `Up to date`, `3 to look at`, `All good` |
| `detail` | `s` | `45 GB free · filling about 2 GB a day` (the rate only from 100 MB a day), `Last updated 9 days ago` |
| `percent` | `i` | Storage only: how full, in whole points |
| `waiting`, `daysBehind` | `i` | Updates only: how many, and days since the last full update |
| `problems`, `toLookAt` | `i` | Health only: how many problems, and how many things to look at with them, as the Health check counts |
| `notifications` | `i` | Focus only: how many notifications came in during Do Not Disturb |
| `program` | `s` | Windows programs only: the program the installer is for, such as `Zoom`. Empty if its name gives none |
| `rule` | `s` | Protector only: what kind of warning it is, such as `malware` or `upkeep` |
| `apps`, `count` | `as`, `i` | Workspace Memory and Automations only. Not used now |
| `dismissText` | `s` | Shuffle trial and Automations only: what the Not now button says |
| `daysLeft`, `ends` | `i`, `s` | Shuffle trial only: the days left, and the day it ends (`2027-03-18`) |
| `choices` | `aa{sv}` | Extra buttons, each with an `action` to pass to `Act` and the `text` to show, such as Shuffle trial's `buy`, "Buy Shuffle". If you don't show them, still offer the tap and Not now |
| `level` | `s` | `quiet`, `ticker` or `island` |
| `attention` | `s` | `island` while the island should show it, otherwise `none` |
| `icon` | `s` | An icon name from the icon theme |
| `actionText` | `s` | What the button says, such as `Free up space`, `Check for updates`, `Health check`, `Find Zoom`, `See them`, `Open Protector` or `Add key` |
| `keywords` | `as` | The words Search finds it by |

## What Core sees

A desktop can show Core itself: when it looks, what it can see, and what changed on the
computer. Shuffle's bottom left corner does, as two eyes. Core works the same if nothing
shows it.

**Looks.** `Looking` is sent only when Core really looks:

- at the drive, for updates, or at the size of Downloads and the Desktop
- at the desktop's settings, or over the computer's health
- when a device it hasn't seen comes in

It isn't sent when Core judges an old look again, or finds the settings as they were.
Programs write beside those files all day. `Looks` is kept in memory for today only, and
the logbook keeps what mattered. If Core finds the same thing again, its line moves up.

**What it can see.** `Sees` lists it all, with what Core can't tell. None of it is a window,
the screen, a key pressed, a web page or a message. A topic that's switched off says "Not
looking". Protector is listed only if the register is set up.

**Closing its eyes.** `SetAwake(false)` stops every look and takes Core's islands down. The
history is then read only when someone asks for it. Protector carries on, with its own
switch. Opening the eyes looks again at once.

**Ask Codex** says when the person's words leave the computer. That happens only while Codex
answers something they asked.

### The history

`History` is What changed's own list, read by `split-rock --look changes`, which only reads.
Core reads it:

- 45 seconds after it starts
- when a setting changes, or the package log stops changing
- when someone asks and the list is over ten seconds old

It can't say which app changed a setting, because the files don't.

| Key | What it is |
| --- | --- |
| `id`, `at`, `day`, `kind`, `title`, `detail` | Which change, when, and what to call it |
| `exact` (`as`) | The exact values |
| `action`, `actionLabel`, `password` (`b`), `way` | The way back, what its button says, whether it needs a password, and the way back in words |
| `parts` (`as`) | Everything an update, an install or a removal brought. Each has its name, the version before and the version after, with tabs between. Those a person knows come first |
| `settings` (`aa{sv}`) | Each setting in the change (below) |

Each entry in `settings` has `id`, `title` and `name`, the setting's name alone. It also has:

- `was` and `now`, in words
- `putBack` (`b`), whether it can go back
- `back` (`b`), whether it's already as it was
- `show`, if the two can be drawn: `wallpaper`, `scale`, `color` or `keys`, with `wasValue`
  and `nowValue`

`PutBack` runs `split-rock --put-back` with the names alone. It's the same change as Put
back on What changed's card: written down first, and kept with its Undo and a line of its
own in the history.

- Undo brings back what each setting was a moment before, so a later change isn't lost.
- If a setting changed more than once among those named, it goes back to the oldest value.
- Core tries every one, and says which failed.

## Actions from Search

Every Helper opens from Search. Core lists them with the words each is found by, and Search
matches what is typed without asking Core. They come in this order:

1. The everyday ones: Check for updates, Install an app, Your apps, Free up space and Tidy up
   Downloads.
2. Health check, Protector if it's set up, Fix a problem, What changed, Restore points and
   Backup.
3. Report a problem, only if `/usr/bin/inputos-report` is installed.
4. Bring your things, then Check this PC.

Search shows as many as fit and puts the rest behind its More. It places its own Layouts after
Health check, and Settings last.

**Add the app store.** If Discover, Flatpak or Flathub is missing, Core lists Add
the app store just before Install an app. Core looks for their files each time it
looks at the drive, and sends `ActionsChanged` when that changes. The Helper takes
a restore point, then adds Discover and Flatpak from the system's packages and
Flathub for everyone, with the administrator's `appstore` job. Install an app's
results offer it too, because only the system's packages can be searched until
then.

**Windows words.** These work as well: Add or remove programs opens Install an
app, Disk Cleanup Free up space, Windows Update Check for updates, System
Restore Restore points and File History Backup.
Enter on one asks Core to open it. Install an app searches for what was
typed. A Windows installer's name typed in full, such as ZoomInstaller.exe, searches for its
program, Zoom. Fix a problem opens at the fault the words name, such as "no sound"
([REPAIRS.md](REPAIRS.md)). Each Helper looks first and changes nothing until the person says
yes. The logbook records each Helper opened.

**Your apps** lists the apps the person added, biggest first: apps in the app menu
whose package was installed on purpose, and Flathub's apps. It never lists what the
system runs on. Removing one works as in Install an app, one app and one password at
a time. It opens from Search and from the last row of Free up space.

## Opening a Helper

Core opens a Helper with `split-rock --card space`, or with
`split-rock --card install --query "pdf editor"` for the one that takes words
(`DESKTOP.md`). The Helper opens in an ordinary window. If one Helper hands over to
another, as Health check does to Free up space, the next one opens in the same
window. You can't close the window while a Helper is changing something. A backup is the
exception, because it goes on without the window (`BACKUP.md`).

The window's title is the Helper's name, then one fact if it has one:
`Update · 12 waiting`, `Free up space · 46 GB free`, `Health check · 2 to look at`.
Shuffle's top bar shows the name with the fact beside it, lighter.
