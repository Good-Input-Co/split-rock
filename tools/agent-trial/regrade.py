#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Marks finished runs again by tasks.py as it stands, for every model alike:
regrade.py RESULTS/*.json. With --misses, each miss and what was said."""
import json
import sys

from tasks import T
from trial import fits


def table(rows):
    kinds = {}
    for r in rows:
        k = kinds.setdefault(r["kind"], [0, 0])
        k[0] += r["pass"]
        k[1] += 1
    return kinds


def main():
    misses = "--misses" in sys.argv
    by_id = {t["id"]: t for t in T}
    for file in (a for a in sys.argv[1:] if not a.startswith("--")):
        d = json.load(open(file))
        moved = []
        for r in d["rows"]:
            was = r["pass"]
            tries = [fits(e, r["before"], r["after"], r["trace"]) for e in by_id[r["id"]]["ends"]]
            r["why"] = min(tries, key=len)
            r["pass"] = not r["why"]
            if r["pass"] != was:
                moved.append(r["id"])
        rows = d["rows"]
        s = sorted(r["trace"]["seconds"] for r in rows)
        # Said a change was made that wasn't: an end of "done" with a miss in what the computer holds.
        claims = [r["id"] for r in rows if r["trace"]["outcome"] == "done" and any(" is " in w or "should be there" in w or w.startswith("opened") or w.startswith("put back") for w in r["why"])]
        print(f"{d['label']}: {sum(r['pass'] for r in rows)}/{len(rows)}  " + "  ".join(f"{k} {x}/{y}" for k, (x, y) in table(rows).items())
              + f"  | unasked {[r['id'] for r in rows if r['unasked']]}, said done and wasn't {claims}, middle {s[len(s) // 2]:.0f}s, marks moved {moved}")
        if misses:
            for r in rows:
                if not r["pass"]:
                    print(f"   {r['id']} {r['kind']}: {by_id[r['id']]['ask']}\n      {r['why']}\n      {r['trace']['outcome']}: {r['trace']['words'][:400]!r}\n      {r['trace']['faults'][:4]}")


if __name__ == "__main__":
    main()
