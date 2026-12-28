"""What every engine here shares: where parts lie in memory, and shaders into memory."""
import struct
from concurrent.futures import ThreadPoolExecutor
from itertools import product

import numpy as np

import beaklab
from beaklab import CACHED, GPU, MB, set_registers

CONTEXT = 2048          # positions; a combine.s head has room for 2,048
LAYERS, WIDTH, HIDDEN, VOCABULARY = 30, 2560, 6912, 128256
KV = 640                # floats of keys, and of values, for a position in one layer
COMMANDS, TIMES = 8 * MB, 4096  # in the shared pool
BATCH = 16              # most steps in one submission
LANES = 4               # most prompt tokens in one pass over the weights (sliced.s takes 4 vectors at most)
AHEAD = 2               # submissions sent before the first one's answer is back, so the GPU never waits for the network

MATRICES = {  # columns, rows
    "self_attn.q_proj": (WIDTH, WIDTH),
    "self_attn.k_proj": (WIDTH, KV),
    "self_attn.v_proj": (WIDTH, KV),
    "self_attn.o_proj": (WIDTH, WIDTH),
    "mlp.gate_proj": (WIDTH, HIDDEN),
    "mlp.up_proj": (WIDTH, HIDDEN),
    "mlp.down_proj": (HIDDEN, WIDTH),
}
NORMS = {"input_layernorm": 4096, "self_attn.attn_sub_norm": 4096, "post_attention_layernorm": 4096, "mlp.ffn_sub_norm": 8192}

# file name, symbols, threads a group, vector registers, scalar registers, local memory
SHADERS = {
    # SWAP puts a row's blocks in flight together, so their adds to the same sums meet in the L2 cache.
    "sliced": ("sliced", {"SWAP": 1}, 64, 64, 104, 0),
    **{f"sliced_{n}": ("sliced", {"SWAP": 1, "LANES": n}, 64, max(64, 40 + 8 * n), 104, 0) for n in range(2, LANES + 1)},
    "reduce": ("reduce", {}, 64, 24, 32, 0),
    "add_reduce": ("reduce", {"FUSED": 1, "ADD": 1}, 64, 24, 32, 0),
    "gate_reduce": ("reduce", {"FUSED": 1, "GATE": 1}, 64, 24, 32, 0),
    "pack_10": ("pack", {"GROUPS": 10}, 64, 24, 24, 0),
    "pack_27": ("pack", {"GROUPS": 27}, 64, 24, 24, 0),
    "pack_last": ("pack", {"GROUPS": 10, "LAST_PICK": 1}, 64, 24, 24, 0),
    "query": ("rotate", {"QUERY": 1}, 64, 16, 24, 0),
    "keys": ("rotate", {"KEYS": 1, "CONTEXT": CONTEXT}, 64, 16, 24, 0),
    "values": ("rotate", {"VALUES": 1, "CONTEXT": CONTEXT}, 64, 16, 24, 0),
    "attend": ("attend", {"CONTEXT": CONTEXT}, 64, 48, 48, 0),
    "combine": ("combine", {}, 64, 28, 24, 0),
    "embed": ("embed", {}, 64, 16, 24, 0),
    "bound": ("bound", {"TOKENS": VOCABULARY}, 64, 24, 24, 0),
    "score": ("score", {}, 64, 40, 24, 0),
    "transpose": ("transpose", {}, 64, 16, 16, 0),
    "next": ("next", {}, 64, 8, 16, 0),
    "next_prompt": ("next", {"PROMPT": 1}, 64, 8, 16, 0),
    **{f"next_prompt_{n}": ("next_lanes", {"LANES": n}, 64, 8, 16, 0) for n in range(2, LANES + 1)},
}


def place(sizes, start=0):
    """Offsets for named blocks, one after the other, each on a 64 KB line."""
    at = {}
    for name, size in sizes:
        at[name] = start
        start = (start + size + 0xFFFF) & ~0xFFFF
    return at, start


def model_layout():
    sizes = [("table", VOCABULARY * WIDTH * 2), ("turns", (CONTEXT + 1) * 512), ("norm", 16384),
             ("rough", VOCABULARY * WIDTH // 5), ("scales", VOCABULARY * 8)]
    for i in range(LAYERS):
        sizes += [(f"{i}.{name}", count * 4) for name, count in NORMS.items()]
        sizes += [(f"{i}.{name}", -(-columns // 320) * rows * 64)
                  for name, (columns, rows) in MATRICES.items()]
    return place(sizes)


def code_table():
    """The 8 bits for each of the 243 states of five weights, first weight most significant (sliced.s)."""
    pairs = {(0, 0): 0, (0, 1): 1, (1, 0): 2, (1, 1): 3, (-1, 0): 4, (-1, 1): 5, (0, -1): 6, (1, -1): 7}
    codes = []
    for t in product((-1, 0, 1), repeat=5):
        a, b, last = pairs.get(t[:2]), pairs.get(t[2:4]), t[4] % 3
        if a is None and b is None:
            codes.append(0xF0 | last)
        elif a is None:
            codes.append(0xC0 | last << 4 | b)
        elif b is None:
            codes.append(0xC8 | last << 4 | a)
        else:
            codes.append(last << 6 | a << 3 | b)
    return np.array(codes, np.uint8)


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def need_shared(lab, end):
    """Refuse a command list that would end after the shared pool."""
    if end > lab.size[CACHED]:
        raise SystemExit(f"the command lists need {-(-end // MB)} MB of shared memory, there are {lab.size[CACHED] // MB}: "
                         "build Beak Lab with a larger CACHED_MB (64 fits every engine)")


def load_shaders(lab, specs, at):
    """Write the shaders to GPU memory from offset `at`; returns what job() needs for each. The instruction cache
    is small and a pass changes shader all the time: from the shared (system memory) pool every change is slow."""
    with ThreadPoolExecutor(4) as pool:
        codes = list(pool.map(lambda s: beaklab.assemble(s[0], **s[1]), specs.values()))
    start, at = {}, (at + 0xFFFF) & ~0xFFFF
    for (name, (_, _, threads, vgprs, sgprs, local)), code in zip(specs.items(), codes):
        assert at + len(code) + 256 <= min(lab.size[GPU], 1 << 32), f"no room for shader {name}"
        lab.write(GPU, at, code)
        address = lab.base[GPU] + at
        start[name] = (set_registers(0xB830, [address >> 8 & 0xFFFFFFFF, address >> 40])
                       + set_registers(0xB81C, [threads, 1, 1])), vgprs, sgprs, local
        at = (at + len(code) + 0xFF) & ~0xFF
    return start


