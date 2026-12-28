#!/usr/bin/env bash
# Run the whole PS5 program with LIGHT on the laptop, with stand-ins for the console: light_check.sh OUT_FOLDER [SECONDS]
# PLAY: what the controller does, see light_check.cpp. FAULT: see ../light/laptop.c. PS5_IMAGE: as in scripts/kit.sh.
# CPUS: how many processors it may use, 2 if not set. The picture is narrow (320), for time.
# OUT_FOLDER gets the first and the last picture and said.txt. Sends nothing to the PS5.
set -euo pipefail
if [[ $# -lt 1 || $1 == -h || $1 == --help ]]; then sed -n '2,5s/^# //p' "$0"; exit "$([[ $# -lt 1 ]] && echo 2 || echo 0)"; fi
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd)
image=${PS5_IMAGE:-ps5-homebrew:clang-18}
mkdir -p "$1"; out=$(realpath "$1"); work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
"$here/../light/build_kernel.sh" "$here/../light/scene.cl" "$work/scene_kernels.h"
cp "$work/scene_kernels.h" "$work/kernels.h"
python3 "$here/people.py" "$work/people.h"
for name in read touch clock fill; do echo "static const unsigned char ${name}_code[8] = {1, 2, 3, 4, 5, 6, 7, 8};"; done >"$work/shaders.h"
mkdir "$work/ps5"; printf '#ifdef __cplusplus\nextern "C"\n#endif\nint klog_printf(const char *, ...);\n' >"$work/ps5/klog.h"
names=$(sed -n 's/^static struct Kernel \([a-z]*\)_kernel.*/HOST(\1)/p' "$work/kernels.h" | tr '\n' ' ')
box=(podman run --rm --network none --memory 6g --cpus "${CPUS:-2}" --security-opt label=disable -v "$root/apps:/apps:ro" -v "$work:/work" -v "$out:/out")
"${box[@]}" "$image" sh -ec 'names=$1 seconds=$2; shift 2; cd /work
  clang "$@" -Ddlsym=fake_dlsym -include stdbool.h -x c -c /apps/light/scene.cl -o kernels.o
  clang "$@" -Ddlsym=fake_dlsym "-DHOST_KERNELS=$names" -c /apps/light/laptop.c -o laptop.o
  clang "$@" -Ddlsym=fake_dlsym -c /apps/light/chip.c -o chip.o
  clang++ "$@" -std=gnu++17 -c /apps/light/laptop_place.cpp -o place.o
  clang++ "$@" -std=gnu++17 -c /apps/island-ps5/light_check.cpp -o pad.o
  clang++ "$@" -std=gnu++17 -Ddlsym=play_dlsym -DLIGHT -DLIGHT_NARROW=320 -DRUN_SECONDS=$seconds -DSTUCK_SECONDS=120 "-DSAVES=\"/out/saves\"" -isystem /apps/island -c /apps/island-ps5/main.cpp -o main.o
  clang++ main.o pad.o chip.o laptop.o place.o kernels.o -lpthread -lm -o program' sh "$names" "${2:-30}" \
  -w -O3 -march=x86-64-v3 -I/work -I/apps/light -DBEAKLAB_APP_END -Ddlopen=fake_dlopen
code=0
"${box[@]}" -e "PLAY=${PLAY:-}" -e "FAULT=${FAULT:-}" -e DUMP=/out/light "$image" /work/program 2>&1 | grep -v submit >"$out/said.txt" || code=$?
for f in "$out"/light-*.ppm; do [[ -f $f ]] && magick "$f" "${f%.ppm}.png" && rm "$f"; done
echo "ended with $code"; tail -25 "$out/said.txt"
