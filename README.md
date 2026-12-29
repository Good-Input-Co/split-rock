<p align="center">
  <img src="assets/readme/banner.webp" alt="Split Rock. The Update Helper, with a drawing of a house front in the snow." width="100%">
</p>

Split Rock looks after your computer. Its Helpers are windows that each do one
job: update it, free up space, install an app, or put something back the way it was.
Each one says what it found in plain words, and changes nothing until you tap its
button.

It's made for people who used Windows for years and are new to Linux.

<p>
  <a href="#install"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-install-dark.png"><img src="assets/readme/pill-install-light.png" alt="Install" width="88"></picture></a>
  <a href="docs/INPUT.md"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-controls-dark.png"><img src="assets/readme/pill-controls-light.png" alt="Controls" width="106"></picture></a>
  <a href="docs/README.md"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-docs-dark.png"><img src="assets/readme/pill-docs-light.png" alt="Docs" width="80"></picture></a>
  <a href="https://shuffleplasma.com"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-shuffle-dark.png"><img src="assets/readme/pill-shuffle-light.png" alt="Shuffle for Plasma" width="189"></picture></a>
</p>

Free and open source, for Arch Linux, CachyOS and other Arch-based systems with KDE
Plasma 6. It doesn't work on Ubuntu or Fedora. You don't need a touchscreen.

## Update

See every update before it starts, with the big ones first. If your computer makes
restore points, the Helper makes one before it changes anything, so you can go back.

<img src="assets/readme/features/update.webp" alt="The Update Helper, under a drawing of a snowy porch. 9 updates are waiting, with the big ones first and an Update button." width="100%">

## Free up space

See what can go, and how much room each kind takes. You choose what to clear.

<img src="assets/readme/features/space.webp" alt="The Free up space Helper. Up to 6.1 GB can come free, with a list of what can go." width="100%">

## Install a new app

Search for an app by name, or by what you need it for, such as "photo editor". You can
remove apps too, and see the ones you've added, biggest first.

<img src="assets/readme/features/install.webp" alt="The Install a new app Helper with a search for photo editor. It found six apps, such as digiKam and Krita, each with a button." width="100%">

## Health check

It looks at your disk, updates, restore points and the programs that run in the
background, and tells you what needs attention.

<img src="assets/readme/features/health.webp" alt="The Health check Helper. One thing to look at, old copies of past updates, and a list of what is fine." width="100%">

## What changed

The last two weeks on your computer, newest first. A change that can be put back has a
button beside it: **Undo**, **Put back** or **Go back**.

<img src="assets/readme/features/changed.webp" alt="The What changed Helper. The last two weeks, newest first, with a button beside each change to go back." width="100%">

## Backup

Keep a locked copy of your files on a USB drive. It runs by itself once a day while the
drive is plugged in, and you can get back a file from any day it kept.

<img src="assets/readme/features/backup.webp" alt="The Backup Helper, under a drawing of a boat carrying a locked chest. It backed up today, with a list of days to get files back from." width="100%">

## All the Helpers

| Helper | What it does |
| --- | --- |
| **Update** | Updates the system and your apps |
| **Install a new app** | Finds an app and adds it, or removes one |
| **Your apps** | Lists what you've added, biggest first |
| **Free up space** | Clears files you don't need |
| **Tidy up Downloads** | Moves old downloads to the Trash |
| **Health check** | Looks for problems |
| **Fix a problem** | Puts right everyday faults, such as no sound, no Wi-Fi or a frozen panel. It makes one repair at a time, and only after you tap its button |
| **What changed** | Shows recent changes and undoes them |
| **Restore points** | Goes back to how the system was. It needs a Btrfs disk with snapper, as CachyOS has |
| **Backup** | Keeps a locked copy of your files on another drive, once a day while it's plugged in |
| **Bring your things** | Copies your files from Windows or another Linux on the same computer |
| **Check this PC** | Says which parts of your computer work with Linux |

**Fix a problem** is new. Its Wi-Fi and Bluetooth repairs haven't been tested on a real
computer yet.

**Protector,** a watch over downloads, saved passwords and programs that start by
themselves, is installed but off. It hasn't been tested on a real computer yet.

## Open a Helper

<img src="assets/readme/features/ask.webp" alt="The Ask page in Search, with a row of seven Helpers, from Check for updates to Layouts, and a button for 8 more." width="100%">

| To | Touch or mouse | Keys |
| --- | --- | --- |
| Open one from Search | Tap or click it | Type what you need, then `Enter` |
| Open one without Search | Open **Helpers** in the app launcher | |
| Go to another Helper | Tap or click the Helper's name | `F10` |
| Do what it offers | Tap or click its button | `Tab` to it, then `Enter` |

Search comes with [Tettegouche](https://github.com/Good-Input-Co/tettegouche), a
separate launcher. It's the easiest way in: type "updates", or a name you know from
Windows, such as "Disk Cleanup". Search calls the first two **Check for updates** and
**Install an app**.

[docs/INPUT.md](docs/INPUT.md) has everything a Helper takes.

## Core

Core is a small program that runs in the background. It tells you when space is low,
when updates have waited too long, when a problem turns up, or when a Windows program
lands in Downloads. Tap the notice, and the Helper for it opens. Core changes nothing
by itself.

## Ask

Ask a question about your computer in plain words, in Tettegouche's Search. A language
model on your own computer answers, so your question stays there, and Ask names the
Helper that fits.

<details>
<summary>Set up Ask</summary>

1. Open Search, choose **Ask** and type a question. Ask offers to download the model,
   **Qwen3 4B**, an open model under the Apache 2.0 license.
2. Tap **Download**. It's one file of about 2.5 GB. If it stops, it carries on from
   there next time.

Until the model is there, Ask still points you to the Helper that fits.

If you have Codex's adapter installed, **Ask Codex** can hand a bigger question to
OpenAI's Codex, online and on your own ChatGPT plan, only when you choose it. To turn
Ask off, change who answers or remove the model, open **Split Rock Settings** from the
app launcher.

</details>

## What it never does

- Change the computer from a Helper before you tap its button.
- Keep your password. The system's own prompt asks for it.
- Ask you to use a terminal while a Helper is doing its job.
- Ask for money or card details.

Before a Helper changes anything, it writes down what it will change, and how to undo it
when that's possible, in `Documents/Notebook`.

## Before you install

- **It works only on Arch-based systems,** because updates and apps go through pacman
  and Flatpak.
- **Core starts each time you sign in.** It has no window.
- **We test on CachyOS.**

[Known limits](docs/LIMITATIONS.md) has the rest.

## Install

Split Rock is built on your computer from the code on this page. Type the commands into
Konsole, Plasma's terminal.

1. Update your computer, install what the build needs, and download Split Rock. Type
   your password when asked, and answer `Y`.

   ```bash
   sudo pacman -Syu --needed base-devel git cmake ninja python dbus bubblewrap noto-fonts qt6-base qt6-declarative qt6-svg llama-cpp pacman-contrib
   cd ~ && git clone https://github.com/Good-Input-Co/split-rock.git
   ```

   If that updated Plasma or the kernel, restart the computer now.

2. Install it. It asks for your password after the tests, and ends with **Split Rock
   installed**.

   ```bash
   cd ~/split-rock && ./install.sh
   ```

3. Sign out and back in, so that Core starts.

4. Open **Helpers** from your app launcher. Health check opens and looks your computer
   over. It changes nothing.

<details>
<summary>What else you can add</summary>

`llama-cpp` runs Ask's model, and `pacman-contrib` lets Core tell you when system
updates are waiting. Both are in step 1. These are optional:

| Package | What it adds |
| --- | --- |
| `restic` | Backup |
| `flatpak` | Apps from Flathub |
| `snapper` | Restore points, once it's set up on a Btrfs disk |
| `clamav`, `audit`, `lynis`, `ufw`, `openssh` | What Protector's checks and switches use |

</details>

<details>
<summary>Update or remove it</summary>

To get a newer Split Rock:

```bash
cd ~/split-rock && git pull && ./install.sh
```

To remove it, run this:

```bash
cd ~/split-rock && ./uninstall.sh
```

These stay, and you can delete them yourself:

| What | Where |
| --- | --- |
| Your notebook, with what each Helper changed | `Documents/Notebook` |
| Ask's model, Core's logbook and the copies Undo needs | `~/.local/share/split-rock` |
| Settings | `~/.config/split-rock-corerc` |

</details>

## For developers

<details>
<summary>Working in this repository</summary>

Start with [AGENTS.md](AGENTS.md), the rules for working here, and
[docs/CONCEPT.md](docs/CONCEPT.md), the idea behind the Helpers.
[docs/README.md](docs/README.md) lists every other page. Run `tests/verify.sh`
before you propose a change. It checks the text, builds Split Rock and runs the
tests.

`tools/run.sh space` builds Split Rock and opens Free up space from your copy of
the code. Other names are `update`, `tidy`, `install`, `uninstall`, `apps`, `health`,
`fix`, `changes`, `restore`, `backup`, `bring`, `pc`, `report`, `protector` and `appstore`.

| Folder | What is in it |
| --- | --- |
| `src/` | The programs: `app` is the Helpers, `core` is Core, `ask` and `desk` are Ask, `register` is the system service |
| `qml/` | The windows and each Helper's page |
| `data/` | Launcher entries, D-Bus and systemd files, password prompts, and the model list |
| `skills/` | The settings changes Ask can offer |
| `tests/` | The automated checks |
| `tools/` | Trials of the model, and the script that runs one Helper |
| `scene/` | The lake in the Helpers' pictures, shared with other Good Input apps |
| `topbar/` | The bar along the top of each window, shared with other Good Input apps |

</details>

## Part of Shuffle

Split Rock works on its own, and does more with two of the parts below:
[Tettegouche](https://github.com/Good-Input-Co/tettegouche) puts the Helpers and Ask in
its Search, and [Gooseberry](https://github.com/Good-Input-Co/gooseberry) lets Ask find
your notes and save an answer as one.

In [Shuffle for Plasma](https://shuffleplasma.com), a desktop for any PC, especially
tablets, Split Rock's windows are called Helpers, and it is already set up with these:

<p align="center">
<a href="https://github.com/Good-Input-Co/kadunce"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-kadunce-dark.png"><img src="assets/readme/dock-kadunce-light.png" alt="Kadunce" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/tettegouche"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-tettegouche-dark.png"><img src="assets/readme/dock-tettegouche-light.png" alt="Tettegouche" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/temperance"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-temperance-dark.png"><img src="assets/readme/dock-temperance-light.png" alt="Temperance" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/gooseberry"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-gooseberry-dark.png"><img src="assets/readme/dock-gooseberry-light.png" alt="Gooseberry" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/split-rock"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-split-rock-dark.png"><img src="assets/readme/dock-split-rock-light.png" alt="Split Rock" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/shuffle-keyboard"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-shuffle-keyboard-dark.png"><img src="assets/readme/dock-shuffle-keyboard-light.png" alt="Shuffle Keyboard" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/output-browser"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-output-dark.png"><img src="assets/readme/dock-output-light.png" alt="Output Browser" width="112"></picture></a>
</p>

## Help and bugs

Report a bug in this repository's [Issues](../../issues). Say what you did, what
happened, and your Plasma version (`plasmashell --version`). If Health check
shows a problem, tap **Copy for help** beside it and paste the details in.

## License

Split Rock is licensed under GPL-2.0-or-later. See [LICENSE](LICENSE).

The project names and marks are not covered by that license. See
[docs/TRADEMARKS.md](docs/TRADEMARKS.md).

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/good-input-white.png"><img src="assets/readme/good-input-ink.png" alt="Good Input" width="140"></picture><br><i>Good software starts with good input.</i></p>
