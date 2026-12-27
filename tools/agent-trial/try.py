#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The prototype, in a terminal: you ask, it shows its plan, you say yes, it
acts through Core, and you can put it back.

  try.py --url http://127.0.0.1:8080 "Put the PDFs in Downloads into Documents/Papers"

It changes this account for real, through Split Rock's broker and hands, which
must be running (README.md). --codex lets it ask Codex; without it, the job
ends where Codex would be needed. --record FILE keeps what was shown.
"""
import argparse
import getpass
import json
import os
import socket
import sys

import agent
import supervisor
from live import Live


class Terminal:
    def __init__(self, core, record, answers):
        self.core, self.record, self.answers = core, record, answers

    def ask(self, question):
        if self.answers is None:
            got = input(question + " [y/N] ").strip().lower() in ("y", "yes")
        else:
            got = self.answers.pop(0) if self.answers else False
            print(f"{question} {'yes' if got else 'no'}")
        self.record.append({"asked": question, "yes": got})
        return got

    def yes(self, title, steps):
        lines = [self.core.words.get(self.core.key(s["tool"], s["args"]), s["tool"]) for s in steps]
        self.record.append({"plan": title, "steps": lines})
        print(f"\n  {title}")
        for i, line in enumerate(lines, 1):
            print(f"   {i}. {line}")
        return self.ask("  Do it?")

    def send(self, text, left):
        self.record.append({"brief": text, "kept here": left})
        print("\n  This would go to OpenAI, and nothing else would:\n")
        print("\n".join("   | " + line for line in text.splitlines()))
        if left:
            print("\n  Kept on this computer: " + ", ".join(left))
        return self.ask("  Send it to Codex?")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("ask")
    p.add_argument("--url", default="http://127.0.0.1:8080")
    p.add_argument("--key", default="")
    p.add_argument("--codex", metavar="PROGRAM")
    p.add_argument("--codex-model")
    p.add_argument("--record", metavar="FILE")
    p.add_argument("--answers", help="y and n, one for each question, for a run with no one there")
    p.add_argument("--undo", action="store_true", help="put everything back at the end without asking")
    a = p.parse_args()

    core, record = Live(), []
    person = Terminal(core, record, None if a.answers is None else [c == "y" for c in a.answers])
    names = (getpass.getuser(), socket.gethostname().split(".")[0])
    codex = None
    if a.codex:
        home = os.path.expanduser("~/.local/share/split-rock/agent-trial/codex")
        codex = supervisor.supervise(supervisor.AppServer(a.codex, home, a.codex_model), core, person, names,
                                     lambda what, d: record.append({"codex": what, **d}))

    def tell(what, d):
        record.append({"event": what, **d})
        if what == "read":
            print(f"  looked: {d['tool']} {' '.join(str(v) for v in d['args'].values())}".rstrip())

    print("You: " + a.ask)
    trace = agent.run(agent.Llama(a.url, a.key), core, person, a.ask, tell=tell, codex=codex)
    print(f"\n{agent.tidy(trace['words']) or 'It stopped without an answer.'}")
    # Whether to call Codex in is never left to the local model alone: when it
    # ends without the job done, the person is offered it.
    if codex and "codex" not in trace and trace["outcome"] in ("cannot", "gave_up", "partly_done", "said") and person.ask("Ask Codex about this?"):
        trace["ask_codex"]()
        print(f"\n{trace['words']}")
    for change in reversed(core.made):
        if a.undo or person.ask("Put it back?"):
            said = core.undo(change)
            record.append({"undone": said})
            print("  " + said)
    if a.record:
        with open(a.record, "w") as f:
            json.dump({"ask": a.ask, "outcome": trace["outcome"], "words": trace["words"], "shown": record}, f, indent=1, ensure_ascii=False)
    return 0


if __name__ == "__main__":
    sys.exit(main())
