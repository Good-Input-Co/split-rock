# Concept

What Split Rock is for, who it is for, and the rules it keeps. What it doesn't do
yet is in `LIMITATIONS.md`. Why it works the way it does is in `DECISIONS.md`.

## The person

Pat has used Windows for decades, at work and at home, and has just moved to a
KDE Plasma desktop on Linux. Pat knows how to use a computer, but not this one:
where the settings are, what the Windows habits turn into here, and how to keep
it running. Pat has never needed a terminal and shouldn't need one now.

Every decision here is tested against Pat first. A feature that only works for
someone who already understands Linux isn't a Split Rock feature.

## What it is

The three main parts are the Helpers, Core and the register:

- **The Helpers.** Small windows that each do one upkeep job: Check for
  updates, Health check, Protector, Fix a problem, What changed, Restore points, Backup, Your apps,
  Install an app (or remove one), Free up space, Tidy up Downloads, Bring your things and Check this PC.
  There's also Report a problem on inputOS, and Add the app store on a computer that has
  none.
  A Helper looks first, says in plain words what it found and what it would
  change, and changes nothing until Pat taps its button. Its window closes
  when it is done.
- **Core.** A background program with no window. It notices when space runs
  low, updates or a backup have waited too long, the Health check finds a problem, a
  Windows installer lands in Downloads, or a new printer, drive, Bluetooth
  device, game controller or screen appears. It says so once, without nagging.
  Tapping what it says opens the Helper that fits. How Core decides when to
  speak is in `CORE.md`.
- **The register.** A system service that starts before anyone signs in. It can
  run the Helpers' jobs that need an administrator, asking for a password each
  time, and it keeps one record of every change. Protector is part of it: it watches for
  harmful downloads, programs that start by themselves, and programs that read
  saved passwords. The register is installed switched off (`REGISTER.md`).

Three more parts answer questions:

- **Ask.** Answers plain questions about the computer with a language model that
  runs on it. Its questions and answers appear in Search (`ASK.md`).
- **Ask Codex.** A window that hands a bigger question to OpenAI's Codex, on
  Pat's own ChatGPT account, when Pat asks for it (`ASK.md`, Codex).
- **The broker.** Lets other apps use the same models (`BROKER.md`).

A Helper opens from Search, by its name or by the Windows words Pat already
knows: Add or remove programs, Disk Cleanup, Windows Update, System Restore. It
also opens from one of Core's notices. Search is Tettegouche, a separate
project. Without it, the app launcher has one entry, Helpers. The command line is in
`DESKTOP.md`.

Linux already has nearly every tool a person needs to keep a computer healthy.
What it lacks is a way in for someone who has never used them.

## Rules

- **No terminal.** When a Helper runs a command, Pat sees what it does in plain
  words. The command is behind a "Show details" fold.
- **Ask before doing.** A Helper changes nothing until Pat taps its button. Not
  now leaves everything as it was. Protector has a few exceptions, such as
  setting a harmful download aside at once.
- **Write it down first.** Before a change, Split Rock writes what it will change
  and how to put it back. A few changes can't be undone, such as deleting old
  restore points.
- **Keep a way back.** A system change takes a restore point first, if the
  computer is set up for them. A personal settings file is copied aside. What
  changed lists the last two weeks, with the way back beside each change.
- **Never hold a password.** Anything that needs administrator rights uses the
  system's own password prompt, one action at a time. The one password Pat types into a
  Helper opens an old system's locked drive. It's passed straight on and never kept.
- **Never ask for money or card details to fix the computer.** On Windows, a
  window asking to be paid was often how a scam arrived. A Helper never does
  this.
- **Plain words by default.** Use jargon only when there is no plainer word, and
  explain it.
- **Big and touchable.** Large text and touch targets, one job at a time, so a
  Helper works on a tablet as well as with a mouse.

## Keeping this computer working

People leave Windows on the hardware they own, and some of it is unusual. A
tablet such as the ASUS ROG Flow Z13 has its own power firmware and kernel
quirks, and breaks in ways a plain laptop never does. On Windows the maker's own
software hid that.

Split Rock writes what the hardware reports into the notebook the first time a
Helper opens. When something is wrong, the Health check's "Copy for
help" hands that description, with the problem, to whoever Pat asks for help.
Split Rock itself sends nothing anywhere, except a Check this PC result that Pat has read
and chosen to send (`PC-CHECK.md`).

## What Split Rock relies on

| Need | Approach |
| --- | --- |
| Updates and apps | pacman and Flatpak |
| A way to undo system changes | snapper restore points, if the disk is Btrfs and set up for them |
| Administrator rights | The system's own password prompt, through `split-rock-admin`, which runs only Split Rock's named jobs |
| A record of what changed | `This computer.md` in the notebook, and each change's own folder (`MEMORY.md`) |
| Notices | The desktop's ordinary notifications, and a notice beside Search if Tettegouche is installed |

## What can go wrong

- **Updates can break things.** Arch-based systems get new versions all the
  time. A restore point before an update lets Pat go back.
- **Unusual hardware breaks in new ways.** A kernel or firmware update can change
  how a device behaves overnight.
- **One bad change loses Pat for good.** That is why a Helper looks first, asks
  first and keeps a way back.
