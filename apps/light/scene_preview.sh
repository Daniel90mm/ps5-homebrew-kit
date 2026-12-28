#!/usr/bin/env bash
# Make pictures of the island on your computer, without a PS5: scene_preview.sh OUT_FOLDER [SCENE|all|motion] [WIDTH] [SECONDS]
set -euo pipefail
if [[ $# -lt 1 || $1 == -h || $1 == --help ]]; then sed -n '2s/^# //p' "$0"; exit "$([[ $# -lt 1 ]] && echo 2 || echo 0)"; fi
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"; out=$(realpath "$1"); shift
podman run --rm --network none --security-opt label=disable -v "$here:/light:ro" -v "$here/../island:/game:ro" -v "$out:/out" "${PS5_IMAGE:-ps5-homebrew:clang-18}" \
  clang++ -x c++ -std=gnu++17 -O3 -ffast-math -fno-finite-math-only -march=x86-64-v3 -Wall -Wno-unused-function -Wno-missing-braces -isystem /game -I/light \
  ${LOOKS:-} /light/scene_preview.c -o /out/scene_preview -lpthread
nice "$out/scene_preview" "$out" "$@"
for f in "$out"/*.ppm; do [[ -f $f ]] && magick "$f" "${f%.ppm}.png" && rm "$f"; done
