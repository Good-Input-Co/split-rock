# SPDX-License-Identifier: GPL-2.0-or-later
"""This computer behind the agent's tools, through Split Rock's broker.

The loop holds no power of its own: it can call the broker's Tools, Call and
Run and nothing else. A read runs at once. A write comes back from the broker
as a card with a token that works once, and Run is called with it only after
the person's yes.
"""
import json
import subprocess

import agent

BROKER = ("io.github.carlsonjm.splitrock.Broker", "/Broker", "io.github.carlsonjm.SplitRock.Broker")

# The broker tools each of the agent's tools stands on. One with none of its
# own here is left off the model's list, so it never offers what isn't there.
NEEDS = {
    "core_overview": ["core.facts"], "core_history": ["hands.changes"], "settings_look": ["hands.look"],
    "files_list": ["hands.files"], "notes_search": ["notes.search"], "notes_read": ["notes.read"], "layouts_list": ["core.layouts"],
    "settings_change": ["hands.would_change", "hands.change"], "history_put_back": ["hands.changes", "hands.put_back"],
    "files_move": ["hands.would_move", "hands.move"], "notes_create": ["notes.create"], "layouts_open": ["core.layouts", "core.open_layout"],
}
AREAS = ["look", "pointer", "startup"]


def plain(v):
    """busctl's typed JSON as plain values."""
    if isinstance(v, dict) and set(v) == {"type", "data"}:
        return plain(v["data"])
    if isinstance(v, dict):
        return {k: plain(x) for k, x in v.items()}
    if isinstance(v, list):
        return [plain(x) for x in v]
    return v


def bus(method, signature="", *args):
    done = subprocess.run(["busctl", "--user", "--json=short", "--timeout=30", "call", *BROKER, method, *([signature, *args] if signature else [])],
                          capture_output=True, text=True)
    if done.returncode:
        return {"ok": False, "problem": "Split Rock didn't answer: " + done.stderr.strip()[:200]}
    return plain(json.loads(done.stdout)["data"][0])


def call(tool, **args):
    pairs = [x for k, v in args.items() for x in (k, "s", str(v))]
    return bus("Call", "sa{sv}s", tool, str(len(args)), *pairs, "agent-trial")


class Live:
    def __init__(self):
        there = bus("Tools")
        if isinstance(there, dict):
            raise SystemExit(there["problem"])
        names = {t["name"] for t in there}
        self.missing = [n for n in agent.TOOLS if not set(NEEDS.get(n, ["none"])) <= names]
        for n in self.missing:
            del agent.TOOLS[n]
        for n in ("settings_look", "settings_change"):
            for a in agent.TOOLS.get(n, {"args": []})["args"]:
                if a["name"] == "area":
                    a["enum"] = AREAS
                    a["says"] = "look: light or dark theme. pointer: mouse pointer. startup: apps that open at sign-in."
        # What each change in a plan would do, in Core's words, and its card.
        self.words, self.cards = {}, {}
        self.made = []

    @staticmethod
    def read_one(tool, **args):
        got = call(tool, **args)
        return got["result"] if got.get("ok") else {"problem": got.get("problem", "It didn't answer.")}

    def read(self, name, a):
        if name == "core_overview":
            return self.read_one("core.facts")
        if name == "core_history":
            return {"made here": self.read_one("hands.changes"), "everything else": self.read_one("core.history")}
        if name == "settings_look":
            return self.read_one("hands.look", area=a["area"])
        if name == "files_list":
            return self.read_one("hands.files", folder=a["folder"])
        if name == "notes_search":
            return self.read_one("notes.search", words=a["words"])
        if name == "notes_read":
            return self.read_one("notes.read", id=a["id"])
        if name == "layouts_list":
            return self.read_one("core.layouts")
        raise KeyError(name)

    def card(self, key, words, tool, **args):
        got = call(tool, **args)
        if not got.get("ok") or not got.get("token"):
            return got.get("problem", "It can't be done here.")
        self.words[key], self.cards[key] = words, got["token"]
        return None

    @staticmethod
    def key(name, a):
        return name + json.dumps(a, sort_keys=True)

    def checks(self, name, a):
        key = self.key(name, a)
        if name == "settings_change":
            would = self.read_one("hands.would_change", **a)
            return would.get("problem") or self.card(key, would["what"], "hands.change", **a)
        if name == "files_move":
            would = self.read_one("hands.would_move", **{"from": a["from"], "match": a["match"], "to": a["to"]})
            return would.get("problem") or self.card(key, would["what"], "hands.move", **{**a, "seen": would["seen"]})
        if name == "history_put_back":
            c = next((c for c in self.read_one("hands.changes") if c["id"] == a["id"]), None)
            if not c or not c["can put back"]:
                return "That change has no way to be put back from here."
            return self.card(key, "Put back: " + c["what"], "hands.put_back", id=a["id"])
        if name == "notes_create":
            return self.card(key, "Save a note: " + a["text"][:200], "notes.create", **a)
        if name == "layouts_open":
            one = next((x for x in self.read_one("core.layouts") if x.get("name", "").lower() == a["name"].lower()), None)
            return self.card(key, "Open the layout " + one["name"], "core.open_layout", id=one["id"]) if one else "There is no layout by that name."
        return "That isn't offered here."

    def label(self, step):
        return self.words.get(self.key(step["tool"], step["args"]), "")

    def make(self, steps):
        out, stopped = [], False
        for s in steps:
            if stopped:
                out.append({**s, "went": "not tried", "says": "An earlier step failed."})
                continue
            got = bus("Run", "s", self.cards.pop(self.key(s["tool"], s["args"]), ""))
            r = got.get("result")
            r = r if isinstance(r, dict) else {}
            says = got.get("problem") or r.get("problem") or (r.get("what", "Done.") + (f" Read back: {r['checked']}." if r.get("checked") else ""))
            ok = bool(got.get("ok")) and not r.get("problem")
            if ok and r.get("id") and s["tool"] != "history_put_back":
                self.made.append(r["id"])
            elif not ok and s["tool"] in ("settings_change", "files_move"):
                # One that stopped halfway can still be put back.
                last = (self.read_one("hands.changes") or [{}])[0]
                if last.get("state") == "failed" and last["can put back"] and last["id"] not in self.made:
                    self.made.append(last["id"])
            out.append({**s, "went": "done" if ok else "failed", "says": says})
            stopped = not ok
        return out

    def undo(self, change):
        """Puts back one change made here, after the person's own tap on Undo."""
        got = call("hands.put_back", id=change)
        got = bus("Run", "s", got["token"]) if got.get("token") else got
        return got.get("problem") or got["result"].get("what", "Put back.")

    def look_for_codex(self, what, about):
        got = self.read_one("hands.log_lines", name=about) if what == "log_lines" else self.read_one("hands.settings_file", path=about)
        return got.get("lines") or got.get("text") or got.get("problem", "Nothing.")
