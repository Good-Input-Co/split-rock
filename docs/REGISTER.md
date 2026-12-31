# The register and Protector

The register is a system service, `split-rock-register`. It runs the Helpers' jobs
that change the system, keeps one record of what changed, and holds Protector, the
security watch. This page covers its safety rules, its jobs and D-Bus interface,
and what Protector watches.

- [Safety rules](#safety-rules)
- [The jobs](#the-jobs), and their D-Bus calls
- [Moving the Helpers' jobs](#moving-the-helpers-jobs), the `register.conf` file
- [Bringing a file back](#bringing-a-file-back)
- [Upkeep](#upkeep)
- [Where apps come from](#where-apps-come-from)
- [The record](#the-record)
- [Protector](#protector)
- [Files](#files)

The register starts before anyone signs in and stays running, so its jobs and
Protector don't stop when someone signs out. `install.sh` installs it without
switching it on. inputOS, a system image that includes Split Rock, switches it on.

## Who may ask

Any program a person runs can ask for a job. The register then asks polkit, the
system's password prompt, whether that person may run it.

- It asks for every change, every time, on behalf of whoever asked.
- The prompt is the one each job had before the register existed. A Helper's job
  uses the action `io.github.carlsonjm.splitrock.admin.<job>`, and Protector's jobs
  use `io.github.carlsonjm.splitrock.protector.<job>`.
- The register never sees a password, and keeps no administrator rights for the
  person between jobs.
- If it can't tell which account is asking, it refuses.

## Safety rules

- **Named jobs only.** The register runs the jobs `split-rock-admin` has, and
  Protector's. It refuses any other before anything runs. `split-rock-admin` checks
  the arguments itself.
- **Every change asks.** A closed or refused prompt runs nothing. It's noted in the
  system journal, not in the record.
- **The prompt says what will change:** the package, the restore points, the
  service or the app, such as "Your password is needed to: Put back what changed
  between restore points 12 and 13". It uses only arguments that pass
  `split-rock-admin`'s checks. With any others it shows the job's plain title, and
  `split-rock-admin` refuses the job.
- **Limits on a request.** At most 200 arguments, 512 characters each and 16 KB in
  all, and two prompts waiting for each account. An argument with a `$` is refused,
  so the prompt, the record and the job always see the same words.
- **One change at a time.** A second change is refused with the words the package
  manager uses for a held lock.
- **Recorded before it runs.** Each allowed change is written to the record as
  asked and started before it runs, and as done or failed after, with its restore
  points and how to put it back. Jobs that only read aren't recorded.
- **A time limit.** A job still running after three hours is stopped.
- **Rules, not a model.** Protector raises alarms by rules and known-malware
  lists. A model may later raise an alarm of its own, never lower one.
- **Nothing leaves this computer.** No lookups, no reports, no telemetry. A Check this PC
  report is sent by the person's own Helper. The register only notes that it went.

### A change outlives the register

Restarting, stopping or updating the register never stops a running change.

- Each change runs as a systemd unit of its own, `split-rock-job-ID`. Shutdown and
  sleep are held off while it runs. Its output and exit code are kept in
  `/run/split-rock/jobs/ID`.
- When the register starts again, it finds the change and follows it to its end, or
  records the end it already reached.
- Only a change whose process is gone with no end, as after a power cut, is
  recorded as interrupted.
- If a Helper stops waiting before the change ends, it says the change is still
  running, not that it failed.

## The jobs

| Job | What it does | Asks |
| --- | --- | --- |
| `update`, `update-rest`, `install`, `remove`, `free-space`, `restore-delete`, `restore-undo`, `restore-repair`, `restore-keep`, `start-service`, `clear-lock`, `flatpak-back`, `appstore` | The Helpers' jobs, as `split-rock-admin` runs them | Each time |
| `wifi-reset`, `wifi-driver`, `bluetooth-reset`, `printing-restart`, `printing-clear`, `clock`, `servers`, `package-back`, `package-again`, `package-keys`, `flatpak-mend` | Fix a problem's repairs ([REPAIRS.md](REPAIRS.md)), as `split-rock-admin` runs them | Each time |
| `restore-list` | Lists the restore points | No, at the computer; not recorded |
| `remote-login on\|off` | Turns the SSH server on or off (below) | Each time |
| `firewall on\|off` | The firewall (ufw) | Each time |
| `home-network on\|off UUID NAME` | inputOS only: adds the connected, saved Wi-Fi network to `/etc/inputos/home-networks`, or takes it off (Home networks, below) | Each time |
| `tightening on\|off` | System tightening: the kernel settings and rarely used modules below | Each time |
| `quarantine-restore ID` | Puts a set-aside file back exactly where it was. The prompt and What changed name the file ("Put back “eicar.com”") | Each time |
| `quarantine-delete ID` | Deletes a set-aside file for good ("Deleted “eicar.com” for good") | Each time |
| `startup-off ID` | Sets aside something that starts by itself | Each time |
| `protector-keep ID` | Closes a warning: keeps what it found, or allows the program | Each time |
| `protector-seen ID` | Got it: closes a warning about a file already set aside, or about a downloaded installer. It changes nothing else | No; not recorded |
| `protector-set downloads\|startup\|secrets on\|off` | Turns one of Protector's senses on or off | Each time |
| `pc-report sent\|taken-back` | Notes that a Check this PC report was sent or taken back, with nothing from the report. It changes nothing, and takes at most 20 a day for each account. The register can't check it: any program the person runs could write one | No; only the person at the computer |
| `weekly-check` | Runs the weekly security check now | No |
| `home-copies`, `home-look N FOLDER` | Lists the hourly copies of the caller's own home, and what is in one folder of copy N | No; not recorded |
| `home-bring N FILE` | Brings one of the caller's own files back from copy N, beside the one they have now ("Brought back “report.odt” from an hourly copy") | No; recorded for them |

**Remote login.** On allows keys only: no passwords and no root. The job first
checks with `sshd -T` that the server will really refuse passwords, and refuses to
go on if a Match block would change that. It then reloads a server already running
and limits port 22 in the firewall. Off stops the server and its socket, and
removes the firewall rule only if the job added it.

**Home networks.** On inputOS, KDE Connect's ports are open only on networks the person has
marked as home.

- NAME must be the Wi-Fi network's own name. The prompt shows it, and it is kept with the
  entry.
- The network must be connected and protected by a WPA password. Wired, VPN, open Wi-Fi and
  every other kind are refused.
- The router it is connected behind is kept too. A café network with the same name, and a
  password typed there, opens nothing.
- If the network is connected, the job runs inputOS's NetworkManager script at once. The
  script opens the ports to the network's own private range, or closes them.

On the system bus the register is:

- **Name:** `io.github.carlsonjm.splitrock.Register`
- **Object:** `/Register`
- **Interface:** `io.github.carlsonjm.splitrock.Register1`

| Call | Answer |
| --- | --- |
| `ProtocolVersion()` | `1` |
| `Start(job, arguments)` | A ticket. The job's lines come as `Line(ticket, line)` and its end as `Finished(ticket, exit)`, only to the caller. A refused prompt ends with 126, and no prompt at all with 127 |
| `Carries()` | Which of the Helpers' jobs the register runs on this computer |
| `Entries(days)` | The record as JSON, one entry a change, newest first. Each person sees their own and the system's; the administrator sees all |
| `State()` | Its version, the Helper jobs it runs and Protector's state, as JSON |
| `Alerts()` | Protector's open warnings for the caller |
| `Watch()` | Asks for `Alert(json)` signals. Core calls it at sign-in |

From a command line, for tests and for setting a computer up:

| Command | What it does |
| --- | --- |
| `split-rock-register call JOB ARGUMENTS` | Runs one job through the register |
| `split-rock-register carries` | Prints which Helper jobs the register runs |

`serve`, `job` and `bring` are for the register's own use.

## Moving the Helpers' jobs

A Helper's job can run in two ways: through the register, or by the password prompt
starting `split-rock-admin` directly. The direct way is the default.
`/etc/split-rock/register.conf` lists the jobs that go through the register:

```ini
[Register]
Jobs=update,install,remove
```

- `Jobs=all` moves every one.
- A job that isn't listed takes the direct way, and so does every job when the
  register isn't running.
- The file belongs to the computer, not to a person. A package or a system image
  sets it.
- The section must be `[Register]`. Earlier builds read `[Helpers]`, and one of
  those would stop an update halfway if it restarted. Such a build finds nothing
  under `[Helpers]`, so its jobs stay on the direct way.
- What changed's Undo of an old system change (`restore-undo`) follows the file too.
- `unused` and `kept` only read. The Helpers run them as the person, so the register
  doesn't offer them.

Until every job is listed, a job started directly and one in the register can run
at the same time. pacman's own lock keeps package jobs apart. Restore point jobs
have no such lock.

A job that only reads waits for no change, and each account can have two running.

If the register stops while a job runs, `split-rock-register call` ends with one of
these:

| Exit code | When |
| --- | --- |
| 125 | The job only read something, or the register wasn't running |
| 124 | It was a change, which is still running |

`State()` reads Protector's switches at most every half minute, and again after any
change.

A job runs with the administrator's `HOME`, `USER` and `LOGNAME`, as under the
password prompt, because pacman's hooks, gpg and Flatpak need them.

## Bringing a file back

inputOS keeps hourly read-only copies of `/home` with snapper's `home` settings: 24
hourly and 7 daily. Protector's page lists them by time. The person picks one, opens
folders in it and brings a file back. No password is needed at the computer, because
the files are the person's own.

- **Only their own.** The register opens the copy one folder at a time and follows
  no link. Every folder from the person's home down, and the file, must belong to
  them. It refuses `..`, `.` and absolute paths.
- **Never over anything.** The file goes into the same folder of their home today,
  made again if it's gone. If the name is taken, it becomes
  `report (copy from 22 Dec 10:00).odt`. Today's file is never touched.
- **Written as them.** A process of its own reads the file, then becomes the person
  for good before it writes.
- **Recorded.** Each file brought back is a row in What changed, for them alone. At
  most sixty an hour, one at a time for each person.
- **It never blocks a system change.** It runs beside the one change at a time, and
  is stopped after two minutes.
- **Not saved passwords or keys.** Protector doesn't watch a copy, so it refuses to
  bring back `~/.ssh`, `~/.gnupg`, the password keepers, and browsers' password files
  with their journals. It knows them by folder and name, so an old browser profile's
  are refused too.

## Upkeep

Health check looks the computer over while someone is signed in. The register also
looks once an hour, from a few minutes after the system starts, whether or not
anyone is signed in. It reports only what a person's own session can't see, or can't
fix without the administrator. Each warning is for every account, so it waits for
whoever signs in next.

| What it watches | The warning | Do it |
| --- | --- | --- |
| A system service listed as failed | "“CUPS Scheduler” stopped working", a notification | Start it again (`start-service`, with the password prompt) |
| The hourly copies of the homes, if they're set up: none newer than three hours once the register has run that long, or their service failed | "The hourly copies of your files stopped", the island | Start it again, if their service failed |
| New read, write or corruption errors that Btrfs counts on the system's drive | "The drive is reporting errors", the island | None. Copy your files, then run Health check |
| pacman's lock left for ten minutes with no package manager running. A lock that came with a restore point the computer was started from doesn't count | "An update was cut off", the island | None. Update offers to put it right, or offers the restore point from before it if a package was left half changed |
| A file named `no-restore-point`, ten minutes old. It means a change stopped because no restore point could be taken, and none has been since. It's in `/var/lib/split-rock`, or in `/run/split-rock-points` if the drive had no room | "Restore points have stopped", the island | Repair restore points (`restore-repair`, with the password prompt). None if the drive is full, because a repair can't fix that |

- **Do it** is a button on the warning in Protector. It runs only the job the warning
  names. The register checks the job again and asks for the password. Only
  `start-service` and `restore-repair` can be offered.
- **Each warning is said once.** It goes when the problem clears, and is said again
  only if the problem comes back. Got it keeps it quiet until then. For the drive,
  Got it keeps it quiet until there are more errors.
- After a service is started again, the register looks again five seconds later.
- The register remembers what it has said across a restart.

## Where apps come from

The Helpers install only from the software sources the system names.

| Source | The rule | Set in `register.conf`, under `[Sources]` |
| --- | --- | --- |
| The system's packages | The `install` job asks pacman what it would bring, the package and everything it needs. It refuses if any of it comes from a source not named. The Helper says which package and which source | `Repos=` |
| Flatpak | An app installs only from a source whose address is named | `Flatpak=` |

- On inputOS, a missing `Repos=` line means `inputos`, `core` and `extra`, and a
  missing `Flatpak=` line means Flathub's address. On any other system a missing line
  means no rule.
- An empty line switches that rule off.
- pacman, Flatpak and Discover aren't restricted when the person uses them directly.

**Downloads.** If Protector checks a Linux installer or script (`.sh`, `.run`,
`.AppImage`, `.deb`, `.rpm` or a pacman package) and finds nothing known in it, one
notification says so. It says no store looked at the file, so run it only if you
trust where it came from. Got it needs no password.

## The record

The record is `record.jsonl` in the register's folder, one line a step. Lines are
never rewritten. Only the administrator can read the file, and each person reads
their own entries through `Entries()`. At 16 MB it's renamed `record.1.jsonl`, which
is still read, and a new one starts.

The folder is `/var/lib/split-rock`, or what `SPLIT_ROCK_STATE` says. inputOS sets it
to `/var/lib/inputos`, which restore points never roll back, so the record of a
restore
survives the restore. What changed reads it for what no other log shows:
Protector's changes, the warnings it raised, and Check this PC reports sent
or taken back.

## Protector

Protector's Helper comes after Health check in Search. It's listed only if the
register is switched on to start with the system, or is running. Shuffle doesn't
switch it on.

Core shows what Protector finds as an ordinary notification under Protector's name.
For what matters at once it also uses the island, the notice beside Search, unless Do
Not Disturb is on (`CORE.md` § Protector). When a warning is closed in Protector, or
its file is put back or deleted, its island goes and an open Protector window
refreshes.

| Sense | What it watches | When it speaks |
| --- | --- | --- |
| Downloads | New and changed files in each person's Downloads folder, once they stop growing, checked by ClamAV (`clamd` when running, else `clamscan`). What a folder holds at the register's first look is taken as already there; a folder that appears later, as Downloads does at a fresh install's first sign-in, is found within half a minute and all of it is checked. A put-back download has a watch of its own, so one written over in place is checked too | A known-malware match is set aside at once, then the island. A file it can't check is only recorded |
| Starting by itself | Autostart entries, login scripts and systemd units, the person's and the system's | Something new from an installed app: a notification. A system one, or one whose program isn't installed: the island. A sign-in script that only sets harmless variables, as Shuffle's own do, is only recorded. So is the one-time script from Bring your things, if it matches word for word. The first look takes what is there as known |
| Passwords and keys | Who opens saved browser passwords and cookies, SSH and GnuPG keys and the keyring, through audit watches. Only a read of a watched file counts: any name that leads to it (checked with the file itself, so links and odd spellings count), or, when the name no longer leads anywhere, its own name relative to an open folder with its inode. On btrfs the kernel can tag another compartment's file that shares an inode number, and those are not reads. A link made, read through and removed within the three-second look can't be told from that, and is missed. Looking at a file's labels, details or link without opening it (`ls -l`, `stat`) isn't a read. The watch leaves out the register's own process by its number, so its own checks never feed it; `tests/real-audit.sh` proves that on a real kernel | A program that isn't the browser, the key's own tools, the sign-in screen's helper opening the wallet, or an installed app: the island, once a day per program |
| Accounts | The list of accounts | A new account with the administrator's number, 0: the island. A new person, numbered 1000 to 59999: a notification |
| Preloading | `/etc/ld.so.preload` | Anything in it: the island |

- Protector gives at most twenty warnings of one kind to one person in an hour, then
  one that says more came. This stops a program from flooding the record to hide
  something.
- It checks downloads one at a time, for at most five minutes each. At most 500 wait;
  any more are recorded as not checked.

What Protector can miss is in `LIMITATIONS.md`.

### Set aside

Protector sets a file aside instead of deleting it. It copies the file into the
register's folder with no permissions. Then it removes the file from where it was,
only if it's still the same file.

- **Put back** returns it with its owner, permissions and name. If the name is taken,
  it goes beside the new file.
- **Delete for good** is the only thing that deletes it, and only the person can.
- A download that was put back isn't checked again while its contents stay the same.
  Anything else at that path is a new download.
- Protector follows no link anywhere along a path. It sets aside only the very file it
  checked, known by its device and inode.
- Something set to start by a link in a `.wants` folder is set aside as the link.
  Protector never reads or touches what a link points to outside its own units folder.
- At most 200 items are kept. After that, Protector asks the person to delete some.

### System tightening

System tightening is two files of settings that make the system harder to attack.
They ship switched off in `share/split-rock/protector`:

| File | What it does |
| --- | --- |
| `sysctl.conf` | Kernel settings. They hide kernel addresses and logs from apps, stop one app reading another's memory, and refuse loading a new kernel in place. They also limit BPF, unsafe use of links in shared folders, and network redirects |
| `modprobe.conf` | Blocks rarely used network protocols and old file systems. It keeps every file system a person is likely to plug in: exFAT, NTFS, UDF and HFS+ |

- **On** links each from `/etc/sysctl.d` and `/etc/modprobe.d`, as
  `60-split-rock-protector.conf`.
- **Off** links them to `/dev/null`, so the choice is remembered. The system's own
  values come back at the next start.
- On inputOS (`ID=inputos` in `/etc/os-release`) the register switches it on the first
  time it starts, and records that. On any other system it waits for the person. Once
  either link exists, the register never changes it again.
- It sets `kernel.kptr_restrict`, `kernel.dmesg_restrict` and
  `kernel.yama.ptrace_scope` (1), so nothing else should set them.

### Audit watches

The audit watches put a line in the system's audit log when something changes
accounts, `sudo` and polkit rules, sign-in settings, the SSH server's settings,
autostart folders or preloading. They also log each use of `sudo`, `pkexec` and `su`.
The rules are in `data/protector/60-split-rock-protector.rules`.

### The weekly check

Once a week the register runs Lynis, a security checker, and keeps its score and
warnings. Health check's Security check row shows the result: good, warnings to copy
for help, or worth a look if the check stopped running.

## Files

In the register's folder:

| File | What it holds |
| --- | --- |
| `record.jsonl`, `record.1.jsonl` | The record, and the older part of it |
| `protector/settings.json` | Which senses are on, and the programs allowed to read each kind of secret |
| `protector/known.json` | What starts by itself and the accounts, as last seen; the last weekly check; what upkeep has said; downloads that were put back |
| `protector/alerts.json` | Open warnings, at most 200 |
| `protector/set-aside/` | What is set aside, each with its own description |
| `protector/weekly-check.dat`, `protector/weekly-check.log` | Lynis's last report and log |

Elsewhere:

| Path | What it holds |
| --- | --- |
| `/etc/split-rock/register.conf` | Which jobs the register runs, and the software sources |
| `/run/split-rock/jobs/` | Each running change's output and exit code |
