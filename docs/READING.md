# Core's model, lent to Mail

Mail looks for good mail hiding in its trash, when a person asks in Shuffle's
corner. It finds by meaning with the model Core already runs on this computer
(`ASK.md`), and with one small model more. This is how the two are lent. The code
is `src/reading/`.

## What it does, and never does

An app hands over a question and one stretch of one email. It gets back a number,
one sentence that stands in that stretch, or numbers that say what a text means.

- The words the model is given are fixed and Core's own. An app can't change them.
- The model has no tools here, sees one email at a time, and remembers none. What a
  stranger wrote in an email can move a number at most.
- The email stands between marks. Every `<` and `>` in it is changed, and marks that
  can't be seen are taken out, so nothing in it passes for Core's words or the
  model's own.
- A sentence is given back only if it stands in the stretch, word for word.
- Nothing is written down, neither questions nor emails. Nothing leaves this computer.
- Whoever asks decides what a number means. Mail only shows what it found, and moves
  an email on the person's tap.

## Who goes first

The person's own question to Ask, and a job of Core's, always go before this. A
question here waits until they are done. One goes at a time, at most eight wait, and
an app that has gone is forgotten with what it asked.

## The models

| Model | For | Where it is listed |
| --- | --- | --- |
| The one Ask has | How likely an email is what was asked about, and its sentence | `data/models.json` |
| Qwen3 Embedding 0.6B, 639 MB, Apache 2.0 | Which emails are near a question in meaning | `data/meaning.json` |

The small one is enough to find mail: its nearest three hold the right email 31 times
in 32 (made-up mail, 26 December 2026). It can't tell when nothing fits; Ask's model
can, so where that one is here already, it weeds out what doesn't. `State` calls this
`weighs`. Looking through mail never asks for Ask's model.

The small one is offered only where mail is looked through, so nobody who only asks
questions downloads it. Each model has its own Remove in Settings.

The small one runs in the same fence as Ask's (`ASK.md`), counts the other's memory
before it starts, and gives its own back a minute after the last question.

A computer with less than 8 GB gets neither. Mail then looks for the question's words
and says so.

## The bus

| | |
| --- | --- |
| Service | `io.github.carlsonjm.splitrock.Ask`, on the session bus |
| Path | `/Reading` |
| Interface | `io.github.carlsonjm.SplitRock.Reading`, version 0 |

| Call | Gives |
| --- | --- |
| `ProtocolVersion() → u` | The version |
| `State() → a{sv}` | `ready` with the small model alone; `why` not (`small`, `off`, `noengine`, `nomodel`, `getting`); `weighs`, whether `Likely` and `Sentence` answer; `kind`, the small model's id; and of its download `name`, `size`, `state`, `progress`, `problem` |
| `Likely(s question, s who, s subject, s stretch) → d` | From 0 to 1, how likely this email is what was asked about |
| `Sentence(s question, s who, s subject, s stretch) → s` | The stretch's own sentence that shows it, or nothing |
| `Meaning(b question, as texts) → aay` | One row of small signed numbers for each text. The larger the sum of two rows multiplied, the nearer they are |
| `Download()`, `StopDownload()`, `Remove()` | Fetches the small model, only after the person's tap; stops it; deletes it |
| signal `Changed(a{sv} state)` | The state, when it changes |

Any program the person runs can call these, as with Ask. It gains nothing by it: it
gets numbers about text it already has. It could start the download without the
person's tap, which brings the listed file and nothing else, and sends nothing; or delete
it, as it could the file.

A question has at most 400 letters, a stretch 4,000, a name or subject 1,000, and
`Meaning` takes at most 80 texts. More is refused, never cut.

## Trying it

`split-rock-ask --server URL --meanings URL` uses two llama-servers that are running
already. The second needs `--embeddings --pooling last`. `tests/test_reading.cpp` plays
both.
