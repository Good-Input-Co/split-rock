# Known limits

What Split Rock doesn't do yet, and what it won't do.

## Not yet

**Installing and opening**

- It works only on Arch-based systems with KDE Plasma 6.
- There's no package. `install.sh` builds it from source and installs it.
- The app launcher has one entry for all the Helpers. It opens Health check, and the name
  in that window lists the others.
- If the build folder's list of files is gone, `uninstall.sh` leaves some behind:
  the Split Rock Settings launcher entry, the register's system files, the
  password prompts' files and `/usr/share/split-rock/protector`. It also doesn't
  stop a running register.
- German, French, Spanish and Brazilian Portuguese were translated by machine. No native
  speaker has read them. The words about losing data, keys and restore points were
  checked a second time against the English, by machine too.
- Core's notifications, the system's password prompts, Ask's answers, what "Copy for
  help" copies and what a program printed are English in every language.
- The help pages in `guide/` and `tour/` are installed, but no Helper shows them
  (`DECISIONS.md`, Genie's chat is gone).

**Ask and Codex**

- Ask needs llama.cpp (`llama-server`). Split Rock never installs it on its own.
  Ask's first answer offers it through Install an app.
- Ask and Codex both need `bubblewrap`, which keeps them away from your files.
  Without it, neither starts.
- Codex needs its adapter, `codex-acp`. Nothing in Split Rock installs it.
- Search can't show Ask's Do it card for a settings change yet. It shows the one
  for an app's tool, such as saving an answer to Notes.
- The broker is version 0 and may still change. Mail is the only app that calls
  it for the models.

**Tested only with stand-ins**

These parts work in the tests, which use a pretend version of what they talk to.

| Part | Not tried yet |
| --- | --- |
| The Helpers | A freshly installed computer |
| Core's Devices topic | A real printer, game controller or second monitor |
| Health check's Battery row | A battery that has worn |
| Ask | The real model, since Ask became a program of its own. `tools/desk-trial/` runs that trial |
| Codex | Signing in to ChatGPT from inside its sandbox, and what it costs |
| Codex with the apps' tools | A real Codex starting `split-rock-tools-mcp`, listing its tools and being allowed a call |
| The broker | The real model and the real Codex |
| The apps' tools | The real model and the real Notes |
| The register and Protector | A real computer. No Helper job goes through the register unless `register.conf` lists it |
| Fix a problem | A person, on their own computer. Sound, printing, screens, the desktop, taking one part back a version and the signing keys were repaired for real on a test Arch system with Plasma. Wi-Fi, Bluetooth and Shuffle's cards were tried only with stand-ins |
| Bring your things | A real old drive or a real Windows. The tests use made-up systems, opened by the real UDisks in a virtual computer |
| Bringing browser profiles | Thunderbird, LibreWolf and a Windows Firefox. Firefox 162's profiles, and Output Browser's for Firefox, were opened in Flathub's own Firefox on one computer, outside Flatpak |
| Saving to a USB drive | A real USB drive, or one pulled out halfway. The tests use FAT32 and exFAT drive images |
| Backup | A real USB drive or a second real computer. The tests use made-up homes on ext4, btrfs and NTFS drive images, and FAT and exFAT sticks in virtual computers, with the daily backup and bringing files back on a second one |
| Report a problem | A real inputOS. The tests use a recorded report |
| Check this PC | A real computer. The tests use recorded results and a stand-in for the website. Bluetooth and the fingerprint reader count as working once found, and nothing is paired or enrolled |
| The Helpers' pictures | How much work they are for a tablet. They were measured without a real graphics chip |
| Remote login | `sshd -T` and the firewall rules, with a real SSH server |

**What Protector can miss**

- Its download check needs ClamAV and its daily lists. Without them, the
  Downloads row says so. A file larger than `clamd` is set to read is recorded as
  not checked.
- Passwords and keys needs `auditd` running. Without it, the row says so.
- Copying tools (rsync, scp, sftp, restic) and file managers may read any saved
  password or key without a warning. A key copied off the computer with `scp`
  isn't reported.
- Programs allowed to read saved passwords are recognized by where they live
  (`/usr/lib/...`). A program in its own user namespace can fake that path, so a
  program that sets out to can get past the check.
- Passwords and keys watches reads, not moves. A program that moves a saved
  password file to another name and reads it there, or opens it through a link it
  removes straight away, can read it without a warning.
- Output Browser runs its own engine from its folder in the person's home. That
  engine reading Output's own profile is quiet. Something already running as the
  person could put its own program in the engine's place and read Output's
  profile without a warning.
- What starts by itself doesn't look at `~/.config/environment.d` or the shell's
  own sign-in files, which can set any variable.
- Accounts reports a new administrator account. It doesn't report someone added
  to the administrators' group or to sudoers.
- System tightening loses to any sysctl file that sorts after `60-`. The register
  doesn't check the values the kernel ends up with.
- Turning the firewall off doesn't bring back default rules the person had set
  before Protector turned it on.

**Other limits**

- The notice beside Search may read Protector's words as markup. Core turns angle
  brackets into look-alikes until Search shows them as plain text.
- Backups go only to a drive, not to a server or an online account.
- Putting back a file from the hourly snapshots of home folders isn't built.
- Report a problem saves or copies a report. There's nowhere to send one yet.
- Updates sizes each parcel in its picture by the download. It doesn't know what a Flathub
  app will download, so those join the last parcel without a size.

**Backup** (`BACKUP.md`)

- If you forget the password, you can change it only on a computer that already uses the
  backup. Without one, nothing opens it.
- Anyone who has the drive can delete the backup, though they can't read it.
- A file an app is writing during the backup, such as a mail program's database, is kept as
  it was read and may be half changed.
- Some drives claim to hold more than they do. Backups there can be missing, and only the
  weekly look or `check all` finds that.
- If the damage is in a date's own lists of names, only the next backup repairs it. On a new
  computer, that date may come back in part or not at all.
- When older dates go on without files that are gone, that can be reversed for a week. Making
  room by hand, or a full drive, ends that sooner.
- On a FAT drive, removing old dates gives back only the room of pieces nothing uses any
  more. On exFAT or ext4 it gives back all of it.
- On a drive that keeps Linux's owners (ext4, btrfs), a backup opens only for an account with
  the same number as the one that made it. The first account on every computer has the same
  number, so this only affects a second one.
- The daily backup closes a drive it opened, even if you've started looking at it in Files.
  Files then goes back to the start. Nothing is lost.
- If the home folder is on a drive that can't give one file two names, such as FAT, a file
  created under the same name at the moment one comes back would be replaced.

**Bring your things** (`BRING.md`)

- A browser profile brings what it trusted on the old drive: its extensions, its proxy and
  its certificate authorities. A Flathub app's data and the servers SSH knew do the same.
- A home folder that belongs to another account number can't be brought over, because reading
  it would need the administrator.
- `windows-apps.json` is copied from the catalogue by hand, so it can be out of date.
- The order of the taskbar isn't kept.

## Not planned

- Handling anyone's account, payment or password, except the password of an old drive that
  the person asks to open, and the one they choose for their backup.
- Changing the computer without the person's yes on a Helper.
