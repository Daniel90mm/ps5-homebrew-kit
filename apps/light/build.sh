#!/usr/bin/env bash
# Test the renderer on your computer, then build it for the PS5: build/light.elf, which shows one look on the TV.
# Usage: [LOOK=sample.h:sample] [RUN_SECONDS=30] [MIND=bonsai] [PICTURES=folder] bash apps/light/build.sh
# LOOK: the file in this folder and its function "float3 NAME(Frame f, float x, float y)". PICTURES gets the laptop's pictures.
# MIND=bonsai: the model in /data/beak speaks meanwhile, and the file is build/light-mind.elf. Sends nothing to the PS5.
# PS5_SDK, PS5_IMAGE, MODELS: scripts/kit.sh has the defaults.
set -euo pipefail
if [[ $# -ne 0 ]]; then sed -n '2,6s/^# //p' "$0"; exit "$([[ $1 == -h || $1 == --help ]] && echo 0 || echo 2)"; fi

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
look=${LOOK:-sample.h:sample}
[[ ${RUN_SECONDS:-30} =~ ^[0-9]+$ ]] || { echo "RUN_SECONDS is a number" >&2; exit 2; }
[[ $look =~ ^[a-z_0-9]+\.h:[a-z_0-9]+$ && -f $here/${look%:*} ]] || { echo "LOOK is FILE.h:FUNCTION, a file in $here" >&2; exit 2; }
[[ ${MIND:-} =~ ^(bonsai)?$ ]] || { echo "MIND is bonsai or not set" >&2; exit 2; }
output=light
[[ -n ${MIND:-} ]] && output=light-mind
source "$root/scripts/kit.sh"
rm -f "$root/build/$output.elf"       # a failed build must not leave the old program
mkdir "$work/ps5"
printf '#ifdef __cplusplus\nextern "C"\n#endif\nint klog_printf(const char *, ...);\n' >"$work/ps5/klog.h"

# The kernels, and gpu.h's first small job.
settings=("-DLOOK_FILE=\"${look%:*}\"" "-DLOOK=${look#*:}")
"$here/build_kernel.sh" "$here/light.cl" "$work/kernels.h" "${settings[@]}"
write_shaders real

warnings=(-Wall -Wextra -Werror -Wno-unused-function -Wno-unused-const-variable)
plus=(-std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -mssse3)

# On the laptop: the same program and kernels with laptop.c in place of the console.
laptop=("${warnings[@]}" -O2 -march=x86-64-v3 -I/work -I/apps/light -DBEAKLAB_APP_END -Ddlopen=fake_dlopen -Ddlsym=fake_dlsym "-DFOLDER=\"/work/log\"")
names=$(sed -n 's/^static struct Kernel \([a-z]*\)_kernel.*/HOST(\1)/p' "$work/kernels.h" | tr '\n' ' ')
"${box[@]}" sh -ec 'names=$1; shift; cd /work
  clang "$@" -x c -c /apps/light/light.cl -o kernels.o
  clang "$@" "-DHOST_KERNELS=$names" -c /apps/light/laptop.c -o laptop.o
  clang++ "$@" -std=gnu++17 -c /apps/light/laptop_place.cpp -o place.o
  clang "$@" -c /apps/light/chip.c -o chip.o
  clang++ "$@" -std=gnu++17 -DRUN_SECONDS=4 -c /apps/light/main.cpp -o main.o
  clang++ "$@" -std=gnu++17 -DRUN_SECONDS=12 -DWITH_MIND -c /apps/light/main.cpp -o main-mind.o
  clang "$@" -c /apps/mind/machine_ps5.c -o machine.o
  clang++ main-mind.o machine.o chip.o laptop.o place.o kernels.o -lpthread -lm -o program-mind
  clang++ "$@" -std=gnu++17 -c /apps/light/slices_test.cpp -o slices.o
  clang++ slices.o chip.o laptop.o place.o kernels.o -lpthread -lm -o slices
  clang++ main.o chip.o laptop.o place.o kernels.o -lpthread -lm -o program' sh "$names" "${settings[@]}" "${laptop[@]}"
try() {   # WANTED-CODE FAULT
  local code=0
  "${toolkit[@]}" -e "FAULT=$2" -e DUMP=/work/picture "$PS5_IMAGE" /work/program >"$work/said.txt" 2>&1 || code=$?
  [[ $code == "$1" ]] || { cat "$work/said.txt"; echo "FAIL: fault \"$2\" ended with $code, not $1" >&2; exit 1; }
  echo "PASS: fault \"$2\", code $code"
}
for pair in 6:wrong 5:silent 9:term 9:alarm 5:refuse 3:notv 7:hot; do try "${pair%:*}" "${pair#*:}"; done
try 10 ""
grep -v submit "$work/said.txt" | tail -9
if [[ -n ${PICTURES:-} ]]; then mkdir -p "$PICTURES"; cp "$work"/picture-*.ppm "$PICTURES/"; fi
if [[ -f $MODELS/mind.bundle ]]; then
  "${toolkit[@]}" -v "$MODELS:/models:ro" "$PS5_IMAGE" /work/slices /models >"$work/said.txt" 2>&1 || { tail -5 "$work/said.txt"; exit 1; }
  tail -1 "$work/said.txt"
  if [[ -n ${MIND:-} ]]; then      # the laptop's chip does not run the model, so the mind must fail and the picture go on
    "${toolkit[@]}" -v "$MODELS:/data/beak:ro" "$PS5_IMAGE" /work/program-mind >"$work/said.txt" 2>&1 && code=0 || code=$?
    tail -9 "$work/log/log.txt"     # machine_open sends what is printed after it to /dev/null
    [[ $code == 10 ]] && grep -q "the mind failed" "$work/log/log.txt" || { echo "FAIL: beside the mind, code $code" >&2; exit 1; }
    echo "PASS: the picture goes on beside a mind that fails"
  fi
else echo "NOT TESTED: the mind's slices, no $MODELS/mind.bundle"; fi

flags=("${warnings[@]}" -O2 -DBEAKLAB_APP_END -I/work -I/apps/light -Wno-unused-command-line-argument)
objects=(/work/chip-ps5.o)
"${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" -c /apps/light/chip.c -o /work/chip-ps5.o
if [[ -n ${MIND:-} ]]; then
  "${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" -c /apps/mind/machine_ps5.c -o /work/machine.o
  objects+=(/work/machine.o); plus+=(-DWITH_MIND)
fi
"${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" "${plus[@]}" "-DRUN_SECONDS=${RUN_SECONDS:-30}" -c /apps/light/main.cpp -o /work/main-ps5.o
"${box[@]}" /sdk/bin/prospero-clang++ -Wno-unused-command-line-argument -o "/work/$output.elf" /work/main-ps5.o "${objects[@]}" -lSceSystemService
finish "$output"
