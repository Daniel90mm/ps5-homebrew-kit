#!/usr/bin/env bash
# Build Island for the PS5: build/island-ps5.elf, with LIGHT=1 build/island-light.elf. Sends nothing to the PS5. guides/island.md.
# Usage: [LIGHT=1] [MIND=bonsai] [HEARING=1] [TALKS=1] [RUN_SECONDS=60] [FOLDER=/data/island/test] [MOST_KEPT=0] bash apps/island-ps5/build.sh
# PS5_SDK, PS5_IMAGE: scripts/kit.sh has the defaults.
# FOLDER: where the saves, the log and remote.txt are on the PS5, /data/island if not set. A test build has its own.
# MOST_KEPT: how many characters keep their start in memory (7). 0 takes 2,409 MB, for a careful first run.
# RUN_SECONDS: the game ends by itself after this time, for a first run. Not set: the player ends it.
# MIND=stand-in: the characters say the stand-in's fixed answers, to try the path. MIND=bonsai: the model in /data/beak
# (guides/language-model.md) speaks. Not set: their written lines.
# HEARING=1: hold L2 in a talk and speak (guides/microphone.md); the program's name then ends in -hearing. Needs /data/beak/hearing.bin,
#   or the better and slower /data/beak/small.bin, which is taken first.
# ALONE_SECONDS: the game ends by itself after this time without a controller (120).
# TALKS=1: keeps what players say and the answers as text on the console (talk_log.h); the program's name then ends in -talks.
#   Off unless you set it. Tell every player first, and never give such a build to others.
# LIGHT=1: the graphics chip draws the island (light_view.h, guides/renderer.md). Not set: the processor draws, as before.
set -euo pipefail
if [[ $# -ne 0 ]]; then sed -n '2,/^set /s/^# //p' "$0"; exit "$([[ $1 == -h || $1 == --help ]] && echo 0 || echo 2)"; fi

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
[[ ${RUN_SECONDS:-0}${ALONE_SECONDS:-120} =~ ^[0-9]+$ ]] || { echo "RUN_SECONDS and ALONE_SECONDS are numbers" >&2; exit 2; }
mind=()
case ${MIND:-} in "") ;; stand-in) mind=(-DMIND_STAND_IN) ;; bonsai) mind=(-DMIND_BONSAI) ;; *) echo "MIND is stand-in, bonsai or not set" >&2; exit 2 ;; esac
[[ ${LIGHT:-} =~ ^1?$ ]] || { echo "LIGHT is 1 or not set" >&2; exit 2; }
leave=/apps/island-ps5/leave.c light=() output=island-ps5
[[ -n ${LIGHT:-} ]] && output=island-light
[[ ${HEARING:-} =~ ^1?$ ]] || { echo "HEARING is 1 or not set" >&2; exit 2; }
hearing=()
[[ -n ${HEARING:-} ]] && output+=-hearing hearing=(-DHEARING)
[[ ${TALKS:-} =~ ^1?$ ]] || { echo "TALKS is 1 or not set" >&2; exit 2; }
talks=()
[[ -n ${TALKS:-} ]] && output+=-talks talks=(-DKEEP_TALKS)
source "$root/scripts/kit.sh"
rm -f "$root/build/$output.elf"  # a failed build must not leave the old program
python3 "$here/people.py" "$work/people.h"
flags=(-Wall -Wextra -Werror -Wno-unused-function -O2)
objects=(/work/leave.o)
if [[ -n ${LIGHT:-} ]]; then            # chip.c has the log and the way out of leave.c, and closes the chip on the way
  leave=/apps/light/chip.c light=(-DLIGHT -Wno-unused-const-variable -mssse3)
  "$root/apps/light/build_kernel.sh" "$root/apps/light/scene.cl" "$work/scene_kernels.h"
fi
if [[ ${MIND:-} == bonsai || -n ${LIGHT:-} ]]; then write_shaders real; else write_shaders; fi
if [[ ${MIND:-} == bonsai ]]; then
  "${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" -DBEAKLAB_APP_END -I/work -c /apps/mind/machine_ps5.c -o /work/machine.o
  objects+=(/work/machine.o)
fi
"${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" -DBEAKLAB_APP_END -I/work -c "$leave" -o /work/leave.o
if [[ -n ${HEARING:-} ]]; then
  "${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" -std=gnu++17 -O3 -mavx2 -mfma -c /apps/voice/whisper.cpp -o /work/whisper.o
  objects+=(/work/whisper.o)
fi
# No fused arithmetic, so that the game goes on as it does on the PS4 and the laptop.
"${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" -std=gnu++17 -ffp-contract=off -DRUN_SECONDS="${RUN_SECONDS:-0}" -DALONE_SECONDS="${ALONE_SECONDS:-120}" -DSAVES="\"${FOLDER:-/data/island}\"" -DMOST_KEPT="${MOST_KEPT:-7}" "${mind[@]}" "${light[@]}" "${hearing[@]}" "${talks[@]}" -Wno-unused-command-line-argument \
  -I/work -I/apps/island-ps5 -isystem /apps/island -o "/work/$output.elf" /apps/island-ps5/main.cpp "${objects[@]}" -lSceSystemService
finish "$output"
