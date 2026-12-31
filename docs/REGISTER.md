# The register and Protector

The register is `split-rock-register`, a program of its own beside Core, Ask
and the broker. It is a system service: it starts before anyone signs in and
stays running, so the Helpers' jobs, the one record of what changed and
Protector's watch keep going whoever is signed in, and before anyone is.

It holds no password and no standing permission. It runs only the named jobs
`split-rock-admin` already holds, and Protector's own, and asks the system's
password prompt (polkit) for every one, on behalf of whoever asked, at the
moment they ask. The prompt is the same one each job had before: the register
asks for the job's own action, `io.github.carlsonjm.splitrock.admin.<job>`,
or Protector's, `io.github.carlsonjm.splitrock.protector.<job>`.

## What holds

- **Named jobs only.** A job outside the table is refused before anything
  runs. Arguments are checked by `split-rock-admin` itself, as before.
- **Every change asks.** Each job asks polkit for the caller, every time. A
  closed or refused prompt runs nothing; it goes to the system journal, not
  the record, so an ask with no password costs the record nothing. The
  prompt names what will change: the package, the restore points, the
  service or the app ("Your password is needed to: Put back what changed
  between restore points 12 and 13"). The words are built only from
  arguments that pass `split-rock-admin`'s own checks; anything else gets
  the job's plain title, and `split-rock-admin` refuses it anyway.
- **Bounded asks.** At most 200 arguments, 512 characters each and 16 KB in
  all, and two prompts waiting per account; anything more is refused before
  anything is written. No job takes a `$`, so an argument holding one is
  refused: the prompt, the record and the job always see the same words. A caller whose account can't be told is refused.
- **One change at a time.** A second change while one runs is refused with
  the same words the package manager uses for a held lock, so the Helpers
  say what they already say.
- **Recorded before it runs.** Every allowed change is written to the record
  as asked and started before it runs, and done or failed after, with
  its restore points before and after and how to put it back. Jobs that only
  read are not recorded. A job still running after three hours is stopped.
- **A change outlives the register.** Each change runs on its own, as a
  systemd unit of its own (`split-rock-job-ID`), with shutdown and sleep held
  off while it runs, and keeps its output and its exit code in
  `/run/split-rock/jobs/ID`. Stopping, restarting or updating the register
  never stops an update halfway: when the register starts again it finds the
  change still running and follows it to its end, or finds the end it left
  and records it. Only a change whose process is gone without an end, as at
  a power cut, is closed as interrupted. A Helper whose wait ends first,
  because its card stopped waiting or the register restarted, says the
  change is still running, not that it failed.
- **Rules, not a model.** Protector raises alarms by rules and known-malware
  lists. A model may later raise an alarm of its own, never lower one.
- **Nothing leaves this computer.** No lookups, no reports, no telemetry. A
  Check this PC report is sent by the person's own Helper, never by the
  register, which only notes that it went.

## The jobs

| Job | What it does | Asks |
| --- | --- | --- |
| `update`, `update-rest`, `install`, `remove`, `free-space`, `restore-delete`, `restore-undo`, `restore-repair`, `restore-keep`, `start-service`, `clear-lock`, `flatpak-back`, `appstore` | The Helpers' jobs, as `split-rock-admin` runs them | Each time |
| `wifi-reset`, `wifi-driver`, `bluetooth-reset`, `printing-restart`, `printing-clear`, `clock`, `servers`, `package-back`, `package-again`, `package-keys`, `flatpak-mend` | The repairs of everyday faults (`REPAIRS.md`), as `split-rock-admin` runs them | Each time |
| `restore-list` | Read only | Not recorded |
| `remote-login on\|off` | Turns the SSH server on with keys only, no passwords and no root, after checking with `sshd -T` that the server will really refuse passwords, with no Match block changing that (refused otherwise), reloads a server already running, and limits port 22 in the firewall; off stops the server and its socket, and takes away the firewall rule only if it added it | Each time |
| `firewall on\|off` | The firewall (ufw) | Each time |
| `home-network on\|off UUID NAME` | inputOS only: adds the saved Wi-Fi network (with a WPA password; NAME must be its Wi-Fi network name, which the prompt shows and which is kept with it; it must be connected, and the router it is connected behind is kept too, so a café network with the same name and a password typed there opens nothing) to `/etc/inputos/home-networks`, or takes it off, and where that network is up runs inputOS's NetworkManager script at once, which opens KDE Connect's ports on it from its own private range, or closes them. Wired, VPN, open Wi-Fi and every other kind are refused | Each time |
| `tightening on\|off` | System tightening: the kernel settings and rarely used modules below | Each time |
| `quarantine-restore ID` | Puts a set-aside file back where it was, exactly; the prompt and What changed name the file ("Put back “eicar.com”") | Each time |
| `quarantine-delete ID` | Deletes a set-aside file for good ("Deleted “eicar.com” for good") | Each time |
| `startup-off ID` | Sets aside something that starts by itself | Each time |
| `protector-keep ID` | Closes a warning: keeps what it found, or allows the program | Each time |
| `protector-seen ID` | Closes a warning about a file already set aside (Got it); the file stays set aside | No; not recorded |
| `protector-set downloads\|startup\|secrets on\|off` | Turns one of Protector's senses on or off | Each time |
| `pc-report sent\|taken-back` | Writes that a Check this PC report was sent or taken back: a line for that person, with nothing from the report in it. Changes nothing, and at most 20 a day for each account. It is the Helper's word: any program the person runs can write one without sending | No; only the person at the computer |
| `weekly-check` | Runs the weekly security check now | No |
| `home-copies`, `home-look N FOLDER` | The hourly copies of the caller's own home, and what of theirs is in one folder of one | No; not recorded |
| `home-bring N FILE` | Brings one of the caller's own files back from copy N, beside the one they have now ("Brought back “report.odt” from an hourly copy") | No; recorded for them |

On the bus the register is `io.github.carlsonjm.splitrock.Register` on the
system bus, path `/Register`, interface `io.github.carlsonjm.splitrock.Register1`:

| Call | Answer |
| --- | --- |
| `ProtocolVersion()` | `1` |
| `Start(job, arguments)` | A ticket; the job's lines come as `Line(ticket, line)` and its end as `Finished(ticket, exit)`, only to the caller. A refused prompt ends with 126, no prompt at all with 127 |
| `Carries()` | Which of the Helpers' jobs the register runs on this computer |
| `Entries(days)` | The record, folded by change, newest first, as JSON; each person sees their own and the system's, the administrator sees all |
| `State()` | Its version, what it carries and Protector's state, as JSON |
| `Alerts()` | Protector's open warnings for the caller |
| `Watch()` | Asks for `Alert(json)` signals; Core calls it at sign-in |

`split-rock-register call JOB ARGUMENTS` runs one job through the register
from a command line, for tests and for the person setting a computer up.

## Moving the Helpers' jobs

The Helpers keep their old path, the password prompt straight to
`split-rock-admin`, until each job passes on the tablet. `Carries()` reads
`/etc/split-rock/register.conf`:

```ini
[Register]
Jobs=update,install,remove
```

The section is `[Register]`, not the `[Helpers]` of earlier builds: a
register from before changes ran apart from it would run an update as its
own child, which a restart of the register stops halfway. Such a register
reads only `[Helpers]`, so a computer that still has one keeps the old path
whatever the file lists.

A job listed there goes through the register; any other job, or any job
when the register isn't running, takes the old path. `Jobs=all` moves every
one. The file is the computer's, not the person's, so a job moves on a
computer when its package says so.

Every place that asks for one of these jobs follows the file, What changed's
Undo of an old system change (`restore-undo`) included. `unused` and `kept`
only read, and the Helpers run them as the person, so the register doesn't
offer them.

A job that only reads asks no password on the person's own seat and waits
for no change, so each account has at most two running at once. If the
register stops mid-job, `split-rock-register call` ends with 125, as when it
isn't running; for a change, which runs on by itself, it ends with 124 and
says it is still running. Protector's switches in `State()` are read at most every half
minute, and again after any change.

The order they move in: `restore-list` first, as it
only reads; then `restore-delete`, `restore-undo`, `restore-repair` and `restore-keep`; then `update` and
`update-rest`; then `install`, `remove`, `appstore` and `flatpak-back`; then
`free-space` and `start-service`; and last the repairs (`REPAIRS.md`). Each moves on inputOS, in
`inputos-defaults`' `register.conf`, only once it has passed on the tablet.

While some jobs still take the old path, one change at a time holds only
inside the register: a job through the password prompt and one through the
register can run together. pacman's own lock keeps package jobs apart;
restore point jobs have none. That lasts only while the jobs move.

The job runs with the administrator's own `HOME`, `USER` and `LOGNAME`, as
under the password prompt, for pacman's hooks, gpg and Flatpak's helper.

## Bringing a file back

inputOS's installer keeps an hourly read-only copy of `/home` (snapper's
`home` config: 24 hourly and 7 daily). Protector's page lists them by time;
the person picks one, opens folders in it and brings a file back.

- **Only their own.** The register opens the copy itself, one folder at a
  time, following no link; every folder from the person's home down, and
  the file, must be theirs. `..`, `.` and absolute paths are refused.
- **Written as them, never over anything.** The file is read in a process
  of its own, which then becomes the person for good before it writes. The
  file goes into the same folder of their home today, made again if it went,
  under its own name if nothing has it now, else as
  `report (copy from 22 Dec 10:00).odt`. Today's file is never touched.
- **No password, but recorded.** Looking and bringing back need no password
  at the person's own seat, as they are the person's own files; each file
  brought back is a row in What changed, for them alone. At most sixty an
  hour, one at a time for each person.
- **Never in the way of a change.** Once it is the person, anything of
  theirs could stop it or keep it waiting, so it neither waits for nor holds
  the system's one change at a time, and it is ended after two minutes.
- **Not saved passwords or keys.** A copy of one would be a file
  Protector doesn't watch, so those (`~/.ssh`, `~/.gnupg`, the password
  keepers and the browsers' password files, with their journals) aren't
  brought back here. They are known by their folders and names, not by what
  is in the home today, so an old browser profile's are refused too.

## Upkeep

Health check looks the computer over while someone is signed in. The register
also looks once an hour, starting a few minutes after the system starts and
whether or not anyone is signed in. It says only what a person's own session
can't see or can't mend without the administrator. Each warning comes as a
Protector warning for every account, so it waits for whoever signs in next.

| What it watches | Said as | Do it |
| --- | --- | --- |
| A system service listed as failed | "“CUPS Scheduler” stopped working", a notification | Start it again (`start-service`, with the password prompt) |
| The hourly copies of the homes, where the installer set them up: none newer than three hours once the register has run that long, or their service failed | "The hourly copies of your files stopped", the island | Start it again, when their service failed |
| Read, write or corruption errors that btrfs counts on the system's drive, more than were already said | "The drive is reporting errors", the island | None: copy your files, then Health check |
| pacman's lock left behind for ten minutes with no package manager running, and not one that came with the restore point the computer was started from | "An update was cut off", the island | None: Update offers to put it right, or the restore point from before it when a package was left half changed |
| `no-restore-point` in `/var/lib/split-rock`, or in `/run/split-rock-points` where the drive had no room for it, ten minutes old: a change stopped because no restore point could be taken, and none has been since | "Restore points have stopped", the island | Repair restore points (`restore-repair`, with the password prompt); none when the drive is full, which no repair mends |

- **Do it** is a button on the warning in Protector. It runs only the one job
  the warning names, and the register checks that job again and asks for the
  password as it does for any other. `start-service` and
  `restore-repair` are offered so far.
- **Said once.** A warning stays until what it is about clears, then comes
  down by itself; it is said again only if it comes back. Got it keeps it
  quiet until it clears; for the drive, until more errors are counted.
  Starting a service again is followed by a fresh look five seconds later.
  What it already said lasts a restart.

## Where apps come from

The source rule: the Helpers install only from sources the system names,
so an app reaches a person through a store that looked at it first.

- **The system's shelf.** Install an app's `install` job asks pacman what it
  would bring, the package and everything it needs, and refuses when any of
  it comes from a source not named. `register.conf`'s `[Sources]` `Repos=`
  names them; on inputOS, without that line, they are inputOS's own
  (`inputos`, `core`, `extra`); elsewhere there is no rule. The refusal names
  each package and its source, and the card says it in those words.
- **Flatpak.** An app installs only from a source whose address
  `[Sources]` `Flatpak=` names; on inputOS, Flathub's.
- **Downloads.** An installer or script for Linux (`.sh`, `.run`,
  `.AppImage`, `.deb`, `.rpm`, pacman's packages) that Protector checks and
  finds nothing known in is said once, as a notification: no store looked at
  it, so run it only if you trust where it came from. Got it needs no
  password, as for a file already set aside.
- **Each line on its own.** `Repos=` and `Flatpak=` each fall back to
  inputOS's own when that line is missing; a line left empty turns that
  half of the rule off.
- **Not a lock.** pacman, flatpak and Discover in the person's own hands are
  theirs to use: the rule is what the Helpers do, not what the computer
  allows.

## The record

The record is `record.jsonl` in the register's folder, one line per step,
never rewritten, readable only by the administrator: each person reads their
own entries through `Entries()`. At 16 MB it moves aside whole as
`record.1.jsonl`, which is still read, so the record can't fill its folder
and reading it stays bounded. The folder is `/var/lib/split-rock`, or what
`SPLIT_ROCK_STATE` says; inputOS sets it to `/var/lib/inputos`, its own
compartment that restore points never roll back, so the record of a restore
survives the restore. What changed reads it for what no other log shows:
Protector's changes, the warnings it raised, and Check this PC reports sent
or taken back.

## Protector

Protector is the register's watch. Its Helper sits after Health check, and is
listed only where the register is switched on to start with the system or is
running: Shuffle installs the register without switching it on, so a Shuffle
computer has no Protector tile, while inputOS switches it on. What it
finds comes to Core, which says it as an ordinary notification under
Protector's own name, on any desktop, and, for what matters at once, opens
Search's island as well, unless Do Not Disturb is on. A warning closed in
Protector (kept, seen, or its file put back or deleted) takes its island
down and refreshes an open Protector window. Putting a file back or deleting
it closes the warnings about it.

| Sense | What it watches | When it speaks |
| --- | --- | --- |
| Downloads | New and changed files in each person's Downloads folder, once they stop growing, checked by ClamAV (`clamd` when running, else `clamscan`). What a folder holds at the register's first look is taken as already there; a folder that appears later, as Downloads does at a fresh install's first sign-in, is found within half a minute and all of it is checked. A put-back download has a watch of its own, so one written over in place is checked too | A known-malware match is set aside at once, then the island. A file it can't check is only recorded |
| Starting by itself | Autostart entries, login scripts and systemd units, the person's and the system's | Something new from an installed app: a notification. A system one, or one whose program isn't installed: the island. A sign-in script that only sets harmless variables, as Shuffle's own do, is only recorded, and so is the one-time script Bring your things leaves, when it is that script word for word. Its first look takes what is there as known |
| Passwords and keys | Who opens saved browser passwords and cookies, SSH and GnuPG keys and the keyring, through audit watches. Only a read of a watched file counts: any name that leads to it (checked with the file itself, so links and odd spellings count), or, when the name no longer leads anywhere, its own name relative to an open folder with its inode. On btrfs the kernel can tag another compartment's file that shares an inode number, and those are not reads. A link made, read through and removed within the three-second look can't be told from that, and is missed. Looking at a file's labels, details or link without opening it (`ls -l`, `stat`) isn't a read. The watch leaves out the register's own process by its number, so its own checks never feed it; `tests/real-audit.sh` proves that on a real kernel | A program that isn't the browser, the key's own tools, the sign-in screen's helper opening the wallet, or an installed app: the island, once a day per program |
| Accounts | The list of accounts | A new administrator account: the island. A new person: a notification |
| Preloading | `/etc/ld.so.preload` | Anything in it: the island |

**Set aside** is Protector's quarantine. A file set aside is copied into the
register's folder with no permissions, then removed from where it was only if
it is still the same file. Put back restores it with its owner, permissions
and name, beside a new file if the name was taken. A download put back isn't
checked again while its contents stay the same; anything else at that path
is a new download. Nothing is ever deleted on
its own: only Delete for good, by the person, deletes. No link is followed,
anywhere along a path. Only the very file that was checked is set aside, by
its device and inode. Something set to start by a link in a `.wants` folder
is set aside as the link: Protector never reads or touches what a link
points to outside its own units folder. At most 200 items are kept; past
that, Protector asks the person to delete some.

Protector says at most twenty warnings of one kind for one person in an
hour, then one saying more came, so nothing planted can wash the record
away.

Downloads are checked one at a time, each for at most five minutes, with at
most 500 waiting; more than that are noted as not checked.

**System tightening** is kernel settings (`sysctl.d`) that hide kernel
addresses and logs from apps, stop one app reading another's memory, refuse
loading a new kernel in place, and refuse network redirects, and a block on
rarely used network protocols and old file systems (`modprobe.d`). It keeps
every file system a person plugs in: exFAT, NTFS, UDF, HFS+. Its two files
ship inactive under `share/split-rock/protector`. On links each from
`/etc/sysctl.d` and `/etc/modprobe.d`; off links them to `/dev/null`, so the
choice stays made, and the modules come back at the next start. On inputOS
(`ID=inputos` in `/etc/os-release`) the register switches it on the first
time it starts, and records that; anywhere else it waits for the person. Once
either link exists, the register never touches it again. It sets
`kernel.kptr_restrict`, `kernel.dmesg_restrict` and `kernel.yama.ptrace_scope`
(1), so nothing else should set them.

**Audit watches** record changes to accounts, `sudo` and polkit rules, login
settings, the SSH server's settings, autostart folders and preloading, so a
change is in the system's audit log even when nothing asked.

**The weekly check** runs Lynis once a week and keeps its hardening index and
warnings. The Health check's Security check row shows it: good, warnings to
copy for help, or worth a look when the check stopped running.

## Files

| Where | What |
| --- | --- |
| `record.jsonl` | The record |
| `protector/settings.json` | Which senses are on, and the programs allowed to read each kind of secret |
| `protector/known.json` | What starts by itself and the accounts, as last seen; the last weekly check |
| `protector/alerts.json` | Open warnings, at most 200 |
| `protector/set-aside/` | What is set aside, each with its own description |
