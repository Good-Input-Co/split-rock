#!/bin/bash
# one.sh LABEL REPO TAG [THINK] [SEED] [SET]: fetches one model from Docker Hub's ai/ shelf, runs the tasks on it alone, prints the score.
here=$(cd "$(dirname "$0")" && pwd); lab=${AGENT_LAB:-$HOME/agent-lab}; cd "$lab" || exit 1
label=$1 f=$2-$3.gguf; mkdir -p res
[ -s "$f" ] || python3 "$here/pull.py" "ai/$2" "$3" "$f" | grep -i sha || exit 1
./llama-server -m "$f" --port 8101 --host 127.0.0.1 -t "$(nproc)" -c 16384 -np 1 --jinja --no-webui --cache-ram 256 > "srv-$label.log" 2>&1 & s=$!
for i in $(seq 120); do curl -sf localhost:8101/health >/dev/null && break; sleep 1; done
python3 "$here/../trial.py" --url http://127.0.0.1:8101 --set "${6:-held}" --label "$label" --think "${4:-0}" --seed "${5:-7}" --out res > "res/$label.log" 2>&1
grep VmHWM /proc/$s/status >> "res/$label.log"; kill $s; wait $s 2>/dev/null; tail -2 "res/$label.log"
