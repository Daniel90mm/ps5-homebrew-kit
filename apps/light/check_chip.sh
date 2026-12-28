#!/usr/bin/env bash
# Compile a look for the PS5's graphics chip and say what it costs. Runs nothing. Usage: check_chip.sh FILE.h FUNCTION
# FUNCTION is "float3 FUNCTION(Frame f, float x, float y)". Fails when it needs a stack, a call or an unknown function.
set -euo pipefail
if [[ $# -ne 2 ]]; then sed -n '2,3s/^# //p' "$0"; exit "$([[ ${1:-} == -h || ${1:-} == --help ]] && echo 0 || echo 2)"; fi
here=$(cd "$(dirname "$0")" && pwd)
file=$(realpath "$1")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
cat >"$work/k.cl" <<END
#include "gpuc.h"
#include "/look/$(basename "$file")"
__attribute__((reqd_work_group_size(8, 8, 1))) kernel void look(GLOBAL float4 *restrict out, CONSTANT Frame *restrict frame)
{
    const Frame f = *frame;
    const uint x = __builtin_amdgcn_workgroup_id_x() * 8 + __builtin_amdgcn_workitem_id_x();
    const uint y = __builtin_amdgcn_workgroup_id_y() * 8 + __builtin_amdgcn_workitem_id_y();
    const float3 c = $2(f, (float)x + 0.5f, (float)y + 0.5f);
    out[y * f.width + x] = f4(c.x, c.y, c.z, 1.0f);
}
END
podman run --rm --network none --security-opt label=disable -v "$here:/light:ro" -v "$(dirname "$file"):/look:ro" -v "$work:/work" \
  "${PS5_IMAGE:-ps5-homebrew:clang-18}" clang -x cl -cl-std=CL2.0 -target amdgcn-amd-amdhsa -mcpu=gfx1013 -mwavefrontsize64 -nogpulib -O3 \
  -cl-fast-relaxed-math -cl-denorms-are-zero -Wall -Werror -Wno-unused-function -I/light -S /work/k.cl -o /work/k.s
stack=$(awk '/.amdhsa_private_segment_fixed_size/{print $2}' "$work/k.s")
calls=$(grep -c 's_swappc\|@rel32' "$work/k.s" || true)
echo "$2: $(grep -cE '^\s+(v_|s_|global_|image_|buffer_)' "$work/k.s") instructions, $(awk '/.amdhsa_next_free_vgpr/{print $2}' "$work/k.s") vector registers, stack $stack, calls $calls"
[[ $stack == 0 && $calls == 0 ]]
