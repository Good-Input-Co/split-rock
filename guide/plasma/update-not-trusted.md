---
id: update-not-trusted
title: An update says a signature is not trusted
also:
  - Invalid or corrupted package
  - Signature is unknown trust
  - Updates fail with a PGP error
  - The keyring is out of date
checked: unreleased
format: 1
---

## What you see

An update stops and says that a signature is not trusted, that a package is
invalid or damaged, or that a key is unknown.

## Why

Every update is signed, so the computer can tell it is genuine. After a long
time without updates it does not know the newest signing keys yet. A clock
that is wrong has the same effect, and so does a download that broke off.

## What to do

1. Check that the date and time are right. If not, ask Core to let the clock
   set itself.
2. Try the update once more: a broken download is fetched again.
3. Ask Core to renew the keys that show updates are genuine, then update.
4. Never follow advice to turn off the check of signatures or to delete the
   folder of keys. That lets anyone put anything on the computer.
