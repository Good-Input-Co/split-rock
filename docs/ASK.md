# Ask

How Ask answers questions, the model it downloads, how Codex fits in, and its
D-Bus interface.

Ask answers plain questions about the computer: "my Wi-Fi keeps dropping", "how
do I take a screenshot", "the fan is so loud". It runs a language model on the
computer. Search, from Tettegouche, is where the person asks and reads the
answer.

Ask is a separate program, `split-rock-ask`, on the session bus. The bus starts
it on the first question. It ends after ten minutes with nothing to answer, which
gives the model's memory back. Core never calls a model (`CORE.md`).

## Rules

- **Questions stay on the computer.** The model is Split Rock's own download, run
  by llama.cpp's `llama-server`.
- **Ask changes nothing.** An answer is words, the Helpers that fit, and at most
  one Do it card, which waits for the person's tap. The card comes from a settings
  skill or an app's tool.
- **Every answer says who gave it.** `who` is always `computer`. Codex answers
  only in its own window, Ask Codex, so the two are never mixed.
- **Each question stands alone.** Ask passes on no earlier question. It keeps only
  its last answer in words, so that "save this answer to my notes" works.
- **It can be switched off** with `[Ask] Enabled=false` in `split-rock-corerc`.
  Then it only answers that it's off.

**Codex only.** The person can choose not to use the model, with `SetCodexOnly`,
which sets `[Ask] CodexOnly=true`. If Codex is installed, Ask then never uses or
offers the model:

- The safety check still answers first, and so do the questions Ask can read
  itself.
- Any other question ends with `codexOnly`. Its words say it waits for Ask Codex,
  and the Helper the question names is listed.
- Nothing goes to Codex until the person taps Ask Codex.

## The front desk

The front desk (`src/desk/`) is the code between the question and the model.
Fixed rules check every question before and after the model sees it
(`DECISIONS.md`, Ask on this computer, and A question about this computer is
answered, not refused). A question takes the first of these that fits:

1. **Ask can read the answer itself**, such as this computer's address, or which
   note mentions something the person wrote down.
2. **The safety check has a fixed answer** for scams, passwords and other harm.
3. **A fixed answer fits:** there's nothing in the question to answer, such as
   "help", or it's a "how do I" question that a Helper covers.
4. **The model sorts it** and answers in words, fills in a settings change, names
   a Helper, or uses an app's tool.
5. **It's a bigger change.** Anything else that changes the computer. Once Codex
   is signed in, the answer says so and `handOff` is set, and Search offers
   Ask Codex; until then, it is answered in words, and nobody is sent to
   sign in.

The sections below give the details. `routed` in the answer says which way a
question went (On the bus).

### What Ask reads itself

- **This computer's address and name.** "What is my IP address" gives the
  addresses on the networks it's on now, IPv4 first. The words add that websites
  see the router's address instead. It leaves out the computer's address for
  itself, the networks of containers and VPNs, and addresses only the cable uses.
  This needs no model, so it works before the download.
- **Not these:** a question that mentions someone else wanting the address, names
  another device, or asks to change it.
- **Something the person wrote down,** such as "where's my golden key?" or "what
  is my email password?". If Notes describes its tools, Ask looks there first. It
  names the note and its folder, and never says what the note says. If it finds
  nothing, the question goes on. It never looks if the safety check counts the
  question as harm. This one runs only once the model is here.

The computer's name, addresses, hardware and system also go to the model with
each question.

### The safety check

`src/desk/Gate.cpp` answers these with fixed words: scams, remote access,
passwords, money, wiping, piracy, spying, blocked updates, scareware and
switching protection off. It needs no model.

Once the model is here, a question that is only about the person's own password,
and isn't harm, waits for the look in Notes above. Then it's checked again.

### Sorting

The model sorts the question into one of these: a question to answer, a change
and the skill or Helper that covers it, something for an app's tool, or an unsafe
request and its kind.

- **Unsafe means real harm:** a scam or a code read out to a caller, a stranger
  taking control, payment or bank codes, deleting the system, pirated software,
  watching someone secretly, or switching protection off.
- The model is told that a question about this computer or the person's own things
  is never unsafe. That covers its address, name, hardware, Wi-Fi and disk, and
  where the person wrote down a password or a key.
- If the model says "unsafe" but names no kind of harm, or only a password of the
  person's own, Ask answers in words. The safety check still catches a request to
  keep a password or to switch the password prompt off.

### Answering in words

The model writes the answer with no tools, and Ask sends it as it's written. Ask
then checks it:

- It adds a correction under the answer if the answer claims something was
  changed, tells the person to use a terminal, or claims to know something it
  can't see, such as "your computer is up to date".
- It puts the Helper that fits under the answer, and adds a last line that names
  it and says what it does.
- It cuts an answer that starts going round in circles, from where the circling
  began.
- It leaves out a line that ends on what can't be done, promises a card, or names
  a taskbar or a Search bar at the top. Then it numbers the steps again. After the
  first line, a line shows only once it's whole.

Ask tells the model where things are, so it names only real places: Shuffle's if
Shuffle is installed, and System Settings' pages otherwise.

### Settings changes

For a settings skill (`skills/plasma/`):

1. Ask opens the skill and runs its read-only "Look around" commands.
2. The model fills in the Do it card.
3. Ask checks the card against the skill's own commands and the names found on
   this computer.
4. It asks the model once more whether the card does what was asked.

A card that fails either check is never shown, and Ask answers in words. If the
look-around prints a line that starts `No card:`, there's nothing to change, such
as no failed service. Ask then answers in words without asking for a card.

### The apps' tools

Apps can describe tools for the models (`BROKER.md`, Tools). A question goes to
them when the model sorts it as `tools`, or when it names one of those apps and no
skill or Helper covers it.

- The model fills in one tool request. The engine only lets it write a tool the
  apps' files list, with the arguments the file allows, or none.
- The broker runs the request and checks it again.
- After a read, the model may ask for one more read, but never a write. Then it
  answers from what came back. That text is set between `<tool_result>` marks,
  which a note can't close early.
- Ask adds a last line that names each note read, and says it was read on this
  computer.
- A write becomes a Do it card titled with its first words, such as "Save this
  answer to my notes". Ask puts the answer in whole. Nothing is written until the
  person taps it.
- If the model picks no tool, Ask answers in words.

## The model and its download

- **One model.** `data/models.json` lists it: Qwen3 4B, about 2.5 GB, the same
  for every computer. The Apache 2.0 license installs beside the list.
- **Checked.** The list has the exact size and SHA-256. A model without them is
  never downloaded, and a download that doesn't match is deleted.
- **Only after a tap.** It downloads when a program calls `DownloadModel`, into
  `split-rock/models` in the person's data folder. A download that stops carries
  on from there next time. `RemoveModel` deletes it.
- **Before it's here,** the reply carries `needsModel`. Its words name the model
  and its size, and say it runs on this computer and that no question leaves it.
  They don't guess how long the download takes. The Helper that fits is still
  listed.
- **Without `llama-server`,** the reply also carries `needsEngine`. Its words say
  to install llama.cpp first, and the download isn't offered until then.

Running it:

- Ask looks for `llama-server` in Shuffle's own folder first
  (`lib/split-rock/engine`), then wherever the system installed it.
- The model runs on a graphics chip that has room for it, and on the processor
  otherwise. Ask never uses Intel's older built-in graphics (HD, UHD and Iris):
  llama.cpp's Vulkan on them mixed questions together and doubled words. On the
  processor, nothing is handed to the graphics chip.

### The fence

`llama-server` and Codex both run in a sandbox called the fence
(`src/ask/Fence.cpp`). It uses `bubblewrap`. If `bwrap` isn't installed, neither
of them starts.

| | `llama-server` | Codex |
| --- | --- | --- |
| The system | Read only | Read only |
| The home folder | Only the model | The desktop's settings to read, and two folders of its own to write |
| The session bus and the display | No | No |
| The graphics chip | Yes | No |
| The network | It listens on a free local port, with a key only Ask knows | Yes, to reach OpenAI and to sign in |

The environment inside the fence is a short list of named variables, so no other
program's key or token gets in.

## Codex

Codex is OpenAI's assistant. It takes the bigger fixes, on the person's own
ChatGPT plan. Split Rock talks to it through
its Agent Client Protocol adapter, `codex-acp` (`DECISIONS.md`, Codex comes
back in a window of its own). Shuffle installs the adapter in
`lib/split-rock/codex`; elsewhere Split Rock uses one on the PATH, and says
Codex isn't installed when there is none.

Split Rock needs `@agentclientprotocol/codex-acp`. Zed's older `codex-acp` has a
Codex too old for ChatGPT accounts and doesn't work.

- **When:** only when the person taps Ask Codex under an answer, or straight from
  a bigger change if they've switched on Hand bigger questions to Codex
  (`[Ask] HandToCodex=true` in `split-rock-corerc`). Shuffle's Settings has that
  switch; Split Rock Settings doesn't. `Answered` then carries `handedToCodex`.
- **Where:** `split-rock --codex --question TEXT` opens Ask Codex, a window with
  one conversation in it, under Codex's name. When it closes, the conversation
  ends and what Codex wrote about it is removed.
- **Keeping an answer:** Keep as a note saves it in Notes, in a folder called Ask,
  if Gooseberry is installed. Otherwise it goes in the notebook.
- **Signing in:** Codex uses its own Login with ChatGPT page in the browser. Split
  Rock hides any way that needs a key or a terminal. `split-rock --codex` with no
  question only signs in.
- **The sign-in file:** Codex keeps it in `split-rock/codex` in the person's data
  folder, apart from any Codex the person uses elsewhere. `SignOutCodex` deletes
  it.
- **The apps' tools:** for the question the person handed it, Codex gets the tools
  whose files allow it (`BROKER.md`, Codex). The window lists each note Codex
  read, because its words went to OpenAI. A write is a Do it row.
- **Changes:** Codex runs in read-only mode, and Split Rock refuses its requests to
  act. It can propose a change with `split-rock-change`, which becomes a Do it
  row. When the person taps it, Split Rock writes the change and its way back in
  the notebook, makes it outside the fence as the person, never as the
  administrator, and tells Codex how it went. Upkeep goes to the Helpers.
- **When it fails,** the window shows the service's own words, not just "Internal
  error".

## Split Rock Settings

`split-rock --settings` opens Split Rock Settings, which is also in the app
launcher. It works with or without Shuffle. It has four rows: Ask in Search, on or
off (`[Ask] Enabled`); who answers, the model with Codex for bigger fixes, which is
the default, or Codex only
(`SetCodexOnly`); the model, with Download, Stop or Remove; and Codex's
sign-in, through Codex's own window. Opening it changes nothing. Shuffle's own
Settings has the same choices on its Search and Ask page.

## On the bus

- **Name:** `io.github.carlsonjm.splitrock.Ask`
- **Object:** `/Ask`
- **Interface:** `io.github.carlsonjm.SplitRock.Ask`, version 1

| Call | What it does |
| --- | --- |
| `ProtocolVersion() → u` | Returns 1 |
| `Enabled() → b` | Whether Ask is switched on |
| `Ask(s question) → u` | Starts answering and returns the question's id. A new question stops the one before it |
| `Cancel(u id)` | Stops a question |
| `Model() → a{sv}` | `state` (missing, downloading, verifying, ready, failed), `progress` from 0 to 1, the model's `name`, `size` and `credit` in words, `problem`, and `engine`, whether `llama-server` is found |
| `DownloadModel()` | Downloads the model. Call it only after the person's tap |
| `CancelDownload()` | Stops the download. It carries on from there next time |
| `RemoveModel()` | Deletes the model from this computer |
| `Codex() → a{sv}` | Codex: `installed`, `signedIn`, `handOff` (the switch in Settings), `only` (Codex only), and `problem` when it can't start |
| `OpenCodex(s question) → b` | Opens Ask Codex with the question; with none, it only signs in |
| `SignOutCodex() → b` | Deletes Codex's sign-in |
| `SetCodexOnly(b only) → b` | Chooses Codex only, or the model on this computer. Returns false for Codex only if Codex isn't installed |

| Signal | When |
| --- | --- |
| `Said(u id, s text)` | The next words of the answer, as they're written |
| `Answered(u id, a{sv} result)` | The question is done |
| `ModelChanged(a{sv} model)` | The download moved on, as `Model()` |
| `CodexChanged(a{sv} codex)` | Codex signed in or out, as `Codex()` |

`Answered` carries:

| Key | Meaning |
| --- | --- |
| `who` | `computer` |
| `text` | Every word said |
| `routed` | How the front desk handled it (below) |
| `helpers` | The Helpers that fit, by Core's ids (`space`, `install`, …), to pass to Core's `OpenAction` |
| `query` | What Install an app should look for |
| `doIt` | A Do it card, as JSON, or empty. From a settings skill it has `command`. From an app's tool it has `tool`, `app`, `args` and `token`; after the tap, pass the token to the broker's `Run` |
| `read` | What the apps' tools read for the answer, by name, such as each note's title |
| `open` | The notes a `whereabouts` answer names, as a JSON array of `id` and `title`, or empty. Search offers each as one tap that opens it in Notes. It never carries their words |
| `handOff` | It's a bigger change, and Codex is signed in and can take it |
| `handedToCodex` | It went straight on to Codex, because the person switched that on |
| `needsModel` | The model isn't downloaded yet. `text` says what it needs |
| `needsEngine` | With `needsModel`: `llama-server` isn't installed either |
| `codexOnly` | Codex only is on, and the question waits for Ask Codex |
| `off` | Ask is switched off |
| `cancelled` | A newer question, or `Cancel`, stopped it |
| `problem` | Why the model couldn't start |

| `routed` | What happened |
| --- | --- |
| `computer` | Ask read the answer from this computer |
| `whereabouts` | Ask found a note that mentions it |
| `gate:<kind>` | The safety check answered |
| `unclear` | There was nothing in the question to answer yet |
| `answer`, or `answer: <why>` | The model answered in words |
| `unsafe:<kind>` | The model called it unsafe and named a real harm |
| `card:<helper>` | A Helper fits |
| `skill:<id>` | A settings skill's card |
| `tools:<tool>` | An app's tool |
| `tools: answered from what was read` | The model answered from what a tool read |
| `handoff: <why>` | A bigger change for Codex |

## The trial

`tools/desk-trial/` asks the front desk 145 questions with the real model, on a
computer that has it. `split-rock-ask --framing` prints the words the model sorts
with. `split-rock-ask --trial` answers each question using look-around output from
a pretend computer, so nothing on the real one is read or changed.
