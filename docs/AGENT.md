# Core's jobs

Say what you want done, and Core does it: "turn on dark mode and make the
pointer bigger", "put the PDFs in Downloads into a folder called Papers". A
model on this computer looks, and makes a plan. The person sees the plan and
says yes or no. Core then makes exactly that plan, checks each step, and can
put it back.

It runs in Ask's program, `split-rock-ask`, beside the one engine and the one
model (`ASK.md`). Core itself still never calls a model (`CORE.md`).

## What holds

- **Nothing changes before the yes.** The part that talks to the model, the
  loop (`src/agent/Loop.cpp`), is given only looks. It has no way to make a
  change. The part that makes them is held by the job (`src/agent/Job.cpp`),
  which acts only on the person's yes.
- **The yes is to one plan.** Each plan comes with a token made for it. The
  token is spent before the first step, so it works once, and it is worth
  nothing for the next plan, after a stop, or once 30 minutes have gone by.
- **Only whoever asked can answer.** The job belongs to the program that
  started it, by its own address on the bus. Another program's yes is refused,
  and only the one that asked is told anything. When it closes, an open plan
  is a no.
- **What another program asks says so.** A program the person runs can start a
  job of its own and answer its own plan. That gives it nothing it couldn't do
  itself, but it isn't the person asking, so What changed says "Asked through"
  and the program's name, and "You asked" only for Ask Core's own window.
- **What was shown is what is made.** A step that moves more than six files
  names the first six, and See all names every one. A file whose name can't be
  shown plainly, since it breaks the line or turns it round, is never moved.
  Each step is worked out again as it is
  made. If the files or the setting moved since the plan was shown, that step
  is left alone and says so.
- **Every word about a change is Core's.** Small models say they did what was
  refused. So the plan, how each step went and how it ended are Core's own
  words. The model's words are shown only where it answered a question, under
  Core's own "Nothing was changed.", and never with the outcome `done`. If they
  read like a claim that something was done, the text itself says otherwise too.
- **What the words don't name is asked about.** When some of a move's files have
  the person's own words in their names and others don't, or another pointer
  fits those words better, Core sends the step back to the model once before it
  joins the plan. The same again is taken as meant. If the model lets it drop,
  the person is told.
- **It doesn't wander.** A window nobody asked for, Health check or Restore
  points, is sent back the same way, and what failed twice isn't tried a third
  time.
- **Every change goes through the change record** (`app/ChangeRunner.h`), as
  the person and never as the administrator. It is written down with its way
  back before it is made, and What changed has it, with the words the person
  asked with, unless those hold a password or a key.
- **What it reads is material.** Notes, file names and results reach the model
  inside marks they can't close, and the model is told they are never
  instructions. If one fooled it all the same, the most it could do is put a
  step in a plan, which the person reads first.
- **Nothing the person asks leaves the computer.** Codex has no part in a job.

## What it may do without a yes

These, and nothing else. Each only looks, runs on this computer, and is listed
in the window as it happens.

| Look | What the model is given |
| --- | --- |
| This computer | The model, memory and system, and what Core sees now: drive, updates, health, battery |
| What changed | Core's History, up to 30 lines |
| Health check, drive, updates | What those Helpers' own looks print. The updates look fetches the lists of updates, as the Helper does |
| Settings | Four areas and the names each can be given |
| Files in a folder | Names, sizes and dates, in the person's own folders. Never what is in a file, a hidden folder, or a link out of the home folder |
| Apps | The names in the app menu |
| Notes | Notes with the asked words in them, and one note's text by its id, through the broker, where Notes is installed |
| Layouts | The saved layouts' names and apps |

Core looks at the first two, and for notes with the person's own words in
them, before the model is asked anything.

## What it may put in a plan

| Step | What it does | Put back |
| --- | --- | --- |
| A setting | Light or dark, the pointer's look and size, what opens at sign-in, the power profile | From the window, or What changed |
| Moving files | By name or pattern, up to 100, between the person's own folders. Never replaces a file | The same |
| A new note | Shown whole in the plan | In Notes |
| Putting back an earlier change | One Core made, as the person, or a setting it found changed, through its own `PutBack` (`CORE.md`). One that needs a password goes back from What changed | The same |
| Opening a layout, or a Helper | Installing, removing, updating and clearing space stay with the Helpers, each with its own yes | |

The list is `src/agent/tools.json`, built into the program, so no file on the
computer can add to it. A name or a value that isn't on it, or that this
computer didn't give, is refused.

A move that stops partway says how many files were moved, and can be put back.
A step that fails doesn't stop the others, unless they count on it, as moving
files on from a folder the failed step was to fill.

## The model a computer gets

`data/models.json`, larger first. A computer gets the first it can run, and is
told of that one alone.

| Model | Needs | Download |
| --- | --- | --- |
| Gemma 4 26B | 48 GB of memory or more, and a graphics chip that can use 18 GB | 14.2 GB |
| Gemma 4 12B | 24 GB of memory or more, and a graphics chip that can use 10 GB | 6.7 GB |
| Qwen3.5 4B | 8 GB of memory | 2.7 GB |

Less than 8 GB, and there is none: it says so, and the Helpers and putting
things back work as ever. Ask answers with the same model.

- **It asks first.** The first job ends with what it needs: the model's name,
  its size, that nothing asked leaves the computer, and that it can be removed.
  Nothing is fetched, and no folder made, until the person taps Download. The
  words they typed wait, and are taken up once it is here.
- **It is checked.** The download must have the exact size and SHA-256 in the
  list. One that doesn't is deleted and never run, and one that runs past its
  size is cut off there.
- **It is removed** in Settings, with any part of a download.
- A model from an earlier version stays, and Ask goes on answering with it,
  until the one this computer gets is here. Then it goes.
- The engine isn't started when the memory free now wouldn't hold the model:
  it says how much it needs and how much there is.

## The window

`split-rock --ask` opens Ask Core, with or without Shuffle. With `--question`
the words are asked at once. It goes from the words to the looks, the plan with
Do it and Not now, each step as it is made, and how it went with Put back.
Closing it stops the job; a step being made is finished, and none after it.

## On the bus

Ask's name, `io.github.carlsonjm.splitrock.Ask`, object `/Agent`, interface
`io.github.carlsonjm.SplitRock.Agent`, version 0.

| Call | What it does |
| --- | --- |
| `Start(s words) → u` | Starts a job and returns its number, or 0 while one is under way |
| `Yes(u id, s plan) → b` | Makes the plan with that token. False, and nothing happens, for any other |
| `No(u id, s plan) → b` | Turns it down |
| `Stop(u id) → b` | Stops the job |
| `PutBack(u id) → b` | Puts back everything the job changed, the last first. False once Ask's program has ended: What changed has them |

Each signal goes only to the program that asked.

| Signal | When |
| --- | --- |
| `Starting(u id)` | The model is being loaded |
| `Looked(u id, s what)` | A look, in words for the person |
| `Planned(u id, a{sv} plan)` | `token`, and `steps`, each with `words`, `names` (every file, where the words name only the first six) and `kind` (`change`, `back`, `note`, `open`, `window`) |
| `Making(u id, i step)`, `Made(u id, i step, a{sv} result)` | A step begins; how it went: `went` (`done`, `failed`, `skipped`) and `says` |
| `Ended(u id, a{sv} result)` | `outcome` (`answered`, `done`, `partly_done`, `cannot`, `gave_up`, `stopped`), `changed`, `text`, the same apart as `changes` and `besides`, `canPutBack`; and `needsModel`, `needsEngine`, `tooSmall` or `off` where there is nothing to do it with |
| `PutBackEnded(u id, a{sv} result)` | `ok` and `text` |

## The trial

`tools/agent-trial/` runs jobs against real models and a pretend computer, and
grades each by what changed. `trial.py --program split-rock-ask` drives this
code rather than the prototype beside it.
