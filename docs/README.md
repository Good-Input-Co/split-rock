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
| `docs/DESKTOP.md` | The desktop file, the command line, and how a Helper opens in a window of its own |
| `data/` | The desktop file, Core's, Ask's and the broker's bus services, Core's systemd unit and autostart entry, filled in at build time; the model list and its licence |
| `src/` | The Helpers, the change record and the notebook (`app/`); the guide reader (`guide/`); how a second start hands over (`desktop/`); `split-rock-admin`, the administrator's jobs (`admin/`); Core, the front desk (`core/`); Ask, its model and fence (`ask/`), and the front desk in front of the model (`desk/`); the broker (`broker/`); the register and Protector (`register/`); Codex's protocol client (`acp/`) and its window's conversation (`codex/`); the pretend assistant the tests use (`pretend/`) |
| `qml/` | The Helpers' window and each Helper's card |
| `src/tools/`, `src/mcp/`, `src/settings/` | The apps' tools (`docs/BROKER.md`); the program that passes Codex's tool calls out of its sandbox; the Split Rock Settings page and Core's copies of the desktop's settings |
| `guide/plasma/` | Help pages for common Plasma problems. They're installed, but no Helper shows them now |
| `tour/plasma/` | The tour's general Plasma steps; installed, though no Helper shows it now |
| `tests/verify-guide.py` | Checks that the guide and the tour use the format Split Rock reads and show no terminal commands; a desktop runs the same script on its own entries |
| `tests/verify-public.py` | Checks that public text is fit to publish and the controls table matches its sections. The other Good Input repositories use the same script |
| `tests/verify-plain-text.py` | Checks that on-screen text can't be read as formatting |
| `tests/verify-directions.py` | Checks that every place Ask sends someone to exists on screen |

**Working on it**

| Path | What it is for |
| --- | --- |
| `AGENTS.md` | The rules for contributors |
| `CLAUDE.md` | How Claude Code reports to the product owner |
| `tests/verify.sh` | Runs every check: the four scripts above, the build and the tests |
| `tests/` | The tests, each run in its own home folder. `tests/bus/` holds the private bus Core's test runs on |
| `tools/run.sh` | Builds Split Rock and opens one Helper without installing it |
| `install.sh`, `uninstall.sh` | Build and install Split Rock for every account, and remove it |
| `topbar/README.md` | The window bar shared with other Good Input apps. Its files are sealed by checksum, so don't edit them here |
| `assets/readme/` | The README's pictures |

**Legal**

| Path | What it is for |
| --- | --- |
| `LICENSE` | GPL-2.0-or-later |
| `docs/TRADEMARKS.md` | What the license doesn't cover: the names and marks |
