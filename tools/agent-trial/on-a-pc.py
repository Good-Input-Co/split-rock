#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""How fast, how big and how hot each model is on a real PC running Arch.

  on-a-pc.py MODEL...     measures each; a model is NAME:TAG on Docker Hub's ai/ shelf
  on-a-pc.py --remove     takes everything it downloaded away again

Everything it needs goes into one folder, ~/agent-speed: Arch's own llama.cpp,
unpacked and not installed, and the models. It asks for no password, changes no
setting and reads none of the person's files; the tasks run against the pretend
computer. Results: ~/agent-speed/results.json and a table at the end.
"""
import glob
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
LAB = Path.home() / "agent-speed"
PORT = 8137
PACKAGES = ["llama-cpp", "ggml", "ggml-vulkan"]


def number(path, by=1.0):
    try:
        return int(Path(path).read_text()) / by
    except (OSError, ValueError):
        return None


class Watch:
    """Heat, power and graphics memory, every second while something runs."""

    def __init__(self):
        self.rows, self.on = [], True
        self.temps, self.power = [], []
        for h in glob.glob("/sys/class/hwmon/hwmon*"):
            try:
                name = Path(h, "name").read_text().strip()
            except OSError:
                continue
            if name in ("k10temp", "coretemp", "zenpower"):
                self.temps.append(f"{h}/temp1_input")
            if name == "amdgpu":
                self.power += [p for p in (f"{h}/power1_average", f"{h}/power1_input") if os.path.exists(p)][:1]
        self.battery = next((b for b in glob.glob("/sys/class/power_supply/BAT*")), None)
        self.cards = glob.glob("/sys/class/drm/card*/device/mem_info_gtt_used") + glob.glob("/sys/class/drm/card*/device/mem_info_vram_used")
        threading.Thread(target=self.run, daemon=True).start()

    def now(self):
        b = self.battery
        drain = None
        if b and Path(b, "status").read_text().strip() == "Discharging":
            drain = number(f"{b}/power_now", 1e6) or ((number(f"{b}/current_now", 1e6) or 0) * (number(f"{b}/voltage_now", 1e6) or 0)) or None
        meminfo = dict(re.findall(r"(\w+):\s+(\d+)", Path("/proc/meminfo").read_text()))
        return {"t": time.time(), "heat": max((v for v in (number(p, 1000) for p in self.temps) if v), default=None),
                "chip_watts": next((v for v in (number(p, 1e6) for p in self.power) if v), None), "battery_watts": drain,
                "graphics_gb": sum(number(c, 1e9) or 0 for c in self.cards), "free_gb": int(meminfo["MemAvailable"]) / 1e6}

    def run(self):
        while self.on:
            self.rows.append(self.now())
            time.sleep(1)

    def since(self, t):
        rows = [r for r in self.rows if r["t"] >= t] or [self.now()]
        out = {}
        for k in ("heat", "chip_watts", "battery_watts", "graphics_gb"):
            v = [r[k] for r in rows if r[k] is not None]
            if v:
                out[k] = {"middle": round(sorted(v)[len(v) // 2], 1), "most": round(max(v), 1)}
        out["least_free_gb"] = round(min(r["free_gb"] for r in rows), 1)
        return out


def engine():
    at = LAB / "engine"
    if (at / "llama-server").exists():
        return at
    arch = LAB / "arch"
    (arch / "pk").mkdir(parents=True, exist_ok=True)
    (arch / "dbextra").mkdir(exist_ok=True)
    mirror = "https://geo.mirror.pkgbuild.com/extra/os/x86_64/"
    urllib.request.urlretrieve(mirror + "extra.db", arch / "extra.db")
    subprocess.run(["tar", "-xf", arch / "extra.db", "-C", arch / "dbextra"], check=True)
    root = arch / "root"
    root.mkdir(exist_ok=True)
    for desc in (arch / "dbextra").glob("*/desc"):
        d = dict(re.findall(r"%(\w+)%\n(.+)\n", desc.read_text()))
        if d["NAME"] not in PACKAGES:
            continue
        file = arch / "pk" / d["FILENAME"]
        urllib.request.urlretrieve(mirror + d["FILENAME"], file)
        got = subprocess.check_output(["sha256sum", file], text=True).split()[0]
        if got != d["SHA256SUM"]:
            raise SystemExit(f"{d['FILENAME']} isn't the file Arch lists. Stopped.")
        subprocess.run(["tar", "-xf", file, "-C", root], check=True, stderr=subprocess.DEVNULL)
    # The programs find their graphics part beside themselves.
    at.mkdir()
    for f in [*root.glob("usr/bin/llama-server"), *root.glob("usr/bin/llama-bench"), *root.glob("usr/lib/ggml/*.so"),
              *root.glob("usr/lib/libggml*"), *root.glob("usr/lib/libllama*"), *root.glob("usr/lib/libmtmd*")]:
        shutil.copy2(f, at / f.name, follow_symlinks=False)
    shutil.rmtree(arch)
    return at


def fetch(model):
    name, tag = model.split(":")
    file = LAB / f"{name}-{tag}.gguf"
    if not file.exists():
        part = file.with_suffix(".part")
        said = subprocess.check_output([sys.executable, HERE / "cloud/pull.py", "ai/" + name, tag, part], text=True)
        if "sha ok" not in said:
            part.unlink(missing_ok=True)
            raise SystemExit(f"{model} didn't arrive whole. Stopped.")
        part.rename(file)
    return file


def start(eng, file, layers):
    env = {**os.environ, "LD_LIBRARY_PATH": str(eng)}
    log = open(LAB / "server.log", "w")
    s = subprocess.Popen([eng / "llama-server", "-m", file, "--port", str(PORT), "--host", "127.0.0.1", "-c", "16384", "-np", "1", "--jinja", "--no-webui",
                          "--cache-ram", "256", "-ngl", str(layers)], env=env, cwd=eng, stdout=log, stderr=log)
    began = time.time()
    while time.time() - began < 180 and s.poll() is None:
        try:
            urllib.request.urlopen(f"http://127.0.0.1:{PORT}/health", timeout=2).close()
            return s, round(time.time() - began, 1)
        except OSError:
            time.sleep(0.3)
    s.kill()
    return None, None


def stop(s):
    s.terminate()
    try:
        s.wait(20)
    except subprocess.TimeoutExpired:
        s.kill()
        s.wait()


def bench(eng, file, layers):
    done = subprocess.run([eng / "llama-bench", "-m", file, "-ngl", str(layers), "-p", "1500", "-n", "100", "-r", "2", "-o", "json"],
                          env={**os.environ, "LD_LIBRARY_PATH": str(eng)}, cwd=eng, capture_output=True, text=True)
    try:
        return {("reads" if r["n_prompt"] else "writes"): round(r["avg_ts"], 1) for r in json.loads(done.stdout)}
    except (json.JSONDecodeError, KeyError):
        return {"failed": done.stderr[-300:]}


def tasks(label):
    subprocess.run([sys.executable, HERE / "trial.py", "--url", f"http://127.0.0.1:{PORT}", "--set", "practice", "--label", label, "--out", LAB / "tasks"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)
    rows = json.loads((LAB / "tasks" / f"{label}.json").read_text())["rows"]
    t = sorted(r["trace"]["seconds"] for r in rows)
    return {"right": sum(r["pass"] for r in rows), "of": len(rows), "middle_seconds": t[len(t) // 2], "longest_seconds": t[-1]}


def main():
    if sys.argv[1:] == ["--remove"]:
        shutil.rmtree(LAB, ignore_errors=True)
        print("Everything in ~/agent-speed is gone. Nothing else was ever added.")
        return
    models = sys.argv[1:]
    if not models or any(not re.fullmatch(r"[\w.-]+:[\w.-]+", m) for m in models):
        raise SystemExit(__doc__)
    LAB.mkdir(exist_ok=True)
    out = {"when": time.strftime("%F %T"), "kernel": platform.release(),
           "chip": next((x.split(":")[1].strip() for x in open("/proc/cpuinfo") if x.startswith("model name")), "?"),
           "memory_gb": round(int(re.search(r"MemTotal:\s+(\d+)", Path("/proc/meminfo").read_text())[1]) / 1e6, 1), "models": {}}
    eng, watch = engine(), Watch()
    time.sleep(20)
    out["at_rest"] = watch.since(0)
    print(f"{out['chip']}, {out['memory_gb']} GB", flush=True)
    for m in models:
        file = fetch(m)
        got = out["models"][m] = {"file_gb": round(file.stat().st_size / 1e9, 1)}
        for where, layers in (("graphics", 99), ("processor", 0)):
            t = time.time()
            got[where] = bench(eng, file, layers)
            got[where]["while"] = watch.since(t)
        s, ready = start(eng, file, 99)
        if s:
            t = time.time()
            try:
                got["tasks"] = {**tasks(m.replace(":", "-")), "ready_seconds": ready, "while": watch.since(t)}
                got["server_gb"] = round(int(re.search(r"VmHWM:\s+(\d+)", Path(f"/proc/{s.pid}/status").read_text())[1]) / 1e6, 1)
            except (subprocess.TimeoutExpired, OSError, TypeError) as e:
                got["tasks"] = {"failed": str(e)[:200]}
            stop(s)
        else:
            got["tasks"] = {"failed": "It didn't start: " + (LAB / "server.log").read_text()[-300:]}
        (LAB / "results.json").write_text(json.dumps(out, indent=1))
        g, p, k = got["graphics"], got["processor"], got["tasks"]
        print(f"{m}: graphics {g.get('reads')} read, {g.get('writes')} write; processor {p.get('reads')} read, {p.get('writes')} write; "
              f"tasks {k.get('right')}/{k.get('of')}, middle {k.get('middle_seconds')} s; {json.dumps(k.get('while', {}))}", flush=True)
        # Cool down, so the next one starts level.
        time.sleep(30)
    print("Kept: ~/agent-speed/results.json. To take it all away: on-a-pc.py --remove")


if __name__ == "__main__":
    main()
