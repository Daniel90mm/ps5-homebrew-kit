#!/usr/bin/env bash
# Build a game made from the starter for the PS5: build/NAME/, the folder to copy to /data/homebrew/. NAME is this folder's name. Sends nothing.
# Usage: [RUN_SECONDS=60] [PS5_SDK=folder] [PS5_IMAGE=name] bash apps/NAME/build.sh     scripts/kit.sh has the defaults.
# RUN_SECONDS: the program ends by itself after so long. For a first run on the console.
# Try it on your computer first: python3 scripts/try_laptop.py NAME.
set -euo pipefail
if [[ $# -ne 0 ]]; then sed -n '2,5s/^# //p' "$0"; exit "$([[ $1 == -h || $1 == --help ]] && echo 0 || echo 2)"; fi

here=$(cd "$(dirname "$0")" && pwd) root=$(cd "$(dirname "$0")/../.." && pwd)
name=$(basename "$here")
source "$root/scripts/kit.sh"
rm -rf "$root/build/$name"              # a failed build must not leave the old program
write_shaders                           # for gpu.h: no graphics chip here
python3 "$root/scripts/assets.py" "$here/assets" "$work" /work       # your pictures and sounds
flags=(-Wall -Wextra -Werror -Wno-unused-function -DBEAKLAB_APP_END -I/work)
"${box[@]}" /sdk/bin/prospero-clang "${flags[@]}" "-DNAME=\"$name\"" -O2 -c /apps/island-ps5/leave.c -o /work/leave.o
"${box[@]}" /sdk/bin/prospero-clang++ "${flags[@]}" "-DNAME=\"$name\"" -DRUN_SECONDS="${RUN_SECONDS:-0}" -std=gnu++17 -O2 -mssse3 -Wno-unused-command-line-argument -o "/work/$name.elf" \
  "/apps/$name/main.cpp" /work/leave.o -lSceSystemService
finish "$name"
mkdir -p "$root/build/$name"
mv "$root/build/$name.elf" "$root/build/$name/"
sed "s|/starter/starter\.elf|/$name/$name.elf|" "$here/homebrew.js" >"$root/build/$name/homebrew.js"
[[ ! -d $here/sce_sys ]] || cp -r "$here/sce_sys" "$root/build/$name/"
echo "Copy the folder build/$name to /data/homebrew/$name on the console"
