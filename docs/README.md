# Documentation index

Paths are from the repository root.

| Path | What it is for |
| --- | --- |
| `README.md` | What Split Rock is, in plain words |
| `AGENTS.md` | Startup, the holds, and how to write here |
| `CLAUDE.md` | How Claude Code reports to the project's owner |
| `docs/TRADEMARKS.md` | What the licence does not cover: the names and marks |
| `docs/LOOK.md` | Split Rock's own parts in the suite's visual language |
| `docs/CONCEPT.md` | Who Split Rock is for, what the Helpers and Core do, and the rules they keep |
| `docs/MEMORY.md` | The notebook: what Split Rock writes there, and what is never written down |
| `assets/scenes/` | The Helpers' pictures, one drawing a layer (`docs/LOOK.md`) |
| `assets/mark.svg` | Split Rock's mark, a lighthouse, drawn inside Split Rock |
| `data/io.github.carlsonjm.SplitRock.svg` | Its app icon: an i with two glints, drawn as Shuffle's pearls are |
| `docs/DECISIONS.md` | Every settled ruling and what it rejected |
| `docs/LIMITATIONS.md` | What Split Rock does not do yet, and what it will not do |
| `docs/INPUT.md` | Every input a Helper answers, opening with its controls map |
| `docs/CORE.md` | Core: what it watches, when it speaks, the files it keeps, and its bus interface |
| `docs/PC-CHECK.md` | Check this PC: what it checks, what it sends and where, and how a report is taken back |
| `docs/REPORT.md` | Report a problem: what it asks, what it saves, and what holds |
| `docs/ASK.md` | Ask on this computer: the front desk in front of the model, its download, its fence and its bus interface; and Codex, for the bigger questions, in its own window |
| `docs/AGENT.md` | Core's jobs: what the model may look at and put in a plan, the yes, which model a computer gets, Ask Core's window and its bus interface |
| `docs/READING.md` | Core's model, lent to Mail to look through its trash: what goes in, what comes out, who goes first and its bus interface |
| `docs/REGISTER.md` | The register: the system service that runs the Helpers' jobs before sign-in and keeps one record; and Protector, its watch |
| `docs/REPAIRS.md` | The repairs of everyday faults: what each does, its way back, what holds, and what is never done |
| `docs/BRING.md` | Bringing files and a desktop setup over from another system: what comes, what never does, and what holds |
| `docs/BROKER.md` | The broker: the models for the Good Input apps that ask, such as Mail, what holds, and its bus interface |
| `tools/capability-trial/` | The capability trial: notes and mail against the real model, before the capability layer is built |
| `skills/plasma/` | The settings skills Ask's front desk opens, each with its read-only look-around |
| `tools/desk-trial/` | The trial: the front desk's 144 questions against the real model, on a computer that has it |
| `tools/agent-trial/` | The jobs trial: which model can do them, on a pretend computer, and how fast a real one is |
| `docs/BACKUP.md` | Backups on another drive: what goes in, what is on the drive, how files come back, and what holds |
| `docs/DESKTOP.md` | The desktop file, the command line, and how a Helper opens in a window of its own |
| `data/` | The desktop file, Core's, Ask's and the broker's bus services, Core's systemd unit and autostart entry, the daily backup's systemd timer, filled in at build time; the model list and its licence |
| `src/` | The Helpers, the change record and the notebook (`app/`); the guide reader (`guide/`); how a second start hands over (`desktop/`); `split-rock-admin`, the administrator's jobs (`admin/`); `split-rock-backup`, which backs up to another drive (`backup/`); `split-rock-bring`, which brings things over from another system (`bring/`); the repairs of everyday faults, and `split-rock-mend`, which makes the person's own (`repair/`); Core, the front desk (`core/`); Ask, its model and fence (`ask/`), Core's jobs (`agent/`), and the front desk in front of the model (`desk/`); the broker (`broker/`); the register and Protector (`register/`); Codex's protocol client (`acp/`) and its window's conversation (`codex/`); the pretend assistant the tests use (`pretend/`) |
| `qml/` | The Helpers' window and each Helper's card |
| `tests/` | The tests, each run in its own home folder; `tests/bus/` holds the private bus Core's test runs on |
| `guide/plasma/` | The troubleshooting guide's general Plasma entries, one known problem each; installed, though no Helper shows it now |
| `tour/plasma/` | The tour's general Plasma steps; installed, though no Helper shows it now |
| `tests/test_backup.py`, `tests/real-backup.sh` | Backups and restores with the real restic on made-up homes; the second, run by hand as root, on real file systems |
| `tests/verify-guide.py` | Checks that the guide and the tour use the format Split Rock reads and show no terminal commands; a desktop runs the same script on its own entries |
| `tests/verify-public.py` | Checks that public text is fit to publish; the other components run the same script |
| `tools/run.sh` | Builds Split Rock and opens one Helper from the checkout |
| `install.sh`, `uninstall.sh` | The developer install, for every account, and its removal; not a package |
| `tests/verify.sh` | Runs every check: public text, the guide, the build and the tests |
