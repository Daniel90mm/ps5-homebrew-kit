#!/usr/bin/env bash
# Build apps/mind for the PS5: build/mind.elf, a program that asks the language model two questions. Sends nothing to the PS5.
# Usage: [PS5_SDK=folder] [PS5_IMAGE=name] bash apps/mind/build.sh     scripts/kit.sh has the defaults.
# The model's files belong in /data/beak on the PS5: guides/language-model.md.
set -euo pipefail
if [[ $# -ne 0 ]]; then sed -n '2,4s/^# //p' "$0"; exit "$([[ $1 == -h || $1 == --help ]] && echo 0 || echo 2)"; fi

root=$(cd "$(dirname "$0")/../.." && pwd)
source "$root/scripts/kit.sh"
rm -f "$root/build/mind.elf"  # a failed build must not leave the old program
write_shaders real
flags=(-Wall -Wextra -Werror -Wno-unused-function -O2 -DBEAKLAB_APP_END)
"${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" -I/work -c /apps/mind/machine_ps5.c -o /work/machine.o
"${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" -std=gnu++17 -mssse3 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -c /apps/mind/main.cpp -o /work/main.o
"${box[@]}" /sdk/bin/prospero-clang++ -Wno-unused-command-line-argument -o /work/mind.elf /work/main.o /work/machine.o -lSceSystemService
finish mind
