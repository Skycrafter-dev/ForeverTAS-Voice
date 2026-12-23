#!/bin/bash
# Builds build/wasm/forevertas-voice.wasm: wasm32, reactor (_initialize), zero imports, memory max 512 pages.
#   tools/build-wasm.sh   prints the module path last
#   FV_FLAGS=-DFV_COLD_CHECK FV_OUT=DIR tools/build-wasm.sh   a module for tests/request_cost.py --cold only
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); O=${FV_OUT:-$R/build/wasm}; mkdir -p "$O/obj"
CC=${WASM_CC:-clang-21}; CXX=${WASM_CXX:-clang++-21}
P="$R/third_party/pcre2/src"
common=(--target=wasm32-wasi -O${FV_OPT:-2} -ffp-contract=off -fno-exceptions -fvisibility=hidden -mno-reference-types)
pflags=("${common[@]}" -DHAVE_CONFIG_H -DPCRE2_CODE_UNIT_WIDTH=16 -DPCRE2_STATIC -I"$R/qtlite/pcre2-config" -I"$P" -w)
flags=("${common[@]}" -std=c++20 -DFV_PARSE_MEMO -I"$R/shim" -I"$R/grammar/src" -I"$R" -I"$R/qtlite/include" -I"$R/qtlite/pcre2-config" -I"$O"
       -DPCRE2_STATIC -Wall -Wextra -Wno-unused-parameter ${FV_FLAGS:-})
# Self-test cases embedded as a C string.
python3 - "${FV_SELFTEST:-$R/selftest/cases.jsonl}" "$O/selftest_cases.inc" <<'PY'
import sys, json
data = open(sys.argv[1], encoding="utf-8").read()
open(sys.argv[2], "w").write("static const char kSelftestCases[] = " + json.dumps(data, ensure_ascii=True).replace("\\u", "\\\\u").replace("\\\\u", "\\u") + ";\n")
PY
pcre=(auto_possess chkdint compile config context convert dfa_match error extuni find_bracket maketables match match_data
      newline ord2utf pattern_info script_run serialize string_utils study substitute substring tables ucd valid_utf xclass)
objs=()
for n in "${pcre[@]}"; do s="$P/pcre2_$n.c"; o="$O/obj/pcre2_$n.o"; objs+=("$o")
  [ -f "$o" ] && [ "$o" -nt "$s" ] || $CC "${pflags[@]}" -c "$s" -o "$o" & done
o="$O/obj/pcre2_chartables.o"; objs+=("$o"); $CC "${pflags[@]}" -c "$R/qtlite/pcre2-config/pcre2_chartables.c" -o "$o" &
wait
srcs=("$R"/qtlite/src/*.cpp "$R"/grammar/src/app/*.cpp "$R"/grammar/src/viewer/go_to.cpp "$R"/shim/mutations/input_event_formatter.cpp
      "$R"/module/understand.cpp "$R"/wasm/exports.cpp "$R"/module/parse_memo.cpp)
for s in "${srcs[@]}"; do o="$O/obj/$(basename "${s%.cpp}").o"; objs+=("$o")
  $CXX "${flags[@]}" -c "$s" -o "$o" & done
wait
$CXX --target=wasm32-wasi -mexec-model=reactor -O${FV_OPT:-2} "${objs[@]}" -o "$O/forevertas-voice.wasm" \
  -lc++abi -Wl,--wrap=_ZN10forevertas3app16ParseLocalIntentERK7QStringRS1_ -Wl,--max-memory=33554432 -Wl,--strip-debug -Wl,--compress-relocations -Wl,--gc-sections
echo "$O/forevertas-voice.wasm"
