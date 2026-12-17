#!/bin/bash
# Builds testmodule.wasm (host test module, zero imports, 4 MiB memory maximum).
set -euo pipefail
cd "$(dirname "$0")"
clang-21 --target=wasm32 -O2 -nostdlib -ffreestanding -fno-builtin -ffp-contract=off -Wall -Wextra \
  -Wl,--no-entry -Wl,--max-memory=4194304 -Wl,--strip-all -o testmodule.wasm testmodule.c
echo "$(pwd)/testmodule.wasm"
