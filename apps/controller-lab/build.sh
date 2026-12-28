#!/usr/bin/env bash
# Build the Controller Lab for the PS5: build/controller-lab.elf. Sends nothing to the PS5.
# Usage: [PS5_SDK=folder] [PS5_IMAGE=name] bash apps/controller-lab/build.sh     scripts/kit.sh has the defaults.
# Test it on your computer first: tests/test_controller_lab.py.
set -euo pipefail
if [[ $# -ne 0 ]]; then sed -n '2,4s/^# //p' "$0"; exit "$([[ $1 == -h || $1 == --help ]] && echo 0 || echo 2)"; fi

root=$(cd "$(dirname "$0")/../.." && pwd)
source "$root/scripts/kit.sh"
rm -f "$root/build/controller-lab.elf"  # a failed build must not leave the old program
write_shaders                           # for gpu.h: no graphics chip here
flags=(-Wall -Wextra -Werror -Wno-unused-function -DBEAKLAB_APP_END -I/work)
"${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" -O2 -c /apps/island-ps5/leave.c -o /work/leave.o
"${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" -std=gnu++17 -O3 -mavx2 -mfma -c /apps/voice/whisper.cpp -o /work/whisper.o
"${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" -std=gnu++17 -O2 -mssse3 -Wno-unused-command-line-argument -isystem /apps/island -o /work/controller-lab.elf \
  /apps/controller-lab/main.cpp /work/whisper.o /work/leave.o -lSceSystemService
finish controller-lab
