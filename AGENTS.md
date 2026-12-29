# Working on Split Rock

The rules for anyone who changes this repository, person or assistant.

## Before you start

1. Read this page, `docs/CONCEPT.md` and `docs/LIMITATIONS.md`.
2. Open only the other pages your change touches. `docs/README.md` lists them.
3. Look in `docs/DECISIONS.md` before you propose an approach. It may have been
   turned down already.
4. For anything a person sees, read the shared visual language first:
   [Itasca](https://github.com/Good-Input-Co/kadunce/blob/main/docs/ITASCA-VISUAL-LANGUAGE.md),
   in the Kadunce repository.

If you have the private Shuffle checkout beside this one, also read
`../shuffle/docs/suite/CURRENT_STATE.md` for what works today and
`../shuffle/docs/suite/SWARM.md` for work in hand. The order of work is on the
board linked from `../shuffle/AGENTS.md`. Without that checkout, say that the
plan wasn't available. Don't invent an order.

## Rules for every Good Input repository

- Get the maintainer's agreement on behavior and looks before you build. Open an
  issue with your evidence, limits and alternatives. For anything people see,
  include a picture. Don't build a proposal that hasn't been agreed.
- Change only what was asked for. Report anything else you find.
- Nothing merges until the maintainer has accepted it on their own PC, even when
  every test passes. If it can't be seen there, say so, say how you tried it, and
  wait for a yes.
- One person or assistant changes the code in a repository at a time. Anyone
  else only reviews, or works on different files.
- Reproduce a bug before you fix it, and measure what causes it.
- Never depend on Shuffle's private features. Split Rock must work on any KDE
  Plasma desktop. Anything that Shuffle adds turns on only when it's present.

## Rules for Split Rock

This program changes people's computers, so:

- Nothing on the computer changes without a card the person approved. A card is
  the page a Helper shows. Protector, the security watch, has a few exceptions,
  such as setting a harmful download aside at once. They are in
  `docs/REGISTER.md`.
- Every change to the system is recorded with how to undo it before it is made.
- Split Rock never holds, stores or asks for a password, with two exceptions that it
  passes straight on: the password of an old system's locked drive, and the one a
  person chooses to lock their backup (`docs/DECISIONS.md`). Administrator rights come only through the system's own
  prompt, one action at a time.
- Split Rock never offers an assistant's sign-in itself. Each agent signs the
  person in through its own window and handles its own billing.
- The person never sees a terminal unless they ask to.
- Tests never act on a real person's settings, files or session.

## Building and trying it

The packages you need are in the README, under Install.

```bash
tests/verify.sh
tools/run.sh space
```

- `tests/verify.sh` runs every check: the text, the build and the tests.
- `tools/run.sh` builds Split Rock and opens one Helper without installing
  anything. The Helper is real: its button changes your computer.

## Writing

- Put a decision in `docs/DECISIONS.md`: the rule, why, and what was turned
  down.
- `docs/LIMITATIONS.md` says only what Split Rock doesn't do yet and won't do.
  Plans are kept privately.
- Keep public text fit to publish: no one named by an initial, and no path into
  a real home folder. `tests/verify-public.py` checks this.
- Code comments explain what the code does and why, and nothing else.

## Git history

- Commits carry no AI assistant as author or committer, and no credit lines for
  one. The `Commit credit` check enforces it.
- Work freely on your own branch, and commit as you go.
- Before you open or merge a pull request, clean up the branch. Its history
  should show product or engineering changes, not your debugging.
- Keep commits that stand for separate behavior, architecture, migration or
  design decisions. Squash failed attempts, test repairs, typo fixes, CI retries
  and forgotten files into the commit they belong to.
- Aim for one to three meaningful commits per pull request. Don't combine
  unrelated changes to get there.
- Clean up the branch before anyone installs or tests it, so that what they test
  is what gets merged. Don't rewrite it after that.
- Never rewrite history that is already on `main`.

## Checks

Run `tests/verify.sh` for every change.
