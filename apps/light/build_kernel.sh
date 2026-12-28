#!/usr/bin/env bash
# Compile the kernels of FILE.cl for the PS5's graphics chip and write them to OUT.h as "static struct Kernel NAME_kernel" (chip.h).
# Usage: build_kernel.sh FILE.cl OUT.h [-DNAME=VALUE ...]     includes come from this folder; PS5_IMAGE as in scripts/kit.sh
# Fails when a kernel needs a stack, a call, a table outside its code, or settings that chip.c does not make. Runs nothing.
set -euo pipefail
if [[ $# -lt 2 ]]; then sed -n '2,4s/^# //p' "$0"; exit "$([[ ${1:-} == -h || ${1:-} == --help ]] && echo 0 || echo 2)"; fi
here=$(cd "$(dirname "$0")" && pwd)
file=$(realpath "$1") out=$2
shift 2
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
printf 's_dcache_inv\ns_waitcnt lgkmcnt(0)\n' >"$work/first.s"
podman run --rm --network none --security-opt label=disable -v "$here:/light:ro" -v "$(dirname "$file"):/from:ro" -v "$work:/work" \
  "${PS5_IMAGE:-ps5-homebrew:clang-18}" sh -ec 'name=$1; shift
    clang -x cl -cl-std=CL2.0 -target amdgcn-amd-amdhsa -mcpu=gfx1013 -mwavefrontsize64 -mno-amdgpu-ieee -nogpulib -O3 \
      -cl-fast-relaxed-math -cl-denorms-are-zero -Wall -Werror -Wno-unused-function -I/light "$@" -S "/from/$name" -o /work/k.s
    clang -target amdgcn-amd-amdhsa -mcpu=gfx1013 -mwavefrontsize64 -c -x assembler /work/k.s -o /work/k.o
    clang -target amdgcn -mcpu=gfx1013 -mwavefrontsize64 -c -x assembler /work/first.s -o /work/first.o' sh "$(basename "$file")" "$@"
python3 "$here/kernel_table.py" "$work/k.o" "$work/first.o" "$work/k.s" >"$work/out.h"
mv "$work/out.h" "$out"
