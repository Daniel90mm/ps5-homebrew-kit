#!/usr/bin/env python3
"""Write the bundle that lets a program on the PS5 run a Bonsai model without the laptop (apps/mind/engine.h).

  bonsai_bundle.py [--model GGUF] [--out FILE]     default: mind.bundle, beside the model. Never commit it.

bonsai_engine.py builds everything as for a PS5 on the network, but its Lab only writes down what is sent: shaders,
tables and command lists. Nothing is connected to. The wide path, with the MTP head's one guess a pass.

The two pools lie elsewhere in each start of a program, so the bundle has the place of every address in the lists. To
find one that was missed, all is recorded for two pairs of addresses: moved to the second pair, the first record must
become the second, byte for byte.

The file, all little endian: HEADER (its fields are those of Header in engine.h), then LISTS lists, 2 files, the blocks
of memory to fill, the places of the addresses, and the bytes of the blocks.
"""
import argparse
import functools
import itertools
import struct
import zlib
from pathlib import Path
from types import SimpleNamespace

import ps5lab  # before the engines
import beaklab
import bonsai_engine
from beaklab import CACHED, GPU, MB
from falcon_engine import CONTEXT, TIMES

MAGIC = b"MINDBND1"
HEADER, LIST, FILE, BLOCK, PLACE = map(struct.Struct, ("<8sQ14I2Q", "<3I", "<104s4I2Q", "<2I3Q", "<2IQ"))
LISTS = "begin", "resume", "prompt", "prompt_pair", "pick", "prompt mtp1", "prompt_pair mtp1", "mtp1"
FIRST_LIST = 0x10000                    # in the CACHED pool, after the marker, the fence and the times
SAMPLE = MB                             # of a model file: this much at its start, middle and end is checked
SIZES = 64 * MB, 3840 * MB              # Beak Lab's pools on the PS5
BASES = (0x2_0020_0000, 0x4_0000_0000), (0x13_5740_0000, 0x25_9AC0_0000)       # any two pairs with no half in common


class Engine(bonsai_engine.Engine):
    """Each list counts its fence values from 1. That is safe because a list ends by setting the fence to 0."""

    def write_list(self, *args, **more):
        ps5lab.fences = itertools.count(1)
        return super().write_list(*args, **more)

    def run(self, *args, **more):
        ps5lab.fences = itertools.count(1)
        return super().run(*args, **more)


class Recorder(ps5lab.Lab):
    """A Lab that keeps what is written and submitted, and reads zeros."""

    def __init__(self, base, files):
        self.base, self.size, self.files = base, SIZES, files
        self.places, self.answers, self.writes, self.submitted = {}, [], [], []
        ps5lab.fence_at = base[CACHED] + ps5lab.FENCE

    def send(self, requests):
        for request in requests:
            _, command, pool, _, offset, size = struct.unpack_from("<4I2Q", request)
            data, value, answer = request[32:], 0, b""
            if command == beaklab.WRITE:
                self.writes.append((pool, offset, data))
            elif command == beaklab.READ:
                answer = bytes(size)
            elif command == beaklab.LOAD:
                value = self.files[data.decode()]
            else:
                assert command == beaklab.SUBMIT, command
                self.submitted.append(next(d for p, at, d in reversed(self.writes) if (p, at) == (pool, offset)))
            self.answers.append((value, answer))

    def receive(self):
        return self.answers.pop(0)


def record(model, base, stop=None):
    """The engine and {list: (words, bytes of one pass)}, as built for pools at these addresses. stop: the tokens that end
    an answer, for a model without a vocabulary."""
    files = {p.name: p.stat().st_size for p in (model.with_suffix(".beak"), model.with_suffix(".mtp.beak"))}
    lab = Recorder(base, files)
    kind = type("Recorded", (Engine,), {"tokens": SimpleNamespace(stop=set(stop))} if stop else {})
    real, beaklab.Lab = beaklab.Lab, lambda ip: lab
    try:
        engine = kind("recorded", model, "wide")
    finally:
        beaklab.Lab = real
    engine.load_guess("mtp1")
    built = len(lab.writes)
    for position in (0, 1):
        engine.begin([0], position)
    lists = {name: (data, len(data)) for name, data in zip(LISTS, lab.submitted)}
    for name in LISTS[2:]:
        at, each, whole = engine.lists[name]
        data, = (d for pool, place, d in lab.writes[:built] if (pool, place) == (CACHED, at))
        assert len(data) == whole == each * engine.batch + 4 * len(engine.done()), name
        lists[name] = data, each
    del lab.writes[built:]
    return engine, lists


def packets(words):
    at = 0
    while at < len(words):
        count = (words[at] >> 16 & 0x3FFF) + 1
        assert words[at] >> 30 == 3 and at + 1 + count <= len(words), f"word {at} starts no packet"
        yield words[at] >> 8 & 0xFF, at + 1, words[at + 1:at + 1 + count]
        at += 1 + count


def find_places(words, base, size):
    """(word, pool, offset, shift) of each address: words[word] and the next one hold (base + offset) >> shift."""
    for kind, at, body in packets(words):
        if kind == ps5lab.SET_REGISTERS and body[0] == (0xB830 - 0xB000) >> 2:
            word, shift = at + 1, 8                                 # where the shader starts
        elif kind == ps5lab.SET_REGISTERS and body[0] == (0xB900 - 0xB000) >> 2:
            word, shift = at + 1, 0                                 # the description of all GPU memory
        elif kind in (ps5lab.RELEASE, ps5lab.WAIT):
            word, shift = at + (2 if kind == ps5lab.RELEASE else 1), 0
        else:
            continue
        address = (words[word] | words[word + 1] << 32) << shift
        pool = next((p for p in (CACHED, GPU) if base[p] <= address < base[p] + size[p]), None)
        assert pool is not None, f"word {word} points to {address:#x}, outside the pools"
        yield word, pool, address - base[pool], shift


def moved(words, places, base):
    words = list(words)
    for word, pool, offset, shift in places:
        address = base[pool] + offset >> shift
        words[word:word + 2] = address & 0xFFFFFFFF, address >> 32
    return words


def check_waits(words, base, starts):
    """Sent again and again, from any of its passes on, a list never finds the value of a wait there before its time, and
    ends with the fence at 0 and then the marker."""
    fence = 0
    for _ in range(2):
        for start in starts:
            waiting = marked = False
            for kind, _, body in packets(words[start:]):
                assert not marked, "a packet after the marker"
                assert not waiting or kind == ps5lab.WAIT, "a fence that nobody waits for"
                if kind == ps5lab.WAIT:
                    assert body[3] == fence and waiting and body[1] | body[2] << 32 == base[CACHED] + ps5lab.FENCE
                    waiting = False
                elif kind == ps5lab.RELEASE and body[1] == 0x20000000:
                    at = (body[2] | body[3] << 32) - base[CACHED]
                    assert at in (ps5lab.FENCE, beaklab.LABEL), hex(at)
                    marked = at == beaklab.LABEL
                    if marked:
                        assert body[4] == 1 and fence == 0, "the fence is not 0 at the end"
                    else:
                        assert body[4] != fence, "this value is there already"
                        fence, waiting = body[4], body[4] != 0
            assert marked, "no marker"


def identity(path):
    size = path.stat().st_size
    with path.open("rb") as file:
        sums = []
        for at in (0, max(0, size // 2 - SAMPLE // 2), max(0, size - SAMPLE)):
            file.seek(at)
            sums.append(zlib.crc32(file.read(SAMPLE)))
    return sums, size


def bundle(model, stop=None):
    """The bytes of the file, and a line about each part."""
    model = Path(model)
    real, beaklab.assemble = beaklab.assemble, functools.cache(beaklab.assemble)      # the shaders do not depend on the addresses
    try:
        (engine, lists), (_, other) = [record(model, base, stop) for base in BASES]
        same = [e.lab.writes for e in (engine, _)]
    finally:
        beaklab.assemble = real
    memory = [[(at, d) for pool, at, d in writes if pool == GPU] for writes in same]
    keep = [(at, d) for at, d in memory[0] if at < engine.loaded]       # after it: what tells the laptop what is loaded
    assert keep == [(at, d) for at, d in memory[1] if at < engine.loaded], "a shader or a table holds an address"

    at, entries, blocks, places, used = FIRST_LIST, [], [], [], set()
    for name in LISTS:
        data, each = lists[name]
        words = struct.unpack(f"<{len(data) // 4}I", data)
        found = list(find_places(words, BASES[0], SIZES))
        wanted = struct.unpack(f"<{len(other[name][0]) // 4}I", other[name][0])
        assert tuple(moved(words, found, BASES[1])) == wanted, f"{name}: an address was missed"
        assert len(words) < 1 << 20, f"{name}: {len(words)} words are too many for one submission"
        check_waits(words, BASES[0], range(0, len(words) - 24, each // 4) if name not in LISTS[:2] else [0])
        for kind, _, body in packets(words):
            if kind == ps5lab.SET_REGISTERS and body[0] == (0xB900 - 0xB000) >> 2:
                used.update(body[5:])
        entries.append((at, each, len(data)))
        blocks.append((CACHED, at, data))
        places += [(at + word * 4, pool | shift << 8, offset) for word, pool, offset, shift in found]
        at = bonsai_engine.up(at + len(data), 256)
    shared = at
    # The narrow path's tables: left out, unless a job has a number that could be a place in them.
    spare = [range(engine.work[f"{i}.dense"], engine.work[f"{i}.dense"] + 1) for i, full in enumerate(engine.cfg["full"]) if not full]
    dropped = {r.start for r in spare if r.start not in used}
    blocks += [(GPU, at, d) for at, d in keep if at not in dropped]
    head = engine.mtp
    need = max(at + len(d) for at, d in keep)
    assert need <= SIZES[GPU] and shared <= SIZES[CACHED]

    files = [(engine.cfg["packed"], 0), (head.packed, head.base)]
    stops = (sorted(engine.cfg["eos"]) + 2 * [0xFFFFFFFF])[:2]
    first = HEADER.size + len(LISTS) * LIST.size + 2 * FILE.size + len(blocks) * BLOCK.size + len(places) * PLACE.size
    table, body = [], []
    for pool, at, data in blocks:
        zeros = not any(data)
        table.append(BLOCK.pack(pool, 0, at, len(data), 0 if zeros else first + sum(map(len, body))))
        if not zeros:
            body.append(data)
    rest = [LIST.pack(*entry) for entry in entries]
    for path, at in files:
        sums, size = identity(path)
        assert len(path.name.encode()) < 104, path.name
        rest.append(FILE.pack(path.name.encode(), *sums, 0, at, size))
    rest = b"".join([*rest, *table, *(PLACE.pack(*p) for p in places), *body])
    w = engine.work

    def header(crc):
        return HEADER.pack(MAGIC, HEADER.size + len(rest), crc, CONTEXT, engine.cfg["vocab"], engine.lanes, engine.batch, TIMES,
                           *stops, w["tokens"], w["position"], w["best"], w["limit"], len(blocks), len(places), shared, need)
    data = header(zlib.crc32(header(0)[20:] + rest)) + rest
    told = [f"{len(data) / 1e6:.1f} MB: {len(blocks)} blocks, {len(places)} addresses in {len(LISTS)} lists",
            f"needs {shared / MB:.1f} MB of shared memory and {need / MB:.1f} MB of graphics memory"]
    return data, told


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", type=Path, default=bonsai_engine.DEFAULT_MODEL, help="Bonsai GGUF, with its .beak files next to it")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    out = args.out or args.model.with_name("mind.bundle")
    data, told = bundle(args.model)
    out.write_bytes(data)
    print(out, *told, sep="\n")


if __name__ == "__main__":
    main()
