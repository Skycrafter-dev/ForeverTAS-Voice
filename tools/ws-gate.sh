#!/bin/bash
# ws-gate.sh [label]: on the workstation: build the native (qtlite) and wasm module through ~/bin/heavy, then the gates:
# visible DEV/d3/d4 counts, held-out counts (~/cc-voice/hidden, counts only), real spoken clips + Mikael's session.
# Data: ~/cc-voice/gate-data (testdata/{dev-clean,d3,d4}, dev252 traces, truth, mic session). Prints one block.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); D=$HOME/cc-voice/gate-data; C=$R/capabilities/app-4b3f6a6.json
~/bin/heavy "$R/tools/build-native-qtlite.sh" > "$R/build/native.log" 2>&1 || { tail -5 "$R/build/native.log"; exit 1; }
FV_OUT=$R/build/wasm ~/bin/heavy "$R/tools/build-wasm.sh" > "$R/build/wasm.log" 2>&1 || { tail -5 "$R/build/wasm.log"; exit 1; }
W=$R/build/wasm/forevertas-voice.wasm
echo "== ${1:-gate} $(git -C "$R" rev-parse --short HEAD)$(git -C "$R" diff --quiet || echo +dirty) wasm $(sha256sum "$W" | cut -c1-12)"
for d in dev-clean d3 d4; do
  python3 "$R/tools/dev-score.py" "$R/build/native-qtlite/fv-native" "$C" "$D/testdata/$d" | head -1 |
    python3 -c "import json,sys; d=json.loads(sys.stdin.read()); print('$d', {k: d.get(k) for k in ('ALL','PROGRAM','refuse','clarify')})"
done
cp "$W" "$HOME/cc-voice/module-score/gate.wasm"
(cd "$HOME/cc-voice/module-score" && python3 hidden-score-module.py gate.wasm app-4b3f6a6.json ../hidden) |
  python3 -c "import json,sys; d=json.loads(sys.stdin.read()); print('HIDDEN', {k: d.get(k) for k in ('ALL','PROGRAM','refuse','clarify')}, d.get('WRONG_KIND'))"
python3 "$R/tools/spoken-score.py" "$W" "$C" "$D/dev252-engine-640x7.jsonl" "$D/truth.json" "$D/mik.json" > "$R/build/spoken.txt"
grep -A1 '^252' "$R/build/spoken.txt" | grep -v '^--'
echo "MIKAEL programs (of 24 = 12 x 2 flows): $(grep -A2 '^MIKAEL' "$R/build/spoken.txt" | grep -c "('program'")"
