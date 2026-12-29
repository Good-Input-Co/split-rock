# Documentation index

Paths are from the repository root.

**Using it**

| Path | What it is for |
| --- | --- |
| `README.md` | What Split Rock is, and how to install it |
| `docs/INPUT.md` | Every tap and key a Helper takes, and what each one does |
| `docs/LIMITATIONS.md` | What Split Rock doesn't do yet, and what it won't do |

**Understanding it**

| Path | What it is for |
| --- | --- |
| `docs/CONCEPT.md` | Who Split Rock is for, its parts, and the rules it keeps |
| `docs/DECISIONS.md` | Why it works the way it does, and what we decided against |
| `docs/LOOK.md` | How its windows look |
| `docs/MEMORY.md` | The notebook: what Split Rock writes there, and what is never written down |
| `assets/scenes/` | The Helpers' pictures, one file for each room (`docs/LOOK.md`) |
| `scene/` | The lake the pictures look out on, shared with other Good Input apps. Its files are sealed by checksum, so follow `scene/README.md` to change them |
| `assets/mark.svg` | Split Rock's mark, a lighthouse, drawn inside Split Rock |
| `data/io.github.carlsonjm.SplitRock.svg` | Its app icon: an i with two glints |

**How each part works**

| Path | What it is for |
| --- | --- |
| `docs/CORE.md` | Core: what it watches, when it speaks, the files it keeps, and its bus interface |
| `docs/ASK.md` | Ask on this computer: the front desk in front of the model, its download, its fence and its bus interface; and Codex, for the bigger questions, in its own window |
| `docs/REGISTER.md` | The register: the system service that runs the Helpers' jobs before sign-in and keeps one record; and Protector, its watch |
| `docs/BROKER.md` | The broker: the models for the Good Input apps that ask, such as Mail, what holds, and its bus interface |
| `tools/capability-trial/README.md` | A trial of whether the model can use an app's tools, on made-up notes and mail |
| `skills/plasma/` | The settings changes Ask can offer. Each page tells the model how to look, change, undo and check |
| `tools/desk-trial/` | The trial: the front desk's 144 questions against the real model, on a computer that has it |
| `docs/REPAIRS.md` | Fix a problem: each repair, how to undo it, and what it never does |
| `docs/BACKUP.md` | Backup: what goes in, what is on the drive, how files come back, and what you can count on |
| `docs/BRING.md` | Bring your things: what comes over from another system, what never does, and how it's kept safe |
| `docs/PC-CHECK.md` | Check this PC: what it checks, what it sends and where, and how to take a report back |
| `docs/REPORT.md` | Report a problem: what it asks, what it saves, and its rules |
| `docs/DESKTOP.md` | The desktop file, the command line, and how a Helper opens in a window of its own |
| `data/` | The desktop file, Core's, Ask's and the broker's bus services, Core's systemd unit and autostart entry, the daily backup's systemd timer, filled in at build time; the model list and its licence |
| `src/` | The code, one folder for each part ([below](#folders-in-src)) |
| `qml/` | The Helpers' window and each Helper's card |
| `guide/plasma/` | Help pages for common Plasma problems. They're installed, but no Helper shows them now |
| `tour/plasma/` | The tour's general Plasma steps; installed, though no Helper shows it now |
| `tests/verify-guide.py` | Checks that the guide and the tour use the format Split Rock reads and show no terminal commands; a desktop runs the same script on its own entries |
| `tests/verify-public.py` | Checks that public text is fit to publish and the controls table matches its sections. The other Good Input repositories use the same script |
| `tests/verify-plain-text.py` | Checks that on-screen text can't be read as formatting |
| `tests/verify-mouse.py` | Checks that no mouse wheel or drag is handled for a mouse alone, because Wayland often reports one as a touchpad |
| `tests/verify-directions.py` | Checks that every place Ask sends someone to exists on screen |

#### Folders in `src/`

| Folder | What it holds |
| --- | --- |
| `app/` | The Helpers, the change record and the notebook |
| `guide/` | The guide reader |
| `desktop/` | How a second start hands over to the first |
| `admin/` | `split-rock-admin`, the administrator's jobs |
| `backup/` | `split-rock-backup`, which backs up to another drive |
| `bring/` | `split-rock-bring`, which brings things over from another system |
| `repair/` | Fix a problem's repairs, and `split-rock-mend`, which makes the ones that need no password |
| `core/` | Core |
| `ask/`, `desk/` | Ask, its model and the fence it runs in; and the front desk that answers before the model |
| `broker/`, `tools/` | The broker and the apps' tools (`docs/BROKER.md`) |
| `register/` | The register and Protector |
| `acp/`, `codex/`, `mcp/` | The client for Codex's protocol, its window's conversation, and the program that passes its tool calls out of its sandbox |
| `settings/` | The Split Rock Settings page and Core's copies of the desktop's settings |
| `pretend/` | The pretend assistant the tests use |

**Working on it**

| Path | What it is for |
| --- | --- |
| `AGENTS.md` | The rules for contributors |
| `CLAUDE.md` | How Claude Code reports to the product owner |
| `tests/verify.sh` | Runs every check: the five scripts above, the build and the tests |
| `tests/` | The tests, each run in its own home folder. `tests/bus/` holds the private bus Core's test runs on |
| `tests/test_backup.py`, `tests/real-backup.sh` | Back up and bring files back with the real restic (`docs/BACKUP.md` § Testing it). Run the second by hand, as root |
| `tools/run.sh` | Builds Split Rock and opens one Helper without installing it |
| `install.sh`, `uninstall.sh` | Build and install Split Rock for every account, and remove it |
| `topbar/README.md` | The window bar shared with other Good Input apps. Its files are sealed by checksum, so don't edit them here |
| `assets/readme/` | The README's pictures |

**Legal**

| Path | What it is for |
| --- | --- |
| `LICENSE` | GPL-2.0-or-later |
| `docs/TRADEMARKS.md` | What the license doesn't cover: the names and marks |
