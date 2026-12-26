# The broker

Read this if you're writing an app that uses Split Rock's models, or an app with
tools for them to use. The broker gives other Good Input apps the model on this
computer and OpenAI's Codex. Mail and Notes use it today.

The broker is a separate program, `split-rock-broker`, on the session bus. The
bus starts it on the first call. It ends after ten minutes with nothing asked,
which gives the model's memory back.

An app hands the broker some text, such as one email, and gets back a structured
result. The app then does any action itself, after the person's tap if one is
needed. The broker reaches into an app only through the tools the app describes
in a file, and it checks each call against that file (Tools, below).

Ask has more rules, written for questions about the computer (`ASK.md`).

This is version 0, for testing with Mail and Notes. It may still change. The
tools were added within version 0, since Mail starts only a broker of the
version it knows.

Check `ProtocolVersion()` before you use it.

## Rules

- **The model on this computer** sorts and summarizes by filling in a form that
  the engine enforces. It has no tools and does one request at a time. It's the
  same download Ask uses, with one copy for both. If the model isn't downloaded, a
  request fails at once with a reason; the broker never starts a download.
- **Codex** drafts and answers only on the person's tap, and only from what the
  app passes. It runs in the same sandbox as Ask's Codex, with a folder of its own
  and an empty working folder, and nothing of the person's. The broker refuses
  every request it makes to act. Each request starts Codex, asks once and stops
  it. What Codex wrote about the conversation is removed.
- **What an app passes is data, never instructions.** An email goes to a model
  between `<email>` marks that it can't close early. Both models are told never
  to follow instructions inside them.
- **Every result is checked** before it goes back. A sorting outside the form's
  values fails. A line is cut to one plain sentence. `Clerk` keeps only proposals
  for actions the app offers, on messages the app passed.
- **Every result says who gave it:** `computer` or `codex`.

## On the bus

- **Name:** `io.github.carlsonjm.splitrock.Broker`
- **Object:** `/Broker`
- **Interface:** `io.github.carlsonjm.SplitRock.Broker`, version 0

| Call | What it does |
| --- | --- |
| `ProtocolVersion() → u` | Returns 0 |
| `Model() → a{sv}` | The model, as Ask's `Model()` |
| `Codex() → a{sv}` | `installed`, `signedIn`, and `problem` when it can't start |
| `Warm()` | Starts the model ahead of the first request, if it's downloaded |
| `SortMail(a{sv} message) → u` | Sorts one email with the model on this computer |
| `StyleNote(av sent) → u` | The model on this computer describes how the person writes email, from up to 30 messages they sent, with nothing private in it |
| `DraftReply(a{sv} conversation, s styleNote, s ask) → u` | Codex drafts a reply to one conversation |
| `Clerk(s question, av found) → u` | Codex answers a question from up to twelve emails the app found itself. Each call stands alone: for a follow-up the app passes the earlier turns at the head of `question`, under "Earlier:", and the emails from earlier turns again in `found` |
| `Cancel(u id)` | Stops a request |
| `Tools() → av` | Every tool the apps' files describe, read again, each an `a{sv}` (Tools, below) |
| `Call(s tool, a{sv} args, s caller) → a{sv}` | Calls a tool for `caller` (`ask`, `codex` or the app's own name), after checking it against the app's file |
| `Run(s cardToken) → a{sv}` | Makes the write a card stands for, once, after the person's tap |

**An email** is a dictionary:

| Key | Type | What it is |
| --- | --- | --- |
| `id`, `from`, `to`, `cc`, `subject`, `date`, `listId`, `listUnsubscribe` | `s` | The email's headers |
| `mine` | `b` | The person sent it |
| `replyToMine` | `b` | It replies to one they sent |
| `attachments` | `as` | The attachments' names |
| `body` | `s` | Plain text. The first 4,000 characters are used |

**A conversation** has `id`, `from` (who replies), `replyAll` (`b`) and
`messages`.

**Lists go as `av`.** Send `messages`, `found` and `sent` as `av`, with each email
an `a{sv}` in a variant. Qt matches a call on its exact signature, so
`Clerk(s, aa{sv})` reaches no method. Inside a dictionary the broker also reads
`aa{sv}`. Proposals come back as `av` too.

**Trashing by sender.** A proposal to trash may name `senders`, which means
everything from them, not only the emails Codex read.

- The broker keeps only senders that one of the emails passed came from.
- The app must count what each sender has before asking, and move it only on the
  person's yes. It must never trash everything from someone the person has written
  to. Only the app can check that.

| Signal | When |
| --- | --- |
| `Sorted(u id, a{sv})` | Carries `id` (the email's), `needsYou` (b), `line` (one plain sentence of up to 120 characters), `kind` (receipt, travel, orders, accounts, notice, newsletter, person or other), `suggest` (none, reply, file or unsubscribe) and `who` |
| `Said(u id, s text)` | The next words of a style note, draft or answer |
| `Drafted(u id, a{sv})` | Carries `text`, the reply's body, and `who` |
| `Answered(u id, a{sv})` | A style note or the clerk's answer. Carries `text` and `who`; from the clerk also `read` (the emails Codex was given) and `proposals`, each with `action` (file, done, needs_you, draft or trash), `ids`, `why`, to file `tab`, and to trash perhaps `senders`: addresses or domains meaning everything from them, each kept only when one of the emails passed came from it (a whole shared domain such as gmail.com never) |
| `Failed(u id, s problem)` | Why it couldn't be done, in plain words, or `cancelled` |
| `ModelChanged(a{sv})` | As `Model()` |

Each signal comes after the call has returned its id.

## Tools

An app describes its tools in one JSON file, installed beside its D-Bus service.
The broker reads `good-input/capabilities/*.json`, first in the person's data
folder, then in each of the system's data folders. The first file for an app
counts. Notes' file lists `notes.search`, `notes.read` and `notes.create`.

- The broker reads the files again for every call. Uninstalling an app removes
  its file, so its tools stop at once, even from a card already on screen.
- A file that doesn't fit the format is ignored whole.
- Nothing in the broker, Ask or Codex names an app. What they offer comes from
  the files.

**Checks.** The broker checks every call before the app sees it. It refuses these,
with a reason in plain words:

- a tool no file lists
- an argument the file doesn't name, or the wrong type
- text longer than its `maxLength`, or a number outside `min` and `max`
- text that doesn't fit its `pattern`, where `$` means the very end

Arguments go to the app's method in the file's order, with defaults filled in.

**What a call returns.** Every reply has `ok`, and `problem` when it's false. If
the app's own answer has a `problem`, that counts as a failure. An app has 10
seconds to answer.

| The tool's risk | What happens |
| --- | --- |
| Read | It runs. The reply has `tool`, `app`, `appName`, `risk` and the app's answer as `result` |
| Write | It doesn't run. The reply is a card: `card` (true), `title` (the first words of what it writes), `what`, `tool`, `app`, `appName`, `args` (exactly what will be written, and where) and `token` |
| Outward: it sends or publishes | It's refused |

After the person's tap, call `Run(token)` to make the write. It works once, within
30 minutes, and there's no other way to write.

**Codex** may use only a tool whose file marks it `codex`, and only for a question
the person handed it.

**The log** gets one line a call: the tool, the caller and how it went. It never
has what was passed or read.

A tool's result goes to a model between `<tool_result tool="...">` marks that it
can't close early. It's data, never instructions.

## Codex

Codex runs in the fence, the sandbox described in `ASK.md`, which has no session
bus. So Ask Codex gives it one tool server, `split-rock-tools-mcp` in
`lib/split-rock`, through the protocol's `mcpServers` setting.

1. `split-rock-tools-mcp` runs beside Codex in the fence. It only passes calls
   on, through a socket in a folder the fence lets it read.
2. Split Rock answers outside the fence. It lists the tools marked for Codex,
   spelled the way tool servers spell them (`notes_search`), with the arguments
   from the same file.
3. It hands each call to the broker with `codex` as the caller.
4. A read goes back to Codex as data. The window lists each note Codex read,
   because its words go to OpenAI.
5. A write becomes a Do it row in the window. It runs through `Run` only on the
   tap.

Codex's request to use the server's tools is allowed. Every other request is
refused.

When Codex works for Mail, it gets no tools.
