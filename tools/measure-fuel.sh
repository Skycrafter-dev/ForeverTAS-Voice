#!/bin/bash
# measure-fuel.sh [REQUESTS on ws]: build a measurement module (one trivial self-test case) and run it through
# cc-engine's checker on the workstation; prints init fuel and the per-request fuel distribution.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); REQ=${1:-sample.jsonl}
one=$(mktemp); printf '%s\n' '{"request":{"interface":1,"id":"s0","context_revision":0,"mode":"typed","final":true,"transcript":"zz"},"expect":{"kind":"refuse"},"must":true}' > "$one"
FV_OUT=$R/build/wasm-measure FV_SELFTEST=$one "$R/tools/build-wasm.sh" > /dev/null; rm -f "$one"
scp -q "$R/build/wasm-measure/forevertas-voice.wasm" linux-workstation:cc-voice/voice-module/measure.wasm
scp -q "$R/capabilities/voice-050-dev.json" linux-workstation:cc-voice/voice-module/
ssh linux-workstation "cd ~/cc-voice/voice-module && timeout 3000 ~/cc-engine/ft-wasm-build/forevertas-voice-module-check measure.wasm voice-050-dev.json $REQ > measure.out 2> measure.err;
  sed -n 3,4p measure.out | cut -c1-200; echo faults \$(grep -c '^FAULT' measure.out);
  grep -o 'fuel [0-9]*' measure.out | tail -n +2 | awk '{print \$2}' | sort -n | awk '{a[NR]=\$1} END {print \"n\",NR,\"p50\",a[int(NR*0.5)],\"p90\",a[int(NR*0.9)],\"p99\",a[int(NR*0.99)],\"max\",a[NR]}'"
