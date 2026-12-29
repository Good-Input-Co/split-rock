<p align="center">
  <img src="assets/readme/hero-dec.jpg" alt="Check for updates: a drawing of parcels at a front door by a lake, and 8 updates waiting, with buttons for Update and Not now" width="100%">
</p>

<h1><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/name-dark.png"><img src="assets/readme/name-light.png" alt="Split Rock" width="346"></picture></h1>

Split Rock looks after your KDE Plasma computer. Its Helpers are small windows
that each do one job: update the computer, free up space, install an app, check
that everything is healthy, or undo a recent change. Each one tells you what it
found in plain words, and changes nothing until you tap its button. It's made
for people who used Windows for years and are new to Linux.

<p>
  <a href="#install"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-install-dark.png"><img src="assets/readme/pill-install-light.png" alt="Install" width="88"></picture></a>
  <a href="#controls"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-controls-dark.png"><img src="assets/readme/pill-controls-light.png" alt="Controls" width="106"></picture></a>
  <a href="docs/README.md"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-docs-dark.png"><img src="assets/readme/pill-docs-light.png" alt="Docs" width="80"></picture></a>
  <a href="https://shuffleplasma.com"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-shuffle-dark.png"><img src="assets/readme/pill-shuffle-light.png" alt="Shuffle for Plasma" width="189"></picture></a>
</p>

For Arch-based systems with KDE Plasma 6, such as CachyOS. It doesn't work on
Ubuntu or Fedora. Free and open source. Tested on CachyOS,
on every Plasma release since 6.7.

## What you get

<table>
  <tr>
    <td width="50%" valign="top"><img src="assets/readme/features/update-page.jpg" alt="Check for updates in light colors, listing the big pieces and every app it will install"><br><b>Check for updates</b><br>See every update before it starts. If your computer is set up for restore points, it makes one first, so you can go back.</td>
    <td width="50%" valign="top"><img src="assets/readme/features/space-page.jpg" alt="Free up space: a jar with one colored layer for each kind of file that can go, and the size of each"><br><b>Free up space</b><br>See what can be cleared, and how big it is, before anything goes. Tidy up Downloads moves old downloads to the Trash.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/readme/features/install-page.jpg" alt="Install an app: a shop counter, and five photo editors found by searching for photo editor"><br><b>Install or remove an app</b><br>Search for an app by its name or by what you need it for. Your apps lists what you've added, biggest first.</td>
    <td width="50%" valign="top"><img src="assets/readme/features/health-page.jpg" alt="Health check with one thing to look at, disk space, and everything else fine"><br><b>Health check</b><br>Looks at services, disk space, updates and restore points, and tells you what needs attention.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/readme/features/changed-page.jpg" alt="What changed: a calendar with the days marked, and recent changes with buttons to undo them"><br><b>What changed</b><br>The last two weeks, with a way to undo a change or go back to before. Restore points have a Helper too.</td>
    <td width="50%" valign="top"><b>Core</b><br>A background program with no window. It notices when space runs low, updates have waited too long, a problem turns up, a Windows program lands in Downloads or a new device is plugged in, and says so without nagging.</td>
  </tr>
  <tr>
    <td colspan="2" valign="top"><b>Ask</b><br>Ask a question about your computer in plain words. A language model on your computer answers, and your question stays there. It needs <a href="https://github.com/Good-Input-Co/tettegouche">Tettegouche</a>, a separate search app, and a 2.5 GB download.</td>
  </tr>
</table>

Each Helper opens in a window of its own. Before it changes anything, it writes
down what it will change, and how to undo it when it can be undone. The notes
are plain files in `Documents/Notebook`.

**What it never does:**

- Ask you to use a terminal while a Helper is doing its job.
- Change the computer from a Helper before you tap its button.
- Keep your password. The system's own prompt asks for it. The only one you type into
  a Helper opens an old system's locked drive, and it isn't kept.
- Ask for money or card details to fix your computer.

<details>
<summary>What else is included</summary>

- **Bring your things:** copies your files, and what it can of your setup, from Windows
  or another Linux on the same computer. It never changes the old system.
- **Check this PC:** says which parts of your computer work. You can share the result,
  and nothing is sent until you've read it and tapped Send.
- **Report a problem:** on inputOS, puts what went wrong and what the computer knows in
  one file for you to read and pass on.
- **Restore points:** see them, go back to one or delete old ones.
- **Backup:** keeps a locked copy of your files on another drive, once a day while it's
  plugged in, and brings them back.
- **Add the app store:** adds Discover, Flatpak and Flathub if any of them is
  missing.
- **Split Rock Settings:** turn Ask on or off, choose who answers, and remove the
  model. It's in your app launcher.
- **Ask Codex:** hands a bigger question to OpenAI's Codex, on your own ChatGPT
  plan, only when you choose it. You don't need an account for anything else.
- **Protector:** a security watch over downloads, saved passwords and programs
  that start by themselves. It's installed but switched off, and it hasn't been
  tested on a real computer yet. See [docs/REGISTER.md](docs/REGISTER.md).

What Split Rock doesn't do yet is in [docs/LIMITATIONS.md](docs/LIMITATIONS.md).

</details>

## Controls

There are three ways to open a Helper:

- **With [Tettegouche](https://github.com/Good-Input-Co/tettegouche)**
  (recommended): press `Meta` and type what you need, such as "updates" or
  "Disk Cleanup". `Meta` is the Windows key.
- **From a notice:** when Core notices something, tap the notice.
- **From the app launcher:** open **Helpers**. It starts with Health check. The
  Helper's name in the window lists all the others.

<table>
  <tr><th>Task</th><th>Touch</th><th>Keyboard</th></tr>
  <tr><td><b>Open a Helper</b></td><td>Tap it in Search</td><td>Enter on it in Search</td></tr>
  <tr><td><b>Act on a Helper</b></td><td>Tap its button</td><td>Tab to it, then Enter</td></tr>
  <tr><td><b>Undo a past change</b></td><td>Tap Undo beside a change on What changed, then Do it</td><td>Tab to it, then Enter</td></tr>
  <tr><td><b>Scroll</b></td><td>Drag the Helper</td><td>Up and Down</td></tr>
  <tr><td><b>Close</b></td><td>Tap Close or Not now, or close the window</td><td>Your own shortcut for closing a window</td></tr>
</table>

Search is Tettegouche's. Every input, and what happens, is in
[docs/INPUT.md](docs/INPUT.md).

## Install

**Quick start** for Arch Linux or CachyOS with Plasma 6. Paste this into Konsole,
Plasma's terminal:

```bash
sudo pacman -Syu --needed base-devel git cmake ninja python dbus bubblewrap noto-fonts qt6-base qt6-declarative qt6-svg llama-cpp pacman-contrib
git clone https://github.com/Good-Input-Co/split-rock.git
cd split-rock && ./install.sh
```

It brings your system up to date, builds Split Rock, runs its tests and installs
it. It asks for your password. If the first line updated Plasma or the kernel,
restart the computer. Otherwise sign out and back in. Then open a Helper in one
of the ways above.

<details>
<summary>Step by step</summary>

Split Rock is built on your computer from the code on this page, so you type a
few commands into **Konsole**, Plasma's terminal. Open it from the application
launcher.

### 1. What you need

You need Arch Linux, or a system based on it such as CachyOS, with KDE Plasma 6.
Updates and apps go through pacman and Flatpak. Restore points need a Btrfs disk
with snapper set up, as CachyOS does.

Bring the computer up to date. If you just did this for another Good Input app,
skip it:

```bash
sudo pacman -Syu
```

Restart if that updated `kwin`, `plasma-workspace` or the kernel (`linux`, or
`linux-cachyos` on CachyOS). Split Rock is built for the versions you have
installed, so those need to be the ones that are running.

Then install what the build needs. Type your password when asked, and answer
`Y`:

```bash
sudo pacman -S --needed base-devel git cmake ninja python dbus bubblewrap noto-fonts qt6-base qt6-declarative qt6-svg llama-cpp
```

If pacman says a package **is up to date -- skipping**, or **there is nothing
to do**, that is normal: it is already installed.

`llama-cpp` runs the model Ask uses. If you leave it out, everything else works,
and Ask offers to install it.

These are optional. Install the ones you want:

| Package | What it adds |
| --- | --- |
| `pacman-contrib` | Core can tell you when system updates are waiting |
| `flatpak` | Apps from Flathub |
| `snapper` | Restore points, once it's set up on a Btrfs disk |
| `clamav`, `audit`, `lynis`, `ufw`, `openssh` | What Protector's checks and switches use |

### 2. Download

This puts the code in a folder called `split-rock` in your home folder. Use
`git`, not GitHub's Download ZIP, because the installer's checks read the Git
history.

```bash
cd ~
git clone https://github.com/Good-Input-Co/split-rock.git
cd split-rock
```

### 3. Install

```bash
./install.sh
```

The installer checks the code, builds it and runs every test. Then it asks for
your password, to install Split Rock for every account on the computer. Nothing
shows as you type the password. It ends with **Split Rock installed**.

### 4. Finish

Sign out and back in. Core, the background program that watches the computer,
starts at each sign-in from then on. It has no window.

### 5. Check it worked

With [Tettegouche](https://github.com/Good-Input-Co/tettegouche) installed,
press `Meta`, type **Health check** and press Enter. Without it, open
**Helpers** from the app launcher, or run this in Konsole:

```bash
split-rock --card health
```

Health check opens in a window, looks the computer over and tells you what is
fine and what needs attention. It changes nothing. The other names you can use
after `--card` are `update`, `space`, `tidy`, `install`, `uninstall`, `apps`,
`changes`, `restore`, `bring`, `pc`, `report`, `protector` and `appstore`.

### 6. Update

To get a newer Split Rock:

```bash
cd ~/split-rock
git pull
./install.sh
```

It replaces the installed copy, and Core if it's running. A Helper that is
already open keeps the old version until you close it.

### 7. Uninstall

```bash
cd ~/split-rock
./uninstall.sh
```

It asks for your password and ends with **Split Rock removed**. These stay, and
you can delete them yourself:

| What | Where |
| --- | --- |
| Your notebook, with what each Helper changed | `Documents/Notebook` |
| Ask's model, about 2.5 GB | `~/.local/share/split-rock/models` |
| Everything Split Rock saved, including that model, Core's logbook and the copies Undo needs | `~/.local/share/split-rock` |
| Settings | `~/.config/split-rock-corerc` |
| The download | `~/split-rock` |

</details>

<details>
<summary>Setting up Ask</summary>

Ask is a tab in Tettegouche's Search. It runs a language model on your computer,
so your question stays there.

1. Ask your first question. Ask offers to download the model, **Qwen3 4B**, an
   open model under the Apache 2.0 license. It's one file of about 2.5 GB.
2. Tap **Download**. It downloads once. If it stops, it carries on from there
   next time.
3. Ask checks the file, then keeps it in `~/.local/share/split-rock/models`.

Until the model is there, Ask still points you to the Helper that fits.

If you'd rather not download it and you have Codex's adapter installed, tap
**Codex only**. Your questions then go to OpenAI's Codex, online, on your own
ChatGPT plan, and only when you tap **Ask Codex**. To change your mind, open
**Split Rock Settings** from the app launcher.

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
the code. Any other name from step 5 works in place of `space`.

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

Split Rock works on any Arch-based Plasma desktop. More happens when these are
installed:

- **[Tettegouche](https://github.com/Good-Input-Co/tettegouche)**, search from the
  panel: the Helpers and Ask are in it, and Core's more important notices show
  beside it.
- **[Gooseberry](https://github.com/Good-Input-Co/gooseberry)**, notes: Ask can
  find your notes and save an answer as one.
- **[Shuffle for Plasma](https://shuffleplasma.com)**, a desktop for any PC,
  especially tablets, with all the parts set up to work together. It calls Split
  Rock's windows **Helpers**.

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
