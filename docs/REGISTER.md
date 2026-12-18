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
  closed or refused prompt runs nothing and is recorded as refused.
- **One change at a time.** A second change while one runs is refused with
  the same words the package manager uses for a held lock, so the Helpers
  say what they already say.
- **Recorded before it runs.** Every change is written to the record as asked
  before the prompt, started before it runs, and done or failed after, with
  its restore points before and after and how to put it back. Jobs that only
  read are not recorded.
- **Rules, not a model.** Protector raises alarms by rules and known-malware
  lists. A model may later raise an alarm of its own, never lower one.
- **Nothing leaves this computer.** No lookups, no reports, no telemetry.

## The jobs

| Job | What it does | Asks |
| --- | --- | --- |
| `update`, `update-rest`, `install`, `remove`, `free-space`, `restore-delete`, `restore-undo`, `start-service`, `flatpak-back`, `appstore` | The Helpers' jobs, as `split-rock-admin` runs them | Each time |
| `unused`, `kept`, `restore-list` | Read only | Not recorded |
| `remote-login on\|off` | Turns the SSH server on with keys only, no passwords and no root, and opens port 22; off closes both | Each time |
| `firewall on\|off` | The firewall (ufw) | Each time |
| `tightening on\|off` | System tightening: the kernel settings and rarely used modules below | Each time |
| `quarantine-restore ID` | Puts a set-aside file back where it was, exactly | Each time |
| `quarantine-delete ID` | Deletes a set-aside file for good | Once a while |
| `startup-off ID` | Sets aside something that starts by itself | Once a while |
| `protector-keep ID` | Closes a warning: keeps what it found, or allows the program | Once a while |
| `protector-set downloads\|startup\|secrets on\|off` | Turns one of Protector's senses on or off | Each time |
| `weekly-check` | Runs the weekly security check now | No |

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
[Helpers]
Jobs=update,install,remove
```

A job listed there goes through the register; any other job, or any job
when the register isn't running, takes the old path. `Jobs=all` moves every
one. The file is the computer's, not the person's, so a job moves on a
computer when its package says so.

## The record

The record is `record.jsonl` in the register's folder, one line per step,
never rewritten. The folder is `/var/lib/split-rock`, or what
`SPLIT_ROCK_STATE` says; inputOS sets it to `/var/lib/inputos`, its own
compartment that restore points never roll back, so the record of a restore
survives the restore. What changed reads it for what no other log shows:
Protector's changes and the warnings it raised.

## Protector

Protector is the register's watch. Its Helper sits after Health check. What it
finds comes to Core, which says it as an ordinary notification,
`Protector · …`, on any desktop, and, for what matters at once, opens
Search's island as well, unless Do Not Disturb is on.

| Sense | What it watches | When it speaks |
| --- | --- | --- |
| Downloads | New files in each person's Downloads folder, once they stop growing, checked by ClamAV (`clamd` when running, else `clamscan`) | A known-malware match is set aside at once, then the island. A file it can't check is only recorded |
| Starting by itself | Autostart entries, login scripts and systemd units, the person's and the system's | Something new from an installed app: a notification. A system one, or one whose program isn't installed: the island. Its first look takes what is there as known |
| Passwords and keys | Who opens saved browser passwords and cookies, SSH and GnuPG keys and the keyring, through audit watches | A program that isn't the browser, the key's own tools or an installed app: the island, once a day per program |
| Accounts | The list of accounts | A new administrator account: the island. A new person: a notification |
| Preloading | `/etc/ld.so.preload` | Anything in it: the island |

**Set aside** is Protector's quarantine. A file set aside is copied into the
register's folder with no permissions, then removed from where it was only if
it is still the same file. Put back restores it with its owner, permissions
and name, beside a new file if the name was taken. Nothing is ever deleted on
its own: only Delete for good, by the person, deletes. No link is followed,
anywhere along a path.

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
