"""Guesses for bonsai_engine.py from Bonsai's own multi-token prediction (MTP) head.

The head is one more block of the model: row q joins the token at q with the trunk's final vector of q - 1, goes
through one matrix, full attention and an MLP, and its output, through the model's output head, guesses the token at
q + 1. The second guess is the row after it, made of the first guess and the block's own output.

Before each pass that writes the places p, p + 1, p + 2:
  rows p - 2, p - 1 and p with the trunk's vectors, as far as their keys and values (a pass takes up to 3 places, and
  the second guess left keys of its own there), the rest of row p for the first guess, row p + 1 for the second.
So there is nothing to go back to after a wrong guess: keys and values lie by place and are written again.
The weights are MODEL.mtp.beak (bonsai_convert.py): each matrix is the sum of two ternary matrices ("group2"), for
inputs with signs and Hadamard, as the trunk's; so the trunk's shaders run it. Only the token ids below HEAD_ROWS are
looked at: a guess may be wrong.
"""
import json
import struct

import numpy as np

import beak_engine
import beaklab
from beak_engine import place
from beaklab import GPU, MB
from falcon_engine import CONTEXT, bits

ROWS = 3                    # rows before a pass: as many as a pass may have taken
HEAD_ROWS = 65536           # token ids a guess can be
SITE = 2048                 # bytes of max slots a turned input has: 512 a vector
AFTER_SHADERS = 16 * MB     # the engine's own shaders lie after its mark


def up(value):
    return (value + MB - 1) // MB * MB


class Head:
    """The MTP block's weights, areas and shaders in GPU memory, after everything the engine has there."""

    def __init__(self, engine):
        self.engine, cfg = engine, engine.cfg
        self.packed = cfg["packed"].with_suffix(".mtp.beak")
        self.parts = json.loads(self.packed.with_suffix(".json").read_text())["parts"]
        self.block, self.size = f"blk.{cfg['layers']}", self.packed.stat().st_size
        self.base = up(engine.mark + AFTER_SHADERS)
        cache, vector = engine.stride["cache"], engine.stride["vector"]
        assert vector == 32768 and engine.stride["parts"] >= 98304, "lanes of 8,192 floats; 2 x 3 parts of 4,096 rows"
        self.at, self.mark = place([
            ("signs", 32768), ("ring", 8 * 16384), ("back", 256), ("best", 256), ("before", ROWS * vector),
            ("joined", ROWS * vector), ("x", ROWS * vector), ("out", vector), ("slots", vector),
            ("keys", cache), ("values", cache)], up(self.base + self.size))
        self.specs = {
            "mtp_keep": ("mtp_history", {"KEEP": 1}, 64, 8, 24, 0),
            "mtp_before": ("mtp_history", {}, 64, 8, 24, 0),
            "mtp_take": ("mtp_take", {}, 64, 8, 16, 0),
            "sum2": ("hsum", {"SEG": 2}, 64, 8, 16, 0),
            "sum6": ("hsum", {"SEG": 6}, 64, 8, 16, 0),
        }
        self.specs[f"group64.3.{ROWS}"] = ("sliced_group", {
            "GROUPS": 64, "LANES": ROWS, "PLANES": 7, "SEG": 3, "OUT_STRIDE": engine.stride["parts"]},
            64, 48 + 8 * ROWS, 20 + 16 * ROWS, 0)
        self.specs["group64.3.1"] = ("sliced_group", {
            "GROUPS": 64, "LANES": 1, "PLANES": 7, "SEG": 3, "OUT_STRIDE": engine.stride["parts"]}, 64, 56, 36, 0)

    def load(self):
        """Weights, signs and shaders to the console. The weights only if they are not there yet."""
        engine, lab, stat = self.engine, self.engine.lab, self.packed.stat()
        assert self.mark + MB < min(lab.size[GPU], 1 << 32), f"needs {self.mark / MB:.0f} MB of GPU memory"
        mark = struct.pack("<4Q", 0x50544D42, stat.st_size, stat.st_mtime_ns, lab.base[GPU])
        with self.packed.open("rb") as file:
            first = file.read(4096)
        if lab.read(GPU, engine.loaded + 128, len(mark)) != mark or lab.read(GPU, self.base, len(first)) != first:
            done = beaklab.load_file(lab, self.packed, self.base)
            assert done == self.size, f"{done} of {self.size} bytes"
            signs = np.fromfile(engine.cfg["packed"], np.float32, 4096, offset=engine.cfg["parts"]["signs"][0])
            lab.write(GPU, self.at["signs"], np.tile(signs, 2).tobytes())
            lab.write(GPU, engine.loaded + 128, mark)
        engine.start.update(beak_engine.load_shaders(lab, self.specs, self.mark + 256))

    def areas(self):
        """What must be zero before the first token of an answer."""
        vector = self.engine.stride["vector"]
        # "best" and "back" are smaller than their blocks: place() gives each 64 KB
        return [(self.at[name], size) for name, size in (("ring", 4 * vector), ("best", vector), ("slots", vector))]

    def part(self, name):
        return self.base + self.parts[f"{self.block}.{name}.weight"][0]

    def product(self, name, planes, scratch, out, lanes):
        """A matrix times the bit planes of some lanes: the jobs of its two ternary matrices, then the sums."""
        job, stride = self.engine.job, self.engine.stride
        _, size, kind, rows, columns = self.parts[f"{self.block}.{name}.weight"]
        assert kind == "group2", (name, kind)
        groups = columns // 128
        seg = 3 if rows <= 8192 else 1
        one = seg * rows * 4                # bytes of a ternary matrix's parts
        assert lanes == 1 or 2 * one <= stride["parts"], name
        products = [job(f"group{groups}.{seg}.{lanes}", (rows // 64, seg), self.part(name) + n * size // 2,
                        scratch + n * one, planes, rows // 64) for n in (0, 1)]
        sums = [job(f"sum{2 * seg}", rows // 64, scratch + k * stride["parts"], out + k * stride["result"], rows // 64)
                for k in range(lanes)]
        return products, sums

    def row_steps(self, lanes, position, vectors, site, whole=True):
        """The rows of the tokens at the words "position", after the final vectors "vectors". The last of them is
        carried through to its output vector, unless whole is False: then only the keys and values are written.
        site: the first of 5 max slots."""
        engine, at, part = self.engine, self.at, self.part
        cfg, w, job, stride = engine.cfg, engine.work, engine.job, engine.stride
        width, hidden, parts = cfg["width"], cfg["hidden"], cfg["parts"]
        vector, last = stride["vector"], lanes - 1
        signs = parts["signs"][0]
        own = position + last * 4           # the word with the last row's place

        def slot(n):
            return at["slots"] + (site + n) * SITE

        def turn(n, source, signs, blocks, lanes, big=False):
            """Signs, Hadamard and 7 bit planes of some lanes, as in Engine.steps."""
            step = stride["hidden"] if big else vector
            yield "mtp turn", [job("turn_hidden" if big else "turn", (blocks, lanes), source, signs, w["turned"], slot(n))]
            yield "mtp planes", [
                job("pack_hidden" if big else "pack", 16 * blocks, w["turned"] + k * step, slot(n) + k * 512,
                    w["planes"] + k * 32768, w["factor"] + k * 4, bits(1.0), at["slots"] + 15 * SITE) for k in range(lanes)]

        yield "mtp embed", [job("embed", (width // 512, lanes), parts["token_embd.weight"][0], w["tokens"], w["z"], position),
                            engine.zero([(at["x"], lanes * vector)])[1][0]]
        yield "mtp embed", [job("transform", (width // 4096, lanes), w["z"], 0, w["gated"], w["slots"] + MB // 2)]
        yield "mtp embed", [job("signs", (width // 256, lanes), w["gated"], signs, w["x"], 0)]
        yield "mtp join", [job("norm", (1, lanes), w["x"], 0, part("nextn.enorm"), at["joined"], 0),
                           job("norm", (1, lanes), vectors, 0, part("nextn.hnorm"), at["joined"] + 16384, 0)]
        yield from turn(0, at["joined"], at["signs"], 2, lanes)
        products, sums = self.product("nextn.eh_proj", w["planes"], w["p0"], w["r0"], lanes)
        yield "mtp join matrix", products
        yield "mtp join matrix", sums
        yield "mtp norm", [job("add_norm", (1, lanes), at["x"], w["r0"], part("attn_norm"), w["a"], slot(0))]
        yield from turn(1, w["a"], signs, 1, lanes)
        k_products, k_sums = self.product("attn_k", w["planes"], w["p1"], w["r1"], lanes)
        v_products, v_sums = self.product("attn_v", w["planes"], w["p2"], w["r2"], lanes)
        q_products, q_sums = self.product("attn_q", w["planes"] + last * 32768, w["p0"], w["r0"], 1) if whole else ([], [])
        yield "mtp q k v", q_products + k_products + v_products
        yield "mtp q k v", q_sums + k_sums + v_sums
        heads = [job(kind, (cfg["kv_heads"], lanes), w[source], at[kind], part("attn_k_norm"), w["turns"], position,
                     slot(1), w["gates"]) for kind, source in (("keys", "r1"), ("values", "r2"))]
        if not whole:
            yield "mtp heads", heads
            return
        yield "mtp heads", heads + [
            job("query", (cfg["q_heads"], 1), w["r0"], w["queries"], part("attn_q_norm"), w["turns"], own,
                slot(1) + last * 512, w["gates"])]
        yield "mtp attend", [job("attend", (CONTEXT // 16, cfg["kv_heads"]), w["queries"], at["keys"], at["values"],
                                 w["attend_parts"], own)]
        yield "mtp combine", [job("combine", cfg["q_heads"], w["attend_parts"], w["attended"], own)]
        yield "mtp gate", [job("times", (width // 256, 1), w["attended"], w["gates"], w["gated"], 0)]
        yield from turn(2, w["gated"], signs, 1, 1)
        products, sums = self.product("attn_output", w["planes"], w["p0"], w["r0"], 1)
        yield "mtp out", products
        yield "mtp out", sums
        x = at["x"] + last * vector
        yield "mtp norm", [job("add_norm", (1, 1), x, w["r0"], part("post_attention_norm"), w["a"], slot(2))]
        yield from turn(3, w["a"], signs, 1, 1)
        up_products, up_sums = self.product("ffn_up", w["planes"], w["p0"], w["r0"], 1)
        gate_products, gate_sums = self.product("ffn_gate", w["planes"], w["p1"], w["r1"], 1)
        yield "mtp up gate", up_products + gate_products
        yield "mtp up gate", up_sums + gate_sums
        yield "mtp silu", [job("silu", (hidden // 256, 1), w["r0"], w["r1"], w["gated"], slot(3))]
        yield from turn(4, w["gated"], signs + 4 * width, hidden // 4096, 1, big=True)
        products, sums = self.product("ffn_down", w["planes"], w["p0"], w["r0"], 1)
        yield "mtp down", products
        yield "mtp down", sums
        yield "mtp norm", [job("add_norm", (1, 1), x, w["r0"], part("nextn.shared_head_norm"), at["out"], slot(4))]
        yield from turn(5, at["out"], signs, 1, 1)
        rows = HEAD_ROWS
        yield "mtp head", [job("head1", (rows // 64, 1), parts["output.weight"][0], w["scores"], w["planes"], rows // 64)]
        yield "mtp pick", [job("pick_max", (rows // 512, 1), w["scores"], at["best"])]
        yield "mtp take", [job("mtp_take", 1, at["best"], w["tokens"], own)]

    def before(self, guesses):
        """The steps before a pass at the places from p on that has this many guesses to check, or, for a pass over
        the prompt, none: then only keys and values are brought up to p."""
        engine, at = self.engine, self.at
        position, vector = engine.work["position"], engine.stride["vector"]
        yield "mtp before", [engine.job("mtp_before", (16, ROWS), at["before"], at["ring"], position, at["back"]),
                             engine.zero([(at["slots"], vector)])[1][0]]
        yield from self.row_steps(ROWS, at["back"], at["before"], 0, whole=guesses > 0)
        for n in range(1, guesses):
            yield from self.row_steps(1, position + 4 * n, at["out"], 6)

    def keep(self, lanes):
        """The step after a pass's last norm that keeps its final vectors."""
        engine = self.engine
        return "mtp keep", [engine.job("mtp_keep", (16, lanes), engine.work["a"], self.at["ring"], engine.work["position"], 0)]


