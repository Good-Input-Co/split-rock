<p align="center">
  <img src="assets/readme/hero-dec.jpg" alt="The Helpers in Search: updates, health check, what changed and more" width="100%">
</p>

<h1><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/name-dark.png"><img src="assets/readme/name-light.png" alt="Split Rock" width="346"></picture></h1>

Helpers that look after a KDE Plasma computer, built for people leaving decades
of Windows. Each Helper does one job, in plain words, and changes nothing until
you tap its button. Core watches the computer quietly in the background and
points you to the Helper that fits when something needs a look.

<p>
  <a href="#install"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-install-dark.png"><img src="assets/readme/pill-install-light.png" alt="Install" width="88"></picture></a>
  <a href="#controls"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-controls-dark.png"><img src="assets/readme/pill-controls-light.png" alt="Controls" width="106"></picture></a>
  <a href="docs/README.md"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-docs-dark.png"><img src="assets/readme/pill-docs-light.png" alt="Docs" width="80"></picture></a>
  <a href="https://shuffleplasma.com"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/pill-shuffle-dark.png"><img src="assets/readme/pill-shuffle-light.png" alt="Shuffle for Plasma" width="189"></picture></a>
</p>

For Arch-based KDE Plasma 6, tested on CachyOS with Plasma 6.8.3. Free and open source.

## What you get

<table>
  <tr>
    <td width="50%" valign="top"><img src="assets/readme/features/update-1225.jpg" alt="The Update Helper listing six app updates, with a restore point first"><br><b>Update</b><br>Lists every update before it starts, then runs it with a restore point first.</td>
    <td width="50%" valign="top"><img src="assets/readme/features/space-1225.jpg" alt="Free up space naming crash reports, system logs and old app versions before clearing them"><br><b>Free up space</b><br>Names everything it would remove before it removes any of it. Tidy up Downloads moves old downloads to the Trash.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/readme/features/install-1225.jpg" alt="Install an app finding Stellarium"><br><b>Install or remove an app</b><br>Finds the app for what you need, or removes the one you name. Your apps lists what you added, biggest first.</td>
    <td width="50%" valign="top"><img src="assets/readme/features/health-1225.jpg" alt="Health check results: services, space, updates and restore points all fine"><br><b>Health check</b><br>Looks the computer over and says what is fine and what needs a look.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/readme/features/changed-1225.jpg" alt="What changed listing recent changes, each with Go back"><br><b>What changed</b><br>The last two weeks, with a way to undo a change or go back to before. Restore points have a Helper too, and Backup keeps your files on another drive.</td>
    <td width="50%" valign="top"><b>Core</b><br>A background program with no window. It notices when space runs low, updates have waited too long, a problem turns up, a Windows program lands in Downloads or a new device is plugged in, and says so without nagging.</td>
  </tr>
</table>

Each Helper opens in a window of its own, and the window closes with it.
Before it changes anything, it writes what it is about to change in your
notebook, an ordinary folder of notes, with how to undo it. How Core decides
when to speak is in [docs/CORE.md](docs/CORE.md).

<details>
<summary>What it never does</summary>

- Show you a terminal.
- Change anything without asking first.
- Hold your password. Anything that needs one uses the system's own prompt.
- Ask for money or card details.

</details>

## Controls

<table>
  <tr><th>Task</th><th>Touch</th><th>Keyboard</th></tr>
  <tr><td><b>Open a Helper</b></td><td>Tap it in Search</td><td>None yet</td></tr>
  <tr><td><b>Act on a Helper</b></td><td>Tap its button</td><td>None yet</td></tr>
  <tr><td><b>Undo a past change</b></td><td>Tap Undo beside a change on What changed, then Do it</td><td>None yet</td></tr>
  <tr><td><b>Scroll</b></td><td>Drag the Helper</td><td>None yet</td></tr>
  <tr><td><b>Close</b></td><td>Tap Close or Not now, or close the window</td><td>The window's own</td></tr>
</table>

Every input, with what you see happen, is in [docs/INPUT.md](docs/INPUT.md).

## Install

**Quick start** for Arch Linux or CachyOS with Plasma 6, in Konsole:

```bash
sudo pacman -Syu
git clone https://github.com/Good-Input-Co/split-rock.git
cd split-rock && ./install.sh
```

Then sign out and back in. Every step, explained, is below.

<details>
<summary>Step by step</summary>

These steps are for Arch Linux or CachyOS with KDE Plasma. The Helpers look
after an Arch-based system: updates and apps go through pacman and Flatpak,
and restore points through snapper where the disk supports them. Split Rock is
built on your computer from this page's code, so you type a few commands into
**Konsole**, Plasma's terminal. Open it from the application launcher.

### 1. What you need

Bring the computer up to date. If you just did this for another part of the
suite, skip it:

```bash
sudo pacman -Syu
```

Restart the computer only if that update installed a new `kwin`,
`plasma-workspace` or kernel (`linux`, or `linux-cachyos` on CachyOS): Split Rock is built against what is
installed, so that has to be what is running.

Then install what the build needs. Type your password when asked, and answer
`Y`:

```bash
sudo pacman -S --needed base-devel git cmake ninja python dbus bubblewrap noto-fonts qt6-base qt6-declarative qt6-svg llama-cpp
```

`llama-cpp` is the engine that runs Ask's model on this computer. Without it,
Ask can download the model but still can't answer.

If pacman says a package **is up to date -- skipping**, or **there is nothing
to do**, that is normal: it is already installed.

### 2. Download

This puts the code in a folder called `split-rock` in your home folder. Use
`git`, not GitHub's Download ZIP: the installer's checks read the download's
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

The installer checks the code, builds it and runs every test. Then it asks for your password in Konsole (nothing shows as you
type) to install the Helpers, Core, the guide and the tour for every account
on the computer. It ends with **Split Rock installed**.

### 4. Finish

Sign out and back in. Core, the part that watches the computer, starts by
itself from then on, with no window.

### 5. Check it worked

Open a Helper by its name. With [Tettegouche](https://github.com/Good-Input-Co/tettegouche)
installed, press `Meta` and type **Health check**. Without it, run this once
in Konsole:

```bash
split-rock --card health
```

Health check opens in a window of its own, looks the computer over and says
what is fine and what needs a look. It changes nothing. The other Helpers'
names are `update`, `space`, `install`, `uninstall`, `apps`, `changes` and
`restore`.

### Ask, on this computer

Ask answers questions about the computer in plain words, from Search's **Ask**
tab where Tettegouche is installed. It runs a language model on this computer,
so nothing you ask leaves it. The model is not part of the download above. The
first time you use Ask it offers to fetch the one that fits your computer:
**Qwen3.5 4B**, about 2.7 GB, or, where there is the memory and the graphics
chip for it, **Gemma 4 12B**, about 6.7 GB, or **Gemma 4 26B**, about 14.2 GB.
All are open models under the Apache 2.0 licence. Tap **Download** and it comes once, is checked against its known fingerprint, and is kept in
`~/.local/share/split-rock/models`. A download that stops carries on where it
left off. Until it is there, Ask still points you to the Helper that fits.

Good Input Mail can borrow the same model to look for good mail hiding in its trash,
when you ask in Shuffle's corner. That needs one small model more, **Qwen3 Embedding
0.6B**, 639 MB, also under Apache 2.0, and asks first. Nothing about your mail leaves
the computer.

If you'd rather not download it, tap **Codex only**: your questions then go to
OpenAI's Codex, online, on your own ChatGPT plan, and only when you tap **Ask
Codex**. To change your mind, open **Split Rock Settings** from the app
launcher and choose who answers.

### 6. Update

To get a newer Split Rock:

```bash
cd ~/split-rock
git pull
./install.sh
```

It removes what the earlier install placed first, and replaces Core if it is
running. A Helper's window already open keeps the old program until it closes.

### 7. Uninstall

```bash
cd ~/split-rock
./uninstall.sh
```

It asks for your password and ends with **Split Rock removed**. Your notebook,
Documents › Notebook, where each Helper wrote what it changed, stays. To
delete the download too, run `rm -rf ~/split-rock` after uninstalling.
Ask's model stays too; to free its 2.5 GB, run
`rm -rf ~/.local/share/split-rock/models`.

<details>
<summary>With Shuffle</summary>

Split Rock works on any KDE Plasma desktop. Its Helpers open from Core's
notices, and from Search where Tettegouche is installed, as it is in Shuffle.

</details>

</details>

## For developers

<details>
<summary>Working on Split Rock</summary>

Read [AGENTS.md](AGENTS.md) before working in this repository. The documentation
index is [docs/README.md](docs/README.md). Run `tests/verify.sh` before proposing a
change: it checks the public text and the guide, builds Split Rock and runs
every test.

`tools/run.sh space` builds Split Rock and opens Free up space from this checkout;
any other Helper's name works the same way: `update`, `tidy`, `install`,
`apps`, `health`, `changes` or `restore`.

</details>

## Part of Shuffle

Split Rock works on its own. Shuffle calls them the Helpers.
[Shuffle for Plasma](https://shuffleplasma.com) is a touch-first desktop with
the parts already set up to work together.

<p align="center">
<a href="https://github.com/Good-Input-Co/kadunce"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-kadunce-dark.png"><img src="assets/readme/dock-kadunce-light.png" alt="Kadunce" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/tettegouche"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-tettegouche-dark.png"><img src="assets/readme/dock-tettegouche-light.png" alt="Tettegouche" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/temperance"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-temperance-dark.png"><img src="assets/readme/dock-temperance-light.png" alt="Temperance" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/gooseberry"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-gooseberry-dark.png"><img src="assets/readme/dock-gooseberry-light.png" alt="Gooseberry" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/split-rock"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-split-rock-dark.png"><img src="assets/readme/dock-split-rock-light.png" alt="Split Rock" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/shuffle-keyboard"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-shuffle-keyboard-dark.png"><img src="assets/readme/dock-shuffle-keyboard-light.png" alt="Shuffle Keyboard" width="112"></picture></a> <a href="https://github.com/Good-Input-Co/output-browser"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/dock-output-dark.png"><img src="assets/readme/dock-output-light.png" alt="Output Browser" width="112"></picture></a>
</p>

## Help and bugs

Report a bug in this repository's [Issues](../../issues).

## License

Split Rock is licensed under GPL-2.0-or-later. See [LICENSE](LICENSE).

The project names and marks are not covered by that licence. See
[docs/TRADEMARKS.md](docs/TRADEMARKS.md).

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="assets/readme/good-input-white.png"><img src="assets/readme/good-input-ink.png" alt="Good Input" width="140"></picture><br><i>Good software starts with good input.</i></p>
