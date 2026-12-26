# Report a problem

A Helper that puts your description of a problem and what the computer knows in one
plain text file. You read the file first, then give it to whoever is helping you. It
shows only if `/usr/bin/inputos-report` is installed, as on inputOS. Search lists it
there, and the last row of Health check opens it.

## What it does

1. It asks what went wrong. You can leave this empty. Your words go in as you typed
   them.
2. It runs `inputos-report` as you, with no password. That program only reads. It
   leaves out the names of people, files, drives and networks, addresses, keys and
   anything an app said.
3. It shows every part with its exact words, and a tick you can clear to leave that
   part out.
4. It saves the file in your Home folder, or copies the same text.

Nothing is sent. There's no address to send a report to yet.

## Rules

- **The file is the text you read.** It's made from what was on the screen, never
  from a second look at the computer. A part this card doesn't know shows under its
  own name.
- The two lines that belong to no part, when the report was made and what was left
  out, show below the parts.
- The file's last line names any part you left out, so a helper doesn't think it's
  missing.
- Anything `inputos-report` prints besides the report, such as a warning, is dropped.
  If its output isn't a report, the card treats it as no report.
- It's always a new file that only you can read, and it's never written through a
  link. A file that couldn't be written whole is removed, and **Copy it** still works.
- Closing the Helper forgets your words and the parts.

`LOOK.md` describes the window.
