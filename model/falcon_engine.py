"""The step lists of a 1.58-bit language model, as jobs for the graphics chip. bonsai_engine.py changes it for Bonsai.

It began as the engine for the Falcon3 1.58-bit models. bonsai_bundle.py is the only way in here.
"""
import json
import struct
from collections import deque
from functools import cached_property
from pathlib import Path


import beak_engine
import beaklab
from beaklab import CACHED, GPU, LABEL, MB, READ, SUBMIT, WRITE, packet, set_registers
from beak_reference import open_tensors

CONTEXT = 2048
COMMANDS, TIMES = 8 * MB, 4096
BATCH = 8
AHEAD = 2
# How far a 2-bit score may be off, in lmhead_2b.s's standard deviations. No proof: the errors lean towards the best token,
# up to 18 of them. With numpy on 2,048 positions of text, 4.5 to 5.5 lost the 10B's best token once and 6 never; tokens
# left to score exactly: 1,030 on average at 4.5, 6,460 at 6. Engine(exact=True) scores all of them.
SPREAD = 6.0
LANES = 2                          # positions a speculative pass runs: one known token and LANES - 1 guesses
STRIDE = 32768
BIG_STRIDE = 131072
FSTRIDE = 32
EPS_1E6 = 0x358637BD  # float32 1e-6


def load_config(model_dir):
    cfg = json.loads((model_dir / "config.json").read_text())
    layers = cfg["num_hidden_layers"]
    width = cfg["hidden_size"]
    hidden = cfg["intermediate_size"]
    vocab = cfg["vocab_size"]
    q_heads = cfg["num_attention_heads"]
    kv_heads = cfg["num_key_value_heads"]
    head_dim = cfg.get("head_dim", width // q_heads)
    assert head_dim == 256, f"expected head_dim 256, got {head_dim}"
    assert q_heads % kv_heads == 0
    assert width % 512 == 0 and width % 64 == 0 and width // 256 <= 32
    assert hidden % 256 == 0 and hidden <= 32768
    assert vocab % 64 == 0
    kv = kv_heads * head_dim
    gqa = q_heads // kv_heads
    assert CONTEXT <= 2048
    parts_size = kv_heads * MB      # attend256.s and combine256.s step 1 MB a key head, whatever CONTEXT is
    matrices = {
        "self_attn.q_proj": (width, width),
        "self_attn.k_proj": (width, kv),
        "self_attn.v_proj": (width, kv),
        "self_attn.o_proj": (width, width),
        "mlp.gate_proj": (width, hidden),
        "mlp.up_proj": (width, hidden),
        "mlp.down_proj": (hidden, width),
    }
    norms = ("input_layernorm", "post_attention_layernorm")
    # Raw bytes read per decoded token at the PS5's 414.3 GB/s (ternary body + 2-bit lmhead shortlist).
    ternary_weights = layers * sum(c * r for c, r in matrices.values())
    limit_ms = (ternary_weights / 5 + vocab * width / 4) / 414.3e9 * 1e3
    return {
        "raw": cfg,
        "layers": layers,
        "width": width,
        "hidden": hidden,
        "vocab": vocab,
        "q_heads": q_heads,
        "kv_heads": kv_heads,
        "head_dim": head_dim,
        "kv": kv,
        "gqa": gqa,
        "parts_size": parts_size,
        "matrices": matrices,
        "norms": norms,
        "rope_theta": float(cfg["rope_theta"]),
        "eos": {cfg.get("eos_token_id"), 11} - {None},
        "limit_ms": limit_ms,
        "name": f"Falcon3 {round(ternary_weights / 1e9)}B" if ternary_weights < 5e9 else "Falcon3 10B",
        "packed": model_dir.with_name(model_dir.name + ".beak"),
    }


def shader_specs(cfg):
    width, hidden, vocab, gqa = cfg["width"], cfg["hidden"], cfg["vocab"], cfg["gqa"]
    w_groups = width // 256
    h_groups = hidden // 256
    return {
        "sliced": ("sliced", {"SWAP": 1}, 64, 64, 104, 0),
        "sliced_pair": ("sliced", {"PAIR": 1, "SWAP": 1}, 64, 64, 104, 0),
        "sliced_pair_big": ("sliced", {"PAIR": 1, "SWAP": 1, "OUT_STRIDE": BIG_STRIDE}, 64, 64, 104, 0),
        "reduce": ("reduce", {}, 64, 24, 32, 0),
        "reduce_nonorm": ("reduce", {"NONORM": 1}, 64, 24, 32, 0),
        "add_reduce": ("reduce", {"FUSED": 1, "ADD": 1}, 64, 24, 32, 0),
        "gate_reduce": ("reduce", {"FUSED": 1, "GATE": 1, "SILU": 1, "NONORM": 1}, 64, 24, 32, 0),
        "pack_w": ("pack", {"GROUPS": w_groups, "EPS": EPS_1E6}, 64, 24, 24, 0),
        "pack_h": ("pack", {"GROUPS": h_groups, "NONORM": 1, "EPS": EPS_1E6}, 64, 24, 24, 0),
        "pack_last": ("pack", {"GROUPS": w_groups, "LAST_PICK": 1, "EPS": EPS_1E6}, 64, 24, 24, 0),
        "pack_float": ("pack", {"GROUPS": w_groups, "FLOAT_ONLY": 1, "EPS": EPS_1E6}, 64, 24, 24, 0),
        "query": ("rotate256", {"QUERY": 1, "GQA": gqa}, 64, 16, 24, 0),
        "keys": ("rotate256", {"KEYS": 1, "GQA": gqa, "CONTEXT": CONTEXT}, 64, 16, 24, 0),
        "values": ("rotate256", {"VALUES": 1, "GQA": gqa, "CONTEXT": CONTEXT}, 64, 16, 24, 0),
        "attend": ("attend256", {"CONTEXT": CONTEXT}, 64, 64, 48, 0),
        "combine": ("combine256", {"GQA": gqa}, 64, 32, 24, 0),
        "embed_i8": ("embed_i8", {"WIDTH": width}, 64, 24, 24, 0),
        "lmhead_i8": ("lmhead_i8", {"ITERS": width // 64}, 64, 32, 88, 0),
        "prep_lmhead": ("prep_lmhead", {"WIDTH": width, "VOCAB": vocab, "INV_WIDTH": bits(1.0 / width)}, 64, 32, 24, 0),
        "lmhead_2b": ("lmhead_2b", {"GROUPS": w_groups, "VOCAB": vocab}, 64, 40, 88, 0),
        "score_i8": ("score_i8", {"CHUNKS": width // 1024}, 64, 40, 24, 0),
        "next": ("next", {}, 64, 8, 16, 0),
        "next_prompt": ("next", {"PROMPT": 1}, 64, 8, 16, 0),
        "next_prompt_pair": ("next", {"PROMPT": 1, "PAIR": 1}, 64, 8, 16, 0),
        "lmhead_2b_pair": ("lmhead_2b_pair", {"GROUPS": w_groups, "VOCAB": vocab}, 64, 60, 88, 0),
        "accept": ("accept", {"LANES": LANES, "WIDTH": width}, 64, 64, 32, 0),
        "guess_oracle": ("guess_oracle", {"LANES": LANES}, 64, 8, 16, 0),
        "guess_match": ("guess_ngram", {"LANES": LANES}, 64, 8, 32, 0),
        "guess_take": ("guess_ngram", {"LANES": LANES, "TAKE": 1}, 64, 8, 32, 0),
    }


def model_layout(cfg):
    width, vocab, layers = cfg["width"], cfg["vocab"], cfg["layers"]
    half_dim = cfg["head_dim"] // 2
    sizes = [
        ("embed_i8", vocab * width),
        ("embed_scales", vocab * 4),
        ("lmhead_i8", vocab * width),
        ("lmhead_scales", vocab * 4),
        ("turns", (CONTEXT + 1) * half_dim * 8),
        ("norm", width * 4),
    ]
    for i in range(layers):
        sizes += [(f"{i}.{name}", width * 4) for name in cfg["norms"]]
        sizes += [(f"{i}.{name}", -(-columns // 320) * rows * 64)
                  for name, (columns, rows) in cfg["matrices"].items()]
    return beak_engine.place(sizes)


def work_layout(cfg, model_size):
    """Offsets after the model: what a pass writes (from model_size to mark), then the tables made on the GPU."""
    sums = [
        ("q_sum", 65536), ("k_sum", 65536), ("v_sum", 65536), ("out_sum", 65536),
        ("gate_sum", 2 * BIG_STRIDE), ("up_sum", 2 * BIG_STRIDE), ("whole", 65536),
    ]
    floats = [
        ("running", 65536), ("query", 65536), ("mixed", 65536), ("final", 65536),
        ("temp", 2 * BIG_STRIDE), ("parts", 2 * cfg["parts_size"]),
    ]
    small = [
        ("factor", 256), ("best", 256), ("limit", 256), ("reduce", 4096),
        ("tokens", (CONTEXT + 1) * 4), ("position", 256),
    ]
    cache = [(f"{i}.{kind}", CONTEXT * cfg["kv"] * 2) for i in range(cfg["layers"]) for kind in ("keys", "values")]
    work, mark = beak_engine.place(sums + floats + small + cache, model_size)
    extra, prep_mark = beak_engine.place([
        ("lmhead_rm", cfg["vocab"] * cfg["width"]),
        ("lmhead_2b", cfg["vocab"] * cfg["width"] // 4),
        ("lmhead_2b_scales", cfg["vocab"] * 8),
        ("highest", cfg["vocab"] * 4 * LANES),          # lane k at highest + k * vocab * 4
        ("hook_final", STRIDE),                         # see Engine.add_guesser
        ("guesses", (CONTEXT + 2) * 4),                 # the oracle's answers
    ], (mark + 0x100000) & ~0xFFFFF)
    return work, mark, extra, prep_mark


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def ngram_place(tokens, p):
    """What guess_ngram.s finds: the latest earlier place where the longest run (3, 2 or 1) ending at p was seen."""
    best, place = 0, None
    for j in range(p - 1, -1, -1):
        if tokens[j] == tokens[p]:
            length = 1
            if j >= 1 and tokens[j - 1] == tokens[p - 1]:
                length = 3 if j >= 2 and tokens[j - 2] == tokens[p - 2] else 2
            if length > best:
                best, place = length, j
                if length == 3:
                    break
    return place


def ngram_pays(tokens, window=48, least=0.12):
    """A speculative pass costs 12% more than one token (19.49 against 17.35 ms), so the n-gram guess is used
    only while it was right for more than that share of the last "window" tokens."""
    seen = range(max(0, len(tokens) - 1 - window), len(tokens) - 1)
    right = 0
    for p in seen:
        place = ngram_place(tokens, p)
        right += tokens[p + 1] == tokens[p if place is None else place + 1]
    return right > least * len(seen)


class Engine:
    lanes = LANES           # positions of a speculative pass
    batch = BATCH           # passes in one command list
    prompt_lanes = 2        # positions of the "prompt_pair" list
    fed = ()                # the tokens that the console's states, keys and values hold; empty: not known
    exact = False           # True: score every token (lmhead_i8.s) and not only those that lmhead_2b.s leaves

    def __init__(self, ip, model_dir, exact=False):
        self.model_dir, self.exact = Path(model_dir), exact
        self.cfg = cfg = load_config(self.model_dir)
        read = open_tensors(self.model_dir / "model.safetensors")
        self.scale = {
            f"{i}.{name}": bits(1.0 / float(read(f"model.layers.{i}.{name}.weight_scale")[0]))
            for i in range(cfg["layers"]) for name in cfg["matrices"]
        }
        self.lab = lab = beaklab.Lab(ip)
        self.at, size = model_layout(cfg)
        self.work, self.mark, self.extra, self.prep_mark = work_layout(cfg, size)
        # prep_lmhead reads lmhead_i8 once; after that these (offset, bytes) are free for a small draft model.
        self.spare = (self.at["lmhead_i8"], cfg["vocab"] * cfg["width"])
        assert self.prep_mark + 256 < lab.size[GPU], f"needs {self.prep_mark / MB:.1f} MB > GPU {lab.size[GPU] / MB:.1f} MB"
        assert self.prep_mark + 256 < 1 << 32, f"offset {self.prep_mark:#x} exceeds 32-bit shader limit"
        self.specs = shader_specs(cfg)
        for name in ("lmhead_2b", "lmhead_2b_pair"):    # not in shader_specs: the shaders' own is 4.5
            self.specs[name][1]["SPREAD"] = bits(SPREAD)
        self.load_shaders()
        reloaded = self.load_model(size)
        self.prep_lmhead(size, reloaded)
        self.clear()
        self.lists = {
            "prompt": self.write_list("prompt", False, False, 0),
            "pick": self.write_list("pick", True, False, 1),
            "prompt_pair": self.write_list("prompt_pair", False, True, 2),
        }
        self.add_guesser("ngram", self.guess_ngram)
        self.add_guesser("oracle", self.guess_oracle)

    @cached_property
    def tokenizer(self):
        from tokenizers import Tokenizer
        return Tokenizer.from_file(str(self.model_dir / "tokenizer.json"))

    def encode(self, text, chat):
        prompt = f"<|user|>\n{text}\n<|assistant|>\n" if chat else text
        return self.tokenizer.encode(prompt, add_special_tokens=False).ids

    def decode(self, ids):
        return self.tokenizer.decode(ids)

    def clear(self):
        """Zero what a pass adds up in. Needed after step lists that were run only in part."""
        self.lab.write(GPU, self.work["q_sum"], bytes(self.work["0.keys"] - self.work["q_sum"]))

    def add_guesser(self, name, steps):
        """The hook for a guess source, "head" or anything else: steps() gives ("guess", jobs) pairs that run
        before every speculative pass and write tokens[p + 1] to tokens[p + LANES - 1], where p is at
        work["position"]. tokens[p] is the token just picked, extra["hook_final"] the final vector (fp32, after
        the last norm) of position p - 1, not yet written in the first pass. A wrong guess only costs time."""
        self.lists[name] = self.write_list(name, True, True, len(self.lists), steps())

    def guess_ngram(self):
        w = self.work
        match = w["position"] + 128
        return [("guess", [self.job("guess_match", CONTEXT // 64, w["tokens"], w["position"], match)]),
                ("guess", [self.job("guess_take", 1, w["tokens"], w["position"], match)])]

    def guess_oracle(self):
        w = self.work
        return [("guess", [self.job("guess_oracle", 1, self.extra["guesses"], w["tokens"], w["position"])])]

    def set_oracle(self, guesses):
        """guesses[i] is what the oracle guesses for the token at position i."""
        table = (list(guesses) + [0] * (CONTEXT + 2))[:CONTEXT + 2]
        self.lab.write(GPU, self.extra["guesses"], struct.pack(f"<{len(table)}I", *table))

    def load_shaders(self):
        self.start = beak_engine.load_shaders(self.lab, self.specs, self.prep_mark + 256)

    @property
    def loaded(self):
        """256 bytes that say what the memory holds, at the same place for every engine and layout: the model and its
        layout, at + 64 the tables, at + 128 a guess head. Loading a model clears the other two."""
        return self.lab.size[GPU] - 65536

    def load_model(self, size, force=False):
        packed = self.cfg["packed"]
        stat = packed.stat()
        mark = struct.pack("<5Q", 0x4B414546, stat.st_size, stat.st_mtime_ns, self.lab.base[GPU], self.mark)
        with packed.open("rb") as file:
            first = file.read(4096)
        if not force and self.lab.read(GPU, self.loaded, len(mark)) == mark and self.lab.read(GPU, 0, len(first)) == first:
            return False
        self.lab.write(GPU, self.loaded, bytes(256))
        done = beaklab.load_file(self.lab, packed, 0)
        assert done == size, f"{done} of {size} bytes"
        self.lab.write(GPU, self.loaded, mark)
        return True

    def prep_lmhead(self, size, reloaded):
        packed = self.cfg["packed"]
        stat = packed.stat()
        mark = struct.pack("<4Q", 0x32424D4C, stat.st_size, stat.st_mtime_ns, self.lab.base[GPU])
        if not reloaded:
            if self.lab.read(GPU, self.prep_mark, len(mark)) == mark:
                return
            self.load_model(size, force=True)   # lmhead_i8 may have been given away, see self.spare
        ex = self.extra
        secs = self.run([("prep_lmhead", [self.job(
            "prep_lmhead", self.cfg["vocab"] // 64,
            self.at["lmhead_i8"], self.at["lmhead_scales"],
            ex["lmhead_rm"], ex["lmhead_2b"], ex["lmhead_2b_scales"])])])
        self.lab.write(GPU, self.prep_mark, mark)
        print(f"prep_lmhead: {secs * 1e3:.1f} ms")

    def job(self, shader, groups, *values):
        registers, vgprs, sgprs, local = self.start[shader]
        user = self.lab.everything() + list(values)
        across, down = groups if isinstance(groups, tuple) else (groups, 1)
        return (registers + set_registers(0xB848, [beaklab.resource1(vgprs, sgprs), beaklab.resource2(len(user), local)])
                + set_registers(0xB900, user) + packet(0x15, [across, down, 1, 1 | 1 << 2], compute=True))

    def steps(self, pick, pair=False):
        """One pass. pick: choose the next token. pair: two positions at once; with pick it is a speculative pass,
        where tokens[position + 1] is a guess that accept.s checks."""
        cfg, at, w, job = self.cfg, self.at, self.work, self.job
        layers, width, hidden, vocab = cfg["layers"], cfg["width"], cfg["hidden"], cfg["vocab"]
        q_heads, kv_heads, half_dim = cfg["q_heads"], cfg["kv_heads"], cfg["head_dim"] // 2
        row_bytes = half_dim * 8
        turns, straight, position = at["turns"], at["turns"] + CONTEXT * row_bytes, w["position"]
        factor = {name: w["factor"] + 4 * i for i, name in enumerate(("attention", "out", "forward", "down"))}
        lanes = (0, 1) if pair else (0,)
        mat_shader = "sliced_pair" if pair else "sliced"
        mat_big_shader = "sliced_pair_big" if pair else "sliced"
        w_groups = width // 256
        h_groups = hidden // 256
        inv_w = bits(1.0 / width)
        inv_h = bits(1.0 / hidden)
        slot_idx = 0

        def matrix(i, name, out, big=False):
            columns, rows = cfg["matrices"][name]
            sh = mat_big_shader if big else mat_shader
            return job(sh, (-(-columns // 320), rows // 64), at[f"{i}.{name}"], w[out], w["whole"], rows // 64)

        def quantize_pair(source, i, norm, slot, rkind="reduce", src_stride=STRIDE, *more):
            nonlocal slot_idx
            is_big = norm is None
            groups = h_groups if is_big else w_groups
            pkind = "pack_h" if is_big else "pack_w"
            norm_off = 0 if is_big else at[f"{i}.{norm}"]
            inv = inv_h if is_big else inv_w
            rjobs = [job(rkind, groups, w[source] + k * src_stride, norm_off, w["temp"] + k * src_stride,
                         w["reduce"] + (k * 2 + slot_idx) * 256,
                         *(m + k * (src_stride if mi == 0 else FSTRIDE if mi == 1 else 0) for mi, m in enumerate(more)))
                     for k in lanes]
            pjobs = [job(pkind, groups, w["temp"] + k * src_stride, w["reduce"] + (k * 2 + slot_idx) * 256,
                         w["whole"] + k * STRIDE, factor[slot] + k * FSTRIDE, inv,
                         w["reduce"] + (k * 2 + (1 - slot_idx)) * 256 + 128)
                     for k in lanes]
            slot_idx = 1 - slot_idx
            return rjobs, pjobs

        down = None
        yield "embed", [job("embed_i8", width // 512, w["tokens"], at["embed_i8"], at["embed_scales"],
                            w["running"] + k * STRIDE, position + k * 4)
                        for k in lanes]
        for i in range(layers):
            scale = {name.split(".")[1]: self.scale[f"{i}.{name}"] for name in cfg["matrices"]}
            keys, values = w[f"{i}.keys"], w[f"{i}.values"]
            rj, pj = (quantize_pair("running", i, "input_layernorm", "attention", *down) if down else
                      quantize_pair("running", i, "input_layernorm", "attention"))
            yield "quantize", rj
            yield "quantize", pj
            if i == layers - 1 and not pick:
                yield "q k v", [matrix(i, "self_attn.k_proj", "k_sum"), matrix(i, "self_attn.v_proj", "v_sum")]
                yield "rotate", [
                    j for k in lanes for j in (
                        job("keys", kv_heads * 2, w["k_sum"] + k * STRIDE, keys, factor["attention"] + k * FSTRIDE,
                            scale["k_proj"], turns, position + k * 4, row_bytes),
                        job("values", kv_heads * 2, w["v_sum"] + k * STRIDE, values, factor["attention"] + k * FSTRIDE,
                            scale["v_proj"], straight, position + k * 4, 0))]
                break
            yield "q k v", [matrix(i, "self_attn.q_proj", "q_sum"), matrix(i, "self_attn.k_proj", "k_sum"),
                            matrix(i, "self_attn.v_proj", "v_sum")]
            yield "rotate", [
                j for k in lanes for j in (
                    job("query", q_heads * 2, w["q_sum"] + k * STRIDE, w["query"] + k * STRIDE,
                        factor["attention"] + k * FSTRIDE, scale["q_proj"], turns, position + k * 4, row_bytes),
                    job("keys", kv_heads * 2, w["k_sum"] + k * STRIDE, keys, factor["attention"] + k * FSTRIDE,
                        scale["k_proj"], turns, position + k * 4, row_bytes),
                    job("values", kv_heads * 2, w["v_sum"] + k * STRIDE, values, factor["attention"] + k * FSTRIDE,
                        scale["v_proj"], straight, position + k * 4, 0))]
            yield "attend", [job("attend", (CONTEXT // 16, kv_heads), w["query"] + k * STRIDE, keys, values,
                                 w["parts"] + k * cfg["parts_size"], position + k * 4) for k in lanes]
            yield "combine", [job("combine", q_heads, w["parts"] + k * cfg["parts_size"], w["mixed"] + k * STRIDE,
                                  position + k * 4) for k in lanes]
            # Falcon3 has no attn_sub_norm: pack mixed directly with NONORM.
            rj = [job("reduce_nonorm", w_groups, w["mixed"] + k * STRIDE, 0, w["temp"] + k * STRIDE,
                      w["reduce"] + (k * 2 + slot_idx) * 256) for k in lanes]
            pj = [job("pack_h", w_groups, w["temp"] + k * STRIDE, w["reduce"] + (k * 2 + slot_idx) * 256,
                      w["whole"] + k * STRIDE, factor["out"] + k * FSTRIDE, inv_w,
                      w["reduce"] + (k * 2 + (1 - slot_idx)) * 256 + 128) for k in lanes]
            slot_idx = 1 - slot_idx
            yield "quantize", rj
            yield "quantize", pj
            yield "o", [matrix(i, "self_attn.o_proj", "out_sum")]
            rj, pj = quantize_pair("running", i, "post_attention_layernorm", "forward",
                                   "add_reduce", STRIDE, w["out_sum"], factor["out"], scale["o_proj"])
            yield "quantize", rj
            yield "quantize", pj
            yield "gate up", [matrix(i, "mlp.gate_proj", "gate_sum", big=True),
                              matrix(i, "mlp.up_proj", "up_sum", big=True)]
            rj, pj = quantize_pair("gate_sum", i, None, "down", "gate_reduce", BIG_STRIDE,
                                   w["up_sum"], factor["forward"], scale["gate_proj"], scale["up_proj"])
            yield "quantize", rj
            yield "quantize", pj
            yield "down", [matrix(i, "mlp.down_proj", "out_sum")]
            down = ("add_reduce", STRIDE, w["out_sum"], factor["down"], scale["down_proj"])
        if pick:
            ex = self.extra
            yield "quantize", [job("add_reduce", w_groups, w["running"] + k * STRIDE, at["norm"], w["temp"] + k * STRIDE,
                                   w["reduce"] + (k * 2 + slot_idx) * 256, w["out_sum"] + k * STRIDE,
                                   factor["down"] + k * FSTRIDE, scale["down_proj"]) for k in lanes]
            yield "quantize", [job("pack_last", w_groups, w["temp"] + k * STRIDE,
                                   w["reduce"] + (k * 2 + slot_idx) * 256, w["whole"] + k * STRIDE,
                                   w["factor"] + 16 + k * FSTRIDE, inv_w,
                                   w["reduce"] + (k * 2 + 1 - slot_idx) * 256 + 128,
                                   w["limit"] + k * 8, w["final"] + k * STRIDE) for k in lanes]
            if self.exact:
                yield "pick", [job("lmhead_i8", vocab // 64, at["lmhead_i8"], w["final"] + k * STRIDE, w["best"] + k * 8,
                                   at["lmhead_scales"]) for k in lanes]
            else:
                yield "pick", [job("lmhead_2b_pair" if pair else "lmhead_2b", vocab // 64, ex["lmhead_2b"], w["whole"],
                                   ex["lmhead_2b_scales"], ex["highest"], w["limit"])]
                yield "pick", [job("score_i8", vocab // 64, ex["lmhead_rm"], w["final"] + k * STRIDE, w["best"] + k * 8,
                                   ex["highest"] + k * vocab * 4, w["limit"] + k * 8, at["lmhead_scales"]) for k in lanes]
        if pick and pair:
            yield "next", [job("accept", 1, w["best"], w["tokens"], w["limit"], position, w["reduce"], w["final"],
                               self.extra["hook_final"], position + 64, position + 192)]
        else:
            yield "next", [job("next" if pick else ("next_prompt_pair" if pair else "next_prompt"),
                               1, w["best"], w["tokens"], w["limit"], position, w["reduce"])]

    def wait(self, step, following):
        """The packets between a step and the next one."""
        if step == "pick" == following:
            return beaklab.next_job()
        if following in {"embed", "q k v", "o", "gate up", "down", "pick"}:     # embed reads a guessed token
            return beaklab.kcache_sync()
        return beaklab.flush_only()

    def words(self, steps, slot):
        steps = list(steps)
        base = self.lab.base[CACHED]
        words = (set_registers(0xB858, [0xFFFFFFFF, 0xFFFFFFFF]) + set_registers(0xB854, [0x170])
                 + beaklab.flush_caches() + set_registers(0xB860, [0])
                 + beaklab.end_of_pipe(base + TIMES + slot * 16, 3))
        for idx, (_, jobs) in enumerate(steps):
            for one in jobs:
                words += one
            words += self.wait(steps[idx][0], steps[idx + 1][0] if idx + 1 < len(steps) else None)
        return words + beaklab.end_of_pipe(base + TIMES + slot * 16 + 8, 3)

    def done(self):
        return beaklab.end_of_pipe(self.lab.base[CACHED] + LABEL, 2, 1)

    def write_list(self, name, pick, pair, slot_index, before=(), keep=()):
        """before, keep: steps before a pass, and before its last step, which moves the position on."""
        steps = list(self.steps(pick, pair))
        copies = [self.words([*before, *steps[:-1], *keep, steps[-1]], slot) for slot in range(self.batch)]
        words = sum(copies, []) + self.done()
        assert len(words) < 1 << 20, f"{name}: {len(words)} words exceeds 1M"
        at = COMMANDS + (1 + slot_index) * 4 * MB
        beak_engine.need_shared(self.lab, at + len(words) * 4)
        self.lab.write(CACHED, at, struct.pack(f"<{len(words)}I", *words))
        return at, len(copies[0]) * 4, len(words) * 4

    def run(self, steps, rounds=1, before=()):
        """GPU seconds of the steps; the best of several rounds, each after the requests in "before"."""
        words = self.words(steps, 0) + self.done()
        ask, best = self.lab.request, float("inf")
        first = [ask(WRITE, CACHED, COMMANDS, len(words) * 4, data=struct.pack(f"<{len(words)}I", *words))]
        for _ in range(rounds):
            replies = self.lab.calls([*first, *before, ask(SUBMIT, CACHED, COMMANDS, len(words) * 4, 5000),
                                      ask(READ, CACHED, TIMES, 16)])
            first = []
            start, end = struct.unpack("<2Q", replies[-1][1])
            best = min(best, (end - start) / 1e8)
        return best

    def send(self, kind, count, first, window, *more):
        """Run count passes of a list, then read the position and "window" tokens from "first" on."""
        at, each, whole = self.lists[kind]
        skip = self.batch - count
        ask = self.lab.request
        self.lab.send([
            *more, ask(SUBMIT, CACHED, at + skip * each, whole - skip * each, 5000),
            ask(READ, GPU, self.work["tokens"] + first * 4, window * 4),
            ask(READ, GPU, self.work["position"], 4),
            ask(READ, CACHED, TIMES + skip * 16, count * 16)])
        return kind, count, first, window, len(more) + 4

    def receive(self, kind, count, first, window, requests):
        replies = [self.lab.receive() for _ in range(requests)]
        times = struct.unpack(f"<{count * 2}Q", replies[-1][1])
        position, = struct.unpack("<I", replies[-2][1])
        return kind, count, first, position, struct.unpack(f"<{window}I", replies[-3][1]), (times[-1] - times[0]) / 1e8

    def begin(self, tokens, position=0, end=CONTEXT - 1):
        """The tokens from a position on. Everything before it, if anything, was read by earlier passes.
        end is the last position a speculative pass may write a token to; accept.s ends sooner at a stop token."""
        self.fed = ()
        self.lab.calls(self.opening(tokens, position, end))

    def opening(self, tokens, position, end):
        """begin()'s writes as requests, so that they take one trip over the network."""
        w = self.work
        stops = (sorted(self.cfg["eos"]) + 2 * [0xFFFFFFFF])[:2]
        assert len(self.cfg["eos"]) <= 2, "accept.s knows two stop tokens"
        words = lambda *values: struct.pack(f"<{len(values)}I", *values)
        writes = [
            (w["tokens"] + position * 4, words(*tokens)),
            (w["best"], bytes(8 * self.lanes)),
            (w["limit"], bytes(8 * self.lanes)),
            (w["position"], words(*(position + k for k in range(self.lanes)))),
            (w["position"] + 64, words(end, *stops, 0)),
            (w["position"] + 128, bytes(4)),                    # the n-gram's match
        ]
        if not position:
            writes.append((w["position"] + 192, bytes(4)))      # the slot of the state in use
        return [self.lab.request(WRITE, GPU, at, len(data), data=data) for at, data in writes]

    def load_guess(self, guess):
        """Load what a guess source needs. Answer calls it before its clock starts."""

    def generate(self, prompt, words, batch=None, guess=None, resume=False):
        """Yields (new tokens, GPU seconds, tokens for the speed figure) for each request. guess names a source
        ("ngram", "oracle" or one from add_guesser): passes then run speculatively, with the same tokens out.
        batch: the most passes in a request, no more than the lists hold; None: as many as they hold.
        resume: if the prompt goes on from the text the console read last, only the rest of it is read."""
        assert prompt and words >= 0 and len(prompt) + words <= CONTEXT, f"{len(prompt)} tokens and {words} new ones"
        batch = min(batch or self.batch, self.batch)
        if len(prompt) + words + self.lanes - 1 > CONTEXT:
            guess = None                    # a guessed position would not fit the key and value cache
        last = len(prompt) - 1
        end = last + words                  # the position of the last token wanted
        position, reached = self.resumes(prompt) if resume else 0, 0
        self.begin(prompt[position:], position, end)
        history = list(prompt)              # history[i] is the token at position i, as far as it is confirmed
        more, sent = (), deque()
        passes = made = 0                   # of the pick requests answered
        try:
            while True:
                while len(sent) < AHEAD:
                    done = len(history) - 1     # the position the GPU has confirmed
                    if position < last:
                        pairs = (last - position) // self.prompt_lanes
                        kind, count = ("prompt_pair", min(self.batch, pairs)) if pairs else ("prompt", 1)
                        if f"{kind} {guess}" in self.lists:     # a guess source that follows the prompt too
                            kind = f"{kind} {guess}"
                        first, window = 0, 1
                        position += count * (self.prompt_lanes if pairs else 1)
                    else:
                        rate = made / passes if passes else 1.0
                        flying = sum(s[1] for s in sent if not s[0].startswith("prompt"))
                        left = end - done - flying * rate
                        if done >= end or (left <= 0 and flying):
                            break
                        kind = guess if guess and (guess != "ngram" or ngram_pays(history)) else "pick"
                        count = max(1, min(batch, -int(-left // rate)))
                        first, window = done + 1, AHEAD * batch * self.lanes
                    sent.append(self.send(kind, count, first, window, *more))
                    more = ()
                if not sent:
                    return
                kind, count, first, reached, tokens, seconds = self.receive(*sent.popleft())
                new, produced = [], count
                if not kind.startswith("prompt"):
                    new = list(tokens[len(history) - first:reached + 1 - first])
                    history += new
                    produced = len(new)
                    passes, made = passes + count, made + len(new)
                stop = next((i for i, t in enumerate(new) if t in self.cfg["eos"]), None)
                more = (*more, *((yield new[:stop], seconds, produced) or ()))
                if stop is not None:
                    return
        finally:
            while sent:
                kind, _, first, reached, tokens, _ = self.receive(*sent.popleft())
                if not kind.startswith("prompt"):
                    history += tokens[len(history) - first:reached + 1 - first]
            if more:
                self.lab.calls(more)
            self.fed = history[:reached]

    def resumes(self, prompt):
        """How many tokens of the prompt need not be read again: all that were read last, or none, because a linear
        attention state cannot go back."""
        count = len(self.fed)
        return count if count < len(prompt) and list(prompt[:count]) == self.fed else 0


