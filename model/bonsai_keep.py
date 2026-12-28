#!/usr/bin/env python3
"""Write mind.keep, which lets engine.h keep the start of a text it has read (guides/language-model.md). Never commit it.

  bonsai_keep.py [--model GGUF]      reads mind.bundle beside the model and writes mind.keep there
  bonsai_keep.py -h                  this text

Where the model's memory of a text lies: for each linear layer the state, its waiting updates and the ring of the
convolution; for each full layer, and the guesses' head, the keys and values. And copy.s, which copies them. The file
belongs to one bundle, by its checksum: make it again after the bundle.

Little endian: HEADER, then (offset, bytes) of each area, the offset of each cache, and the code of copy.s.
"""
import argparse
import struct
import zlib
from pathlib import Path

import bonsai_bundle  # first: it changes beaklab for the PS5
import beaklab
import bonsai_engine
from bonsai_wide import BASES

MAGIC = b"MINDKEP1"
HEADER = struct.Struct("<8s8I")         # struct Kept in engine.h
UNIT = 4096                             # copy.s
ROWS, ROW_BYTES = 64, 512               # a cache is, for each key head, blocks of 64 places of 512 bytes (bonsai_qkv.s)


def keep(model, check, stop=None):
    """The bytes of mind.keep for the bundle with this checksum."""
    engine, _ = bonsai_bundle.record(Path(model), bonsai_bundle.BASES[0], stop)
    cfg, w, head = engine.cfg, engine.work, engine.mtp
    areas, caches = [(head.at["ring"], 8 * 16384), (w["hook_final"], cfg["width"] * 4)], [head.at["keys"], head.at["values"]]
    for i, full in enumerate(cfg["full"]):
        if full:
            caches += [w[f"{i}.keys"], w[f"{i}.values"]]
        else:
            state = engine.stride["state"]
            areas += [(w[f"{i}.states"], state + BASES + UNIT), (w[f"{i}.ring"], engine.stride["ring"])]
    assert all(size % UNIT == 0 for _, size in areas)
    code = beaklab.assemble("wide/copy")
    body = b"".join([*(struct.pack("<2Q", *a) for a in areas), *(struct.pack("<Q", c) for c in caches), code])
    return HEADER.pack(MAGIC, check, zlib.crc32(body), len(areas), len(caches), cfg["kv_heads"],
                       bonsai_engine.CONTEXT * ROW_BYTES, ROWS * ROW_BYTES, len(code)) + body


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", type=Path, default=bonsai_engine.DEFAULT_MODEL, help="Bonsai GGUF, with mind.bundle next to it")
    model = parser.parse_args().model
    with model.with_name("mind.bundle").open("rb") as file:
        magic, _, check = bonsai_bundle.HEADER.unpack(file.read(bonsai_bundle.HEADER.size))[:3]
    assert magic == bonsai_bundle.MAGIC, "mind.bundle is of another version"
    data = keep(model, check)
    model.with_name("mind.keep").write_bytes(data)
    print(f"{model.with_name('mind.keep')}: {len(data)} bytes")


if __name__ == "__main__":
    main()
