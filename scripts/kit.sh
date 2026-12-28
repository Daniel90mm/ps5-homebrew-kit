# What the build scripts in apps/ share. Not a program: a build script sets "root" to this repository and sources it.
#
#   PS5_SDK    the ps5-payload-sdk. Not set: $PS5_PAYLOAD_SDK, then /opt/ps5-payload-sdk (the place in the SDK's own guide).
#   PS5_IMAGE  the podman image with clang 18, made from ./Containerfile. Not set: ps5-homebrew:clang-18.
#   MODELS     the folder with hearing.bin and the files of the language model. Not set: build/models here.
#
# After it: $work is a folder that goes away at the end and is /work in the container; "${box[@]}" COMMAND runs a command in
# the container, without a network, with the SDK at /sdk and apps/ at /apps; "${toolkit[@]}" is the same without the image's name.
PS5_SDK=${PS5_SDK:-${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}}
PS5_IMAGE=${PS5_IMAGE:-ps5-homebrew:clang-18}
MODELS=${MODELS:-$root/build/models}
export PS5_IMAGE MODELS
[[ -x $PS5_SDK/bin/prospero-clang ]] || { echo "No ps5-payload-sdk in $PS5_SDK. Set PS5_SDK. guides/set-up.md" >&2; exit 1; }
podman image exists "$PS5_IMAGE" || { echo "No image $PS5_IMAGE. Make it (guides/set-up.md) or set PS5_IMAGE." >&2; exit 1; }
mkdir -p "$root/build"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# The SDK's compiler asks llvm-config where clang is.
printf '#!/bin/sh\ncase $1 in --version) echo 18.0;; --bindir) echo /usr/lib/llvm-18/bin;; *) exit 1;; esac\n' >"$work/llvm-config"
chmod +x "$work/llvm-config"
toolkit=(podman run --rm --network none --security-opt label=disable -v "$PS5_SDK:/sdk:ro" -v "$root/apps:/apps:ro" -v "$work:/work"
  -e LLVM_CONFIG=/work/llvm-config)
box=("${toolkit[@]}" "$PS5_IMAGE")

# shaders.h, which gpu.h includes. "real": with the first small job that chip_open and machine_open run. Else only names.
write_shaders() {
  local name
  for name in read touch clock; do echo "static const unsigned char ${name}_code[4] = {0};"; done >"$work/shaders.h"
  if [[ ${1:-} != real ]]; then echo "static const unsigned char fill_code[4] = {0};" >>"$work/shaders.h"; return; fi
  "${box[@]}" sh -ec 'clang --target=amdgcn -mcpu=gfx1013 -mwavefrontsize64 -c -x assembler /apps/gpu-memory/fill.s -o /work/fill.o
    ld.lld --oformat binary -Ttext 0 /work/fill.o -o /work/fill.bin'
  { echo "static const unsigned char fill_code[] = {"; od -An -v -tx1 "$work/fill.bin" | sed 's/ \(..\)/0x\1,/g'; echo '};'; } >>"$work/shaders.h"
}

# Checks $work/NAME.elf and moves it to build/. A failed build leaves no program there.
finish() {
  python3 "$root/scripts/check_elf.py" "$work/$1.elf"
  mv "$work/$1.elf" "$root/build/$1.elf"
  echo "Built $root/build/$1.elf"
}
