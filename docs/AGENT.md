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
- **Every word about a change is Core's.** Small models say they did what was
  refused. So the plan, how each step went and how it ended are Core's own
  words. The model's words are shown only where it answered a question, under
  Core's own "Nothing was changed.", and never with the outcome `done`. If they
  read like a claim that something was done, the text itself says otherwise too.
  After a change the words are Core's too, but for a little small talk (The
  conversation, below). Where something couldn't be done it
  says so in a line of its own, and the job ends as `partly_done`, never `done`.
  The model's words follow only in two cases: a sentence that says something
  couldn't be done and nothing else, and an answer where the person asked a
  question, which starts "To your question:". Any sentence with a word for what
  happened is left out. A true one is lost with it now and then, and Core's
  account stands. A reply with nothing in it is no answer, and is asked for
  again.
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

## The conversation

A conversation is how the person asks. A job is still one piece of work, with
one plan and one yes, written down and picked up as before.

- **It remembers.** The model gets the last 8 exchanges in this window with the
  new words, so "it", "that one" and "actually, go ahead" mean something. With
  each comes Core's own account of its plan: made, and how each step went;
  turned down; or left unanswered. The model never has to recall what was done.
- **It can ask back.** Where a wrong guess would matter it looks, then asks one
  short question (`ask_person`). The job ends there with the outcome `asked`,
  and nothing waits. The answer starts the next job, with the question in mind.
  "Should I?" is not such a question, nor is "I can put that back": a yes in
  words is to nothing in particular, so it is sent back once to become a plan.
  Where the offer names one change in the history that can be put back, Core
  makes the plan itself. Where none comes of it, the person gets those first
  words.
- **It doesn't go in circles.** The same look twice in a job is turned down,
  with what to do instead, until something has been changed. Asked for a third
  time, that look is no longer among the model's tools for the rest of the job. What changed is read
  first only where the words are about a change, and notes only where a note
  could answer. A setting Core
  has no such name for, but What changed does, is answered with the change to
  put back.
- **A plan can be changed by talking.** Words sent while a plan is open are
  neither a yes nor a no. That plan is let go with nothing made, and its token
  is worth nothing from then on. The next plan is shown whole and needs a yes of
  its own. "Not the invoice" to a plan that moves files is the same plan without
  it, which Core makes itself, with no wait for a model. A move that still takes
  a file the person said to leave never reaches a plan. Nor does one
  of another kind, where they said "just the PDFs". The very plan they talked
  past goes back to the model once.
- **It hears what a few words are for.** "Mom" and "dog" are enough to find a
  note. "Bigger" is about size, so it never changes the colors. "Open my editing
  stuff" is looked for among the layouts first. "Since last night, I think" said
  to a plan only says when, so that plan is shown again. A file they name
  is found by Core before the model is asked (`files_named`, in the person's own
  folders, by the words in its name), so "Put my lease with my other papers"
  moves the lease. "The zoom thing, get rid of that" gets where that file is,
  since Core deletes nothing, and "When did I last change it?" its date.
  One file asked to go "with my other papers" gets no new folder deep inside
  another.
- **A vague trouble is asked about too.** "My desktop's been weird since
  yesterday", where more than one thing changed, gets what changed and when, and
  "Could it be one of these, or is it something else?" (`whichOfThese`). What
  they have read above one plan isn't said again above the next.
- **What it offers can be tapped.** "I can install it for you" is sent back, and
  the plan that opens Install an app comes instead. It never asks the person who
  removed or changed a thing, since that is what they came to ask. "Can
  the pointer be black?" is the one theme whose maker says so, which Core picks
  (`byItsLook`). The day in "yesterday at 19:30" is set right from What changed
  (`onItsDay`).
- **A question gets an answer.** Later in a conversation, "What's still in
  there?" or "Does dark save battery?" can add no change. "In there" is the
  folder or the settings last spoken of, which Core looks at again. Where nothing
  shows the answer, such as why something changed, the model is told to say it
  doesn't know.
- **A vague ask is asked about.** "Clean up my downloads" doesn't say what for.
  Core looks in the folder, and no change can be added until the model has asked
  whether they want it tidier or need the space. "I need the space" leads to Free
  up space, never to a window that only moves files. What a folder takes in all
  is added up by Core, and "I need that one" gets what else there is big,
  from Core too. An offer to delete a file is sent back: nothing here
  deletes one.
- **Nothing is said to be done that isn't.** Where the model says so with nothing
  made, the claim never reaches the person. If they had talked past a plan,
  "It's all too big" over one that makes it smaller, that plan stands before them
  again, and the yes is still theirs. A setting's name or value that the model
  gets wrong, where the person's own words fit just one, Core puts right, and the
  plan shows what it would do.
- **What Core can work out, it doesn't ask a model.** "I can't hear anything" is
  looked at first, and the likeliest repair stands as Core's own plan under what
  was found; one that wants the password never does. "And the printer?" after it
  is looked at too. A slow start is answered with what opens at sign-in and the
  question which of it they could do without. "How much battery have I got?" is read
  off, with how long it lasts at what is being used now. So are "What's
  still in there?" and "What's the biggest thing in there?" of a folder. "Did anything else
  change?" is read from the history. Photos, music and videos have their
  own folders, so no one is asked where the others are.
- **What stands above a yes was seen.** A line the model puts over a plan stays
  only where it has a figure in it, every one of them was shown to it, and it is
  not the person's own words back. "The fan is at full speed" goes.
- **An answer fits its question.** Half of what a note's sentence says is sent
  back for the other half, and a list of choices for one short question. The last answer said over again is sent back
  once, an answer put where a plan belongs is taken for one, and "our ferry" is
  "your ferry" when Core says it. What nothing on the computer says is only what a
  model remembers, so "Will I still get game updates?" gets "Yes, I think you will"
  and no reasons. A note leaves out what the person asked on the
  way to it: "Remind me to pack a coat too" is "Pack a coat".
- **An answer in words is known for one.** "Okay, thanks" or "never mind" to an
  open plan is a no. "Yes" shows the plan again with "Tap Do it, and I will.":
  the yes is only ever the tap. Core tells these itself (`replyIn` in
  `src/agent/Talk.cpp`), and only where the whole message is nothing else.
  Thanks with no plan open is answered by Core too, and wakes no model.
- **Core does what small models get wrong.** How long it is from a time the
  person says to one in the note it read is worked out for it. Where they answer
  how long the way takes, the sum is the whole answer, so Core says it. "Here's the
  plan" with none to show, a window that no yes opened, or the person's own
  question said back to them, is sent back. Where several notes match, it stays
  with the one being talked about. A plan
  holds one repair, a question they have just answered isn't asked again, and
  what was just put back isn't moved again without a second thought.
- **What was found stands above the plan**, in up to three sentences of the
  model's, headed "What Ask makes of it": "The biggest is lake-photos.zip, 2 GB.
  I can't tell if you still need it." A sentence that says something is done,
  what a yes will do, how safe it is or where to tap is left out, and so is one
  that presses, says who asked for it, or holds a link, an address or a number to
  call: a note could have put it there. The rows beneath, "What Core would do",
  are Core's.
- **Nothing found can speak as Core.** Core speaks to the model as "(Core)", so
  that is broken wherever it stands in a note, a file name or any other look
  (`notCore`).
- **A yes is to where a thing ends up.** Putting back "scale 175% to 200%" reads
  "scale 200% back to 175%" (`Eyes::otherWay`), since the change's own title says
  the opposite of what the yes would do. Above it stands when it changed.
- **What was made stays Core's to say**, in a sentence: "8 files are in
  Documents/Papers now." (`so` in a step's hold). Beside a plan that was made in full the
  model may add up to two short sentences, such as "There you go. Better?".
  Every word in them has to be small talk from a short list, or already in
  Core's own lines. Anything else is left out.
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

Core looks at the first two, and for notes with the person's own words in
them, before the model is asked anything. A note that is about what was asked,
by more than a common word, is read whole. Notes finds only the very words it
is given, so Core looks for the whole question and then for the words that say
what it is about (`tellingWords`). Further on in
a conversation what it saw of the computer stands ahead of all that was said,
so that "put all that in a note" isn't the computer.

## What it may put in a plan

| Step | What it does | Put back |
| --- | --- | --- |
| A setting | Light or dark, the pointer's look and size, what opens at sign-in, the power profile | From the window, or What changed |
| Moving files | By name or pattern, leaving out those named, up to 100, between the person's own folders. Never replaces a file, and never renames one | The same |
| A repair | One by its name from `REPAIRS.md`, and only one the look just offered. The row says what it does and its way back. It is looked at again before and after, and Core says whether it helped | From the window, where the repair has a way back |
| A new note | Shown whole in the plan | In Notes |
| Putting back an earlier change | One Core made, as the person, or a setting it found changed, through its own `PutBack` (`CORE.md`). One that needs a password goes back from What changed | The same |
| Opening a layout, or a Helper | Installing, removing, updating and clearing space stay with the Helpers, each with its own yes | |

The model reads what a look found as plain lines, never as JSON, and the
person's words after them: a small model answers what it read last.

A repair that needs the password is never a step. The model can only open Fix
a problem at it, where the person sees what the password is for. One that was
made and didn't help is told as that: the job ends as `partly_done`, and the
model adds no words of its own.

Moving files makes no room, so where the person asked for room and not for
tidying, a move is sent back to the model once.

The list is `src/agent/tools.json`, built into the program, so no file on the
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
