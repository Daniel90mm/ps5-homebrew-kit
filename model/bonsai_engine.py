"""Ternary Bonsai 2 as jobs for the graphics chip. bonsai_bundle.py records them for the console.

The .beak file and its .json are made from the GGUF by bonsai_convert.py and lie next to it. Every size comes from the
.json. The model: embedding D H z, layers of gated linear attention with every 4th one full attention, SiLU gated MLPs, and
matrices stored for turned inputs (signs, Hadamard). Each turned input is rounded to whole numbers of at most 63, one scale
a vector.
"""
import hashlib
import json
from functools import cached_property
from pathlib import Path

import numpy as np

import beaklab
import bonsai_mtp
import falcon_engine
from beak_engine import place
from beaklab import GPU, MB
from falcon_engine import bits

DEFAULT_MODEL = beaklab.MODELS / "Ternary-Bonsai-2-9B-PQ2_0-MTP-Q8_0.gguf"
PATHS = "narrow", "wide", "meet"    # the small steps of a pass: one group each, or bonsai_wide.py's two ways
CONTEXT = falcon_engine.CONTEXT     # attend256.s and combine256.s hold 1 MB of parts a key head: 2,048 positions
LANES = 3                           # most positions a pass
SLOTS = LANES + 1                   # copies of each linear layer's state (accept.s)
ROWS_A_PICK = 512                   # pick_max.s
TOP, INV_TOP = 0x427C0000, 0x3C820821       # 63.0 and 1 / 63: 7 bit activations
SITE = 2048                         # bytes of max slots a turned input has: 512 a vector


def up(value, step=65536):
    return (value + step - 1) // step * step


def load_config(model):
    """Sizes from the .json that bonsai_convert.py wrote next to the .beak file."""
    packed = model.with_suffix(".beak")
    index = json.loads(packed.with_suffix(".json").read_text())
    meta, parts = index["meta"], index["parts"]
    arch = meta["general.architecture"]
    assert arch == "qwen35", arch

    def get(key):
        return meta[f"{arch}.{key}"]

    layers = get("block_count") - get("nextn_predict_layers")
    interval = get("full_attention_interval")
    cfg = {
        "layers": layers,
        "full": [(i + 1) % interval == 0 for i in range(layers)],
        "width": get("embedding_length"),
        "hidden": get("feed_forward_length"),
        "vocab": parts["token_embd.weight"][3],
        "q_heads": get("attention.head_count"),
        "kv_heads": get("attention.head_count_kv"),
        "head_dim": get("attention.key_length"),
        "rot": get("rope.dimension_count"),
        "rope_base": get("rope.freq_base"),
        "keys": get("ssm.group_count"),
        "values": get("ssm.time_step_rank"),
        "state": get("ssm.state_size"),
        "kernel": get("ssm.conv_kernel"),
        "block": meta["prism.hadamard.block_size"],
        "sign_widths": meta["prism.hadamard.sign_widths"],
        "parts": parts,
        "packed": packed,
    }
    # What the shaders are written for.
    assert cfg["block"] == 4096 and cfg["width"] % 4096 == 0 and cfg["hidden"] % 4096 == 0, "hadamard.s: 4,096"
    assert (cfg["head_dim"], cfg["rot"], cfg["state"], cfg["kernel"]) == (256, 64, 128, 4)
    assert cfg["keys"] == 16 and cfg["q_heads"] == 4 * cfg["kv_heads"] and cfg["vocab"] % ROWS_A_PICK == 0
    assert cfg["width"] == 4096 and cfg["values"] == 32, "bonsai_mix.s, gla.s, dense.s: width 4,096, 32 value heads"
    bytes_read = sum(size for name, (_, size, kind, _, _) in parts.items()
                     if kind == "group" and not name.startswith(f"blk.{layers}."))
    cfg["limit_ms"] = bytes_read / 414.3e9 * 1e3       # the PS5's reads, by its selftest
    cfg["name"] = meta["general.name"].replace("-", " ")
    return cfg


def sign_offset(cfg, width):
    """Where the signs for inputs of this width are in the "signs" part, in bytes."""
    return cfg["parts"]["signs"][0] + 4 * sum(cfg["sign_widths"][:cfg["sign_widths"].index(width)])


def group_of(cfg, name):
    """A ternary matrix: offset, rows, groups of 128 columns, segments of sliced_group.s."""
    at, _, kind, rows, columns = cfg["parts"][name]
    assert kind == "group", (name, kind)
    periods = columns // 128 // 5
    return at, rows, columns // 128, 3 if rows <= 8192 and periods >= 3 else 1


def work_layout(cfg, model_size):
    """Everything besides the model: offsets of the areas a pass works in, the states, caches and tables."""
    width, hidden, vocab = cfg["width"], cfg["hidden"], cfg["vocab"]
    matrices = [group_of(cfg, n) for n, p in cfg["parts"].items()
                if p[2] == "group" and n != "output.weight" and not n.startswith(f"blk.{cfg['layers']}.")]
    stride = {
        "vector": up(width * 4, 32768),                                     # a float vector of the width
        "hidden": up(hidden * 4),                                           # one of the hidden size
        "result": up(max(rows for _, rows, _, _ in matrices) * 4),          # a matrix's sums
        "parts": up(max(rows * 4 * seg for _, rows, _, seg in matrices)),   # its segments' parts
        "score": up(vocab * 4),
        "state": cfg["values"] * cfg["state"] ** 2 * 4,
        "cache": cfg["kv_heads"] * CONTEXT * cfg["head_dim"] * 2,           # keys or values of a layer
    }
    lanes = [("x", stride["vector"]), ("a", stride["vector"]), ("z", stride["vector"]),
             ("turned", stride["hidden"]), ("gated", stride["hidden"]), ("planes", 32768),
             ("mixed", 32768), ("states_out", 32768), ("attended", stride["vector"]), ("queries", 32768),
             ("gates", 16384), ("attend_parts", cfg["kv_heads"] * MB), ("dense_parts", 4096), ("dense_out", 256),
             ("r0", stride["result"]), ("r1", stride["result"]), ("r2", stride["result"]),
             ("p0", stride["parts"]), ("p1", stride["parts"]), ("p2", stride["parts"]),
             ("scores", stride["score"])]
    stride["ring"] = 8 * (2 * cfg["keys"] + cfg["values"]) * cfg["state"] * 4        # 8 positions, by position % 8
    once = [("slots", MB), ("factor", 4096), ("best", 256), ("limit", 256), ("reduce", 4096),
            ("tokens", (CONTEXT + 4) * 4), ("position", 256), ("hook_final", stride["vector"]),
            ("guesses", (CONTEXT + 4) * 4), ("turns", CONTEXT * cfg["rot"] * 4), ("zeros", stride["state"])]
    linear = [i for i in range(cfg["layers"]) if not cfg["full"][i]]
    per_layer = [(f"{i}.states", SLOTS * stride["state"]) for i in linear]
    per_layer += [(f"{i}.ring", stride["ring"]) for i in linear]
    per_layer += [(f"{i}.decays", 2 * cfg["values"] * 4) for i in linear]
    per_layer += [(f"{i}.dense", 2 * cfg["values"] * width * 4) for i in linear]
    per_layer += [(f"{i}.{kind}", stride["cache"]) for i in range(cfg["layers"]) if cfg["full"][i]
                  for kind in ("keys", "values")]
    per_layer += [(f"{i}.dense_half", cfg["values"] * width * 4) for i in linear]     # bonsai_wide.py's
    work, end = place([(name, LANES * size) for name, size in lanes] + once + per_layer, up(model_size, MB))
    return work, end, stride


def shader_specs(cfg, stride):
    """name: (file, symbols, threads, VGPRs, SGPRs, local bytes)."""
    vector, hidden = stride["vector"], stride["hidden"]
    seven = {"NATURAL": 1, "NONORM": 1, "TOP": TOP, "INV_TOP": INV_TOP}
    specs = {
        "embed": ("bonsai_embed", {"ROW": cfg["width"] // 128 * 34, "STRIDE": vector}, 64, 16, 24, 0),
        "signs": ("bonsai_mul", {"A_STRIDE": vector, "B_STRIDE": 0, "STRIDE": vector}, 64, 16, 16, 0),
        "transform": ("hadamard", {"STRIDE": vector, "NOSIGNS": 1}, 256, 48, 16, 16384),
        "turn": ("hadamard", {"STRIDE": vector}, 256, 48, 16, 16384),
        "turn_hidden": ("hadamard", {"STRIDE": hidden}, 256, 48, 16, 16384),
        "pack": ("pack", {"GROUPS": cfg["width"] // 256, **seven}, 64, 24, 24, 0),
        "pack_hidden": ("pack", {"GROUPS": hidden // 256, **seven}, 64, 24, 24, 0),
        "norm": ("bonsai_norm", {"STRIDE": vector, "NOADD": 1}, 256, 24, 24, 1024),
        "add_norm": ("bonsai_norm", {"STRIDE": vector, "YSTRIDE": stride["result"]}, 256, 24, 24, 1024),
        "dense": ("dense", {}, 64, 40, 64, 0),
        "dense_sum": ("hsum", {"SEG": 16}, 64, 8, 16, 0),
        "mix": ("bonsai_mix", {"IN_STRIDE": stride["result"]}, 64, 24, 32, 0),
        "gate": ("gla_gate", {"GATE_STRIDE": stride["result"]}, 64, 16, 24, 0),
        "silu": ("bonsai_mul", {"SILU": 1, "A_STRIDE": stride["result"], "B_STRIDE": stride["result"],
                                "STRIDE": hidden}, 64, 16, 16, 0),
        "times": ("bonsai_mul", {"A_STRIDE": vector, "B_STRIDE": 16384, "STRIDE": vector}, 64, 16, 16, 0),
        "query": ("bonsai_qkv", {"QUERY": 1, "CONTEXT": CONTEXT, "IN_STRIDE": stride["result"]}, 64, 32, 32, 0),
        "keys": ("bonsai_qkv", {"KEYS": 1, "CONTEXT": CONTEXT, "IN_STRIDE": stride["result"]}, 64, 32, 32, 0),
        "values": ("bonsai_qkv", {"VALUES": 1, "CONTEXT": CONTEXT, "IN_STRIDE": stride["result"]}, 64, 32, 32, 0),
        "attend": ("attend256", {"CONTEXT": CONTEXT}, 64, 64, 48, 0),
        "combine": ("combine256", {"GQA": cfg["q_heads"] // cfg["kv_heads"]}, 64, 32, 24, 0),
        "pick_max": ("pick_max", {"STRIDE": stride["score"]}, 64, 16, 16, 0),
        "guess_oracle": ("guess_oracle", {"LANES": LANES}, 64, 8, 16, 0),
        "guess_match": ("guess_ngram", {"LANES": LANES}, 64, 8, 32, 0),
        "guess_take": ("guess_ngram", {"LANES": LANES, "TAKE": 1}, 64, 8, 32, 0),
    }
    accept = {"WIDTH": cfg["width"], "SLOTS": SLOTS, "FSTRIDE": vector}
    vgprs = max(64, 16 + cfg["width"] // 64)
    matrices = {group_of(cfg, n)[2:] for n, p in cfg["parts"].items()
                if p[2] == "group" and not n.startswith(f"blk.{cfg['layers']}.")}
    for lanes in range(1, LANES + 1):
        specs[f"gla{lanes}"] = ("gla", {"LANES": lanes, "SLOTS": SLOTS, "SLOT_BYTES": stride["state"],
                                        "DSTRIDE": 256}, 64, 148, 100, 0)
        specs[f"accept{lanes}"] = ("accept", {"LANES": lanes, **accept}, 64, vgprs, 32, 0)
        specs[f"advance{lanes}"] = ("accept", {"LANES": lanes, "PROMPT": 1, **accept}, 64, vgprs, 32, 0)
        for groups, seg in sorted(matrices):
            symbols = {"GROUPS": groups, "LANES": lanes, "PLANES": 7, "SEG": seg,
                       "OUT_STRIDE": stride["parts"] if seg > 1 else stride["result"]}
            specs[f"group{groups}.{seg}.{lanes}"] = ("sliced_group", symbols, 64, 48 + 8 * lanes, 20 + 16 * lanes, 0)
        head = group_of(cfg, "output.weight")[2]
        specs[f"head{lanes}"] = ("sliced_group", {"GROUPS": head, "LANES": lanes, "PLANES": 7,
                                                  "OUT_STRIDE": stride["score"]},
                                 64, 48 + 8 * lanes, 20 + 16 * lanes, 0)
    for groups, seg in matrices:
        if seg > 1:
            specs[f"sum{seg}"] = ("hsum", {"SEG": seg}, 64, 8, 16, 0)
    return specs


class Engine(falcon_engine.Engine):
    """Falcon's engine does the requests, command lists, guess sources and streaming; the model is here."""
    lanes = prompt_lanes = LANES
    batch = 2
    path = "wide"
    mtp = None                          # bonsai_mtp.Head once add_mtp has run

    def __init__(self, ip, model=DEFAULT_MODEL, path=path):
        assert path in PATHS, path
        self.path = path
        self.model = Path(model)
        self.cfg = cfg = load_config(self.model)
        size = cfg["packed"].stat().st_size
        self.work, end, self.stride = work_layout(cfg, size)
        self.mark = up(end, MB)
        self.extra = {"hook_final": self.work["hook_final"], "guesses": self.work["guesses"]}
        cfg["eos"] = self.tokens.stop
        self.lab = lab = beaklab.Lab(ip)
        assert self.mark + 256 < min(lab.size[GPU], 1 << 32), f"needs {self.mark / MB:.0f} MB of GPU memory"
        self.specs = shader_specs(cfg, self.stride) | bonsai_wide().shader_specs(cfg, self.stride)
        self.prep_mark = self.mark     # nothing lies after it: the shaders go there
        self.load_shaders()
        self.load_tables(force=self.load_model(size))
        self.lists = {}
        for name, pick, pair in (("prompt", False, False), ("pick", True, False), ("prompt_pair", False, True)):
            self.lists[name] = self.write_list(name, pick, pair, len(self.lists))
        self.add_guesser("ngram", self.guess_ngram)
        self.add_guesser("oracle", self.guess_oracle)

    def add_mtp(self):
        """Guesses from the model's own MTP head (bonsai_mtp.py): "mtp" with two guesses a pass, "mtp1" with one."""
        self.mtp = head = bonsai_mtp.Head(self)
        head.load()
        self.fed = ()                   # the head has not seen the text so far
        for name, lanes in (("mtp", 3), ("mtp1", 2)):
            self.lists[name] = self.write_list(name, True, lanes, len(self.lists), list(head.before(lanes - 1)),
                                               [head.keep(lanes)])
            for prompt, pair in (("prompt", False), ("prompt_pair", True)):
                self.lists[f"{prompt} {name}"] = self.lists.get(f"{prompt} mtp") or self.write_list(
                    f"{prompt} mtp", False, pair, len(self.lists), list(head.before(0)), [head.keep(LANES if pair else 1)])

    @cached_property
    def tokens(self):
        from bonsai_gguf import GGUF
        from bonsai_tokens import Tokens
        tokens = Tokens(GGUF(self.model).meta)
        tokens.stop = {tokens.ids["<|im_end|>"], tokens.ids["<|endoftext|>"]}
        return tokens

    def encode(self, text, chat):
        return self.tokens.chat(text) if chat else self.tokens.encode(text)

    def decode(self, ids):
        return self.tokens.decode(ids)

    def floats(self, name):
        """A float32 part of the .beak file."""
        at, size, kind, rows, columns = self.cfg["parts"][name]
        assert kind == "f32", (name, kind)
        return np.fromfile(self.cfg["packed"], np.float32, size // 4, offset=at).reshape(rows, columns)

    def load_tables(self, force):
        """What the shaders want in another form than the file has. Written once: their hash lies after the model's
        mark (Engine.loaded), and a loaded model with the same hash has them already."""
        tables = list(self.tables())
        digest = hashlib.sha256()
        for at, data in tables:
            digest.update(at.to_bytes(8, "little") + data)
        if not force and self.lab.read(GPU, self.loaded + 64, 32) == digest.digest():
            return
        for at, data in tables:
            self.lab.write(GPU, at, data)
        self.lab.write(GPU, self.loaded + 64, digest.digest())

    def tables(self):
        """(offset, bytes) of each table."""
        cfg, w = self.cfg, self.work
        half = cfg["rot"] // 2
        angle = np.arange(CONTEXT)[:, None] * cfg["rope_base"] ** (-np.arange(half) / half)
        yield w["turns"], np.stack([np.cos(angle), np.sin(angle)], -1).astype(np.float32).tobytes()
        yield w["zeros"], bytes(self.stride["state"])
        for i in range(cfg["layers"]):
            if cfg["full"][i]:
                continue
            decays = np.concatenate([self.floats(f"blk.{i}.ssm_a"), self.floats(f"blk.{i}.ssm_dt.bias")])
            yield w[f"{i}.decays"], decays.tobytes()
            rows = np.concatenate([self.floats(f"blk.{i}.ssm_alpha.weight"), self.floats(f"blk.{i}.ssm_beta.weight")])
            yield w[f"{i}.dense"], dense_table(rows).tobytes()
            yield w[f"{i}.dense_half"], bonsai_wide().half_table(rows).tobytes()

    def zero(self, areas):
        """One step that zeroes (offset, bytes) areas on the GPU: 0 * 0, in rows of 32 KB. The states are 57 MB,
        seconds over the network."""
        row, zeros = self.stride["vector"], self.work["zeros"]
        assert all(size % row == 0 and size <= self.stride["state"] for _, size in areas)
        return "zero", [self.job("signs", (row // 1024, size // row), zeros, zeros, at, 0) for at, size in areas]

    def clear(self):
        """Nothing adds up into memory here (sliced_group.s stores), but the max slots do: see begin."""
        self.run([self.zero([(self.work["slots"], MB)])])

    def begin(self, tokens, position=0, end=CONTEXT - 1):
        self.fed = ()
        areas = [(self.work["slots"], MB)]
        if not position:        # each linear layer's ring, and slot 0 of its states
            areas += [(self.work[f"{i}.{part}"], self.stride[size]) for i in range(self.cfg["layers"])
                      if not self.cfg["full"][i] for part, size in (("ring", "ring"), ("states", "state"))]
            areas += [(self.work[f"{i}.states"] + self.stride["state"] + bonsai_wide().BASES, self.stride["vector"])
                      for i in range(self.cfg["layers"]) if not self.cfg["full"][i] and self.path != "narrow"]
            areas += self.mtp.areas() if self.mtp else []
        self.run([self.zero(areas)], before=self.opening(tokens, position, end))

    def load_guess(self, guess):
        if guess in ("mtp", "mtp1") and not self.mtp:
            self.add_mtp()

    def generate(self, prompt, words, batch=None, guess=None, resume=False):
        self.load_guess(guess)
        if guess in ("mtp", "mtp1"):
            if len(prompt) < bonsai_mtp.ROWS:
                guess = None            # the head's rows start two places back
        return super().generate(prompt, words, batch, guess, resume)

    def wait(self, step, following):
        if self.path == "narrow" or step.startswith("mtp"):
            return beaklab.next_job()       # hadamard.s reads its input through L1, and the guesses' matrices are small
        # The shaders read their vectors and max slots through the constant cache; bonsai_wide.py's mostly do not.
        return beaklab.flush_only() if bonsai_wide().quiet(following) else beaklab.kcache_sync()

    def add_guesser(self, name, steps, lanes=LANES):
        """As Falcon's; lanes: the positions of its speculative passes, 2 or 3. Of the guesses only the first
        lanes - 1 are used, so steps() may write more."""
        self.lists[name] = self.write_list(name, True, lanes, len(self.lists), steps())

    def steps(self, pick, pair=False):
        """One pass as (name, jobs that run at once). pick: choose the next token. pair: LANES positions at once,
        or a number: that many. With pick and more than one it is a speculative pass, where the tokens after the
        first are guesses that accept.s checks."""
        if self.path != "narrow":
            yield from bonsai_wide().steps(self, pick, self.lanes if pair is True else pair or 1)
            return
        cfg, w, job, stride = self.cfg, self.work, self.job, self.stride
        parts, lanes = cfg["parts"], self.lanes if pair is True else pair or 1
        width, hidden = cfg["width"], cfg["hidden"]
        each = range(lanes)
        vector, result = stride["vector"], stride["result"]
        position, tokens = w["position"], w["tokens"]
        sites = 0                               # turned inputs so far: each has its own max slots

        def part(name):
            return parts[name][0]

        def slot(site):
            return w["slots"] + site * SITE

        def turn(source, size, step, last=False):
            """Signs and Hadamard, then 7 bit planes. Gives the two steps and the max slot of this input."""
            nonlocal sites
            here, sites = slot(sites), sites + 1
            clear = slot(0 if last else sites)
            blocks, big = size // 4096, size == hidden and hidden != width
            first = job("turn_hidden" if big else "turn", (blocks, lanes), source, sign_offset(cfg, size),
                        w["turned"], here)
            turned = stride["hidden"] if big else vector
            packs = [job("pack_hidden" if big else "pack", 16 * blocks, w["turned"] + k * turned, here + k * 512,
                         w["planes"] + k * 32768, w["factor"] + k * 4, bits(1.0), clear + k * 512 + 128)
                     for k in each]
            return (step, [first]), (step + " planes", packs), here

        def matrices(*wanted):
            """Matrix products of one input's planes: (matrix, result area) each; then the segments added up."""
            products, sums = [], []
            for n, (name, out) in enumerate(wanted):
                at, rows, groups, seg = group_of(cfg, name)
                products.append(job(f"group{groups}.{seg}.{lanes}", (rows // 64, seg), at,
                                    w[f"p{n}"] if seg > 1 else w[out], w["planes"], rows // 64))
                if seg > 1:
                    sums += [job(f"sum{seg}", rows // 64, w[f"p{n}"] + k * stride["parts"], w[out] + k * result,
                                 rows // 64) for k in each]
            return products, sums

        def norm(name, added=None):
            """a = rmsnorm(x + y * scale). added: (y's result area, the max slots of the input y came from)."""
            if added:
                y, slots = added
                return job("add_norm", (1, lanes), w["x"], w[y], part(name), w["a"], slots)
            return job("norm", (1, lanes), w["x"], 0, part(name), w["a"], 0)

        yield "embed", [job("embed", (width // 512, lanes), part("token_embd.weight"), tokens, w["z"], position)]
        yield "embed transform", [job("transform", (width // 4096, lanes), w["z"], 0, w["gated"], w["slots"] + MB // 2)]
        yield "embed signs", [job("signs", (width // 256, lanes), w["gated"], sign_offset(cfg, width), w["x"], 0)]
        added = None
        for i in range(cfg["layers"]):
            p = f"blk.{i}"
            yield f"{i} norm", [norm(f"{p}.attn_norm.weight", added)]
            first, planes, of_a = turn(w["a"], width, f"{i} turn")
            if cfg["full"][i]:
                yield first
                yield planes
                products, sums = matrices((f"{p}.attn_q.weight", "r0"), (f"{p}.attn_k.weight", "r1"),
                                          (f"{p}.attn_v.weight", "r2"))
                yield f"{i} q k v", products
                yield f"{i} q k v sums", sums
                keys, values = w[f"{i}.keys"], w[f"{i}.values"]
                yield f"{i} heads", [
                    job("query", (cfg["q_heads"], lanes), w["r0"], w["queries"], part(f"{p}.attn_q_norm.weight"),
                        w["turns"], position, of_a, w["gates"]),
                    job("keys", (cfg["kv_heads"], lanes), w["r1"], keys, part(f"{p}.attn_k_norm.weight"),
                        w["turns"], position, of_a, w["gates"]),
                    job("values", (cfg["kv_heads"], lanes), w["r2"], values, part(f"{p}.attn_k_norm.weight"),
                        w["turns"], position, of_a, w["gates"])]
                yield f"{i} attend", [
                    job("attend", (CONTEXT // 16, cfg["kv_heads"]), w["queries"] + k * 32768, keys, values,
                        w["attend_parts"] + k * cfg["kv_heads"] * MB, position + k * 4) for k in each]
                yield f"{i} combine", [
                    job("combine", cfg["q_heads"], w["attend_parts"] + k * cfg["kv_heads"] * MB,
                        w["attended"] + k * vector, position + k * 4) for k in each]
                yield f"{i} gate", [job("times", (width // 256, lanes), w["attended"], w["gates"], w["gated"], 0)]
                first, planes, of_out = turn(w["gated"], width, f"{i} out turn")
                out_matrix = f"{p}.attn_output.weight"
            else:
                yield first[0], first[1] + [job("dense", (16, lanes), w[f"{i}.dense"], w["a"], w["dense_parts"])]
                yield planes[0], planes[1] + [
                    job("dense_sum", 1, w["dense_parts"] + k * 4096, w["dense_out"] + k * 256, 1) for k in each]
                products, sums = matrices((f"{p}.attn_qkv.weight", "r0"), (f"{p}.attn_gate.weight", "r1"))
                yield f"{i} qkv gate", products
                yield f"{i} qkv gate sums", sums
                yield f"{i} mix", [job("mix", (width // 64, lanes), w["r0"], w[f"{i}.ring"],
                                       part(f"{p}.ssm_conv1d.weight"), w["mixed"], position, of_a)]
                yield f"{i} state", [job(f"gla{lanes}", 2 * cfg["values"], w["mixed"], w["dense_out"], w[f"{i}.decays"],
                                         w[f"{i}.states"], position + 192, w["states_out"])]
                yield f"{i} gate", [job("gate", (cfg["values"], lanes), w["states_out"], w["r1"],
                                        part(f"{p}.ssm_norm.weight"), w["gated"], of_a)]
                first, planes, of_out = turn(w["gated"], width, f"{i} out turn")
                out_matrix = f"{p}.ssm_out.weight"
            yield first
            yield planes
            products, sums = matrices((out_matrix, "r0"))
            yield f"{i} out", products
            yield f"{i} out sums", sums
            yield f"{i} norm 2", [norm(f"{p}.post_attention_norm.weight", ("r0", of_out))]
            first, planes, of_a2 = turn(w["a"], width, f"{i} mlp turn")
            yield first
            yield planes
            products, sums = matrices((f"{p}.ffn_up.weight", "r0"), (f"{p}.ffn_gate.weight", "r1"))
            yield f"{i} up gate", products
            yield f"{i} up gate sums", sums
            yield f"{i} silu", [job("silu", (hidden // 256, lanes), w["r0"], w["r1"], w["gated"], of_a2)]
            first, planes, of_hidden = turn(w["gated"], hidden, f"{i} down turn",
                                            last=not pick and i == cfg["layers"] - 1)
            yield first
            yield planes
            products, sums = matrices((f"{p}.ffn_down.weight", "r0"))
            yield f"{i} down", products
            yield f"{i} down sums", sums
            added = ("r0", of_hidden)
        yield "norm", [norm("output_norm.weight", added)]
        if pick:
            first, planes, _ = turn(w["a"], width, "head turn", last=True)
            yield first
            yield planes
            at, rows, _, _ = group_of(cfg, "output.weight")
            yield "head", [job(f"head{lanes}", (rows // 64, 1), at, w["scores"], w["planes"], rows // 64)]
            yield "pick", [job("pick_max", (rows // ROWS_A_PICK, lanes), w["scores"], w["best"])]
        name = f"{'accept' if pick else 'advance'}{lanes}"
        yield "next", [job(name, 1, w["best"], tokens, w["limit"], position, w["reduce"], w["a"], w["hook_final"],
                           position + 64, position + 192)]


def bonsai_wide():
    """The other paths' module. It takes its sizes from this one, so it is imported when first used."""
    import bonsai_wide as module
    return module


def dense_table(rows):
    """[64 rows, width] as dense.s reads it: [column / 4][64 rows][4 columns]."""
    count, width = rows.shape
    return np.ascontiguousarray(rows.reshape(count, width // 4, 4).transpose(1, 0, 2))
