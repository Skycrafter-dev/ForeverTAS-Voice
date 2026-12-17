#!/bin/bash
# Native build of the module logic against real Qt 6 (reference for the port).
#   QT=<Qt 6 prefix with include/ and lib/> tools/build-native-qt.sh [outdir]
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$R/build/native-qt}; QT=${QT:?Qt 6 prefix}
mkdir -p "$O"
flags=(-I"$R/grammar/src" -I"$R" ${EXTRA_INCLUDE:+-I"$EXTRA_INCLUDE"} -isystem "$QT/include/QtCore" -isystem "$QT/include" -isystem "$QT/mkspecs/linux-g++"
       -std=c++20 -DQT_CORE_LIB -DQT_NO_DEBUG -DNDEBUG -O2 -fPIC -Wall -Wextra)
srcs=("$R"/grammar/src/app/*.cpp "$R"/grammar/src/viewer/go_to.cpp "$R"/grammar/src/mutations/input_event_formatter.cpp "$R"/module/understand.cpp "$R"/module/native_main.cpp)
objs=()
for s in "${srcs[@]}"; do o="$O/$(basename "${s%.cpp}").o"; objs+=("$o")
  if [ ! -f "$o" ] || [ "$s" -nt "$o" ]; then g++ "${flags[@]}" -c "$s" -o "$o" & fi; done; wait
g++ "${objs[@]}" -Wl,-rpath,"$QT/lib" "$QT/lib/libQt6Core.so.6" -o "$O/fv-native"
echo "$O/fv-native"
