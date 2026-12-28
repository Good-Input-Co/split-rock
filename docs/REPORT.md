# Report a problem

A Helper that puts what a person says went wrong beside what the computer
knows, in one plain text file they read first and then hand to whoever helps.
It is offered only where `/usr/bin/inputos-report` is, as on inputOS: Search
lists it there, and the Health check's last row opens it.

## What it does

1. Asks what went wrong. The words are optional and go in as they were typed.
2. Runs `inputos-report` as the person, with no password. It only reads. What
   it leaves out (names of people, files, drives and networks, addresses, keys
   and anything an app said) is decided there and kept with it.
3. Shows every part, each with its exact words and a tick to leave it out.
4. Saves the file in the Home folder, or copies the same text.

Nothing is sent, and there is no address to send it to yet.

## What holds

- The file is made from the text that was on the screen, never written by a
  second look, so nothing is in it that couldn't be read first. A part this
  card doesn't know is shown by its own name.
- The two lines in no part, when it was made and what was left out, are shown
  under the parts as they stand in the file.
- A part left out is named in the file's last line, so whoever helps doesn't
  take it for one that is missing.
- What `inputos-report` says beside the report, such as a warning, is dropped.
  Output that isn't a report is treated as none.
- It is always a new file, readable by that person alone, never through a
  link. A file that couldn't be written whole is removed, and Copy it stays.
- Nothing is kept: closing the Helper forgets the words and the parts.

## The window

It is the first Helper laid out as a whole page (`qml/HelperPage.qml`): the
picture, the headline and the buttons in a panel, tiles beside it, and one
column under 760 wide. `LOOK.md` has the picture's rules.
