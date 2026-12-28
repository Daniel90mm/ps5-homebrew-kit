"""Turn a Bonsai 2 GGUF into the file the engine loads, and print what it takes of the console's memory.

  uv run --no-project --with numpy model/bonsai_convert.py map MODEL.gguf      sizes only, nothing written
  uv run --no-project --with numpy model/bonsai_convert.py convert MODEL.gguf  writes MODEL.beak and MODEL.json,
      and the MTP head alone as MODEL.mtp.beak and MODEL.mtp.json, so that its format can change by itself
      (--only mtp: just the MTP head)

The weights are only read as data; nothing here runs the model. The .json names every part of the .beak file as
[offset, bytes, kind, rows, columns]. Kinds: "group" is a ternary matrix with a scale per 128 columns in the
layout of sliced_group.s (group_pack.py); "group2" is two of them, one after the other, whose sum stands for a matrix
of the MTP head after signs and Hadamard on its input side (two_ternaries.py): only guesses come from it; "pq2_0", "ptq1_0", "q4_0" and "q8_0" are rows as the GGUF has them (the
embedding table, and the 27B's MTP matrices); "f32" is float32.
"""
import argparse
import ctypes
import json
import subprocess
import tempfile
from pathlib import Path

import numpy as np

import group_pack
import two_ternaries
from bonsai_gguf import F32, GGUF, PQ2_0, PTQ1_0, Q4_0, Q8_0

NAMES = {PQ2_0: "pq2_0", PTQ1_0: "ptq1_0", Q4_0: "q4_0", Q8_0: "q8_0", F32: "f32"}
CHUNK = 1024  # rows converted at a time, a multiple of 64
ALIGN = 256
MB = 1e6
FREE_MB = 4318 * 1.048576  # GPU memory Beak Lab has for a model (guides/language-model.md)


def kind_of(gguf, name):
    kind = gguf.tensors[name][0]
    if kind == Q8_0 and is_mtp(gguf, name):
        return "group2"
    return "group" if kind in (PQ2_0, PTQ1_0) and name != "token_embd.weight" else NAMES[kind]


def size_of(gguf, name):
    _, rows, row, _, length = gguf.tensors[name]
    kind = kind_of(gguf, name)
    if kind not in ("group", "group2"):
        return length
    assert rows % 64 == 0 and row % 128 == 0, (name, rows, row)
    return rows // 64 * group_pack.tile_bytes(row // 128) * (2 if kind == "group2" else 1)


def is_mtp(gguf, name):
    """The MTP head's blocks come after the trunk's."""
    if not name.startswith("blk."):
        return False
    arch = gguf.meta["general.architecture"]
    return int(name.split(".")[1]) >= gguf.meta[f"{arch}.block_count"] - gguf.meta[f"{arch}.nextn_predict_layers"]


def layout(gguf, mtp=False):
    """name: [offset, bytes, kind, rows, columns], and the bytes of the whole file: the MTP head's, or the rest."""
    parts, at = {}, 0
    for name, (_, rows, row, _, _) in gguf.tensors.items():
        if is_mtp(gguf, name) != mtp:
            continue
        size = size_of(gguf, name)
        parts[name] = [at, size, kind_of(gguf, name), rows, row]
        at += -(-size // ALIGN) * ALIGN
    if mtp:
        return parts, at
    count = sum(gguf.meta["prism.hadamard.sign_widths"])
    parts["signs"] = [at, count * 4, "f32", 1, count]
    return parts, at + -(-count * 4 // ALIGN) * ALIGN


def ternary_of(gguf, name, first, count):
    """Some rows as -1, 0, 1 [count, row] and their FP16 scales [count, row / 128]. Fails on any other weight."""
    kind = gguf.tensors[name][0]
    raw = gguf.packed(name, first, count)
    at = 0 if kind == PQ2_0 else 26
    scales = np.frombuffer(np.ascontiguousarray(raw[:, at:at + 2]).tobytes(), np.float16).reshape(count, -1)
    values = gguf.rows(name, first, count)
    steps = np.repeat(scales.astype(np.float32), 128, axis=1)
    ternary = np.rint(np.divide(values, steps, out=np.zeros_like(values), where=steps != 0)).astype(np.int8)
    assert np.abs(ternary).max() <= 1, f"{name}: a weight outside -1, 0, 1"
    assert np.array_equal(ternary * steps, values), f"{name}: scale times trit is not the weight"
    return ternary, scales


def signs_of(gguf, row):
    """The signs of an input of this width; the MTP head's joined input takes those of the model's width twice."""
    values, first = np.array(gguf.meta["prism.hadamard.sign_values"], np.float32), 0
    for width in gguf.meta["prism.hadamard.sign_widths"]:
        if width == row:
            return values[first:first + width]
        first += width
    return np.tile(values[:row // 2], 2)


def convert(gguf, out_path, mtp=False):
    parts, size = layout(gguf, mtp)
    if not size:
        return
    out = np.memmap(out_path, np.uint8, "w+", shape=(size,))
    names = [name for name in parts if name in gguf.tensors]
    for number, name in enumerate(names):
        at, length, kind, rows, _ = parts[name]
        if kind == "group":
            end = at
            for first in range(0, rows, CHUNK):
                data = group_pack.pack_group(*ternary_of(gguf, name, first, min(CHUNK, rows - first)))
                out[end:end + len(data)] = np.frombuffer(data, np.uint8)
                end += len(data)
            assert end == at + length
        elif kind == "group2":
            half, signs = length // 2, signs_of(gguf, parts[name][4])
            for first in range(0, rows, CHUNK):
                count = min(CHUNK, rows - first)
                ternary, scales = two_ternaries.fit(two_ternaries.turn(gguf.rows(name, first, count), signs))
                for n in range(2):
                    data = group_pack.pack_group(ternary[n], scales[n])
                    start = at + n * half + first // 64 * (half // (rows // 64))
                    out[start:start + len(data)] = np.frombuffer(data, np.uint8)
        else:
            out[at:at + length] = gguf.packed(name).reshape(-1)
        print(f"\r{number + 1} of {len(names)} {name:40}", end="", flush=True)
    if not mtp:
        at, length = parts["signs"][:2]
        out[at:at + length] = np.array(gguf.meta["prism.hadamard.sign_values"], np.float32).view(np.uint8)
    out.flush()
    meta = {k: v for k, v in gguf.meta.items() if not k.startswith(("tokenizer.", "prism.hadamard.sign_values"))}
    out_path.with_suffix(".json").write_text(json.dumps({"meta": meta, "parts": parts}))
    print(f"\n{out_path}: {size / MB:.0f} MB")


def memory_map(gguf, positions, slots):
    """What the model needs on the console, in MB (10^6 bytes)."""
    arch = gguf.meta["general.architecture"]
    get = lambda key: gguf.meta[f"{arch}.{key}"]
    parts = {**layout(gguf)[0], **layout(gguf, True)[0]}
    layers = get("block_count") - get("nextn_predict_layers")
    full = layers // get("full_attention_interval")
    groups = {"trunk matrices": 0, "output head": 0, "embedding": 0, "MTP head": 0, "small floats and signs": 0}
    for name, (_, size, kind, _, _) in parts.items():
        key = ("MTP head" if name != "signs" and is_mtp(gguf, name) else "output head" if name == "output.weight"
               else "embedding" if name == "token_embd.weight" else "trunk matrices" if kind == "group"
               else "small floats and signs")
        groups[key] += size / MB
    state = get("ssm.time_step_rank") * get("ssm.state_size") ** 2 * 4
    conv = (get("ssm.conv_kernel") - 1) * (2 * get("ssm.group_count") + get("ssm.time_step_rank")) * get("ssm.state_size") * 4
    pair = 2 * get("attention.head_count_kv") * get("attention.key_length")  # values of k and v a position
    groups[f"linear attention states, {layers - full} layers, {slots} copies"] = slots * (layers - full) * (state + conv) / MB
    groups[f"keys and values FP16, {full} full layers, {positions} positions"] = full * pair * 2 * positions / MB
    groups[f"MTP keys and values FP16, {positions} positions"] = pair * 2 * positions / MB
    total = sum(groups.values())
    for key, mb in groups.items():
        print(f"{key:66} {mb:8.1f} MB")
    print(f"{'total':66} {total:8.1f} MB of {FREE_MB:.0f}: {FREE_MB - total:.0f} MB left for work buffers")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["map", "convert"])
    parser.add_argument("model", type=Path)
    parser.add_argument("--positions", type=int, default=8192)
    parser.add_argument("--only", choices=["mtp"], help="convert: only the MTP head")
    parser.add_argument("--slots", type=int, default=3, help="copies of the linear attention state, to roll back")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as box:
        lib = Path(box) / "decode.so"
        subprocess.run(["gcc", "-O3", "-mavx2", "-mf16c", "-fopenmp", "-shared", "-fPIC",
                        str(Path(__file__).with_name("bonsai_decode.c")), "-o", str(lib)], check=True)
        gguf = GGUF(args.model)
        gguf.lib = ctypes.CDLL(str(lib))
        if args.command == "map":
            memory_map(gguf, args.positions, args.slots)
        else:
            assert args.model.suffix == ".gguf"
            if not args.only:
                convert(gguf, args.model.with_name(args.model.stem + ".beak"))
            convert(gguf, args.model.with_name(args.model.stem + ".mtp.beak"), mtp=True)


if __name__ == "__main__":
    main()
