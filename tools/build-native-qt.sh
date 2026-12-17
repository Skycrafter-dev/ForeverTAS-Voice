#!/bin/bash
# Native build of the module logic against real Qt 6 (reference for the port).
#   QT=<Qt 6 prefix with include/ and lib/> tools/build-native-qt.sh [outdir]
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$R/build/native-qt}; QT=${QT:?Qt 6 prefix}
mkdir -p "$O"
# The app's answer check is not part of the module: only its shim (shim/app) is used, not the other shims.
mkdir -p "$O/inc/app"; cp "$R/shim/app/voice_answer_check.h" "$O/inc/app/"
flags=(-I"$O/inc" -I"$R/grammar/src" -I"$R" ${EXTRA_INCLUDE:+-I"$EXTRA_INCLUDE"} -isystem "$QT/include/QtCore" -isystem "$QT/include" -isystem "$QT/mkspecs/linux-g++"
       -std=c++20 -DQT_CORE_LIB -DQT_NO_DEBUG -DNDEBUG -O2 -fPIC -Wall -Wextra)
srcs=("$R"/grammar/src/app/*.cpp "$R"/grammar/src/viewer/go_to.cpp "$R"/grammar/src/mutations/input_event_formatter.cpp "$R"/module/understand.cpp "$R"/module/native_main.cpp)
# An object is rebuilt when its source or any header, table (.inc) or this script is newer.
newest=$(find "$R/grammar/src" "$R/shim/app" "$R/module" "$0" -type f \( -name '*.h' -o -name '*.inc' -o -name '*.sh' \) -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
objs=()
for s in "${srcs[@]}"; do o="$O/$(basename "${s%.cpp}").o"; objs+=("$o")
  if [ ! -f "$o" ] || [ "$s" -nt "$o" ] || [ "$newest" -nt "$o" ]; then g++ "${flags[@]}" -c "$s" -o "$o" & fi; done; wait
g++ "${objs[@]}" -Wl,-rpath,"$QT/lib" "$QT/lib/libQt6Core.so.6" -o "$O/fv-native"
echo "$O/fv-native"
