# The notebook

The notebook is where Split Rock writes down what it did to this computer and
how to undo it. It's like the binder that comes with a house: what the place is,
and a log of every repair. It's a plain folder of Markdown files,
`~/Documents/Notebook` unless `--notebook` names another.

## What is in it

Split Rock makes the folder and the first three files when a Helper first opens.
It never overwrites a file that is already there.

| File | What it holds |
| --- | --- |
| `This computer.md` | The hardware, and every change a Helper made, with how to undo it |
| `Device/DEVICE.md` | What this computer is, read from what the hardware reports |
| `ASSISTANT.md` | Rules for an assistant. Nothing reads it now |
| `Notes/<topic>/<title>.md` | An answer you kept from Ask Codex, if Gooseberry, the notes app, isn't installed |

Split Rock used to have a chat with an assistant (`DECISIONS.md`, Genie's chat
is gone). `ASSISTANT.md`, the "Fixed problems" section of `This computer.md` and
the "Still open" list in `Device/DEVICE.md` are left from then. Split Rock still
writes them the first time, but doesn't use them.

## The record of this computer

`This computer.md` has two parts that matter:

- **Hardware:** the maker, model, firmware, processor, memory, system and
  kernel, filled in the first time.
- **Changes:** newest first. Each has the date, what changed in plain words,
  why, how to undo it, and how it went. Undo on What changed marks the change as
  undone.

Each change also has a folder under `split-rock/changes` in the person's data
folder, with what is needed to put it back. Before Undo replaces or removes a
file, it keeps a copy there.

The page isn't shortened as it grows. Moving old changes to a page of their own
isn't built yet.

## The device

`Device/DEVICE.md` starts with a header in the format the help pages in `guide/`
use. Nothing in it comes from another computer, and nothing in it is sent to
one.

## Never written down

Passwords, card numbers, bank details, and codes sent by text or email. Split
Rock checks what it writes to the notebook and refuses these.

## Reading, keeping and deleting it

It's an ordinary folder. Any app that reads Markdown can open it, such as KDE's
Marknote or Obsidian. Uninstalling Split Rock leaves it in place. You can delete
it like any other folder, but you lose the record of what was changed.
