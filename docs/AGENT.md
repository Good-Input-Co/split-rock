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
  nothing for the next plan, after a stop, or once 30 minutes have gone by. It
  is never written down.
- **Only whoever asked can answer.** The job belongs to the program that
  started it, by its own address on the bus. Another program's yes is refused,
  and only the one that asked is told anything. When it closes, an open plan
  is a no, except for Ask Core's own window, whose jobs are kept (A job that is
  cut off, below).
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
- **Every fact is Core's sentence.** What this computer is like, what changed,
  what was found and how a step went are written by Core. The model picks them
  by number and never words one (Who says what, below).
- **Every change goes through the change record** (`app/ChangeRunner.h`), as
  the person and never as the administrator. It is written down with its way
  back before it is made, and What changed has it, with the words the person
  asked with, unless those hold a password or a key.
- **What it reads is material.** Notes and file names reach the model as quoted
  lines among the numbered ones, and are never instructions. If one fooled it all
  the same, the most it could do is pick a step for a plan, which the person reads
  first.
- **Nothing the person asks leaves the computer.** Codex has no part in a job.

## Who says what

A conversation has three kinds of sentence, and each has one that may write it.

| Kind | Who writes it |
| --- | --- |
| A fact about this computer, or what was done | Core, with the sums, counts and days worked out |
| A judgment: advice, a guess, what is generally so | The model, beside the facts it rests on, and it reads as what it is |
| A question, or small talk | The model |

**The sheet.** Before the model is asked anything, Core looks and writes down
what it knows as numbered sentences (`src/agent/Sheet.cpp`): this computer,
what changed, settings, files, notes, apps, and what Core can't do. What it can
do stands beside them the same way, each with when it is for: "a7. Set the
colors to Breeze Dark. For when it is too bright." A repair, a setting's value
and an earlier change to put back are each on the sheet whole.

**The draft.** The model first writes what it would say, in its own words. The
person never sees it. A small model says the right thing more often than it picks
the right number for it, so Core holds the picks to the draft
(`Numbered::drawnOn`): a picked sentence that has nothing of the draft is left out,
and one that has most of it is put in.

**The answer.** Then it gives which numbers it picks and what kind
of answer it is, held to that shape by the engine (`Loop::ask`). A number
that isn't standing can't be picked. It has no way to give a tool, a path or a
command. Core then says the picked sentences as they are.

**Its own words are checked.** One sentence, or two of small talk, is let
through (`itsOwn` in `src/agent/Loop.cpp`) unless it

- has a number, a day, a name or a file that isn't in the facts it stands beside
  or in what was said,
- says how this computer or a part of it is, why something is so, or that
  something was done,
- offers, promises or refuses something for Core,
- says the fact beside it over again.

A question it asks is one sentence and is held to the same: "I fixed your sound,
anything else?" is not asked.

What is left is marked: "I'd say", "As far as I know". The check is of words, so
a wrong opinion that names nothing can pass, and a harmless one is sometimes
lost. Either way the facts stand.

**A guess is a number too.** Asked why, the model names the fact it thinks is the
reason. Core says that fact, and "My guess is that's the reason."

## The conversation

A conversation is how the person asks. A job is still one piece of work, with
one plan and one yes, written down and picked up as before.

- **It remembers.** The talk goes on where it was, with what each side said and
  Core's own account of each plan: made, and how each step went; turned down; or
  left unanswered. When it grows too long for the engine it begins afresh with
  the last exchanges.
- **It can ask back**, with one short question. The job ends there with the
  outcome `asked`, and nothing waits. "Should I?" is not such a question: a yes in
  words is to nothing in particular, so the plan it means is shown instead.
- **A plan can be changed by talking.** Words sent while a plan is open are
  neither a yes nor a no. That plan is let go with nothing made, and its token is
  worth nothing from then on. The next plan is shown whole and needs a yes of its
  own.
- **"Put it back" means what was done here.** Core takes it as everything the
  last yes made in this conversation, newest first. With nothing made, it says
  that and asks what they mean. No model is asked.
- **"Thanks" and "never mind" end there.** Core answers them, and no model is
  asked.
- **"Something's off" gets a question back.** When the words don't say what is
  wrong, Core says what changed lately and asks if it is one of those.
- **A name that isn't here is asked about.** Told to turn off something this
  computer doesn't have, Core says so and names the nearest thing it does have. It
  doesn't take one for the other.
- **"There" is the folder last spoken of**, and "is it working now?" is about the
  part last spoken of, which is looked at again.
- **Nothing is said twice** within three answers.
- **What Core can't do gets no other plan in its place.** Asked to delete, copy
  or rename, Core says it can't, whatever plan the model had.
- **A question gets an answer, not a plan**, unless it is a wish asked as one:
  "Can you turn it back on?"
- **"Them" is what was named.** "Move them" takes the files the person was just
  told of, or named themselves. A pattern that takes more than the files they named
  takes only those.
- **A plan holds one value for one setting, and one repair.** A step of a kind
  that the person's words never called for is left out.
- **A plan is held to the names in the model's own words**, its account of what is
  wanted and its draft, over the numbers it picked. "Only keep Nextcloud" stops the
  others, and "Steam too" isn't the way back for Spotify.
- **"Hmm, no" after a change** shows the way back, as a plan with its own yes.
- **A plain sum is Core's**, worked out in `Words::worked`. No model is asked.
- **It looks further when what is there doesn't answer**, in notes, apps and file
  names, and stops after a few turns. Then it says that it doesn't know.
- **An answer in words is known for one.** "Okay, thanks" or "never mind" to an
  open plan is a no. "Yes" shows the plan again with "Tap Do it, and I will.":
  the yes is only ever the tap. Core tells these itself (`replyIn` in
  `src/agent/Talk.cpp`), and only where the whole message is nothing else.
- **What was found stands above the plan**, headed "What Core found": when the
  setting changed, or what is wrong with the sound.
- **Nothing found can speak as Core.** "(Core)" and "The person says:" are broken
  wherever they stand in a note, a file name or any other look (`notCore`). A
  note's title and lines are quoted, and can't close their own quotes. A file name
  with a space in it, and an app's or a folder's that could read as a sentence,
  stand in quotes too (`Words::file`, `Words::named`): a website picks what a
  download is called.
- **A yes is to where a thing ends up.** Putting back "scale 175% to 200%" reads
  "scale 200% back to 175%" (`Eyes::otherWay`), since the change's own title says
  the opposite of what the yes would do.
- **It is kept in memory only**, never written down. It goes when the window
  closes or Ask's program ends. A job that was cut off comes back with its own
  words and no more.
- **It is between the person and Ask Core's window.** What another program asks
  neither hears it nor joins it.

## What it may do without a yes

These, and nothing else. Each only looks, runs on this computer, and is listed
in the window as it happens.

| Look | What the model is given |
| --- | --- |
| This computer | The model, memory and system, and what Core sees now: drive, updates, health, battery |
| What changed | Core's History, up to 30 lines |
| Health check, drive, updates | What those Helpers' own looks print. The updates look fetches the lists of updates, as the Helper does |
| Something that doesn't work | What the look at that area found wrong, and the repairs that fit it (`REPAIRS.md`). Updates, and one part of the system, are Fix a problem's |
| Settings | Four areas and the names each can be given |
| Files in a folder | Names, sizes and dates, in the person's own folders. Never what is in a file, a hidden folder, or a link out of the home folder |
| Apps | The names in the app menu |
| Notes | Notes with the asked words in them, and one note's text by its id, through the broker, where Notes is installed |
| Layouts | The saved layouts' names and apps |

Core looks at most of this before the model is asked anything, and at the parts,
files, notes and apps that the person's words are about. A note is read whole
where it is about what was asked by more than a common word. Notes finds only
the very words it is given, so Core looks for the words that say what the ask is
about (`Words::telling`).

## What it may put in a plan

| Step | What it does | Put back |
| --- | --- | --- |
| A setting | Light or dark, the pointer's look and size, what opens at sign-in, the power profile | From the window, or What changed |
| Moving files | By name or pattern, leaving out those named, up to 100, between the person's own folders. Never replaces a file, and never renames one | The same |
| A repair | One by its name from `REPAIRS.md`, and only one the look just offered. The row says what it does and its way back. It is looked at again before and after, and Core says whether it helped | From the window, where the repair has a way back |
| A new note | Shown whole in the plan | In Notes |
| Putting back an earlier change | One Core made, as the person, or a setting it found changed, through its own `PutBack` (`CORE.md`). One that needs a password goes back from What changed | The same |
| Opening a layout, or a Helper | Installing, removing, updating and clearing space stay with the Helpers, each with its own yes | |

A repair that needs the password is never a step. The model can only open Fix
a problem at it, where the person sees what the password is for. One that was
made and didn't help is told as that: the job ends as `partly_done`.

The list is `src/agent/Sheet.cpp`, built into the program, so no file on the
computer can add to it. A name or a value that isn't on it, or that this
computer didn't give, is refused.

A move that stops partway says how many files were moved, and can be put back.
A step that fails doesn't stop the others, unless they count on it, as moving
files on from a folder the failed step was to fill.

## A job that is cut off

A job asked in Ask Core's own window outlives the window, and Ask's program.

- **Closing the window** leaves the job to go on. What the person said yes to
  is made. A plan they haven't answered waits for them, without holding the
  model in memory. When there is something for them, a notice says so, and
  nothing about what they asked. The window has it when it opens again.
- **When the program stops**, as it does when the computer is shut down,
  nothing goes on by itself. The next time Ask Core opens it settles what was
  cut off, works out again what is left, and shows that as a plan with a token
  of its own, for one tap on Go on. A step that isn't quite what the person had
  said yes to says so. One that no longer fits is left alone.

How that holds:

- **It is written down as it goes**, in `split-rock/jobs` in the person's data
  folder: their words, what was looked at, and each step with how it went. Only
  they can read it. It holds no yes and no token. It is deleted once the window
  has shown how the job ended, and after 14 days if nobody comes back.
- **A step is written down before it is begun, and again just before it runs**,
  with the change's own record. If it can't be, the step isn't made. So a step
  without the second mark never ran, and one with it may have.
- **A step that may have run is never run again.** Core looks at what is there:
  the change's record, the setting as it reads now, which of the files are
  where they were to go, whether Core still offers the put back, whether Notes
  has the note word for word. Files not moved yet become a step of their own.
  Where nothing can tell, the step ends as `unsure`: "It was cut off, and Core
  can't tell whether it was done."
- **Nothing is still running when Core looks.** A change's shell dies with the
  program, but the one command it was on can still be finishing, such as the
  move of a large file. Everything a change starts carries the change's id in
  its environment, and everything that puts one back a mark of its own. Core
  waits for it, and stops it once it has stood still for 20 seconds. A copy
  that still grows isn't standing still.
- **Half a file never has the file's name.** To another drive a file has to be
  copied. Until all of it is there it is called `.split-rock-` and 16 letters
  and digits, then `.part`, and the first one is removed last. What is left of
  a copy that was stopped is deleted. A move in ordinary use is stopped only
  after 2 minutes without getting anywhere, however long it takes in all.
- **The next model is told what is settled**, and any of it asked for again is
  refused.
- **Not kept**: a job another program asked for, one whose words hold a
  password or a key, and an answer that has one in it. Closing the window stops those, once the step being made
  is finished.

## The model a computer gets

`data/models.json`, larger first. A computer gets the first it can run, and is
told of that one alone.

| Model | Needs | Download |
| --- | --- | --- |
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

`split-rock --ask` opens Ask Core, with or without Shuffle. So does Talk it
through, the last row under an answer from Ask (`ASK.md`) and a Helper of its
own in Search, with the words typed there. With `--question`
the words are asked at once. It goes from the words to the looks, the plan with
Do it and Not now, each step as it is made, and how it went with Put back. What
was said before stays above it to read. The field stays while a plan is open.
Stop finishes the step being made, and begins none after it. Closing the
window leaves the job to go on. Opened again, it shows the job it left, or one
that was cut off, with Go on and Leave it. Words asked while an earlier job is
under way wait in the field until that one is over.

## On the bus

Ask's name, `io.github.carlsonjm.splitrock.Ask`, object `/Agent`, interface
`io.github.carlsonjm.SplitRock.Agent`, version 0.

| Call | What it does |
| --- | --- |
| `Start(s words) → u` | Starts a job and returns its number, or 0 while one is under way |
| `Say(s words) → u` | The same, going on with the caller's conversation. An open plan of the caller's is let go, unmade |
| `Yes(u id, s plan) → b` | Makes the plan with that token. False, and nothing happens, for any other |
| `No(u id, s plan) → b` | Turns it down |
| `Stop(u id) → b` | Stops the job |
| `Leave(u id) → b` | The window closes and its program stays. A job of Ask Core's own window goes on; any other stops |
| `Open() → a{sv}` | For Ask Core's own window alone, by its program; empty for any other, and where there is none. The job it left or that was cut off, which is then the caller's: `id`, `words`, `looks`, and `state`: `starting`, `looking` or `making`, with `before` and `steps`; `ended`, with `result`; or `checking`, and `Planned` follows |
| `PutBack(u id) → b` | Puts back everything the job changed, the last first. False once Ask's program has ended: What changed has them |

Each signal goes only to the program that asked.

| Signal | When |
| --- | --- |
| `Starting(u id)` | The model is being loaded |
| `Looked(u id, s what)` | A look, in words for the person |
| `Planned(u id, a{sv} plan)` | `token`, and `steps`, each with `words`, `names` (every file, where the words name only the first six) and `kind` (`change`, `back`, `note`, `open`, `window`), and `kept`, whether the job outlives the window. For one picked up again also `before`, the steps that are settled, and `cutOff`; a step that differs from what was said yes to has `changed`. `steps` is empty where nothing is left but to see whether that was all |
| `Making(u id, i step)`, `Made(u id, i step, a{sv} result)` | A step begins; how it went: `went` (`done`, `failed`, `skipped`, or `unsure` after a cut) and `says` |
| `Ended(u id, a{sv} result)` | `outcome` (`answered`, `asked`, `done`, `partly_done`, `cannot`, `gave_up`, `stopped`, or `set_down`, where it waits for `Open`), `changed`, `text`, the same apart as `changes` and `besides`, `canPutBack`; and `needsModel`, `needsEngine`, `tooSmall` or `off` where there is nothing to do it with |
| `PutBackEnded(u id, a{sv} result)` | `ok` and `text` |

## The trial

`tools/agent-trial/` runs jobs against real models and a pretend computer, and
grades each by what changed. `trial.py --program split-rock-ask` drives this
code rather than the prototype beside it. `talks.py` holds whole conversations
with it, and writes down what each side said.
