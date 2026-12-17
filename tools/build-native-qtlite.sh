#!/bin/bash
# Native build of the module logic on qtlite (no Qt): the same sources as the wasm module.
#   tools/build-native-qtlite.sh [outdir]   prints the binary path last
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$R/build/native-qtlite}; CXX=${CXX:-g++}; CC=${CC:-gcc}
mkdir -p "$O/obj"
P="$R/third_party/pcre2/src"
pflags=(-O2 -DHAVE_CONFIG_H -DPCRE2_CODE_UNIT_WIDTH=16 -DPCRE2_STATIC -I"$R/qtlite/pcre2-config" -I"$P" -w)
flags=(-DFV_PARSE_MEMO -I"$R/shim" -I"$R/grammar/src" -I"$R" -I"$R/qtlite/include" -I"$R/qtlite/pcre2-config" -DPCRE2_STATIC
       -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter)
pcre=(auto_possess chkdint compile config context convert dfa_match error extuni find_bracket maketables match match_data
      newline ord2utf pattern_info script_run serialize string_utils study substitute substring tables ucd valid_utf xclass)
objs=()
for n in "${pcre[@]}"; do s="$P/pcre2_$n.c"; o="$O/obj/pcre2_$n.o"; objs+=("$o")
  [ -f "$o" ] && [ "$o" -nt "$s" ] || $CC "${pflags[@]}" -c "$s" -o "$o" & done
o="$O/obj/pcre2_chartables.o"; objs+=("$o"); $CC "${pflags[@]}" -c "$R/qtlite/pcre2-config/pcre2_chartables.c" -o "$o" &
wait
# An object is rebuilt when its source or any header, table (.inc) or this script is newer.
newest=$(find "$R/grammar/src" "$R/shim" "$R/qtlite/include" "$R/module" "$0" -type f \( -name '*.h' -o -name '*.inc' -o -name '*.sh' \) -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
srcs=("$R"/qtlite/src/*.cpp "$R"/grammar/src/app/*.cpp "$R"/grammar/src/viewer/go_to.cpp "$R"/shim/mutations/input_event_formatter.cpp
      "$R"/module/understand.cpp "$R"/module/native_main.cpp "$R"/module/parse_memo.cpp)
for s in "${srcs[@]}"; do o="$O/obj/$(basename "${s%.cpp}").o"; objs+=("$o")
  [ -f "$o" ] && [ "$o" -nt "$s" ] && [ "$o" -nt "$newest" ] || $CXX "${flags[@]}" -c "$s" -o "$o" & done
wait
$CXX "${objs[@]}" -Wl,--wrap=_ZN10forevertas3app16ParseLocalIntentERK7QStringRS1_ -o "$O/fv-native"
echo "$O/fv-native"
