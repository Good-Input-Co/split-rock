#!/bin/bash
# Gets Arch's own llama.cpp, the one a PC running Arch or inputOS has, into ~/agent-lab on any Linux machine.
set -e
here=$(cd "$(dirname "$0")" && pwd); lab=${AGENT_LAB:-$HOME/agent-lab}; mkdir -p "$lab/arch/pk" "$lab/arch/root"; cd "$lab/arch"
command -v zstd >/dev/null || { apt-get update -q; apt-get install -y -q zstd; } >/dev/null 2>&1
for r in core extra; do curl -sSf https://geo.mirror.pkgbuild.com/$r/os/x86_64/$r.db -o $r.db; mkdir -p db$r; tar -xf $r.db -C db$r; done
python3 "$here/get-engine.py" root llama-cpp >/dev/null 2>&1
ln -sfn "$PWD/root/usr/lib/ggml" /usr/lib/ggml
printf '#!/bin/sh\nR=%s\nexec $R/usr/lib/ld-linux-x86-64.so.2 --library-path $R/usr/lib $R/usr/bin/llama-server "$@"\n' "$PWD/root" > "$lab/llama-server"
chmod +x "$lab/llama-server"; "$lab/llama-server" --version 2>&1 | head -1
