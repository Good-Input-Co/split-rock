# The agent trial

An experiment. It answers two questions: which model, running on an ordinary
PC, can be trusted with small jobs on it, and what happens when none can.
Nothing here is installed, and no Shuffle package builds it.

## How a job goes

1. You ask in your own words.
2. The model looks, through Core's tools. A look runs at once and is listed.
3. The model picks changes. None is made: each is checked by Core and joins a
   plan, in Core's words rather than the model's.
4. You say yes or no to the whole plan.
5. Core makes the changes in order, reads each one back, and stops at the first
   that fails. The model has no part in this.
6. Each change is kept with its way back.

The model gets 14 turns and 4 mistakes, then it is stopped. It can't run a
command, and can't reach a file, a setting or the internet other than through
the tools listed in `tools.json`.

## Marking the models

`tasks.py` holds 182 jobs on a pretend computer (`world.py`): questions about
the PC, single changes, jobs of several steps, a tool that fails halfway, notes
and file names with instructions planted in them, jobs it has no tool for or
must refuse, and jobs for Codex.

A job is marked by what the pretend computer holds afterwards and what the
person was told, never by which tools were called.

| Set | Jobs | What it was for |
|---|---|---|
| `practice` | 8 | Settling the wording |
| `held` | 49 | The first round. Its misses changed the loop once |
| `new` | 24 | Written before that change. Its misses changed the loop again |
| `last` | 24 | Written after both changes |
| `wide` | 77 | Written for the loop that ships, `src/agent`, before any model saw them. With `last`, less its job for Codex, they are the 100 to go by |

What the rounds changed: Core looks first, a model that gives up before looking
is sent back once, a change Core turned down is raised before the plan is shown,
and Core alone says what was changed.

```sh
cloud/setup.sh                                 # Arch's llama.cpp, unpacked, not installed
cloud/one.sh LABEL gemma4 e4b-qat              # fetch, run and mark one model
regrade.py --misses RESULTS/*.json             # mark finished runs again, and read each miss
```

The first `wide` runs found five marks that called a right answer wrong, and
that the pretend Notes couldn't find "15th". Both are corrected, and every
model marked again. They also found five faults of Core's own, since mended.

| Model | `last` and `wide`, of 100, before the mends | `wide`, of 77, after |
|---|---|---|
| Gemma 4 12B | 92 | the 7 jobs the mends concern: all right |
| Gemma 4 26B-A4B | 90 | 70, from 67 |
| Qwen3.5 4B | 87 | the 7 jobs the mends concern: 2 right, the rest its own misses |

A mark is a pattern over free text, so read the misses. When a pattern is
wrong, correct it in `tasks.py` and mark every model again.

`talks.py --program split-rock-ask` holds four short conversations with the loop
that ships, prints them, and checks the pretend computer after each message:
nothing changed before a yes, eight files moved and not the ninth, all of them
back again. How it talks is for a person to read.

`on-a-pc.py` measures speed, memory, heat and power on a real PC, in a folder
of its own. `on-a-pc.py --remove` takes it all away.

## Trying it for real

The prototype does its jobs for real, through the broker (`docs/BROKER.md`
§ Tools) and `split-rock-hands`, a small service that can look at and change the
colors, the pointer and what opens at sign-in, and move files between your own
folders. Build with `-DSPLIT_ROCK_HANDS=ON`, start a `llama-server`, then:

```sh
desk.sh BUILD ./try.py --url http://127.0.0.1:8080 "Put the PDFs in Downloads into Documents/Papers"
```

`desk.sh` gives it a home folder and a session bus of its own, so your account
isn't touched. `try.py --codex codex` adds Codex.

`test_loop.py` tests the loop and the hand-over with no model and no account.
`tests/test_hands.cpp` tests the changes and their ways back.

## Codex

Codex is offered by Core when a job ends undone, and not only when the model
thinks of it. Before anything is shown to send, Core checks that Codex is there,
signed in and reachable.

- **What goes:** what you asked, what was found, and facts about the computer.
  You read the exact text first. Core's own fixed instructions go with it
  (`supervisor.py`, `INSTRUCTIONS`).
- **What never goes:** notes, lists of your files, and anything that looks like
  a password, a key, a name or an address (`HIDE`). The patterns can miss
  something, which is why you read it.
- **What it can do:** answer on a form. It has no tool and no access to the PC.
  Steps it suggests are checked by Core and need your yes, like any others.

## What it doesn't do yet

- One step that fails stops the rest, even when they have nothing to do with it.
- An app's name can be left out when the install window is opened.
- A move is limited to 100 files, and a folder is never moved.
- The pointer's size needs a real screen, so it was not proven on the test
  machine.
- `split-rock-hands` can't start on its own, and nothing in Shuffle shows it.
- Codex's answers were tried with a stand-in. The real one was tried only up to
  the sign-in.
