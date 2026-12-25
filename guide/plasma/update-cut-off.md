---
id: update-cut-off
title: An update was cut off and now nothing installs
also:
  - The power went during an update
  - It says something else is installing but nothing is
  - The package manager is locked
  - Updates are stuck after a power cut
checked: unreleased
format: 1
---

## What you see

Health check says an update or install was cut off, so nothing else can
install until it's put right. Check for updates says something else is
installing right now, even after a restart, though nothing is.

## Why

The power went, or the computer was turned off, while an update was
installing. While it works, the package manager leaves a sign that it is
busy, so that two installs never run at once, and it takes the sign away when
it finishes. Cut off, it never did. Like a door left on the latch, everything
else now waits for an install that will never end. Your files are not
touched.

On inputOS from the stick after 0.1z, the computer puts this right by itself
within a few minutes of starting, and says so if it can't.

## What to do

1. Restart the computer once, and give it a few minutes after you sign in.
2. If Health check still says the update was cut off, leave the package
   manager's files alone: removing the wrong one can stop the computer from
   starting.
3. Ask someone who knows Arch Linux to clear the busy sign safely and run the
   update again. Copy for help on Health check gives them what they need.
4. If the update then says a package can't be read, go back to the restore
   point from before the update, from the start menu or the stick's Repair.
