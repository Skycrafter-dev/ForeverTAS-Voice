#!/bin/bash
# measure-fuel.sh MODULE.wasm [REQUESTS.jsonl on ws]: run the module through the app's own check
# (ForeverTAS --check-voice-module, FV_APP on the workstation) with every budget scaled by FV_CHECK_FUEL_SCALE (default 8,
# so no request stops on fuel) and print init fuel, the self-test maximum and the per-request fuel distribution.
set -euo pipefail
M=${1:?module}; REQ=${2:-golden-sample.jsonl}
APP=${FV_APP:-'~/cc-voice/build-4b3f6a6/bin/ForeverTAS'}; SCALE=${FV_CHECK_FUEL_SCALE:-8}
scp -q "$M" linux-workstation:cc-voice/voice-module/measure.wasm
ssh linux-workstation "cd ~/cc-voice/voice-module && QT_QPA_PLATFORM=offscreen FV_CHECK_FUEL_SCALE=$SCALE timeout 3000 $APP \
    --check-voice-module measure.wasm $REQ > measure.out 2>&1; grep -m3 -E '^(LOADED|self-test|FAILED)' measure.out | cut -c1-200;
  grep -o 'fuel [0-9]*' measure.out | awk '{print \$2}' | sort -n | awk '{a[NR]=\$1; if(\$1>60000000)o++} END {print \"n\",NR,\"p50\",a[int(NR*0.5)],\"p90\",a[int(NR*0.9)],\"p99\",a[int(NR*0.99)],\"max\",a[NR],\"over60M\",o+0}';
  rm -f measure.wasm"
