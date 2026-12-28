# Known limits

What Split Rock does not do yet, and what it will not do.

## Not yet

- Split Rock has no package of its own; Shuffle builds one inside its own
  package source. On its own, the only install is the developer install
  (`install.sh`), which is not for handing to anyone else.
- The troubleshooting guide and the tour are installed, but no Helper shows
  them since Split Rock stopped holding a conversation (`DECISIONS.md`,
  Genie's chat is gone).
- The Helpers have been run in test sessions and on the maintainer's computer,
  not yet on a freshly installed one.
- English only.
- Fix a problem and its repairs (`REPAIRS.md`) are not yet tried by a person. Sound,
  printing, screens, the desktop, one part back a version and the signing keys
  have been run for real on a test Arch system with Plasma. Wi-Fi, Bluetooth and
  Shuffle's cards have been run only against stand-ins, not yet with a real
  adapter or the cards themselves.
- Core's Devices topic has been run against stand-ins for UDisks2, BlueZ and
  systemd, not yet with a real printer. Game controllers and second screens
  have been run against a stand-in of the kernel's folders, not yet with a
  real controller or monitor.
- Workspace Memory and Automations are retired, not waiting: the desktop's
  own session restore is the only thing that reopens apps at sign-in
  (`CORE.md` § Workspace Memory, § Automations). Their calls stay in the code
  for a later release; nothing starts them.
- The Health check's Battery row has been run against a stand-in power supply
  folder and a stand-in UPower, not yet on a computer whose battery has worn.
- Ask's front desk has been tested against a pretend model here. Its last
  trial against the real model was before it became a program of its own;
  `tools/desk-trial/` runs it again on a computer that has the model.
- Core's jobs have been run with real models against a pretend computer, and
  with a scripted model against real files and settings, not yet both together
  on a person's computer. How long a plan takes on one isn't measured yet.
- Ask's front desk was tuned on Qwen3 4B. Its 144 questions have not been run
  yet on the two models that take its place.
- A job can put back only what Core changed. For any other change it points to
  What changed.
- Ask and the broker each load the model for themselves, so an app that writes
  with it while Ask is up needs the memory twice. The engine says so and
  doesn't start when there isn't room.
- Ask needs `llama-server` installed. Split Rock never installs it on its own; Ask's first card offers it through Install an app, after the person's yes.
- Codex has been tested here against a pretend assistant. Its ChatGPT sign-in
  through the fence, and what it costs, are still to be checked live.
- Codex needs its adapter, `codex-acp`, installed; nothing in Split Rock
  installs it.

- The broker is version 0. It has been tested against a pretend model and the
  pretend assistant, not yet against the real model or Codex, and Mail is the
  only app that calls it for the models.
- The apps' tools (`BROKER.md`, Tools) have been tested against a stand-in
  Notes, the pretend model and the pretend assistant only. Still to do: the
  trial of about 40 note questions against the real model on the tablet, a
  pass mark for it agreed before it runs, and a check with the real Notes once
  it ships `Read`, `Create` and its `notes.json`.
- Codex with the apps' tools is still to be checked live. The codex-acp
  adapter Shuffle ships (2.5.0) reads stdio tool servers from the session's
  `mcpServers` and asks before each call with the title `mcp.apps.<tool>`, as
  read from its source, but no real Codex has yet started
  `split-rock-tools-mcp` in the fence, listed its tools or had a call allowed.
- Search shows no Do it card from Ask yet, so a card from an app's tool, such
  as saving an answer to Notes, waits for Search to show it and hand its token
  to the broker's `Run`.
- The register and Protector have been tested against a stand-in password
  prompt, a stand-in `split-rock-admin`, a stand-in virus scanner and
  stand-in audit logs, not yet on a real computer. No Helper job is listed in
  `register.conf` yet, so every Helper still takes the old path.
- Protector's download check needs ClamAV and its daily lists; without them
  the Downloads row says so. A file larger than what `clamd` is set to read is
  recorded as not checked.
- Passwords and keys needs `auditd` running; without it the row says so.
- Remote login's check with `sshd -T`, and the firewall rules it adds, have
  not yet run against a real SSH server.
- Passwords and keys lets copying tools (rsync, scp, sftp, restic) and file
  managers read any saved password or key without a word, so a key copied
  off the computer with `scp` is not said.
- What starts by itself doesn't look at `~/.config/environment.d` or the
  shell's own sign-in files, which can set any variable.
- Programs allowed to read saved passwords and keys are known by where they
  live (`/usr/lib/...`), and a program in its own user namespace can make
  any path look like that one, so Passwords and keys can be fooled by a
  program that sets out to.
- Accounts says a new administrator account, not a person added to the
  administrators' group or to sudoers.
- System tightening's settings lose to any sysctl file that sorts after
  `60-`; the register doesn't check the values the kernel ends up with.
- Turning the firewall off doesn't bring back default rules the person had
  set before Protector turned it on.
- Search's island may read Protector's words as markup; Core turns angle
  brackets into look-alikes until Search shows them as plain text.
- Backups on another drive (`BACKUP.md`) have been tested on made-up homes: on
  ext4, btrfs and NTFS drive images, and on FAT and exFAT sticks in virtual
  computers, the daily run and a restore on a second one included. No real USB
  drive or second real computer has been tried.
- On a FAT drive, taking out old dates gives back only the room of pieces
  nothing uses any more. A drive formatted as exFAT or ext4 gives back all.
- A drive that says it holds more than it does takes backups that aren't there.
  The weekly look and `check all` find it, no sooner.
- A bad spot in a date's own lists of names is mended only by the next backup.
  On a new computer that date can come back in part, or not at all.
- For a week after old dates went on without files that were gone, they can be
  put back as they were. Making room by hand, or a full drive, ends that sooner.
- The daily backup lets go of a drive it opened, even if the person has begun
  looking at it in Files since. Files goes back to the start; nothing is lost.
- A home on a drive that can't give one file two names, such as FAT, gets files
  back by a check and then a move: a file made under the same name in that
  instant would be replaced.
- A file an app is writing while it is backed up, such as a mail program's
  database, goes in as it was read and may be half changed.
- On a drive that keeps Linux's owners (ext4, btrfs), a backup opens only for
  an account with the same number as the one that made it. The first account
  on every computer has the same number, so this is for a second one.
- A forgotten backup password can be changed only from a computer that already
  uses the backup. Without one, nothing opens it.
- Whoever holds the backup drive can delete the backup, though not read it.
- Putting a file back from the hourly snapshots of home folders is not built.
- Bring your things (`BRING.md`) has been tested on
  made-up systems, opened by the real UDisks in a virtual computer, not yet
  with a real old drive or a real Windows.
- Firefox 162's profiles, and Output's opened by it, have been brought to
  Flathub's own Firefox and read back there, on one computer and without
  Flatpak around it. Thunderbird's, LibreWolf's and a Windows Firefox's
  haven't.
- A browser brought whole trusts the old drive: its extensions, its proxy and
  the certificate authorities it was told to trust come with it. So does a
  Flathub app's own data, and the servers SSH knew there.
- Saving to a USB drive has been tested on FAT32 and exFAT drive images, not
  on a real USB drive, nor one pulled out half way.
- `windows-apps.json` is a copy of the catalogue, made by hand; nothing brings
  it up to date yet. The order of the taskbar isn't kept.
- A home folder that belongs to another account number can't be brought over:
  it would need the administrator to read it.
- Backups to anywhere but a drive, such as a server or an online account, are
  not built.
- Search's Helpers row places its own Layouts after Health check; with
  Protector there, Search decides whether Layouts comes before or after it.
- Report a problem saves or copies a report; there is nowhere to send one yet.
  It has been run against a recorded report, not yet on a real inputOS.
- Check this PC has been run against recorded looks and a stand-in service,
  not yet on a real computer. Bluetooth and the fingerprint reader count as
  working once found; nothing is paired or enrolled.
- The Updates picture sizes a parcel by its download. What a Flathub app will
  download isn't read yet, so those join the last parcel, uncounted.
- What a Helper's picture costs has been measured without a real graphics chip,
  not yet on a tablet.

## Not planned

- Handling anyone's account, payment or password.
- Changing the computer without the person's yes on a Helper.
