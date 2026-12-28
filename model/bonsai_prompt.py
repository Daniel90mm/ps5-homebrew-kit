#!/usr/bin/env python3
"""Write mind.wide, which lets engine.h read a text 16 tokens a pass (guides/language-model.md). Never commit it.

  bonsai_prompt.py [--model GGUF]      reads mind.bundle beside the model and writes mind.wide there
                                       (uv run --no-project --with numpy --with 'tokenizers<1' python model/...)
  bonsai_prompt.py -h                  this text

A pass of 3 tokens waits for the weights to come out of memory, so more tokens in the same pass cost little until the
arithmetic is the limit. The list here is bonsai_wide.py's, made for 16 vectors, with these shaders of its own in
model/shaders/wide: the matrices on bytes (matrix.s), and the state, the convolution and the end of a pass, which take only the
first n of the 16: n is a word in memory (begin.s), so one list reads any 1 to 16 tokens. The tokens of a pass change the
state one after the other, as before, with the same operations: the numbers are the same bit for bit.
After it the guesses' head gets its rows for the tokens read, and the narrow lists go on as if they had read the text.

The file belongs to one bundle, by its checksum: make it again after the bundle. Without it all works as before. Its
memory lies behind the bundle's. Little endian: HEADER, the places of the addresses (bonsai_bundle.PLACE), the list, the
shaders.
"""
import argparse
import contextlib
import copy
import functools
import itertools
import struct
import zlib
from pathlib import Path

import bonsai_bundle  # first: it changes beaklab for the PS5
import beak_engine
import beaklab
import bonsai_engine
import bonsai_mtp
import bonsai_wide
import gcn_decode
import gfx10_check
import ps5lab
from beaklab import CACHED, GPU, MB
from falcon_engine import CONTEXT

LANES = 16
SITE = LANES * 512                      # bytes of largest values for each turned input
MAGIC = b"MINDWID1"
HEADER = struct.Struct("<8s8I2Q")       # struct Wide in engine.h
FOLDER = beaklab.ROOT / "model/shaders/wide"
UNTIL = 128                             # begin.s: in "places", the place to stop at
LIST_ROOM = 65536                       # engine.h: its list of copies lies between the bundle's lists and this one


# v_msad_u8, which the PS4's shaders do not use: how the checker reads it. LLVM gives it no slower rate than v_add_f32.

MSAD, MSAD_CODE = "v_msad_u8", 369


def teach():
    """Lets gcn_decode and gfx10_check know v_msad_u8."""
    if MSAD in gcn_decode.THREE:
        return
    gcn_decode.VOP3[MSAD_CODE] = MSAD
    gcn_decode.THREE.add(MSAD)
    gcn_decode.VOP3_ONLY[MSAD] = MSAD_CODE
    gfx10_check.PAIRS[MSAD] = gfx10_check.EXACT
    plain = gcn_decode.decode_one

    def decode_one(code, at):
        inst = plain(code, at)
        if inst.name == MSAD:           # decode_one takes numbers from 353 on for two operands
            inst.src = (*inst.src[:2], struct.unpack_from("<I", code, at + 4)[0] >> 18 & 511)
        return inst
    gcn_decode.decode_one = decode_one


# Shaders that are others with a few lines changed.

def between(text, first, last):
    start = text.index(first)
    return text[start:text.index(last, start)]


def changed(text, *changes):
    for old, new in changes:
        assert text.count(old) == 1, f"{text.count(old)} times: {old[:60]}"
        text = text.replace(old, new)
    return text


def matrix():
    rows = beaklab_source("sliced_group")
    return changed((FOLDER / "matrix.s").read_text(), ("// UNPACK:", between(rows, ".macro pair", "// Word w") + "// UNPACK:"))


def mix():
    """mix_parts.s without the ring and the updates' keys: it would write over what other vectors still read."""
    text = beaklab_source("mix_parts")
    return changed(text, (between(text, "  s_and_b32 s17, s13, 7 ", "  .irp a, 6, 7"), ""),
                   (between(text, "  s_cmp_ge_u32 s11, 16 ", "store:"), ""))


def state():
    """gla_replay.s for one token, n times over, and then always the new state and its place; no updates are kept.

    n comes from begin.s and is clamped again here. LANES must be 1; the per-lane address adds go away. The value
    load is waited for where it is used, so it overlaps the key product."""
    text = beaklab_source("gla_replay")
    store = between(text, "  s_waitcnt vmcnt(0)\n  .set c, 0\n  .rept 32\n  buffer_store", "kept:")
    return changed(
        text,
        ("  s_buffer_load_dword s26, s[0:3], s21 ", "  s_add_u32 s8, s8, 132\n  s_buffer_load_dword s8, s[0:3], s8     // n\n"
         "  s_buffer_load_dword s26, s[0:3], s21 "),
        ("  s_waitcnt lgkmcnt(0)\n  s_sub_u32 s27, s25, s26                 // updates to repeat\n",
         "  s_waitcnt lgkmcnt(0)\n  s_max_u32 s8, s8, 1                    // 1 .. 16 whatever the memory holds: with 0 the loop below would not end\n"
         "  s_min_u32 s8, s8, 16\n  s_sub_u32 s27, s25, s26                 // updates to repeat\n"),
        ("  v_mov_b32 v8, 0                         // key S\n  s_waitcnt vmcnt(0)\n  .set j, 0\n",
         "  v_mov_b32 v8, 0                         // key S\n  s_waitcnt vmcnt(1)                      // state ready, value may wait\n  .set j, 0\n"),
        ("  v_sub_f32 v4, v4, v8\n", "  s_waitcnt vmcnt(0)\n  v_sub_f32 v4, v4, v8\n"),
        ("  s_add_u32 s26, s17, lane*32768\n  buffer_load_dword v4, v3, s[0:3], s26 offen glc      // value\n",
         "  buffer_load_dword v4, v3, s[0:3], s17 offen glc      // value\n"),
        ("  s_add_u32 s26, s5, lane*4096\n  s_buffer_load_dwordx16 s[64:79], s[0:3], s26    // alpha\n"
         "  s_add_u32 s26, s26, 2048\n  s_buffer_load_dwordx16 s[80:95], s[0:3], s26    // beta\n",
         "  s_buffer_load_dwordx16 s[64:79], s[0:3], s5     // alpha\n  s_add_u32 s26, s5, 2048\n"
         "  s_buffer_load_dwordx16 s[80:95], s[0:3], s26    // beta\n"),
        ("  s_add_u32 s29, s16, lane*32768          // keys\n  s_buffer_load_dwordx16 s[32:47], s[0:3], s29\n"
         "  s_add_u32 s29, s29, 64\n",
         "  s_buffer_load_dwordx16 s[32:47], s[0:3], s16    // keys\n  s_add_u32 s29, s16, 64\n"),
        ("  s_add_u32 s29, s16, lane*32768\n  s_add_u32 s30, s15, lane*32768\n.macro chunk into\n",
         ".macro chunk into\n"),
        (".endm\n  chunk 32\n",
         ".endm\n  s_buffer_load_dwordx16 s[32:47], s[0:3], s16\n  s_buffer_load_dwordx16 s[48:63], s[0:3], s15\n"
         "  s_add_u32 s29, s16, 64\n  s_add_u32 s30, s15, 64\n"),
        ("  s_add_u32 s26, s9, lane*32768\n  buffer_store_dword v9, v3, s[0:3], s26 offen\n",
         "  buffer_store_dword v9, v3, s[0:3], s9 offen\n"),
        (between(text, "  s_cmp_eq_u32 s28, 0", "kept:"), "  s_add_u32 s25, s25, s8\n"),
        ("  .rept LANES\n", "next_token:\n  .rept LANES\n"),
        (between(text, "  s_add_u32 s26, s25, lane ", "  // S += key delta"), ""),
        ("  s_lshr_b32 s12, s11, 1                  // value head h\n",
         "  .if LANES != 1\n  .error \"wide state needs LANES 1\"\n  .endif\n  s_lshr_b32 s12, s11, 1                  // value head h\n"),
        ("  .set lane, lane + 1\n  .endr\n  s_endpgm\n", """  .set lane, lane + 1
  .endr
  s_add_u32 s17, s17, 32768
  s_add_u32 s16, s16, 32768
  s_add_u32 s15, s15, 32768
  s_add_u32 s9, s9, 32768
  s_add_u32 s5, s5, 4096
  s_sub_u32 s8, s8, 1
  s_cmp_lg_u32 s8, 0
  s_cbranch_scc1 next_token
""" + store + "  s_endpgm\n"))


def attend():
    """attend256.s for 16 vectors in one job: group x = 16 places * 16 + vector, so that waves side by side read the same keys."""
    return """  s_and_b32 s12, s9, 15
  s_lshr_b32 s9, s9, 4
  s_lshl_b32 s13, s12, 15
  s_add_u32 s4, s4, s13
  s_mul_i32 s13, s12, PARTS
  s_add_u32 s7, s7, s13
  s_lshl_b32 s13, s12, 2
  s_add_u32 s8, s8, s13
""" + beaklab_source("attend256")


CHANGED = {"wide matrix": matrix, "wide mix": mix, "wide state": state, "wide attend": attend}
beaklab_source = beaklab.source


def source(name):
    return CHANGED[name]() if name in CHANGED else beaklab_source(name)


def install():
    """Lets beaklab.assemble, for either chip, find the shaders above and know the instruction."""
    teach()
    beaklab.source = source


class Wide(bonsai_bundle.Engine):
    """An engine that is loaded, with memory and shaders for 16 vectors a pass: enough of one for bonsai_wide.steps and
    bonsai_mtp.Head.row_steps. base: the first free bytes of each pool. A pass starts at place 3 or later."""

    def __init__(self, engine, base):
        self.cfg, self.stride, self.lab, self.path = engine.cfg, engine.stride, engine.lab, "wide"
        cfg, stride = self.cfg, self.stride
        vector, hidden, result, parts = (stride[n] for n in ("vector", "hidden", "result", "parts"))
        self.attended = cfg["kv_heads"] * MB
        lanes = [("x", vector), ("z", vector), ("turned", hidden), ("gated", hidden), ("planes", 16384),
                 ("mixed", 32768), ("states_out", 32768), ("attended", vector), ("queries", 32768), ("gates", 16384),
                 ("attend_parts", self.attended), ("dense_parts", 4096), ("r0", result), ("r1", result), ("r2", result),
                 ("p0", parts), ("p1", parts), ("p2", parts), ("mtp_joined", vector), ("mtp_x", vector)]
        sites = 4 * cfg["layers"] + 2
        own, end = beak_engine.place([(name, LANES * size) for name, size in lanes]
                                     + [("finals", (3 + LANES) * vector), ("slots", bonsai_engine.up(max(sites * SITE, MB // 2 + SITE))), ("mtp_slots", 16 * SITE),
                                        ("factor", 256), ("places", 256)], base[GPU])
        self.live = engine.work
        self.work = engine.work | own | {"position": own["places"], "a": own["finals"] + 3 * vector}
        self.head = copy.copy(engine.mtp)
        self.head.engine = self
        self.head.at = engine.mtp.at | {name: own[f"mtp_{name}"] for name in ("joined", "x", "slots")}
        matrices = {bonsai_engine.group_of(cfg, n)[2:] for n, p in cfg["parts"].items()
                    if p[2] == "group" and n != "output.weight" and not n.startswith(f"blk.{cfg['layers']}.")} | {(64, 3)}
        specs = {f"group{groups}.{seg}.{LANES}": ("wide matrix", {"GROUPS": groups, "SEG": seg, "OUT_STRIDE": parts if seg > 1 else result},
                                                 64, 64, 84, 0) for groups, seg in sorted(matrices)}
        for name, each in (("bytes", vector), ("bytes_hidden", hidden)):
            specs[name] = (str(FOLDER / "bytes"), {"STRIDE": each, "TOP": bonsai_engine.TOP}, 64, 12, 16, 0)
        ring = {"YSTRIDE": parts, "INV_TOP": bonsai_engine.INV_TOP}
        specs |= {
            "mix_parts": ("wide mix", {"YSTRIDE": parts}, 64, 48, 32, 0),
            f"replay{LANES}": ("wide state", {"LANES": 1}, 64, 144, 100, 0),
            "attend": ("wide attend", {"CONTEXT": CONTEXT, "PARTS": self.attended}, 64, 64, 48, 0),
            "begin": (str(FOLDER / "begin"), {}, 64, 4, 16, 0),
            "next": (str(FOLDER / "next"), {}, 64, 8, 24, 0),
            "ring": (str(FOLDER / "ring"), ring, 64, 12, 16, 0),
        }
        self.start = engine.start | beak_engine.load_shaders(self.lab, specs, end)

    def job(self, shader, groups, *values):
        """The narrow lists' jobs, but where they have one for each vector and here is one for all: that, and no others."""
        if shader in ("pack", "pack_hidden"):       # turned, slot, planes, factor, 1.0, the slot to clear
            if values[3] != self.work["factor"]:
                return []
            shader, groups, values = shader.replace("pack", "bytes"), (groups, LANES), (*values[:3], values[5])
        elif shader == "attend":
            if values[4] != self.work["position"]:
                return []
            groups = groups[0] * LANES, groups[1]
        elif shader == "mix_parts":                 # for ring.s, a step later
            self.ring = values[1], values[5]
        elif shader.startswith("advance"):          # next.s does that
            return []
        return super().job(shader, groups, *values)

    def steps(self):
        """One pass that reads up to 16 tokens, as Engine.steps."""
        w, live, job, head = self.work, self.live, self.job, self.head
        width = self.cfg["width"]
        zero = self.zero([(w["slots"], 32768), (w["mtp_slots"], 16 * SITE)])[1]
        # mtp_before.s: the final vectors before the places p - 2, p - 1 and p, to lie in front of this pass's.
        yield "begin", [job("begin", 1, live["position"], w["places"]), *zero,
                        job("mtp_before", (width // 256, 3), w["finals"], head.at["ring"], live["position"], w["factor"])]
        for name, jobs in bonsai_wide.steps(self, False, LANES):
            if name.endswith(" state"):             # mix has read the ring: now it may change
                at, slots = self.ring
                jobs = [*jobs, job("ring", (width // 64, 3), w["p0"], at, slots, w["places"])]
            if name != "next":
                yield name, jobs
        yield "next", [job("next", (width // 256, 4), w["a"], live["hook_final"], head.at["ring"], live["position"], w["places"])]
        # The guesses' rows of the places p - 2 .. p + 13. The next pass, wide or narrow, makes the rest again or first.
        yield from head.row_steps(LANES, w["places"] + 192, w["finals"], 0, whole=False)

    def list(self):
        ps5lab.fences = itertools.count(1)          # as bonsai_bundle.Engine
        with sites():
            return self.words(self.steps(), 0) + self.done()


@contextlib.contextmanager
def sites():
    """bonsai_wide and bonsai_mtp place their slots by their own SITE, for up to 4 vectors."""
    kept = bonsai_wide.SITE, bonsai_mtp.SITE
    bonsai_wide.SITE = bonsai_mtp.SITE = SITE
    try:
        yield
    finally:
        bonsai_wide.SITE, bonsai_mtp.SITE = kept


def wide(model, bundle, stop=None):
    """The bytes of mind.wide for a bundle, given its first bytes, and a line about it."""
    install()
    _, _, check, *_, shared, graphics = bonsai_bundle.HEADER.unpack(bundle[:bonsai_bundle.HEADER.size])
    base = bonsai_engine.up(bonsai_engine.up(shared) + LIST_ROOM), bonsai_engine.up(graphics)
    real, beaklab.assemble = beaklab.assemble, functools.cache(beaklab.assemble)      # the shaders do not depend on the addresses
    made = []
    try:
        for bases in bonsai_bundle.BASES:
            engine, _ = bonsai_bundle.record(Path(model), bases, stop)
            before = len(engine.lab.writes)
            one = Wide(engine, base)
            made.append((one, one.list(), [(at, data) for _, at, data in engine.lab.writes[before:]]))
    finally:
        beaklab.assemble = real
    (one, words, shaders), (_, other, again) = made
    assert shaders == again, "a shader holds an address"
    places = list(bonsai_bundle.find_places(words, bonsai_bundle.BASES[0], bonsai_bundle.SIZES))
    assert bonsai_bundle.moved(words, places, bonsai_bundle.BASES[1]) == list(other), "an address was missed"
    assert len(words) < 1 << 20, f"{len(words)} words are too many for one submission"
    bonsai_bundle.check_waits(words, bonsai_bundle.BASES[0], [0])

    first = shaders[0][0]
    code = bytearray()
    for at, data in shaders:
        code += bytes(at - first - len(code)) + data
    end = bonsai_engine.up(first + len(code))
    body = b"".join([*(bonsai_bundle.PLACE.pack(base[CACHED] + word * 4, pool | shift << 8, offset) for word, pool, offset, shift in places),
                     struct.pack(f"<{len(words)}I", *words), code])
    data = HEADER.pack(MAGIC, check, zlib.crc32(body), LANES, one.work["places"] + UNTIL, base[CACHED], len(words) * 4, len(places),
                       len(code), first, end) + body
    return data, (f"{len(data) / 1e6:.1f} MB: {len(words)} words, {len(places)} addresses; "
                  f"{(end - graphics) / MB:.0f} MB more graphics memory")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", type=Path, default=bonsai_engine.DEFAULT_MODEL, help="Bonsai GGUF, with mind.bundle next to it")
    model = parser.parse_args().model
    bundle = model.with_name("mind.bundle").read_bytes()
    assert bundle[:8] == bonsai_bundle.MAGIC, "mind.bundle is of another version"
    data, told = wide(model, bundle)
    model.with_name("mind.wide").write_bytes(data)
    print(model.with_name("mind.wide"), told, sep="\n")


if __name__ == "__main__":
    main()
