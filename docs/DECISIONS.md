# Decisions

Why Split Rock works the way it does, and what we decided against. Look here before
you propose a different approach.

A few names used throughout. A Helper's page is its **card**. Core is the background
program that notices things, and it tells the person on the **ticker**, an ordinary
notification, or the **island**, a notice beside Search. Search is Tettegouche, a
separate app. Kadunce shows windows as cards, Gooseberry is the notes app, and
Shuffle for Plasma is the desktop that bundles them all.

| Subject | Decisions |
| --- | --- |
| The rules | [Who it's for](#the-person-is-leaving-decades-of-windows) · [Unusual devices](#keeping-an-unusual-device-working-is-a-core-job) · [Cards](#nothing-changes-without-a-card) · [Undo](#every-system-change-is-recorded-with-its-undo) · [Passwords](#administrator-rights-only-through-the-systems-prompt) · [Named jobs](#the-administrator-runs-only-split-rocks-own-named-jobs) · [No administrator commands](#no-card-runs-a-command-as-the-administrator) · [Running to the end](#a-change-the-person-approved-runs-to-the-end) · [Open source](#open-component-desktop-extras-outside) · [C++ and Qt](#written-in-c-and-qt-like-the-rest-of-the-suite) |
| Updates and restore points | [Update](#the-update-card-updates-the-computer) · [Updates held back](#an-update-something-holds-back-says-so) · [Restore points](#restore-points-say-whose-they-are) · [Keeping one](#keep-this-asks-nothing-but-the-password) · [No restore point](#a-change-stops-when-its-restore-point-cant-be-taken) |
| Space, apps and health | [The upkeep Helpers](#upkeep-has-cards-of-its-own) · [Removing packages](#a-package-is-removed-only-by-name-after-the-person-saw-it) · [Finding apps](#a-search-for-apps-shows-each-source-as-it-answers) · [Removing apps](#apps-are-removed-from-the-app-card) · [Your apps](#your-apps-lists-only-what-the-person-added-and-removes-one-at-a-time) · [Downloads](#tidy-up-downloads-moves-to-the-trash-and-ticks-only-the-plainly-safe) · [Health](#health-looks-once-a-week-and-a-problem-is-copied-for-help) · [Battery](#the-batterys-wear-is-a-health-row) |
| What changed | [One place to start](#recovery-starts-from-what-changed) · [Putting back](#what-changed-says-each-change-and-puts-it-back-right-there) · [Names](#what-changed-names-apps-and-counts-the-rest) |
| Fix a problem | [Repairs by name](#a-repair-is-chosen-by-name-and-checked-afterwards) · [Several ways forward](#fix-a-problem-offers-several-ways-forward) · [One package back](#one-package-goes-back-alone-only-when-nothing-depends-on-it) |
| Core | [A program of its own](#core-lives-in-split-rock-as-a-program-of-its-own) · [Core's eyes](#core-says-when-it-looks-and-can-be-told-to-stop) · [Windows installers](#a-windows-installer-gets-one-island-and-the-helpers-know-windowss-words) · [New devices](#a-new-device-gets-one-ticker-line-that-opens-its-settings) · [Do Not Disturb](#when-do-not-disturb-ends-focus-says-once-what-came-in) · [Reopening apps](#plasma-reopens-your-apps-at-sign-in) · [Order in Search](#the-helpers-stand-in-the-order-they-are-used) · [Add the app store](#add-the-app-store-is-offered-while-its-missing) |
| Look and windows | [Look](#the-helpers-follow-itasca) · [Windows](#a-helper-stays-an-ordinary-window) · [Placing windows](#window-arrangement-is-requested-never-done-directly) · [App icon](#the-app-icon-keeps-an-icon-themes-margin) · [Names on screen](#the-names-on-screen) · [Pictures](#a-helpers-picture-shows-only-what-is-true) · [Page layout](#a-helpers-picture-stands-across-the-top-in-every-shape) · [One launcher entry](#one-entry-in-the-launcher-and-every-helper-under-its-name) |
| The notebook and the guide | [The notebook](#the-notebook-is-a-plain-folder) · [Local](#split-rock-is-local-each-computer-learns-its-own-device) · [The guide](#the-guides-entries-plain-files-in-shared-folders-one-per-problem) · [The tour](#the-tour-is-written-like-the-guide) · [The chat](#genies-chat-is-gone) |
| Ask, Codex and the broker | [Ask](#ask-on-this-computer) · [The first answer](#asks-first-card-says-what-it-downloads-and-offers-codex-only) · [What it refuses](#a-question-about-this-computer-is-answered-not-refused) · [Settings skills](#the-assistant-opens-settings-skills-from-a-shelf) · [Codex](#codex-comes-back-in-a-window-of-its-own-in-a-tighter-fence) · [Accounts](#each-agent-owns-its-sign-in-and-billing) · [The broker](#the-broker-is-a-program-of-its-own-and-apps-do-their-own-actions) · [Apps' tools](#apps-describe-their-tools-in-a-file-the-broker-checks-every-call) |
| The register and Protector | [The register](#the-register-runs-the-named-jobs-before-sign-in-asking-for-each) · [Protector](#protector-speaks-by-rules-and-a-model-may-only-raise-an-alarm) · [Harmful downloads](#a-harmful-download-is-set-aside-never-deleted) · [Weekly check](#the-weekly-security-check-is-a-health-row) · [Our sign-in script](#protector-knows-one-sign-in-script-word-for-word) · [What inputOS installs](#what-inputos-installs-itself-starts-without-a-word) |
| Bringing things over | [A drive's password](#bring-your-things-asks-for-a-drives-own-password) · [Browser profiles](#a-browsers-whole-profile-comes-only-when-ticked) · [What stays behind](#what-stays-behind-is-said-before-copying) · [USB drives](#things-saved-to-a-usb-drive-arent-locked) · [Old drives](#an-old-drive-isnt-written-to-even-to-finish-what-a-crash-left) |
| Backup | [restic](#backups-use-restic-on-a-drive-that-is-never-erased) · [The password](#a-backup-is-locked-with-a-password-we-never-keep) · [Every day](#the-daily-backup-is-a-timer-not-cores-work) · [Opening a drive](#a-drive-is-opened-only-when-it-is-picked) · [Second copies](#a-backups-small-files-are-on-the-drive-twice) · [Speaking up](#a-missing-backup-is-mentioned-one-never-set-up-isnt) · [Bringing files back](#files-that-come-back-never-replace-what-is-there) · [Stopping](#a-backup-can-be-stopped-for-good-and-deleted) · [Going on behind](#a-backup-goes-on-behind-the-other-helpers) |
| What is shared | [Problem reports](#a-problem-report-is-the-text-that-was-read) · [Check this PC](#check-this-pc-sends-only-what-was-read-first) |

## The person is leaving decades of Windows

Split Rock is for someone who has used Windows for decades and has just moved to
Linux. They're at ease with a computer and new to this one. Questions about scams
matter, because decades of Windows taught people that a warning in a window can be
real, that support may phone, and that a fix is a program to download.

**We decided against** designing for an older person set up by a relative. That
framed Split Rock around frailty instead of the switch, and missed the habits people
bring.

## Keeping an unusual device working is a core job

Split Rock helps with the hardware it runs on, including unusual hardware such as a
tablet with its own power firmware.

**Why:** hardware problems are what a person leaving Windows meets first, and what
they can least fix alone.

## Nothing changes without a card

Every change to the computer is shown on a card first, and made only after the person
approves it. A small change, such as text size, gets a card too. It needs one tap.

Protector's exceptions are below (A harmful download is set aside, never deleted).

**Why:** one unwanted change costs more trust than saved taps earn.

**We decided against:**

- Acting without asking, to save time.
- Making small changes at once and offering Undo after. Where "small" ends isn't
  clear.

## Every system change is recorded with its undo

Before a change, Split Rock writes what it will change and how to undo it to
`This computer.md`, and takes a restore point if the computer is set up for them. A
change is never made unless that record was written whole.

- Before it changes a personal settings file, it copies the file aside. Undo puts the
  copy back.
- If a file has changed since, Undo leaves it as it is and puts nothing back. Undo
  keeps a copy of any file it replaces or removes.
- If a change can't be undone automatically, its card says so before the tap.

**Why:** the record is still there after the Helper closes, and makes the next
problem faster to fix. Restore points usually cover the system and not the person's
own settings, and not every disk supports them.

**We decided against** relying on an assistant to remember, and on restore points
alone.

## Administrator rights only through the system's prompt

Split Rock asks through KDE's password prompt for each action that needs an
administrator. It never sees the person's or the administrator's password. It asks for only
two others: a [locked old drive's](#bring-your-things-asks-for-a-drives-own-password), and
the one a person chooses [for their backup](#a-backup-is-locked-with-a-password-we-never-keep).

**We decided against** storing a password to avoid repeated prompts.

## The administrator runs only Split Rock's own named jobs

Everything that needs the administrator goes through one program,
`split-rock-admin`. It's installed where only the administrator can change it, and
starts through the password prompt (`pkexec`) or the register.

| Jobs | For |
| --- | --- |
| `update`, `update-rest`, `clear-lock` | Check for updates |
| `install`, `remove`, `appstore`, `flatpak-back` | Apps |
| `free-space` | Free up space |
| `restore-list`, `restore-delete`, `restore-undo`, `restore-repair`, `restore-keep` | Restore points |
| `start-service` | Starting a stopped service |
| `wifi-reset`, `wifi-driver`, `bluetooth-reset`, `printing-restart`, `printing-clear`, `clock`, `servers`, `package-back`, `package-again`, `package-keys`, `flatpak-mend` | Fix a problem's repairs |
| `remote-login`, `tightening`, `firewall` | Protector's switches |
| `unused`, `kept`, `servers-look`, `package-versions`, `package-changed` | Reading only, run as the person |

- It takes a job's name and arguments, checks them, and refuses anything else before
  it runs. No job takes a command, a script or a path to run.
- It ignores the caller's environment and uses its own `PATH`.
- Split Rock uses it only if the file and every folder above it belong to the
  administrator and nobody else can write to them.
- Each job has a polkit action of its own, so the prompt says what the job is for:
  "Your password is needed to update this computer". No action matches the program
  alone, because `pkexec` could pick that for any job.
- Every job asks for the password every time, except those that only read. Away from
  the computer, `restore-list` asks too.
- A job that no Helper uses any more is taken out.

**Why:** each Helper used to pass a script to `pkexec /bin/sh`, so the prompt
approved a shell and whatever text it was given.

**We decided against:**

- One polkit action for every job. Its prompt said "make this change" even to read
  the restore points.
- Letting the person use snapper directly (`ALLOW_USERS`). Anything running as them
  could then delete restore points.
- A job that takes a command.

## No card runs a command as the administrator

This covers changes that a model or Codex proposes, not the Helpers' own jobs. Such a
change runs as the person, or not at all.

- If a proposal asks for the administrator, or has `sudo`, `pkexec`, `su`, `doas`,
  `run0`, `systemd-run` or `machinectl` anywhere in its command, undo or check, it's
  never shown.
- The change, its undo and its check run in `bubblewrap` with `no_new_privs` set, so
  `sudo` gains nothing however the command spells it.
- The system bus is hidden. If `xdg-dbus-proxy` is installed, only the fan and
  power-profile services can be reached. Without `bubblewrap`, no change is made.
- A system change recorded before this rule can still be undone, only with
  `snapper undochange` and its two restore points.

**Why:** the title and the reasons on such a card are the model's words, and the
person can't judge a shell command. A web page or a file the model read could
otherwise ask for administrator rights behind a friendly title.

**We decided against:**

- Showing the command and letting the person decide.
- A word list alone, which a command can spell around. We keep it as well, because it
  tells the model why it was refused.
- Hiding the whole system bus, which would stop fan and power settings.

## A change the person approved runs to the end

The person says yes on the card, so the change never stops to ask again. pacman gets
`--noconfirm`, and Flatpak gets `-y --noninteractive`.

**Why:** without it, pacman stopped at "Do you want to remove these packages?" with
nobody to answer.

**We decided against** feeding "y" to the change, which would answer every other
question too.

## Open component, desktop extras outside

Split Rock is open source and works on any KDE Plasma desktop. Anything made for one
desktop turns on only when that desktop is installed.

**Why:** people have to be able to inspect a program that acts with administrator
rights.

## Written in C++ and Qt, like the rest of the suite

Split Rock uses C++ and Qt, with a protocol client for Codex written here and tested
against a pretend assistant.

**We decided against:**

- Rust or Python, for their protocol libraries. That adds a second language and set of
  tools for a small project.
- Copying Qt Creator's client, whose license doesn't match.

## The Update card updates the computer

Updating the whole computer happens on Check for updates, never from any other card.

**A whole-system update is not made from a card.** If a proposal's command would
update the system (`pacman -Syu`, or `paru` or `yay` alone) or only fetch the package
lists (`pacman -Sy`), Check for updates opens instead.

**It looks first,** as the person, and tells them before Update:

- what is waiting, with each package's version now and after, its download size, any
  new packages, and the Flatpak apps
- the big parts of the desktop at the top (the kernel, Plasma, KWin, Qt, graphics
  drivers), marked when they move a version step
- notices Arch posted since the last update, except on inputOS, whose releases take
  those steps themselves
- a Plasma release Shuffle may not support yet, and a computer with no restore points

Our own packages go by fixed names, not by the first app they hold.

Nothing is called up to date unless the package lists were fetched.

**Update is unavailable,** and the card says why:

- on battery under half
- under 2 GB free
- while something else installs. A lock left by an update that was cut off is told
  apart from one in use, and the card offers Put it right
- in a restore point started from the startup menu, until it's kept. A change would
  reach the real `/boot` while the rest is gone at the next start

**When the person taps Update:**

- It looks again. If the list changed, the person sees the new list and nothing is
  installed.
- If Shuffle is installed and Plasma or KWin moves a step, it asks once more.
- It takes a restore point before and after, and tells pacman's snap-pac hook to skip,
  so there is only one pair for a change. Every Helper that changes packages does
  this.
- It keeps the computer awake and is never stopped by a timer. It writes a log of its
  own, so the update finishes even if Split Rock stops.
- Flatpak apps update after it, as the person.
- It then says what is left to do: a restart, new versions of settings files, or
  services that failed.

**Put it right, after an update was cut off,** clears the lock, then finishes that
update. pacman takes its last steps, such as making the files the computer starts
from, only for what the run that reaches them installed. So what the cut-off update
had installed goes in again:

- Each package's own record says when it was installed. Every one since the lock was
  made is written down before the lock goes, in `/var/lib/split-rock/cut-off-update`.
- It uses the package lists that update had, and leaves waiting what it left waiting.
- If it stops too, the next update takes those packages along. The card says not to
  restart before then.
- A package from outside the lists, such as one built on the computer, is left out.

**Community (AUR) packages** are never part of it, because anyone can write their
recipes. The card says how many have updates and leaves them to the person.

**Going back** means starting the computer from the restore point. It isn't Undo.
Putting system files back under a running kernel can leave a computer that won't start.

**Installing one app while updates wait.** If the package lists are newer than the
system, pacman can install an app that won't open. Split Rock unpacks the app to one
side first and checks its programs against the system's libraries. If one couldn't
open, it isn't installed, and the card says what to do first.

**We decided against:**

- A longer time limit on an ordinary card. The questions above go unanswered, and Undo
  isn't safe.
- A terminal beside the card.
- Holding Plasma back while the rest updates. Arch doesn't support that.
- Refusing every app that needs a part still waiting. Some of them would open.

## An update something holds back says so

Something installed may need a package at its current version. Shuffle's parts, for
example, need the Qt and KWin they were built for. pacman then refuses the whole
update. The Update card notices this before the tap and says what is waiting and for
what. It never calls it a failed update.

- What waits is the package pacman named and everything in the update tied to it, both
  what uses it and what it uses, all the way along.
- The card offers the apps alone. It offers the rest of the system with them only if
  pacman's own look, with the waiting packages left out, brings none of them.
- The rest runs as its own job, `update-rest`. It fetches the lists, asks pacman once
  more, and stops before any change if a waiting package would come too. It takes a
  restore point first.

**Why:** Split Rock doesn't choose to hold anything back. It only lets the rest go
ahead of a hold that something installed already makes.

**We decided against:**

- Showing pacman's refusal as a failure.
- `pacman -Syu --ignore` with one package, which updates what was built against the
  new version beside the old one.
- A fixed list of what Qt or Plasma touch, which goes out of date.

## Restore points say whose they are

Each restore point says whether Split Rock took it before a change, or the system did,
as snap-pac does on CachyOS. The card says how many the computer keeps before it
clears old ones.

The person can delete one, or all but the newest 3. The newest 3 always stay when they
clear the rest. Each asks first, says it can't be undone, and says how much space came
back. The `restore-delete` job refuses the point the computer runs from, the one it
starts from next, and the system as it is now. It deletes a before-and-after pair
together.

**Why:** the system's own limit can hold more than the drive has room for. On one test
computer, 45 restore points took 11.5 GB.

**We decided against** leaving it to the system's own cleanup, and ticking points one
by one in a list.

## Keep this asks nothing but the password

On a computer started from a restore point, Keep this puts it back for good. Limine's
own restore tool does the work. It turns the system as it was into a restore point, and
brings back the kernel that goes with the one kept.

- The tool asks its questions in a terminal, so the `restore-keep` job answers them.
  It answers a question only when it's there word for word and names the restore point
  the computer was started from.
- It never guesses at a question it doesn't know. It ends the tool before anything
  changed, and the card offers to open the tool instead.
- The card then asks for a restart, and doesn't offer to keep it twice.

**Why:** a person who just went back has already had a bad update. Four questions in a
terminal look like one more thing gone wrong.

**We decided against:**

- Putting it back ourselves. That would be a second program that has to know the startup
  menu's layout and every kernel in it.
- Sending the answers without reading the questions. That could say yes to a question
  that changed.

## Upkeep has cards of its own

Free up space, Install an app, Restore points and Health check follow the Update card's
pattern. Each looks as the person, shows what it found, makes the change after one tap,
and writes it in `This computer.md` before it starts. The code of each Helper decides
its commands; a model can only open one.

- **Free up space** offers the package cache, the system journal, old crash
  reports, the person's cache and leftover app builds, Flatpak runtimes nothing
  uses, the Trash and packages nothing needs, each with its size. Packages
  nothing needs and the Trash start unticked, and removing packages takes a restore
  point first.
  - It looks at the Trash again when you tap, and once more after a password. If there's
    anything in it that wasn't on the list, on any drive, it leaves the Trash alone and
    shows the new list.
  - Old copies of packages never include the version installed now. `paccache` alone would
    take it if a newer one was downloaded and not yet installed.
  - Show which names each part by its launcher or a short list of well-known parts, and
    folds the rest into System parts.
  - Older restore points are a row too, unticked, if they can be counted without a
    password. The newest 3 stay. How much they held shows only once they're gone, because
    counting it first is slow.
- **Install an app** searches the system's packages and Flathub. The best match comes
  first, and the system's package comes first on a tie. Apps made for GNOME come last
  unless the person asks for GNOME. It never offers community (AUR) packages.
- **Restore points** says how to start from one through the startup menu, and how to
  keep it with Btrfs Assistant if that's installed. It never rolls back itself, because
  that replaces the system under a running session. Starting from the point first shows
  that it works. On a computer with Limine,
  [Keep this](#keep-this-asks-nothing-but-the-password) needs one press and one password.
- **Health check** only reads. It looks at services, space, the drive, the battery, the
  last update, the newest restore point, new versions of settings files, the security
  check and recent crashes. Each row has the Helper or the question that helps.
  - Its Space row needs attention at the same free space where Core first speaks, so the
    two never disagree. That is 50 GB, or a quarter of a smaller drive, unless the person
    chose a number of their own. It was three quarters full, which called 72 GB free too little.
  - New versions of settings files are listed but don't count as a problem, because the
    person has nothing to do about them.
  - It names things as the person knows them: an app by its launcher's name, a service
    by its description, `plasmashell` as "the desktop". Copy for help adds the raw names
    for whoever answers.

**We decided against:**

- Running `snapper rollback` from the card.
- Community packages inside Install an app or the update. We had a Helper for them and
  removed it with its administrator job, so nothing installed can build a recipe as the
  administrator.
- A Helper for the day Plasma releases.

## A package is removed only by name, after the person saw it

Every row of Free up space opens to show exactly what it holds. It lists each package
it would remove by name, and removes only those (`pacman -Rn`, not `-Rns`). Removing an
app takes only that app; what came with it stays, for Free up space to list.

The list of parts nothing uses comes from `split-rock-admin`'s `unused` job, the same
one it removes from. It leaves out what building software needs: compilers, build tools,
and any package with headers, CMake or pkg-config files, Qt's build files or protocol
descriptions.

**Why:** the card once offered build-only packages as unused, and `-s` then took `cmake`
and four more that no list had shown.

**We decided against** reading what each project on the computer builds against, and
dropping unused parts from the card, which is the only place the person can see them.

## Apps are removed from the app card

"Uninstall", "remove" or "get rid of" an app opens Install an app at removing one.

- It finds installed apps by their name in the app menu and by the package's name, so it
  also finds an app that came from elsewhere.
- It asks first, takes a restore point, and removes nothing if another app depends on it.
- It never lists what the system runs on: the kernel, the desktop, the package manager or
  Shuffle's parts. The `kept` job says so before any password is asked: by name, by
  Plasma's own package groups, or because another installed package needs it. The
  `remove` job refuses them too.

**We decided against** letting the local model write the removal, which it can't do
safely, and a separate Remove an app Helper.

Some apps weren't installed from a package:

- **A web app** is removed by the browser that made it.
- **An Android app** is removed by Waydroid, the program that runs it.

If that browser or Waydroid is gone, the card says so before the yes. The yes then clears
what was left behind: the app's shortcut, its icons, and its copies on the desktop and at
sign-in. Each goes only if its name and command are that app's, and a link is never
followed. They're copied first, so What changed has the Undo.

If a removal fails, the card says why: nobody chose Uninstall, Android didn't start, or the
password prompt was closed.

**We decided against** opening a browser that's no longer there, and sending the person to
the system's log, which says nothing about it.

## A search for apps shows each source as it answers

Install an app shows the system's own apps as soon as they're found, and says it's still
looking in Flathub. Flathub's apps then go under them, in a group of their own, however
well they match. If Flathub can't be searched, the card says so.

Opening the card brings Flathub's list up to date, except on a metered connection. Closing
it stops that.

**Why:** the first Flathub search of a day fetches its list of apps, which took 17 seconds
on a new computer. The system's own list answers in one to three.

**We decided against** one list with the best match first. Rows would move while someone
reaches for them.

## Translations are built into the program

The words in a window ask for a translation with Qt's `qsTr()`. The catalogs
are gettext's, like the suite's other parts (`po/<language>/split-rock.po`),
and are built into the program, which reads them itself (`src/app/Words.h`).
A phrase without a translation is shown in English. `tools/messages.py` finds
words that don't ask, and `tests/verify.sh` runs it.

What the Helpers write in `src/` stays English there: it is compared, kept in
the notebook, given to the model and sent by the system's own part, which can't
know who will read it. The window that shows it asks for the person's language
as it shows it, with `language.say()` (`src/app/Said.h`), which knows a sentence
by the words around what was filled in. Core does the same for what the
desktop shows: its facts, what it offers, what it sees, its looks, the history
and how putting back ended are said in the person's language as they leave on the bus, and its
logbook stays English. The sentences are listed in
`src/app/said.txt`, and the check fails when a source file no longer has the
words of one. Dates, times and sizes follow the language too. A text with any
sentence that isn't known stays English as a whole.

A sentence that says what would be lost stays in English until a second reader
has seen its translation, and so does the button it explains: a wrong word
there does more harm than an English one. Its line in `qml/` says
`// not translated: a second reader first`, or starts with `!` in
`src/app/said.txt`. The way out (Back, Cancel, Close) is always translated.

Rejected: `tr()` where each sentence is made, which would put another language
in the notebook, the model's reading and the comparisons between them; KDE's
`ki18n`, which would be the only thing here that needs more than Qt; and Qt's
own `.ts` catalogs, which are a second format for whoever
translates the suite.

## Your apps lists only what the person added, and removes one at a time

Your apps lists the apps the person installed on purpose, from the system's packages or
Flathub, by how much room each takes. It removes one with Install an app's yes and
restore point.

**Why:** what you added, and how big it is, can be shown accurately, and removing uses
steps that already work.

**Not for now:** when each app was last used, which means reading Plasma's private
record, and removing several with one password.

## Tidy up Downloads moves to the Trash, and ticks only the plainly safe

It looks in the Downloads folder and on the Desktop, and nowhere else. It ticks only
installers of apps already installed, Windows programs, and copies the same as their
original. What the person ticks goes to the Trash, with no password. The groups and
Core's 5 GB notice are in `CORE.md` § Tidy up Downloads.

An AppImage opened in the last month is never ticked, because it's run from where it is.

**Why:** Downloads is where leftovers pile up, and the person can't tell an installer
they used from a document they need.

**We decided against:**

- Deleting for good.
- Ticking old files, which may be the one thing the person kept.
- Using the island, which would make a full folder as loud as a full drive.

## Health looks once a week, and a problem is copied for help

Core looks over the computer once a week with Health check's own look, and speaks of a
new problem on the ticker. Only a drive that reports it is failing uses the island,
because that problem can lose files.

A problem no Helper fixes offers Copy for help: the problem as a question, with what the
computer is, to paste where the person asks. What changed does the same for a change with
no way back.

**Why:** copying works without a network and sends nothing.

**We decided against** a web search for the problem, whose results are often old and don't
fit this computer, and the island for every problem.

## The battery's wear is a Health row

If the battery says what it holds, Health check shows it: "Holds 87% of its original
charge". Under 70%, or with a fault the battery reports, the row is a problem, and Core
says so once on the ticker (`CORE.md` § Health).

**Why:** people leaving Windows on a laptop notice a battery that runs down sooner, and
nothing told them how worn it was.

**We decided against:**

- A ticker line for wear alone, which would treat a slow change as news.
- A step between good and problem, which would make normal aging sound like something to
  act on.

## Recovery starts from what changed

"Undo that", "put it back", "something changed", "it worked yesterday" and "why did this
stop working?" all open What changed. It covers the last two weeks, a day at a time,
newest first:

- changes made from Split Rock's cards, each with Undo
- packages updated, installed and removed
- Flathub apps
- the desktop's settings
- background services that stopped
- a new kernel waiting for a restart

An update, install or removal goes back through Restore points, if the computer takes
them. When the person asks in Ask, fixed words open What changed without the model,
unless the model found a settings skill that makes the change asked for.

**We decided against:**

- Answering "what changed?" in words, which leaves Undo a step away and asks a small model
  to sum up a long list correctly.
- Restarting any service a model names. Only a service listed as failed can be started
  again.

## What changed says each change, and puts it back right there

A settings change shows the values before and after, from Core's copies of the settings
files (`CORE.md` § Settings copies). The way back is on the row:

- **Put back** sets the values from before, after a yes, with Undo. It's only for settings
  proven to take effect at once. The rest open their page in Settings.
- **Undo it**, at the top, acts at once and then stays with the change it undid. It used to
  move on to the next change under the finger, so a double tap undid two.
- **Start it again**, for a service that stopped, with what it said last.
- **Go back**, for a Flathub app whose earlier version Flathub still keeps.
- **Copy for help**, for a system update with no restore point: every version, old to new,
  and the errors since.

Some changes make no row, because nobody made them:

- an app's own shortcut arriving or going at its own keys
- a shortcut taken out and written back within the day
- KWin's own list of which action undoes which (`[$InverseAction]`)

A setting shows the name a person knows, never its id.

**Why:** a list of file names doesn't help anyone. You need to see what changed and put it
back.

**We decided against:**

- Only copying the change, which leaves the person to undo it by hand.
- Putting back panels live. Plasma overwrites its panel file while it runs, or the panel
  breaks.
- Reading the history from a backup tool, which most computers don't have.

## What changed names apps, and counts the rest

An install or removal shows the name of the app it brought, as its launcher shows it:
"Installed Elisa". A package with no app is counted as "parts of the system" on the same
row, and named in what Copy for help copies. Updates are one row a day. Every package
change still has a row and a way back.

**Why:** a list of package names means nothing to most people.

**We decided against** leaving package changes out, which loses "it worked yesterday", and
showing only this account's changes, because anyone's update changes this computer.

## Core lives in Split Rock, as a program of its own

Core is a second program in this repository. It runs as the person, never calls a language
model, never changes the computer, and keeps only plain files the person can read. It
speaks only when something gets worse. Each topic has its own daily limit for the island,
so one never silences another.

**Why:** the checks and Helpers it relies on are here, so what Core says matches what the
Helper then shows.

**We decided against** a repository of its own, putting it in Shuffle's private repository,
and letting a model interpret what Core finds.

## Core says when it looks, and can be told to stop

Core tells the desktop when a look begins and ends, what it can and can't see, today's looks
and what changed lately. Shuffle shows this in the bottom left corner, as two eyes. One
switch closes them, and every look stops. Protector stays on guard, because it has a switch
of its own.

What a desktop's own set-up writes isn't listed as a change. One tap on Put back would leave
half of that desktop.

**Why:** you can trust a program that watches in the background when you can see it watch,
see what it holds, and stop it.

**We decided against:**

- A sign that moves to look alive, which says nothing true.
- Stopping Protector with the same switch, which could leave someone open to harm without
  meaning to.
- Calling Core an AI, which it isn't.

## A Windows installer gets one island, and the Helpers know Windows's words

When a `.exe` or `.msi` arrives in Downloads, Core says once that Windows programs don't
run here, and offers to find the Linux version. The Helpers also answer to Add or remove
programs, Disk Cleanup, Windows Update and System Restore.

**Why:** a downloaded installer that does nothing is where people from Windows get stuck.

**We decided against:**

- A line only in Search or Health check, which waits for the person to look.
- Running Windows programs through a compatibility layer. It fails often enough to look
  like the desktop's fault.

## A new device gets one ticker line that opens its settings

The first time a printer, drive, Bluetooth device, game controller or screen appears, one
ticker line names it and opens KDE's settings page for it. What is plugged in when Core
first looks is already known. How Core sees them is in `CORE.md` § Devices.

**Why:** Windows announces a new device and offers its setup. Here the page exists but has
to be found.

**We decided against:**

- The island, which is for what can't wait.
- A note in the notebook for each device. The notebook describes the computer, not what was
  plugged into it. The logbook keeps it instead.
- Reading controllers and screens through a desktop service, which would tie Core to one
  display server.

## When Do Not Disturb ends, Focus says once what came in

Core says how many notifications came in, and which of its own notices it held back. The
program that shows notifications counts them and tells Core. If Do Not Disturb is switched
off inside the notifications, there's no island, because the person is already looking.

**Why:** the moment it ends is when the person is ready to hear what waited.

**We decided against:**

- Core reading every notification to count them.
- Focus hours that switch Do Not Disturb on.
- A summary at the end of every day.

## Plasma reopens your apps at sign-in

Plasma's session restore is the only thing that reopens apps. Core opens a saved layout only
when the person asks. Two earlier features, Workspace Memory and Automations, asked to bring
apps back; nothing starts them now (`CORE.md` § Workspace Memory).

If they return, these rules hold: Core asks before it opens apps, "Always" is the person's
own choice, kept in `split-rock-corerc` where a settings page can show it, and Not now on an
automation is for good.

## The Helpers stand in the order they are used

Search shows the everyday Helpers first: Check for updates, Install an app, Your apps, Free
up space and Tidy up Downloads. Then come Health check, Protector, Fix a problem, What
changed, Restore points, Backup, Report a problem, Bring your things and Check this PC. Search shows as many
as fit and puts the rest behind More, which adds rows of the same tiles.

**Why:** the Helpers people use most are quickest to reach.

**We decided against:**

- Ordering by how serious each is, which mixed everyday Helpers into the second row.
- A drop-down list behind More, which would cover the results.
- A Connect a device Helper, which only opened settings pages.

## Add the app store is offered while it's missing

If Discover, Flatpak or Flathub is missing, Search offers Add the app store just before
Install an app. It adds what is missing through the `appstore` job, with a restore point
first. If a package source's list was never fetched, the job fetches only that list.

**Why:** a fresh install whose setup failed leaves the person with no way to find apps.

**We decided against** calling Shuffle's own setup, which Split Rock may not depend on, and
fetching every package list first, which would make the install a partial update.

## The Helpers follow Itasca

Every Helper draws to Itasca, the visual language all our projects share. The window is the
card, with a picture across the top and its rows in tiles below. In rows and buttons, color is only for state: green for good, amber
for worth a look, red for a problem. The details are in `LOOK.md`.

**Why:** a Helper should look like every other Good Input app.

**We decided against** a color for each Helper, and redrawing only some of them.

## A Helper stays an ordinary window

A Helper opens in an ordinary window, which Kadunce makes a card like any other.

**We decided against** a fixed-size window floating over the work. Kadunce's views aren't
designed around one, so it didn't look like a real window.

## Window arrangement is requested, never done directly

To place a window, Split Rock asks the window manager, which decides. Split Rock never moves
windows itself, because then two programs would control their positions.

## The app icon keeps an icon theme's margin

The icon's tile keeps the margin that icon themes leave around an app's artwork, 42 of 48 in
Colloid. It's then the size of the apps beside it.

**We decided against** drawing the tile to the edges, which looks a size larger than every
app next to it.

## The names on screen

| Where | The name |
| --- | --- |
| A Helper's window | The Helper's name alone, such as "Free up space" |
| The program, on any Plasma desktop | Split Rock |
| The program's own windows, inside Shuffle | Shuffle |
| The program in restore points and the notebook, inside Shuffle | Shuffle Core. Older restore points say Genie |

The app icon is an i for help with two glints at its tip. The lighthouse
(`assets/mark.svg`) is Split Rock's mark inside its windows.

## The notebook is a plain folder

The notebook is an ordinary folder of plain notes (`MEMORY.md`).

**We decided against** requiring a notes app, which is a setup step many people won't finish,
and a database or an online service.

## Split Rock is local: each computer learns its own device

What Split Rock learns about a device stays in that computer's notebook, in `Device/`. It
starts with what the hardware reports. `Device/DEVICE.md` describes the device and is separate
from `This computer.md`, which is the undo record. Nothing learned on one computer reaches
another.

**We decided against** shipping what was learned on one computer, which gives everyone else's
setup to each person, and collecting it for releases, which needs each person's permission
and is a security risk.

## The guide's entries: plain files in shared folders, one per problem

The guide is a set of help pages for known problems. No Helper shows it now, but the pages are
installed and checked by `tests/verify-guide.py`.

- **An entry** is one Markdown file for one problem. Its header has:

  | Key | What it holds |
  | --- | --- |
  | `id` | Unique in its folder, and the same as the file's name |
  | `title` | The problem as a person would say it |
  | `also` | Other ways people say it |
  | `applies` | A desktop or a device, by the name its hardware reports. Leave it out if the entry fits every Plasma desktop |
  | `checked` | The release it was last checked against |
  | `format` | The version of this format, now 1 |

  The body says what the person sees, why it happens, and what to do in numbered steps.
- **Where they are:** `split-rock/guide/<source>/` in the system's shared data folders. Split
  Rock's own are in `split-rock/guide/plasma/`.
- **How a desktop adds some:** its package installs `split-rock/guide/<desktop>/`. Split Rock
  never names a desktop in its code. An entry may say it `replaces` a general one, as
  `plasma/<id>`.
- **Versions:** an entry in a format Split Rock doesn't know is skipped.
- **Releases:** each release checks every entry, updates `checked`, and removes what no longer
  holds. Nothing is downloaded between releases.

**We decided against** a database or an online service, keeping each desktop's entries here,
and updating entries over the network.

## The tour is written like the guide

The tour's pages are Markdown files in `split-rock/tour/<source>/`, with the same header and a
body of numbered steps. Each step is one action and what the person will see. Split Rock's own
are in `tour/plasma/`. `checked` reads `unreleased` until the first release checks them.

**We decided against** a second format, which every desktop would have to keep up with.

## Genie's chat is gone

Split Rock once had a chat with an assistant, called Genie inside Shuffle, with a window, an
upkeep shelf and a notebook view. It was removed. Each Helper now opens on its own. Ask and
Codex came back later in simpler forms (below).

**Why:** the chat had the unsolved safety problems. It could read outside the home folder, its
undo could lose a file, and it could see tokens in the environment.

**We decided against** keeping it behind a switch, which keeps every problem open, and removing
Undo with it, which would leave earlier changes with no way back.

## Ask on this computer

Ask answers plain questions with a language model that runs on the computer (`ASK.md`). It is a
program of its own, `split-rock-ask`, beside Core. There is no chat: Search asks one question at
a time, and each stands alone.

- **The front desk decides, not the model alone.** Fixed rules check each question before the
  model sees it, and check the answer after.
- **The model is Split Rock's own download,** made once, after a tap. `data/models.json` has its
  exact size and SHA-256.
- **llama.cpp runs it** inside a sandbox.
- **It ends after ten minutes** with nothing to answer, so it costs nothing to someone who never
  asks.

**Why:** Core never calls a model, so Ask can't be part of Core.

**We decided against:**

- Ask inside Core, which would keep 2.5 GB of model in memory all day.
- Ollama, a second service to install and keep running.
- Letting the model run commands in a loop, which a small model doesn't do safely.
- The larger 8B model. In our third trial it scored 115 of 144 against the 4B's 125, for twice
  the download.
- Letting the small model reword a guide entry, or decide what to remember about a person. It got
  them wrong.

## Ask's first card says what it downloads, and offers Codex only

Before the model is there, Ask names it, says it runs on this computer and that no question leaves
it, and gives its size. If `llama-server` isn't installed, Ask says so and offers to install
llama.cpp first. If Codex is installed, it also offers Codex only: no model, and each question
waits for the person's tap on Ask Codex. The safety check still answers on this computer.

**We decided against:**

- Guessing how long the download takes.
- Offering a 2.5 GB download that can't run yet.
- Sending a question to Codex while the person is still typing.

## A question about this computer is answered, not refused

Ask answers plain questions about the computer and the person's own things: its address, name,
hardware, Wi-Fi and disk, or where they wrote down a password or a key. It reads the name and
address itself and says them without the model. It refuses only real harm (`ASK.md`, Sorting).

**Why:** nothing asked leaves the computer, so an answer gives away no more than the settings page
does. A refusal only teaches the person that Ask is no use. The harm worth refusing is being talked
into giving control, codes or money to someone else, or damage that can't be undone.

**We decided against:**

- Counting "passwords" as harm. The model then refused anything that mentioned one.
- Letting the model write the address, because a small model can garble numbers.
- Giving the address websites see, which needs a request to an outside service.

## The assistant opens settings skills from a shelf

A settings skill tells the model how to look at, change, undo and check one kind of setting, such
as the look, the pointer, the fans, startup apps or stopped services. Skills are plain files in
`skills/<source>/`, with the guide's header. They're written for the model, so they may hold
commands.

- The model first sees only the list of skills. It opens one when a question needs it.
- Only the skill's own "Look around" commands run outside the sandbox, never the model's. They
  only read, and are stopped after ten seconds.
- A skill can say what its undo and check are, and Split Rock fills them in. The model's own are
  then never run.
- Startup never lists parts of the desktop itself.

**We decided against:**

- Telling the model about every setting at the start, which slows every question.
- Letting it run its own look-around.

## Codex comes back in a window of its own, in a tighter fence

Bigger questions go to Codex, OpenAI's assistant, only when the person taps Ask Codex, or straight
from the answer once they switch that on. Codex answers in its own window, under its own name, and
the window forgets the conversation when it closes. How it works is in `ASK.md`, Codex.

- **The sandbox** (`bubblewrap`), called the fence, lists what goes in: the programs and the
  system's settings, read-only, the desktop's settings, and Codex's own folders. No other
  account's home, no other drive and no file of the person's is inside. The environment is a list
  of named variables, so no other program's key or token gets in. Without `bubblewrap`, Codex
  doesn't start.
- **Changes:** Codex runs in read-only mode and its requests to act are refused. It proposes a
  change with `split-rock-change`, as JSON (`title`, `what`, `why`, `command`, `undo`, `check`,
  `files`). After the tap, Split Rock copies the files aside, writes the record, runs the command
  outside the fence as the person, runs the check, and tells Codex how it went. A change still
  running after two minutes is stopped.
- **The desktop's look** is undone as a whole, by putting the earlier theme and colors back,
  whatever undo Codex gave. A theme name that fits none installed, or several, is never shown to
  the person.
- **Notes kept from Codex** go to Gooseberry through its own calls, never by writing in its folder.
  If Gooseberry is installed later, moving notes kept in the notebook is the person's choice,
  asked once. That isn't built.

**Why:** a list of what goes in can't miss what a list of things to hide forgets. In early tests
people couldn't tell which of the two was speaking, so each now has its own place.

**We decided against:**

- Codex answering inside Search's answer.
- Codex taking every bigger question by default, which spends the person's plan without a tap.
- Codex's own sandbox instead of ours. It differs between versions and Codex can switch it off.

## Each agent owns its sign-in and billing

Split Rock never handles an account and never pays for anyone's use. An agent signs the person in
through its own page, and Split Rock starts it with a separate folder and none of the person's keys
or settings. It never offers a sign-in that needs a terminal.

If Claude is offered again, it is only with an Anthropic key. Anthropic doesn't allow a third-party
program to offer sign-in with a Claude subscription without its approval.

**We decided against** Split Rock selling or managing accounts, and sharing the person's existing
sign-ins, which could carry over settings that let an agent act without asking.

## The broker is a program of its own, and apps do their own actions

Other apps reach the models through the broker (`BROKER.md`). An app hands it text, gets back a
structured result, and does any action itself, after the person's tap if one is needed.

**Why:** Ask's rules are written for questions about the computer, and don't fit mail or documents.
A model with tools to act on what it reads would let one email give it instructions.

**We decided against:**

- Putting the broker inside Ask.
- Each app talking to the models itself, which repeats the sign-in and the safety rules everywhere.
- Giving the model the app's actions as tools.

## Apps describe their tools in a file; the broker checks every call

Each app lists what it lets the models do in one JSON file beside its bus service: each tool, its
arguments and limits, its risk, and whether results may go to Codex (`BROKER.md`, Tools). The broker
checks every call against the file. A read runs. A write waits on a Do it card, which shows the exact
words. A tool that sends or publishes is refused. The model on this computer fills in one request at a
time and makes at most two reads for a question.

**Why:** an app's tools can be found even when it isn't running, and uninstalling the app removes
them. With one checker, the safety rules are in one place. In our trials the small model announced
actions it never took when it called tools on its own.

**We decided against:**

- Apps registering their tools when they start, which loses them when the app isn't running.
- Each app shipping its own tool server.
- Letting the model call tools in a loop.
- Codex reaching the session bus from inside the fence.
- Saving a note at once, with Undo after.
- Reading Notes' folder directly.

## The register runs the named jobs before sign-in, asking for each

The register is a system service that starts before sign-in and keeps one record of changes
(`REGISTER.md`). It runs only the jobs `split-rock-admin` has, and Protector's. It asks polkit for each
one, with that job's own action, so the person sees the prompt they saw before. A Helper's job goes
through it only when `/etc/split-rock/register.conf` lists it. Otherwise the direct way still works.

**Why:** updates, restore points and Protector keep going with nobody signed in, and one record says
what changed, whoever changed it.

**We decided against:**

- A service that runs any job once someone has signed in.
- Moving every job at once, which leaves nothing to fall back on.
- A record kept by each Helper, which a restore point could roll back.

## Protector speaks by rules, and a model may only raise an alarm

Protector, the register's security watch, uses fixed rules and lists of known malware
(`REGISTER.md` § Protector). It has no model. If one is added, it may raise a warning of its own, but
never close, lower or allow one. Core shows Protector's warnings as ordinary notifications, so they
reach a person on any desktop.

**Why:** protection shouldn't wait for a model.

**We decided against** AppArmor or SELinux profiles for now, lookups in an online service, and warning
only through the island.

## A harmful download is set aside, never deleted

A download that matches known malware is set aside at once (`REGISTER.md` § Set aside). Put back
returns it exactly, and only the person can delete it. Something new that starts by itself is reported,
but not stopped until the person taps Stop it.

**Why:** a match can be wrong, and a deleted file can't come back. A startup entry can be the person's
own, and stopping it unasked would break what they set up.

**We decided against** deleting a match, and stopping a new startup entry without asking.

## The weekly security check is a Health row

Lynis, a security checker, runs once a week in the register. Its warnings are one row in Health check,
to copy for help. Remote login is switched off when Split Rock is installed. It's switched on in
Protector, and allows keys only.

**We decided against** a row for each Lynis warning, which fills Health check with words most
people can't act on.

## Bring your things asks for a drive's own password

The card has a field for the password of an old system's locked drive, or Windows'
recovery key. What the person types goes straight to the program that opens the drive
read-only, and is cleared from the field at once. The person's own password and the
administrator's stay with the system's prompt.

**Why:** the system's prompt asks who the person is, and has no way to ask what opens a
drive. The recovery key is 48 digits, often read off a phone, so the card says beside
the field where to find it.

**We decided against:**

- Sending the person to Files to open the drive first. That opens it for writing and
  leaves it open.
- Keeping the password so a second try is quicker.

## A browser's whole profile comes only when ticked

The person's own folders start ticked. The profile of a browser or mail program, keys and
Flathub apps' settings start unticked, with the browser they used first. If that program
was already used here, the old profile comes in beside the one here, and is the one that
opens.

**Why:** a profile holds saved passwords and sign-ins, so bringing it is a separate choice.
Two profiles can't be mixed. Someone who tried the browser here for a minute first
would otherwise never get their old one.

## What stays behind is said before copying

The files step names what won't come, only if the old drive has it, and says what to do
about it there.

**Why:** if it were said afterwards, the person might find out a week later, when the old
system is gone. A list of everything that could ever be missing would teach people to
skip it.

## Things saved to a USB drive aren't locked

Before an install that erases the old system, a person can save their things to a USB
drive. They are plain files in a folder with the person's name on it, and each is read back
before the save counts.

**Why:** Windows and any other computer can open the drive, so the person can check it
before anything is erased. They don't need this program to get their files back.

**We decided against:**

- A locked container, which only inputOS could open, and which a forgotten password would
  lose.
- Trusting the copy without reading it back, because the originals are erased next.

## Protector knows one sign-in script word for word

Protector warns about any sign-in script it can't show to be harmless. Bring your things
leaves one script, once, to put a desktop setup in place. Protector only records that one,
if it matches to the letter. The script runs only the installed program, and that step can
write only the settings files a setup is made of.

**Why:** without this, the first sign-in after bringing a setup over showed a warning about
Split Rock itself. Tapping Stop would have kept the setup from arriving, and a false warning
teaches people to ignore a real one.

**We decided against:**

- Going by the script's name or folder, which any program can use.
- Allowing any script that runs installed programs, because a shell or an interpreter is
  one.

## An old drive isn't written to, even to finish what a crash left

Bring your things opens an old Btrfs, XFS or F2FS drive without finishing its log. UDisks
doesn't normally allow those mount options, so a rule allows them for such drives, exactly
as they are used.

**Why:** the card says that nothing on the old drive changes, and that drive is often the
only copy of a person's things. Opened read-only, Linux still wrote to a drive that had
crashed, and couldn't open a locked one at all. A system that hibernates to a swap file looks
the same as one that was shut down, and writing under it could harm it.

**We decided against:**

- A file in `/etc/udisks2`, which belongs to the person.
- Refusing every drive that wasn't shut down cleanly, because the old system may no longer
  start. Instead, a file saved in the last half minute before a crash may not show.

## A change stops when its restore point can't be taken

Where the computer takes restore points and one can't be taken, a Helper's
change stops before it changes anything, and its card says so. The person then
picks Repair restore points, or Carry on without one, which counts for that one change.

- **Nothing goes on without one unless the person said so.** A change with nobody at its card
  stops too, and Protector says so ten minutes later. Health check says the last one couldn't
  be taken until one is.
- **Each change takes its own,** named for the change, and tells pacman's snap-pac hook to
  skip. The hook is never relied on, because its settings can leave the system out and it goes
  on when it can't take one.
- **On a drive too full for one,** Free up space clears what needs none first, then tries again
  before it removes unused parts. If there's still no room, it leaves them.
- **The repair adds only what is missing:** snapper's entry for the system, the mount for the
  restore points, or the place they're kept. It takes one to be sure, and leaves alone a folder
  that holds anything.
- **A computer that never took them,** with no snapper set up or a drive other than Btrfs,
  isn't asked at every change. Its cards say it takes none.

**Why:** before, the change went on without a word, the card had promised a
restore point, and Health check said one is taken before each change.

**We decided against** always stopping, which leaves a person with no updates over
something they may not be able to mend; and going on with only a note
afterwards, when the way back is already gone.

## What inputOS installs itself starts without a word

Protector only records a system autostart file, without telling the person, if both are true:

- One of inputOS's own packages put it there. Their names are in `/usr/share/inputos/offered`.
- It still holds exactly what that package's record says.

It tells the person about anything else in that folder, including a file of our own that has
changed, and every file on a system without that list.

**Why:** updates bring inputOS's own apps to older computers. Clock's background part then
showed up as "A new background service was added", a warning about our own update that most
people can't judge.

**We decided against:**

- Staying quiet about any package's file, because a downloaded package is a package too.
- Going by name, which any file can use.

## A problem report is the text that was read

Report a problem saves exactly the text it showed, without the parts the person unticked, as
a new file in their Home folder. It sends nothing.

**Why:** a report is safe to post in public only if the person has read all of it. If a
second look wrote the file, it could hold a line that wasn't there when they read it.

**We decided against:**

- Letting `inputos-report` write the file itself, for that reason.
- Opening an email or a web page with the report in it before there's a place that takes
  reports.

## Check this PC sends only what was read first

Check this PC is one Helper for inputOS and for Shuffle on any other system. Its result leaves
the computer only after two taps, the second on a page that shows everything that goes. A
random number stands for the computer, so a report can be replaced or taken back.

**Why:** people can say which computers work without any tracking. One Helper means one set of
checks, so reports from both systems can be compared.

**We decided against:**

- A separate inputOS app, which people with Shuffle would never get.
- An account to send with.
- A number made from the hardware, which would identify the computer to anyone who has it.

## A Helper's picture shows only what is true

Every Helper has a picture of one house by a lake, and the picture shows that Helper's own
state. Updates shows parcels for what will download, Free up space shows layers in a jar for
what can go, and Health check shows a dog that looks around while the check runs. Amounts are
drawn on one scale, in every state and while they move.

**Why:** people see the Helpers every day, and they were our plainest windows. A picture that
rounds an amount up, or makes one part grow when another leaves, says something false in the
first place people look.

**We decided against:**

- A picture that is the same whatever the Helper found.
- A smallest size for small amounts, which made them look bigger than they are.
- Rescaling to what is left, which made one layer grow when another was unticked.

## Core says when it looks, and can be told to stop

Core tells the desktop when a look begins and ends, everything it can see and
can't, today's looks, and what changed lately, so a surface can show it as it
is. One switch closes its eyes: every look stops, and Protector stays on guard,
since it is the register's and has its own.

Why: a program that watches in the background is trusted when a person can see
it watch, see what it holds, and stop it. The product owner approved the corner
that shows this on 26 December.

What a desktop's own set-up writes is not listed as a change, since one tap on
Put back would leave half of that desktop.

Rejected: a sign that moves to look alive, which says nothing true; stopping
Protector with the same switch, which would leave a person open to harm without
meaning it; and calling Core an AI, which it isn't.

## A Helper's picture stands across the top, in every shape

A Helper's window has one layout: picture, headline, tiles. On a monitor the page is 1156
wide, like a web page, in the middle, with a shorter picture. Nothing changes sides while a
window is resized.

**Why:** cards in Shuffle can be a quarter, a half or all of a monitor, and people resize them
all day. A picture beside the tiles left both too narrow in a half, and pulled them apart
across a monitor.

**We decided against:**

- Moving the picture beside the tiles at a certain width, which makes it jump while a card is
  resized.
- A page as wide as the monitor, with rows too long to read across.
- A page of 1500 with tiles in two columns, where the picture took half the screen.

## One entry in the launcher, and every Helper under its name

The launcher has one entry, Helpers, which opens Health check. The name in any Helper's window
opens a menu of all of them, and choosing one changes the window to it.

**Why:** without Tettegouche's Search there was no way to find the Helpers, and going from one
to another meant going back to Search.

**We decided against:**

- An entry for each Helper, a dozen in a list of the person's own apps.
- The Helpers' own words on the entry, such as update. Search would then list the entry beside
  the Helper itself.

## Backups use restic, on a drive that is never erased

`split-rock-backup` (`docs/BACKUP.md`) leaves the copying, locking and reading back to
restic, which is open source (BSD 2-Clause) and in Arch's own packages. A backup is one
folder on the drive, beside whatever else is there. It works on any kind of drive a
computer comes with. The drive is never formatted, and nothing outside that folder is
written or removed.

**Why:** a drive someone has at home already holds things, and is often formatted for
Windows. A backup must also outlast Split Rock, and restic opens one on any computer
without it.

**We decided against:**

- Sending btrfs snapshots, which needs the drive erased first.
- Borg, which needs links and file locks that FAT and exFAT drives don't have.
- A plain folder of copies. Anyone who finds the drive could read it, and it keeps no older
  dates.
- A format of our own.

## A backup is locked with a password we never keep

The person chooses a password when they set the backup up, and it opens the backup on any
computer. Split Rock passes it to restic through a pipe and forgets it. This computer has a
key of its own, in a file only the person's account can read. So backups run without asking,
and a forgotten password can be changed from here.

**Why:** the drive leaves the house in a pocket, with everything the person has on it.

## Core and the Health check give one answer

Both keep, count and list the same look, whoever made it. A person who opens
what Core sees reads a look no older than 15 minutes. Core speaks up only for
problems, but its line counts everything the Health check does.

**Why:** Core looked by itself once a week and left out what other topics speak for,
so its corner said "All good" from days before while the window listed three
things. Two answers to one question are worse than none.

Only the person's own crashes count, and only while they go on: at least three,
the last today or yesterday. A desktop run aside for tests has a bus of its own
and leaves its crashes in the same records.

**Rejected:** a smaller count in the corner with a note on what it leaves out.

## Everything the Health check finds can be done with

Each row to look at has a Helper that settles it, or "Got it". A row counts only
what the person can settle: old copies are those Free up space clears, and a
program stopped for want of a screen is no crash.

**Why:** a person with a healthy computer couldn't get the Health check to say so. Of
22 crashes, 21 were tools run with no screen, the only button copied words for a
forum, and old copies also counted those that always stay.

Got it deletes nothing and shows on the row, with Undo. What was seen counts
again when it changes, so a new fault is never hidden behind an old one.

**Rejected:** clearing the crash records, which are the person's to keep; a switch
that turns a row off for good; and a failing drive or battery that can be waved away.

**We decided against:**

- No lock.
- Keeping the password in the wallet, when a separate key does the job.
- A code that Split Rock makes up. It would have to be written down before the first backup,
  and would be lost by the day it's needed.

## The daily backup is a timer, not Core's work

A systemd timer in the person's session looks every ten minutes and starts
`split-rock-backup daily`. That backs up if a day has passed and the drive is in. The timer
is on for everyone, and starts nothing until a backup is set up.

**Why:** Core changes nothing on the computer, and switching Core off must not stop the
backups.

**We decided against:**

- Core starting the backup.
- A rule that runs when a drive is plugged in, which would miss a drive that stays in.

## A drive is opened only when it is picked

If this computer has no backup, the card shows the drives by name and size. It opens one only
after the person picks it. Until then the drive's size stands in for its free room. A row
under them, "Have a backup already? Look for it on DRIVE", is for a new computer.

**Why:** the person decides whether to open a drive, above all a stick from somebody else.

**We decided against** opening every USB drive with the card. It would find a backup by itself
and show the free room, but it would open drives nobody asked about.

## A backup's small files are on the drive twice

restic's `config` and keys are a few hundred bytes, and without either one no file comes back.
A second copy is in `spare/`, beside them, so a new computer finds it with only the drive. A
key that is removed goes from there first, or an old password would open the backup again.

Damaged dates, keys and lists are moved to `broken/` and never deleted. If only an old date is
damaged, the backup counts as done and says so once.

**We decided against:**

- A second copy on this computer. The backup is there for when this computer is lost.
- Reading the whole backup every week, which takes hours.

## A missing backup is mentioned; one never set up isn't

Core speaks after a week without a backup, or the same day about something only the person can
fix. Health check has a Backup row once a backup is set up. It calls damage a problem, and an
overdue backup worth a look. With no backup set up, both say nothing.

**Why:** the daily backup waits for its drive in silence, so something has to say when it has
waited too long. A day or two without one is normal for a drive kept in a drawer.

**We decided against:**

- A row that asks for a backup until there is one. A computer with nothing wrong would never be
  all good.
- A notice each time a drive is pulled out halfway, when the next backup carries on.

## Files that come back never replace what is there

A file from a backup goes to its place only if nothing is there. The same file is left alone,
and one that differs goes beside it with the backup's date in its name. Apps' settings come
back only if asked for by name, and into a folder of their own if the app already has some.
That is decided for each app, inside the folders they share, such as `.config`.
Everything is copied to this computer and checked before the first file takes its place. Undo
moves what came back to the Trash.

**Why:** people get files back in a hurry, and often on a computer they have gone on using.

**We decided against:**

- Replacing older files with newer ones. The date doesn't say which one the person wants.
- Asking about each file.

## A backup can be stopped for good, and deleted

"Stop backing up here" makes this computer forget the backup, so the timer has nothing to
start. What is on the drive stays unless the person picks Delete it. Then only that backup's
own folder goes.

**Why:** a drive lent for one backup, or sold, would otherwise be written to every day it's in.
Nobody should have to find a folder by hand to be rid of it.

**We decided against:**

- Deleting it without asking, because it may be the only copy.
- Switching off the system's timer, which an update could switch on again.

## A backup goes on behind the other Helpers

Only one Helper works at a time, because one may change what another is looking at. A backup and
a check of every file are the exception. They go on with their page closed, or with another
Helper in the window.

**Why:** a first backup takes hours, and people couldn't install an app while it ran. Nothing
the other Helpers do harms it. A file that changes meanwhile is in the next backup. A restart
only cuts it short, which it's made for, and the Helper that offers the restart says so.

**We decided against:**

- Holding back the Helpers that offer a restart, because a restart from anywhere else does the
  same.
- Giving the work to the daily timer, which can't say how far it is.

## A repair is chosen by name, and checked afterwards

Fix a problem has a fixed list of repairs. Whoever asks for one, a person, the model on this
computer or an assistant, gives its name. A few also take a package or a sign-in entry, and only
one that Fix a problem has just found. Split Rock looks before and after each repair, and says at
the end whether it helped ([REPAIRS.md](REPAIRS.md)).

**Why:** a model that can write a command can be talked into writing a harmful one, and checking
the command's words always misses some. A name can't be bent. A repair that only says it ran
leaves the person not knowing whether to go on.

**We decided against:**

- A command written by an assistant, however it's checked.
- Settings or paths given along with a repair's name.
- A "fix everything" button. It hides what helped and resets what wasn't broken.
- Saying a repair worked because nothing looks wrong after it, when nothing looked wrong before it.

## Fix a problem offers several ways forward

Fix a problem shows what it found, the likeliest repair, the others that fit, and where to go if
none does. The person picks. Every step can go back to the one before.

**Why:** people want different things at different times. One wants it fixed in a tap, another
wants to see what was wrong, and a third knows which repair they want.

**We decided against:**

- One answer that opens one Helper, which is a search with extra steps.
- Starting the likeliest repair as soon as the Helper opens.

## One package goes back alone only when nothing depends on it

`package-back` takes one package back to an older version. It uses only a signed copy kept on
this computer, takes everything built with it back too, and refuses if anything would miss a
part. The kernel, Qt, Plasma and the core of the system go back only all together, with a restore
point. So does anything that runs as the administrator or guards it. What a package holds decides
this, not its name.

**Why:** one bad package after an update is common, and going back to a restore point gives up
every other fix too. But a package taken back alone can stop other apps from opening, and people
find that out later, when they no longer remember why. An older service can also bring back a
security hole that an update closed.

**We decided against:**

- A list of names alone. It missed the package that mounts drives, the print service and remote
  sign-in.
- Downloading old versions, because software would then come from more places.
- Going back without checking what uses the package, which pacman allows.
- Holding the package back from later updates, which leaves the system half updated for good.
