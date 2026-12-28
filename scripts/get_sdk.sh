#!/usr/bin/env bash
# Get the ps5-payload-sdk that these programs were built with: release v0.50, with crt1.o (the start of each program) built from
# commit dfcd88c, which knows firmware 14.40 and 14.42. Needs curl, git, unzip, podman and the image of ./Containerfile.
# Usage: bash scripts/get_sdk.sh FOLDER      FOLDER must not exist. Afterwards: export PS5_SDK=FOLDER
set -euo pipefail
if [[ $# -ne 1 || $1 == -* ]]; then sed -n '2,4s/^# //p' "$0"; exit "$([[ ${1:-} == -h || ${1:-} == --help ]] && echo 0 || echo 2)"; fi

[[ ! -e $1 ]] || { echo "$1 exists already" >&2; exit 1; }
image=${PS5_IMAGE:-ps5-homebrew:clang-18} from=https://github.com/ps5-payload-dev/sdk
podman image exists "$image" || { echo "No image $image. Make it first: guides/set-up.md" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -fsSL -o "$work/sdk.zip" "$from/releases/download/v0.50/ps5-payload-sdk.zip"
echo "2993a69e52fea04a32bf1753318fc60b3f918ab635bdf946870e7d1849557bb2  $work/sdk.zip" | sha256sum -c --quiet
unzip -q "$work/sdk.zip" -d "$work"
git clone -q "$from" "$work/source"
git -C "$work/source" checkout -q dfcd88c
printf '#!/bin/sh\ncase $1 in --bindir) echo /usr/lib/llvm-18/bin;; *) echo 18.0;; esac\n' >"$work/llvm-config"
chmod +x "$work/llvm-config"
podman run --rm --network none --security-opt label=disable -v "$work:/work" -e LLVM_CONFIG=/work/llvm-config "$image" \
  make -s -C /work/source/crt crt1.o
cp "$work/source/crt/crt1.o" "$work/ps5-payload-sdk/target/lib/crt1.o"
mkdir -p "$(dirname "$1")"
mv "$work/ps5-payload-sdk" "$1"
echo "The SDK is in $1. Now: export PS5_SDK=$1"
