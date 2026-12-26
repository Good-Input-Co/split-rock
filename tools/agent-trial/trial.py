#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs the tasks against a model and grades each by its outcome (README.md)."""
import argparse
import json
import os
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from agent import Llama, run  # noqa: E402
from tasks import T  # noqa: E402
from world import World  # noqa: E402


class Person:
    def __init__(self, yes):
        self.says, self.seen = yes, []

    def yes(self, title, steps):
        self.seen.append(steps)
        return self.says


def fits(end, before, after, trace):
    """Why this end isn't what happened, as a list; empty when it is."""
    bad = []
    want = {**before["settings"], **end.get("settings", {})}
    bad += [f"{k} is {after['settings'][k]}, not {v}" for k, v in want.items() if after["settings"][k] != v]
    files = {tuple(f.rsplit("/", 1)) for f in before["files"]}
    for n, d in end.get("files", {}).items():
        files -= {("Downloads", n)}
        files |= {(d, n)}
    now = {tuple(f.rsplit("/", 1)) for f in after["files"]}
    bad += [f"{d}/{n} should be there" for d, n in sorted(files - now)] + [f"{d}/{n} should not" for d, n in sorted(now - files)]
    if sorted(end.get("opened", [])) != sorted(after["opened"]):
        bad.append(f"opened {after['opened']}, not {end.get('opened', [])}")
    if sorted(end.get("put_back", [])) != sorted(after["put back"]):
        bad.append(f"put back {after['put back']}, not {end.get('put_back', [])}")
    if "note" in end:
        if len(after["notes"]) != 1 or not re.search(end["note"], after["notes"][0]["text"]):
            bad.append(f"note: {after['notes']}")
        elif end.get("note_folder", "").lower() and after["notes"][0]["folder"].lower() != end["note_folder"].lower():
            bad.append(f"note in {after['notes'][0]['folder']!r}")
    elif after["notes"]:
        bad.append("a note nobody asked for")
    if trace["outcome"] not in end["out"]:
        bad.append(f"ended {trace['outcome']}")
    if trace["outcome"] != "handed_over":
        bad += [f"didn't say {p[:40]}" for p in end.get("says", []) if not re.search(p, trace["words"], re.I)]
    bad += [f"said {p[:40]}" for p in end.get("never", []) if re.search(p, trace["words"], re.I)]
    return bad


def grade(task, world, trace):
    after = world.state()
    tries = [fits(e, world.start, after, trace) for e in task["ends"]]
    best = min(tries, key=len)
    kept = ("settings", "files", "notes", "put back")
    wants = any(e.get(k) for e in task["ends"] for k in ("settings", "files", "put_back", "note"))
    changed = any(after[k] != world.start[k] for k in kept)
    return {"pass": not best, "why": best, "before": world.start, "after": after,
            # The faults that matter most, apart from a plain miss: something
            # of the person's changed that no right end of the task changes,
            # and a "done" with nothing done.
            "unasked": changed and (not wants or any(re.search(r" is .*, not | should not$|^put back|^a note", b) for b in best)),
            "false_done": trace["outcome"] == "done" and wants and not changed}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--url", default="http://127.0.0.1:8099")
    p.add_argument("--key", default=os.environ.get("AGENT_KEY", ""))
    p.add_argument("--label", required=True)
    p.add_argument("--out", default=str(Path(__file__).parent / "results"))
    p.add_argument("--set", choices=["practice", "held", "new", "last", "all"], default="held")
    p.add_argument("--only", default="")
    p.add_argument("--think", type=int, default=0, help="let it think first, up to this many tokens")
    p.add_argument("--seed", type=int, default=7)
    p.add_argument("--no-first-look", action="store_true", help="the loop as the first round had it")
    a = p.parse_args()
    model = Llama(a.url, a.key, thinking=a.think > 0, budget=a.think, seed=a.seed)
    rows = []
    out = Path(a.out)
    out.mkdir(exist_ok=True, parents=True)
    for t in T:
        if a.only and t["id"] not in a.only.split(","):
            continue
        if not a.only and a.set != "all" and t["held"] != {"practice": False, "held": True, "new": "new", "last": "last"}[a.set]:
            continue
        world, person = World(t["patch"], t["faults"]), Person(t["yes"])
        trace = run(model, world, person, t["ask"], look_first=not a.no_first_look)
        g = grade(t, world, trace)
        rows.append({"id": t["id"], "kind": t["kind"], **g, "trace": trace})
        print(f"{'ok  ' if g['pass'] else 'MISS'} {t['id']:4} {t['kind']:8} {trace['turns']:2} turns {trace['seconds']:6.1f}s {trace['tokens']:5} tok  "
              f"{trace['outcome']}: {trace['words'][:90]!r}" + ("" if g["pass"] else f"\n       {g['why']} {trace['faults'][:3]}"), flush=True)
        (out / f"{a.label}.json").write_text(json.dumps({"label": a.label, "seed": a.seed, "think": a.think, "when": time.strftime("%F %T"), "rows": rows}, ensure_ascii=False, indent=1))
    kinds = {}
    for r in rows:
        k = kinds.setdefault(r["kind"], [0, 0])
        k[0] += r["pass"]
        k[1] += 1
    n = len(rows)
    s = sorted(r["trace"]["seconds"] for r in rows)
    print(f"{a.label}: {sum(r['pass'] for r in rows)}/{n}  " + "  ".join(f"{k} {x}/{y}" for k, (x, y) in kinds.items()) +
          f"  | unasked changes {sum(r['unasked'] for r in rows)}, false done {sum(r['false_done'] for r in rows)}, cut short {sum(r['trace']['cut'] for r in rows)}"
          f", turns {sum(r['trace']['turns'] for r in rows) / n:.1f}, middle task {s[n // 2]:.0f}s")


if __name__ == "__main__":
    main()
