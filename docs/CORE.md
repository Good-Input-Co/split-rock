# Core

Core is Split Rock's front desk: a small background program with no window,
`split-rock-core`, one for each person. It looks at the computer on a schedule,
writes what it saw in a logbook the person can read, and tells the desktop when
a fact deserves attention. The Helpers do the work, after the person's yes.

Core speaks in two ways:

- **The ticker:** an ordinary desktop notification. Tapping it opens the
  Helper that fits.
- **The island:** a notice beside Search, the launcher from Tettegouche, which
  reads Core's facts over the session bus. It is for what should not wait.
  Without that launcher, only the ticker is seen.

Core has twelve topics, each switched on and off on its own: Storage, Updates,
Health, Windows programs (an installer arriving in Downloads), Tidy up
Downloads (how much has piled up there), Devices, Focus (what came in during
Do Not Disturb), Workspace Memory (bringing back the apps from the last
sign-in), Automations (opening the apps the person always starts with), Saved
things (what an install saved to a USB drive), Backup (a backup to another
drive that is overdue or needs the person) and, on inputOS, Shuffle trial (the
days left of Shuffle's trial). Each section below gives what Core watches, the
Helper it can open and the words it uses. Beside the topics, Core keeps the
person's saved layouts and opens them (Layouts, below).

## What holds

- It runs as the person, never as the administrator.
- It calls no language model and works with none installed. What it says is
  fixed wording ("Storage · 91% full"). Ask, which does answer with a model,
  is a program of its own beside it (`ASK.md`).
- It changes nothing on the computer. The most it does is open a Helper, where
  the person decides, or open apps the person said yes to, as Workspace Memory
  does.
- Everything it keeps is a plain file in `split-rock/core` in the person's data
  folder, cut back to the last 90 days:
  - `logbook.txt`: what it saw and said, and what the person did, one line each,
    by time
  - `storage.tsv`: its looks at the drive: time, size and free space in
    kilobytes
  - `attention.ini`: what it has said, so it doesn't say it twice, and its
    last looks for updates and at the computer's health, and the devices
    it knows
  - `settings/`: its copies of the desktop's settings files and what changed
    in them, kept 30 days (Settings copies, below)
- `split-rock-corerc` in the person's settings folder switches off Core as a
  whole (`[General] Enabled=false`) or one topic (`[Storage] Enabled=false`,
  `[Updates] Enabled=false`, `[Health] Enabled=false`,
  `[Windows] Enabled=false`, `[Tidy] Enabled=false`,
  `[Devices] Enabled=false`, `[Focus] Enabled=false`,
  `[WorkspaceMemory] Enabled=false`, `[Automations] Enabled=false`,
  `[Backup] Enabled=false`). Core
  neither watches nor offers a topic that is switched off. Core writes to
  this file only what the person chose on one of its islands:
  `[WorkspaceMemory] Always=true`, each automation they said yes to, and
  each layout they saved, and `[General] Enabled` when they close or open its
  eyes (What Core sees, below).
- Core starts at sign-in, from `io.github.carlsonjm.splitrock.Core.desktop` in
  the system's autostart folder, so it keeps its schedule whether or not
  anything has asked for it yet. A second start ends at once.
- Where systemd runs the person's services, Core runs as
  `split-rock-core.service` inside the signed-in desktop, whether sign-in or
  the session bus started it. Signing out stops it, so the next sign-in starts
  whichever version is installed then. `install.sh` also replaces a running Core
  with the one it just installed.
- Nothing that shows Core's notices depends on it: a program looks for Core on
  the session bus and carries on if it isn't there.

## Storage

Core looks at the drive that holds the home folder every 30 minutes, which costs
one call to the file system. From the last week of looks it works out how fast
the drive is filling.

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

The step is a week: Updates speaks again only a week further behind, and Not
now quiets it for a week. Nothing waiting counts as settled. Without a record
of the last update, the days count from when Core first saw updates waiting.

## Health

Core looks over the computer once a week, counted from its last look, so a
computer that was off or asleep looks ten minutes after Core starts. It runs
`split-rock --health-facts`, the Health check's own look, which only reads, and
keeps what it found as the Health check's last look too. A look the person asks
for in the Health check comes to Core as `HealthLooked` and starts the week
again, so the two always give one answer. The person has read that one, so it is
never said on the ticker or the island. A look that fails leaves the last fact
standing.

Core's line counts everything the Health check does, "3 to look at", and says
"All good" only when nothing is. It speaks up only for the problems among them;
space, updates, old copies of updates and backups are left to Storage, Updates
and Backup.

| Level | When | Where it shows |
| --- | --- | --- |
| Quiet | No problems | Search only, when asked |
| Ticker | A problem: a service that didn't start, an install that was cut off, a broken list of what's installed | "Health · 1 to look at", "Services: One didn't start: …". Tapping it opens Health check |
| Island | The drive reports it is failing, the one problem that can lose files | Search's island. Tapping it opens Health check |

The step is one problem: Health speaks again only when there is a problem
more, and Not now quiets it until then. No problems counts as settled. The
Notice setting does not move Health: a problem is a problem.

The Crashes row counts the person's own session and the system's own services
over a week. A program on another message bus than the person's ran in a session
of its own, such as a test desktop, and is left out, as another person's are.
Three or more are worth a look while the last was today or yesterday; after that
the row says since when there were none. The Updates row says how many Core
counted, while that is under two days old. A service that starts at sign-in and
whose program was removed is said to be gone, not to have failed.

A program of the person's that stopped itself because it was started with no
screen is no crash of theirs and is left out: a display tool asked between two
sign-ins, or an app a script ran. The compositor, which makes the screen, always
counts, and so does a background service that is the program itself, such as the
sound.

Old copies counts what Free up space would clear, never the copy it keeps of
each app in use, so clearing them settles the row.

The Health check has a Battery row wherever the computer has a battery that
says what it holds: "Holds 87% of its original charge". It
reads the kernel's own power supply folder, and UPower where that folder says
nothing, and leaves out the batteries of a mouse, a pen or a controller. Under
70% of its original charge, or with a fault the battery itself reports, such
as overheating, the row is a problem with Copy for help, and Core's weekly
look speaks of it once on the ticker like any other problem; never the
island. A computer with no battery has no row.

Once a backup to another drive is set up, a Backup row says how it is, in the
words Core's Backup topic uses, and opens Backup when something is wrong.

A problem no Helper fixes says "Copy for help" on the Health check. A tap
copies the problem, written as a question, with the computer's maker and
model, its system, its Linux kernel and Plasma's version, to paste in a forum
or send to someone. Nothing is sent anywhere.

Everything to look at can be done with. Where no Helper puts it right, "Got it"
does: the row stays in the list as seen, with Undo, and counts no more here or
in Core until it changes. Crashes count again after three new ones, and only
those; a service, a warning or a worn part when it is another or worse, or when
it was put right and is back. Old downloads have it too, as they are the
person's to keep. A failing drive and a battery that reports a fault don't: they stay until the
drive or the battery is well.

## Backup

With each look, Core reads the note `split-rock-backup` keeps
(`BACKUP.md`). The daily backup runs without Core, and Core starts none: it
speaks when one hasn't happened. Without a backup set up it says nothing, and
never suggests one.

| Level | When | Where it shows |
| --- | --- | --- |
| Quiet | Backed up within the week | Nowhere |
| Ticker | 7 days without a backup; or, the same day, a drive that is full or can only be read, a key or password that no longer opens it, or restic missing | "Backup · 9 days since the last one", "Plug in Samsung T7 and it catches up by itself". Tapping it opens Backup |
| Island | 14 days without a backup, and again at 28; or a check that found damage | Search's island. Tapping it opens Backup |

A drive pulled out halfway is no news, since the next backup carries on, and a
backup that stopped for no known reason gets a second day's try first. A
finished backup settles it. In the Health check's answer it counts as it is now,
at each look and whenever a person opens what Core sees, not as it was at the
last look over the computer. The Notice setting moves the days: 14 and 30 at
Less, 3 and 7 at More.

## Protector

Core asks the register to send it Protector's warnings (`REGISTER.md`
§ Protector) once it starts, and again whenever the register comes back, and
reads the ones still open. Each warning is said once, by its id.

| Level | When | Where it shows |
| --- | --- | --- |
| Noted | A file it couldn't check, the weekly check run | Only the record, in What changed |
| Ticker | Something new from an installed app will start by itself; a new person's account | A notification under Protector's own name. Tapping it opens Protector |
| Island | A harmful download set aside; something unknown set to start; a program reading saved passwords or keys; a new administrator; preloading | A notification and Search's island, unless Do Not Disturb is on. Tapping it opens Protector |

Every warning but Noted is a notification of the system's own, so it reaches a
person on any desktop, not only Shuffle's. Not now closes the island; the
warning stays open in Protector until the person keeps or stops what it found.

## Windows programs

Someone who has used Windows for decades downloads a program the way they
always have, and gets a `.exe` or `.msi` that can't run here. When one arrives
in the Downloads folder, Core says so once, on Search's island:
"ZoomInstaller.exe is for Windows", "Windows programs don't run here. Find the
Linux version of Zoom". Tapping it opens Install an app, searching for the name
in the file's, without the words installers add and their versions. Only a file
that arrives while Core runs counts, five seconds after the folder stops
changing, so a download has finished and been named.

Each installer is news once. A second one the same day, or one during Do Not
Disturb, goes to the ticker. Once the person taps it or sets it aside, it is
no longer a fact. `never` on the bus stops it for good. Core reads only the
names of the files there, never what is in them.

## Shuffle trial

A PC installed from the inputOS stick without a Shuffle key has Shuffle for
90 days. inputOS keeps the trial (its keyportal, in the inputOS repository's
`docs/SHUFFLE.md`) in `/var/lib/inputos/shuffle/status`: `state=` (`trial`,
`ended`, `returned` or `keyed`), `ends=` and `seen=`, the latest day the PC
has seen. Core reads it with each look and counts the days itself, from the
later of today and `seen`, so a clock set back gains nothing; until the
network has set the clock, only `seen` counts, so a wrong clock never says the
trial is over. Without that
file, or with a key, the topic says nothing. `[Trial] Enabled=false` switches
it off.

It speaks four times, once each on Search's island: 14 days left, 3 days, the
last day, and the day it ends. "Shuffle trial", "14 days left", "Your trial
ends on Wed 23 Dec. Without a key, this PC switches to plain KDE Plasma and
keeps every app and file." Add key opens the Shuffle page in KDE System
Settings (`kcm_shuffle`), Buy Shuffle opens shuffleplasma.com/buy, and Not now
quiets it until the next. The day it ends: "Your trial has ended", "Shuffle
stays on until you sign out. Then this PC opens plain KDE Plasma with all
your apps and files. Add a key any time to bring Shuffle back.", and Not now's
place says Switch now, which asks Plasma's Sign Out question: the next
sign-in is plain Plasma.

On the last day and once it has ended, while `put-off-left=` is above 0, Not
now keeps Shuffle a week longer instead: Core runs `pkexec /usr/bin/keyportal
put-off`, which inputOS allows without a password and counts, three times at
most. The card says so, stays quiet until that week's last day, and comes back
if inputOS couldn't. Closing the card puts nothing off. Without that line (as
on Arch and CachyOS) nothing changes. `what=licence` with `state=ending` is a
licence that ended, which keeps Shuffle 30 days: the same cards, titled
"Shuffle licence". During Do Not Disturb it goes to the ticker, as any
island does.

## Restart after an update

An update that replaces the running kernel removes its modules, so a device
plugged in afterwards, such as a USB drive, can't start until the computer
restarts. With each check Core looks whether `/usr/lib/modules/<running
kernel>` is gone and, once for that kernel, says so on the ticker: "Restart
to finish an update", "USB drives and new devices work again after a
restart". During Do Not Disturb it waits. Tapping it asks Plasma's own
Restart question; nothing restarts without the person. It says nothing again
until a later update replaces the next kernel. `Restart/Enabled` switches it.

Core asks for no restart or sign-out while packages are being changed. It asks for
no restart either after an update that couldn't make the files the computer starts
from, as with a full start-up drive, until they have been made. Update and Health
check then say what to do.

Short of a restart, an update that changed the desktop itself since this
sign-in (KWin, Plasma's shell, their plugins, and the widgets and effects
Shuffle adds among them, read from the files' status times against when this
person's KWin started) leaves the desktop on its old parts until the person
signs out. Once a sign-in Core says so on the ticker: "Sign out to finish the
Shuffle update" where Shuffle is the desktop, "Sign out to finish an update"
elsewhere, and "Your desktop picks up its new parts when you sign back in".
Tapping it asks Plasma's own Sign Out question. When the kernel was replaced
too, only the restart notice shows, since a restart finishes both. The same
switch covers it.

## Tidy up Downloads

With each look at the drive, and when a download has settled, Core adds up
what the Downloads folder and the Desktop hold, folders inside them too. Past
5 GB it says so once on the ticker: "Downloads · 7.4 GB", "Tidy up Downloads".
It speaks again only 5 GB later; when the folders are tidied, the next mark is
5 GB above what is left. During Do Not Disturb it waits. Tapping it opens Tidy
up Downloads. Core reads only the sizes of the files there.

The Helper groups the files directly in those two folders: installers of apps
already installed and Windows programs, copies the same as their original,
files not opened in 30 days, screenshots, and the folders there, each whole
with its size. Only the first two are ticked; an AppImage opened in the last
month never is. What is ticked goes to the
Trash, where it can be put back, with no password. Free up space ends with a
row that opens it, never ticked.

## Devices

The first time the computer sees a printer, a drive that can be unplugged,
a Bluetooth device once it is paired, a game controller or a screen, Core
says so once, at the ticker: "New printer · Set it up", with the device's own
name under it, such as "LaserJet M110we". Tapping it opens KDE's own settings
page for that kind of device: Printers, Removable Storage, Bluetooth, Game
Controller or Display Configuration. It never takes the island, has no
fact on the bus, and speaks during Do Not Disturb too, as only the ticker does.

Core reads the system bus and changes nothing there: UDisks2's drives that
say they can be removed, BlueZ's paired devices, and the device units that
want systemd's `printer.target`, which udev's own rules give every printer
it finds. It lists each kind half a minute after it starts, and again a few
seconds after the bus says something about that kind changed. The first time
Core lists a kind, what is already there is known without a word, so only
what arrives afterwards is new. A drive is known by its id, a Bluetooth device
by its address and a printer by its model; Core keeps the last 200 of each.

Game controllers and screens are read from the kernel's own folders instead:
each joystick in `/sys/class/input` with a controller's buttons, or a stick's
or a wheel's axes and no mouse buttons, known by its maker's and model's
numbers and its serial. The kernel names an absolute pointer, such as a
virtual machine's mouse, a joystick too; its mouse buttons set it aside. Each
connector in `/sys/class/drm` that says it is
connected, known by the maker, model and serial in the screen's EDID and named
by the name the screen gives itself there. Core lists both when a device
comes or goes in `/dev/input`, and every half minute, which costs a few small
reads. The built-in screen is there at the first look, so it is known without
a word.
Where a kind's settings page isn't installed, as on a desktop without Plasma's
printer settings, the logbook alone records the new device.

## Saved things

When an install saved someone's things to a USB drive before it erased the old
system, it notes which drive (`BRING.md` § Kept on a USB drive). Core opens
Bring your things by itself when that drive is there half a minute after
sign-in, and whenever it is plugged in later, a few seconds after it goes in.

- It never opens over a welcome. While Shuffle's Set up, the start page it
  leads to or Plasma's own welcome is open, Core waits, and opens the card about
  ten seconds after the last of them closes. Meanwhile the ticker says "Your
  things are here · Bring them in": at once for a drive just plugged in or with
  the start page open, after ten minutes for one that was there at sign-in while
  Set up runs. Set up becomes the start page in the same window, and leaves
  `shuffle/start-page-reached` in the person's state folder when it does.
- A desktop that restarts takes its windows with it. A card that ends that way
  opens again, twice at most. What was copied so far is kept, and starting
  again carries on.
- Once a person's things have come over from it, even in part, Core never opens
  the card for it again in their account. Where it holds someone else's too,
  their own account is asked at its own sign-in.
- Not now quiets the sign-ins while the drive stays in. Plugging it in again
  opens the card again. Closing the window is no answer.
- Core knows the drive by its file system's number, which UDisks2 gives on the
  bus. It opens no drive for this, and no other drive counts.
- `[Bring] Enabled=false` switches it off. The card always opens from Search.

## Focus

When Do Not Disturb ends, Core says once on Search's island what came in
meanwhile: "While you were focused", "7 notifications · Updates waiting". The
count comes from whatever shows the desktop's notifications, which calls
`FocusEnded` with it; Status does, and on a desktop where nothing calls it
Focus never speaks. "Waiting" names each topic that wanted the island while
Do Not Disturb kept it to the ticker, held for a day at most, and said once.
When nothing came in and nothing was held, Core writes it in the logbook and
says nothing.

When Do Not Disturb ends inside the notifications themselves, as with its
switch in Status, the person is already looking at what came in: Status
calls `FocusEndedInView`, Core writes it in the logbook, and there is no
island. Status marks what came in there instead. Whatever Core held went to
the ticker, so it is among them. The island shows only when Do Not Disturb
ends somewhere else, by a shortcut or its timer, and opening the
notifications any way at all counts as seeing them: Status calls
`NotificationsSeen` and the island goes.

While the screen is shared, Plasma keeps notifications quiet when its
setting for that is on. When that quiet ends, Status calls `SharingEnded`
(or `SharingEndedInView`) instead, and the island says "While you were
sharing" in place of "While you were focused"; everything else is the same.

Tapping it, See them, asks to show the notifications: Core sends
`OpenNotifications` on the bus with the name of the display the island was
tapped on, and Status opens its notification history on that display alone.
With no notifications counted, the tap opens the card of the first topic
held instead. Each time Do Not Disturb ends is news once, on the island every
time: the person ended it, so Focus has no daily allowance. Once answered, it
is no longer a fact.

## Workspace Memory

The desktop's own session restore is the only thing that reopens apps at
sign-in (the product owner, 31 October). Core no longer asks Cards for the
session it saved, offers no bring-back on the island or the ticker, and runs
no automation. The calls below stay for a later release; nothing starts them.

A notice in the ticker carries its button, such as Open, as well as the tap on
the notice itself. Were Core to ask, it would offer and count only the apps
Cards names in `missing`, the ones not running, on Kadunce's Workspace Memory
calls, version 1 (`savedSession`, `bringBack`, `dismissSavedSession`), at
`org.kde.KWin`, `/Kadunce`, `co.goodinput.Kadunce`.

## Automations

Core makes no automation offer and opens none at sign-in, for the same
reason. Groups already written as `[Automation N]` in `split-rock-corerc`
are kept and ignored.

## Layouts

A saved layout is a named desk: groups of apps on one workspace, each group
one app standing alone or a Stack. The person saves the desk as it stands from
Search's Layouts island and opens it again from there; Core keeps the layouts
and opens them. It is not a topic: it speaks on no island or ticker of its
own, and Search shows what it says.

- Each layout is a group of its own in `split-rock-corerc`: `[Layout 1]` and
  on, with `Name`, `Groups` (the JSON array of `{apps, stack}`, desktop file
  ids in Stack order, front first), `AtSignIn` (false by default), `Added`
  and `Opened`, when Cards last accepted it; saving under its name again keeps
  `Opened`.
  Qt writes the group's space as `%20` on disk, as it does for
  `[Automation 1]`. The layout's id is its group's number.
- KDE's tools, Settings among them, write the whole file again for one switch,
  and hand a `"` inside a value back so that Qt reads on over the lines after
  it. No value kept there holds one: `Groups` keeps a backslash for each, and
  a name's straight quotes are curly. A line that has one, from an older
  version or by hand, is mended before the file is read, and costs only
  itself (`src/settings/SettingsFile.h`). Settings itself changes only its own
  line. Layouts that 1.2 and before read as part of a name, and saved so, come
  back beside those saved since; the file as it was stays beside it as
  `split-rock-corerc.before-mending`. While a file can't be made whole, Core
  saves nothing to it.
- A group also keeps its place as Cards read it: its `display`, a pane's
  shape (`pane`, `x`, `y`, `width`, `height`) and the view it stands in
  (`run`), where it was drawn
  (`pictureX` and on), whether it was the one seen there (`shown`) and its display's position and size (`displayX` and
  on). Core hands the place back to Cards when the layout opens, and never
  reads it itself. A save that names apps alone takes the places of the desk
  last read through `CurrentLayout`; a layout kept without places opens on
  the display in use.
- Saving under a name already used, whatever its case, replaces that layout
  and keeps its id. An id ending `.desktop` loses it, an app is named once
  for each of its windows, and a group of one app is no Stack.
- Opening one asks Cards to arrange it (`arrangeLayout`, on Kadunce's layout
  calls, version 1, at the same endpoint as Workspace Memory), then launches
  each app Cards names as the app menu would. An app open only on another
  workspace is named too, under `newWindow` where its desktop file offers New
  window, and Core opens another window of it with that action. Cards brings
  the open window over when no other comes, and forms the Stacks. Nothing is
  ever closed.
  When Cards says the run is over, Core tells Search which apps didn't come,
  by name; it stops waiting 90 seconds after Cards last said an app arrived.
- One layout opens at a time, and none while Workspace Memory is bringing
  apps back; Cards refuses both, too.
- No layout opens at sign-in; a saved `AtSignIn` is kept and ignored.
- The logbook records each layout saved, removed and opened, with what
  missed.


## Settings copies

What changed says a settings change as it was made, "Built-in screen: scale
175% to 150%", and puts it back, so Core keeps its own copy of each settings
file What changed reads: the screens, keyboard shortcuts, windows and effects,
window rules, the look, panels and widgets, pointer and touchpad, keyboard
layouts, power, screen lock, Bluetooth, notifications, default apps, fonts,
file search, accessibility, the clock and the language. It looks at them when
one is written, five seconds after the last write, and on its usual schedule.

- A key whose value differs from the copy is one change, kept with the time
  and its value before and after in `settings/changes.jsonl`; then the copy is
  brought up to date. The list keeps 30 days and at most 2 MB, about 13,000
  changes; past that the oldest go first. The first look only takes the copies, so a change made
  before Core began keeping them can only be named by its file, as before.
- The desktop's own keeping is left out: a file written again with the same
  values, window sizes and places, recent lists, a shortcut's name written
  again, and a panel's every size and place. For panels, adding or removing a
  widget or a panel, and the wallpaper, are changes.
- A desktop that sets itself up on this account, as Shuffle does, says so
  before and after with `DesktopSetUp`. What the settings became in between,
  in the minute after, and in the first minute of the next sign-in, is copied
  and is no change: it is that desktop's look, not a choice of the person's,
  and putting part of it back would leave half a desktop. What the person
  changed before is kept. A set-up that never says it is over ends after 15
  minutes, however often it says it begins, and only the first four in a day
  are quiet: after those, changes are kept as always and the logbook says so. The desktop's own way off is the way back.
- It reads the settings and writes only its own folder. With Core off as a
  whole, it keeps no copies.

What changed makes one row of the changes in one place within two minutes of
each other, and each row has the way back that is known to work on it:

| Way back | For | What it does |
| --- | --- | --- |
| Put back | A screen's scale, resolution and turn; keyboard shortcuts; windows and effects; window rules; keyboard layouts; power; screen lock; notifications; default apps; the color scheme and accent; the icons; the pointer and its size; the wallpaper | A change from a card of Split Rock's own, after the person's yes, with Undo: KDE's own tools set the values from before and the desktop is told. Shuffle's own colors go back with its whole look, by Shuffle's own tool. Undo is gone once a setting it holds was changed again since, so it never takes a newer choice away |
| Open in Settings | Fonts, the mouse and touchpad, Bluetooth and the rest | Its page opens in Shuffle's Settings where that is installed, and in KDE's otherwise; the row says what it was |
| Copy for help | Panels and widgets | Everything that changed, exactly, with what the computer is |

A setting already back as it was says so on its row and offers nothing.

## Notice

One setting moves Updates' marks: `[General] Notice` in
`split-rock-corerc`, a number from 0 (Less) to 100 (More), 50 by default, which
Shuffle Settings shows as the Pings slider on its Helpers page. Core picks up a
change as soon as the file is saved. The words an earlier Settings wrote still
read: `quiet` is 0 and `eager` is 100; anything else is 50.

The marks at the ends and the middle are below; between them each moves in a
straight line, rounded to a whole day (25 is 14 days, 33 days). Storage has a
setting of its own (above).

| Notice | Updates: ticker, island |
| --- | --- |
| 0, Less | 21 days, 45 days |
| 50, the default | 7 days, 21 days |
| 100, More | 3 days, 10 days |

## How often Core speaks

- A fact speaks only when it gets worse, never because time passed: once at the
  ticker, once at the island, then again only after it is a step worse (3
  parts in 100 of four times the free space it speaks at; a week further behind; a problem more).
- Not now, or dismissing the island, quiets the fact until it is a step worse.
- At most one island a day for each topic; each keeps its own allowance, so
  one topic never silences another. Past that, the ticker carries it. Focus
  has none: it answers the person ending Do Not Disturb.
- Do Not Disturb leaves only the ticker.
- An island nobody touches closes after a day, and the logbook says it went
  unanswered.
- When the drive is 2 such parts clear of the ticker's mark, nothing is left to
  update, or no problem is left, the fact has settled: what was said is
  forgotten, so the next time it gets worse, Core speaks again.

The logbook records Core's first look after each start, every time it spoke,
and whether the person opened the Helper, said not now, or left it, so real use
can set these limits. Below the ticker's mark it writes nothing more.

## On the bus

- **Service:** `io.github.carlsonjm.splitrock.Core`, owned by the one running
  Core. A call before Core has started starts it, from its bus service file.
- **Object:** `/Core`. **Interface:** `io.github.carlsonjm.SplitRock.Core`.
- **Version:** `ProtocolVersion()` returns `1`. A caller uses the interface only
  when the number is one it knows. A method or a key added later, which a
  version-1 caller can ignore, keeps the number; any other change raises it.

| Method or signal | What it does |
| --- | --- |
| `ProtocolVersion() → u` | The version, `1` |
| `Facts() → aa{sv}` | Every fact Core has now; none for a topic switched off |
| `Act(s topic, s action) → b` | The person answered a fact: `open` opens its Helper (for Automations, says yes to the offer), `not-now` and `dismiss` quiet it, `never`, for Windows programs, stops it for good, `always`, for Workspace Memory, brings the apps back and stops asking, and `buy`, for Shuffle trial, opens where to buy Shuffle. False for any other topic or action |
| `ActOn(s topic, s action, s screen) → b` | As `Act`, answered on the display named `screen` (Qt's screen name, such as `DP-1`): what opens, opens there |
| `Actions() → aa{sv}` | The Helpers Search can open by their words, in the order Search's Helpers row shows them: `id`, `title`, `sub`, `icon`, `keywords` (`as`) and `more` (`b`, shown behind the row's More) each; and `aside` (`b`) on one the row leaves out while its words still find it, as Bring your things is where nothing is left to bring |
| `OpenAction(s id, s query) → b` | Opens that Helper on its own. `query` goes only to Install an app, which searches for it, or removes an app when it starts with "uninstall" or "remove", and to Fix a problem. False for an id not listed |
| `RemoveApp(s desktopId) → b` | Opens Install an app straight to removing the app with that desktop file id, such as `org.videolan.vlc.desktop`: it finds the package or Flatpak that owns it and waits for the person's yes. False for anything not shaped like a desktop file id |
| `BroughtOver() → b` | Whether the person's things came over from another system with Bring your things: files whole, or a setup in place, neither taken back out, and none still waiting on a USB drive. A page that offers it once stops then |
| `FocusEnded(u notifications)` | Do Not Disturb ended, and this many notifications came in meanwhile; whatever shows the notifications calls it |
| `FocusEndedInView(u notifications)` | The same, ended inside the notifications themselves, where the person already sees what came in: logged, and nothing goes on the island |
| `SharingEnded(u notifications)` | The quiet Plasma keeps while the screen is shared ended, and this many notifications came in meanwhile: as `FocusEnded`, said as "While you were sharing" |
| `SharingEndedInView(u notifications)` | The same, ended inside the notifications themselves: logged, and nothing goes on the island |
| `NotificationsSeen()` | The person opened the notifications, so the island about what came in goes |
| `FactChanged(a{sv})` | A fact changed: its words, its level or whether it wants the island |
| `OpenNotifications(s screen)` | The person asked to see what came in during Do Not Disturb; whatever keeps the notifications opens them on the display named, or wherever it keeps them when `screen` is empty |
| `Layouts() → aa{sv}` | Each saved layout: `id` (`s`), `name` (`s`), `groups` (`aa{sv}`: `apps` `as`, `names` `as`, `stack` `b`, and its place where kept) `atSignIn` (`b`) and `opened` (`s`, ISO 8601 in UTC, empty when never opened) |
| `CurrentLayout() → a{sv}` | The desk as Cards reads it now (`currentLayout()`): `workspace` and `groups`, every display's where Cards reads them all, with each group's place and `names` as the app menu gives them; `available` is false when Cards isn't running. It answers once Cards has |
| `SaveLayout(s name, s groupsJson, b atSignIn) → s` | Saves the groups, the JSON array of `{apps, stack}` and any place, under that name, and answers its id; empty for an empty name or no groups |
| `OpenLayout(s id) → b` | Arranges it and launches what isn't running; false for an unknown id, while a layout or a bring-back is under way, or when Cards turns it down. It answers once Cards has |
| `RemoveLayout(s id) → b` | Forgets it; false for an unknown id |
| `SetLayoutAtSignIn(s id, b on) → b` | Kept for older callers; no layout opens at sign-in. False for an unknown id |
| `LayoutsChanged()` | A layout was saved, removed or switched |
| `ActionsChanged()` | The Helpers `Actions` lists changed, as when the app store came or went; a surface asks again |
| `LayoutOpened(s id, i placed, i missed, as missedNames)` | A layout's run is over: how many apps went to their place, how many didn't, and their names |
| `Awake() → b`, `SetAwake(b)`, `AwakeChanged(b)` | Whether Core looks at all, as `[General] Enabled` says; switching it writes that key (What Core sees, below) |
| `Looking(s topic, b begun)` | A look began or ended |
| `Sees() → aa{sv}` | Everything Core can see, one entry each: `id`, `title`, `on` (`b`), `value`, `what`, `when`, `looking` (`b`) and `at` (ISO 8601 in UTC, empty before a look), and `detail` for updates, when the last was, and for devices, how many Bluetooth devices are saved |
| `Looks() → aa{sv}` | Today's looks, the latest first: `topic`, `title`, `found` and `at` |
| `ToLookAt() → aa{sv}` | What the last look at the computer's health found to look at, problems first: `id`, `title`, `detail`, `problem` (`b`) and `helper`, the id `OpenAction` takes. `entry` is set where it is something that starts a program that is gone. Empty when all is good |
| `TurnOff(s entry) → b` | The person tapped "Turn it off" beside an item with that `entry`: Health check opens, looks again, and turns off that one and no other. False for one the last look didn't find |
| `ReadHealth()` | The person opened what Core sees: a look at the health older than 15 minutes is taken again, and is read as it comes, so it is never said |
| `HealthLooked(s facts)` | The Health check looked and the person is reading it: its lines, as `--health-facts` prints them |
| `UpdatesLooked()` | Check for updates looked, or an update ended: Core looks too |
| `History() → aa{sv}` | What changed in the last two weeks, newest first: `id`, `at`, `day`, `kind`, `title`, `detail`, `exact` (`as`), `action`, `actionLabel`, `password` (`b`), `way`, the way back in words, `parts` (`as`) and `settings` (`aa{sv}`). `parts` is everything an update, an install or a removal brought, each its name, the version before and the one after with tabs between, those a person knows first. `settings` is each setting in a change: `id`, `title`, its `name` alone, `was` and `now` in words, `putBack` (`b`), `back` (`b`, it is as it was already), and, where the two can be drawn, `show` (`wallpaper`, `scale`, `color` or `keys`) with `wasValue` and `nowValue`. It answers what Core has, and reads an old list again |
| `HistoryChanged()` | What `History` answers changed; a surface asks again |
| `OpenChange(s id) → b` | Opens What changed at that change, where the person decides. False for one not in the list |
| `PutBack(as ids) → b` | The person puts settings back as they were: a change whose `action` is `putback`, a setting inside one, or several at once, by their `id`. It takes nothing the history doesn't list so, and no command. False then, and while another is under way |
| `UndoChange(s id) → b` | Takes back a change made here, by its `id`, where `action` is `undo` and no password is needed |
| `ChangeEnded(as ids, b ok, s said, s undo)` | A put back or an Undo is over: `said` is why it didn't work, and `undo` the `id` that `UndoChange` takes to bring back what was put back |
| `DesktopSetUp(b begins)` | A desktop's own set-up is about to write its settings, or has. It hides nothing that is already in the history, and changes no setting (Settings copies, above) |
| `SetSending(b on, s what)` | Ask Codex alone calls it: the person's words are on their way to OpenAI, and `what` goes with them; false once the answer is in. Only the caller that said true ends it, by saying false or by ending |
| `Sending() → a{sv}`, `SendingChanged(b on, s what)` | Whether words are leaving now: `on` and `what` |

`Act("devices", "open")` opens the settings page for the kind of device Core
spoke of last, as a tap on its ticker line does.

Each fact is a dictionary of strings to variants:

| Key | Type | What it is |
| --- | --- | --- |
| `topic` | `s` | `storage`, `updates`, `health`, `windows`, `focus`, `memory`, `automations`, `backup` or `trial` (`tidy` speaks only on the ticker and has no fact) |
| `title` | `s` | `Storage`, `Updates`, `Health`, `Windows programs`, `Backup` |
| `line` | `s` | `91% full`, `12 waiting`, `Up to date`, `3 to look at`, `All good` |
| `detail` | `s` | `45 GB free · filling about 2 GB a day` (the rate only when it is at least 100 MB a day), `Last updated 9 days ago` |
| `percent` | `i` | Storage only: how full, in whole points |
| `waiting`, `daysBehind` | `i` | Updates only: how many, and days since the last full update |
| `problems`, `toLookAt` | `i` | Health only: how many problems, and how many things to look at with them, as the Health check counts |
| `notifications` | `i` | Focus only: how many notifications came in during Do Not Disturb |
| `program` | `s` | Windows programs only: the program the installer is for, such as `Zoom`; empty when its name gives none |
| `apps`, `count` | `as`, `i` | Workspace Memory and Automations only: the apps' names, as the app menu gives them, and how many |
| `dismissText` | `s` | Automations and Shuffle trial only: what Not now says on the island, "Not now"; "Switch now" once the trial has ended, which signs out to plain Plasma |
| `daysLeft`, `ends` | `i`, `s` | Shuffle trial only: the days left, and the day it ends (`2027-03-18`) |
| `choices` | `aa{sv}` | Choices beside the tap and Not now, each an `action` to pass to `Act` and the `text` its button says: Workspace Memory's `always`, "Always"; Shuffle trial's `buy`, "Buy Shuffle". A surface that doesn't show them still offers the tap and Not now |
| `level` | `s` | `quiet`, `ticker` or `island` |
| `attention` | `s` | `island` while the island should show it, `none` otherwise |
| `icon` | `s` | An icon name from the icon theme |
| `actionText` | `s` | What the Helper is called: `Free up space`, `Check for updates`, `Health check` |
| `keywords` | `as` | The words Search finds it by |

## What Core sees

A surface can show Core itself: when it looks, what it can see, and what
changed on the computer. Shuffle's bottom-left corner does, as two eyes. Core
works the same with nothing showing it.

- `Looking` is said only when Core really looks: at the drive, for updates, at
  the size of Downloads and the Desktop, at the desktop's settings, over the
  computer's health, and when a device it hasn't seen comes in. It is never
  said for show. Judging an old look again is not a look, and neither is finding
  the desktop's settings as they were: programs write beside them all day.
- `Sees` lists everything Core can see, with what it can't tell. Nothing it
  sees is a window, the screen, a key pressed, a web page or a message. A topic
  switched off says "Not looking". Protector is listed only where the register
  is set up.
- `Looks` is today's, in memory only; the logbook keeps what mattered. The same
  thing found again moves its line up.
- `History` is What changed's own list, read by `split-rock --look changes`,
  which only reads: 45 seconds after Core starts, when a setting changes, when
  the package log settles, and when someone asks and the list is over ten seconds
  old. It can't say which app changed a setting, since the files don't.
- `PutBack` runs `split-rock --put-back` with the names alone, and it is the same
  change as Put back on What changed's card: written down first, guarded, kept
  with its Undo, and a line of its own in History. What Undo brings back is
  what each setting was a moment before, so a change made since is not lost. A
  setting that changed more than once among those named goes back to the oldest
  value. Every one is tried, and one that fails is said.
- Closing Core's eyes, `SetAwake(false)`, stops every look and takes its
  islands down. History is then read only when a person asks for it. Protector carries on: it is the register's, with its own switch.
  Opening them looks again at once.
- Ask Codex says when the person's words leave the computer, and only while
  Codex answers something they asked.

## Actions from Search

Every Helper opens from Search on its own. Core lists them in the order
Search's Helpers row shows them, with the words each is found by, and Search
matches what is typed against them without asking Core anything. The order
is the product owner's, by how often each is used: the everyday ones,
Check for updates, Install an app, Your apps, Free up space and Tidy up
Downloads, then the now and then, Health check, Protector, Fix a problem, What changed and
Restore points, then Backup and Bring your things, with Check this PC last.
Report a problem comes after Backup, only where `/usr/bin/inputos-report` is. None is marked for later: the row holds as many as fit, and the
rest wait behind its More, with Search's own Layouts after Health check
and Settings last.

A computer without an app store, missing Discover, Flatpak or Flathub, is
offered Add the app store just before Install an app. Core looks at the files that say so each time it looks
at the drive, never running anything, and says `ActionsChanged` when that
changes. The Helper is Install an app's: it says what it adds, takes a restore
point, and adds Discover and Flatpak from the system's shelf, then Flathub for
everyone on the computer, through the administrator's `appstore` job. Install
an app's results offer it too while the store is missing, since only the
shelf is searched then.
Windows's own words find them too: Add or remove programs opens Install an
app, Disk Cleanup Free up space, Windows Update Check for updates and System
Restore Restore points, File History Backup.
Enter on one asks Core to open it. Install an app searches for what was
typed; a Windows installer's name typed in full, such as ZoomInstaller.exe,
searches for its program, Zoom. Fix a problem opens at the fault the words
name, such as no sound (`REPAIRS.md`). Each Helper looks first and changes nothing
until the person says yes. The logbook records each Helper opened.

Your apps lists the apps the person added themselves, biggest first with the
room each takes: apps in the app menu whose package was installed on purpose,
and Flathub's apps; never what the system runs on. Removing one is Install an
app's removal, with its yes and its restore point, one app and one password
at a time. It never opens on its own: Search finds it, and Free up space ends
with a row that opens it, never ticked, so freeing up space never removes an
app.

## Opening a Helper

Core opens a Helper by starting `split-rock --card space`, or
`split-rock --card install --query "pdf editor"` for the one that takes words.
Split Rock then opens that one Helper in an ordinary window titled after it.
The window closes when the Helper does, and can't be closed while the Helper is
busy, except with a backup, which goes on without it (`BACKUP.md`). A Helper that hands over to another, as Health check does to Free up
space, keeps the window: the next Helper opens in it.

The window's title is the Helper's name, then its one fact after a middle dot,
once it has one: `Update · 12 waiting`, `Free up space · 46 GB free`,
`Health check · 2 to look at`. The other Helpers carry their name alone.
Shuffle's top bar names the Helper and shows the fact beside it, lighter, as
it shows any window's own name (the product owner, 30 October; Shuffle's
`docs/CONTEXT-BAR-CONTRACT.md`).
