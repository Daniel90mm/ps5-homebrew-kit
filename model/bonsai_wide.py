"""Bonsai's step list with its small steps spread over many groups: the same numbers as bonsai_engine.Engine.steps,
bit for bit, in fewer and shorter steps. Engine(path="wide") or path="meet" uses it.

What a step reads and writes, for one linear layer (areas of work_layout; "slots" are the largest values):

  norm turn    x, p0 (the last matrix's 3 parts), slots of its input  ->  x, a, turned (half done), sums in slots
  turn high    turned  ->  turned, slots                                   (path "wide", then:)
  planes       turned, slots  ->  planes, next slots zeroed                (path "wide": pack.s)
  turn planes  turned  ->  planes, slots, next slots zeroed                (path "meet": both in one step)
  qkv gate     planes  ->  p0, p1; beside it dense: a  ->  dense_parts
  mix          p0, slots, ring  ->  mixed, ring, updates' keys
  state        mixed, dense_parts, state, updates  ->  states_out, updates, now and then state
  gate turn    states_out, p1, slots  ->  turned (half done)
  ... turn high, planes, "out": planes -> p0, norm turn, turn high, planes, "up gate": planes -> r0, r1
  silu turn    r0, r1, slots  ->  turned (half done)
  ... turn high, planes, "down": planes -> p0

path "wide": waves never wait for each other, a step's work is done when it ends. path "meet": waves of one step wait
for each other's sums through memory (with a limit, so a mistake gives a wrong answer, not a frozen console).
"""
from bonsai_engine import CONTEXT, LANES, ROWS_A_PICK, SITE, TOP, group_of, sign_offset
from beaklab import MB
from beak_engine import bits

BASES = 16 * 32768                  # gla_replay.s: 16 positions of updates, then each group's base
# Steps whose shaders read nothing that a step just wrote through the constant cache: a plain wait will do.
QUIET = {"add turn", "norm turn", "turn high", "planes", "turn planes", "mix", "gate turn", "silu turn", "times turn", "sums", "pick"}


def shader_specs(cfg, stride):
    """name: (file, symbols, threads, VGPRs, SGPRs, local bytes), on top of bonsai_engine.shader_specs."""
    vector, hidden, result, parts = (stride[n] for n in ("vector", "hidden", "result", "parts"))
    specs = {
        "dense_half": ("dense_half", {}, 64, 24, 56, 0),
        "mix_parts": ("mix_parts", {"YSTRIDE": parts}, 64, 48, 32, 0),
        "gate_turn": ("gate_turn", {"YSTRIDE": parts, "STRIDE": vector}, 64, 48, 24, 0),
        "silu_turn": ("mul_turn", {"SILU": 1, "A_STRIDE": result, "B_STRIDE": result, "STRIDE": hidden}, 64, 32, 24, 0),
        "times_turn": ("mul_turn", {"A_STRIDE": vector, "B_STRIDE": 16384, "STRIDE": vector}, 64, 32, 24, 0),
    }
    for name, part in (("add", 1), ("norm", 2), ("add_norm", 0)):
        specs[f"{name}_turn"] = ("norm_turn", {"PART": part, "STRIDE": vector, "YSTRIDE": parts}, 64, 48, 40, 0)
    for name, part in (("first_sum", 1), ("first_norm", 0)):
        specs[f"{name}_turn"] = ("norm_turn", {"PART": part, "NOADD": 1, "STRIDE": vector}, 64, 48, 40, 0)
    for name, size, each in (("", cfg["width"], vector), ("_hidden", cfg["hidden"], hidden)):
        specs[f"high{name}"] = ("turn_high", {"STRIDE": each}, 64, 44, 32, 0)
        specs[f"high_planes{name}"] = ("turn_high", {"STRIDE": each, "MEET": 1, "WAVES": size // 1024, "TOP": TOP},
                                       64, 44, 32, 0)
    for lanes in range(1, LANES + 1):
        specs[f"replay{lanes}"] = ("gla_replay", {"LANES": lanes}, 64, 144, 100, 0)
    return specs


def half_table(rows):
    """[64 rows, width] as dense_half.s reads it: [column / 8][64 rows][8 columns], the upper half of each float."""
    count, width = rows.shape
    raw = rows.view("<u4")
    assert not (raw & 0xFFFF).any(), "alpha or beta has more than 16 bits a number: dense_half.s would round"
    return (raw >> 16).astype("<u2").reshape(count, width // 8, 8).transpose(1, 0, 2).copy()


def steps(engine, pick, lanes):
    """One pass as (name, jobs that run at once), as Engine.steps."""
    cfg, w, job, stride = engine.cfg, engine.work, engine.job, engine.stride
    meet = engine.path == "meet"
    width, hidden, layers = cfg["width"], cfg["hidden"], cfg["layers"]
    each = range(lanes)
    vector, result, parts = stride["vector"], stride["result"], stride["parts"]
    position, tokens = w["position"], w["tokens"]
    sites = 0                               # turned inputs so far: each has its own max slots

    def part(name):
        return cfg["parts"][name][0]

    def slot(site):
        return w["slots"] + site * SITE

    def begin_norm(name, weight, added):
        """The norm of x + y and the first half of its turn. added: the slots of the input y (in p0) came from."""
        y, of_y = (w["p0"], added) if added else (0, 0)
        values = w["x"], y, part(weight), w["a"], of_y, slot(sites), sign_offset(cfg, width), w["turned"]
        groups = width // 512, lanes
        if meet:
            yield name, [job("add_norm_turn" if added else "first_norm_turn", groups, *values)]
        else:
            yield name.replace("norm", "add"), [job("add_turn" if added else "first_sum_turn", groups, *values)]
            yield name, [job("norm_turn", groups, *values)]

    def finish_turn(name, size, last=False):
        """The second half of the turn in "turned", and its 7 bit planes."""
        nonlocal sites
        here, sites = slot(sites), sites + 1
        clear = slot(0 if last else sites)
        big = "_hidden" if size == hidden and hidden != width else ""
        turned = stride["hidden"] if big else vector
        if meet:
            yield f"{name}turn planes", [job(f"high_planes{big}", (size // 1024, lanes), w["turned"], here, w["planes"],
                                             clear)]
            return
        yield f"{name}turn high", [job(f"high{big}", (size // 1024, lanes), w["turned"], here)]
        yield f"{name}planes", [job(f"pack{big}", size // 256, w["turned"] + k * turned, here + k * 512,
                                    w["planes"] + k * 32768, w["factor"] + k * 4, bits(1.0), clear + k * 512 + 128)
                                for k in each]

    def matrices(*wanted):
        """Matrix products of one input's planes: (matrix, area) each. The segments are added up by who reads them."""
        products = []
        for name, area in wanted:
            at, rows, groups, seg = group_of(cfg, name)
            assert seg == (3 if area[0] == "p" else 1), (name, seg)
            products.append(job(f"group{groups}.{seg}.{lanes}", (rows // 64, seg), at, w[area], w["planes"], rows // 64))
        return products

    yield "embed", [job("embed", (width // 512, lanes), part("token_embd.weight"), tokens, w["z"], position)]
    yield "embed transform", [job("transform", (width // 4096, lanes), w["z"], 0, w["gated"], w["slots"] + MB // 2)]
    yield "embed signs", [job("signs", (width // 256, lanes), w["gated"], sign_offset(cfg, width), w["x"], 0)]
    added = None
    for i in range(layers):
        p = f"blk.{i}"
        yield from begin_norm(f"{i} norm turn", f"{p}.attn_norm.weight", added)
        of_a = slot(sites)
        yield from finish_turn(f"{i} ", width)
        if cfg["full"][i]:
            yield f"{i} q k v", matrices((f"{p}.attn_q.weight", "p0"), (f"{p}.attn_k.weight", "p1"),
                                         (f"{p}.attn_v.weight", "p2"))
            yield f"{i} sums", [job("sum3", group_of(cfg, f"{p}.attn_{m}.weight")[1] // 64, w[f"p{n}"] + k * parts,
                                    w[f"r{n}"] + k * result, group_of(cfg, f"{p}.attn_{m}.weight")[1] // 64)
                                for n, m in enumerate("qkv") for k in each]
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
            yield f"{i} times turn", [job("times_turn", (width // 512, lanes), w["attended"], w["gates"], 0,
                                          sign_offset(cfg, width), w["turned"])]
            out = f"{p}.attn_output.weight"
        else:
            updates = w[f"{i}.states"] + stride["state"]        # the narrow path's second copy of the state
            yield f"{i} qkv gate", matrices((f"{p}.attn_qkv.weight", "p0"), (f"{p}.attn_gate.weight", "p1")) + [
                job("dense_half", (16, lanes), w[f"{i}.dense_half"], w["a"], w["dense_parts"])]
            yield f"{i} mix", [job("mix_parts", (width // 64, lanes), w["p0"], w[f"{i}.ring"],
                                   part(f"{p}.ssm_conv1d.weight"), w["mixed"], position, of_a, updates)]
            yield f"{i} state", [job(f"replay{lanes}", 2 * cfg["values"], w["mixed"], w["dense_parts"],
                                     w[f"{i}.decays"], w[f"{i}.states"], position, w["states_out"], updates)]
            yield f"{i} gate turn", [job("gate_turn", (cfg["keys"] // 2, lanes), w["states_out"], w["p1"],
                                         part(f"{p}.ssm_norm.weight"), of_a, sign_offset(cfg, width), w["turned"])]
            out = f"{p}.ssm_out.weight"
        of_out = slot(sites)
        yield from finish_turn(f"{i} out ", width)
        yield f"{i} out", matrices((out, "p0"))
        yield from begin_norm(f"{i} mlp norm turn", f"{p}.post_attention_norm.weight", of_out)
        of_a2 = slot(sites)
        yield from finish_turn(f"{i} mlp ", width)
        yield f"{i} up gate", matrices((f"{p}.ffn_up.weight", "r0"), (f"{p}.ffn_gate.weight", "r1"))
        yield f"{i} silu turn", [job("silu_turn", (hidden // 512, lanes), w["r0"], w["r1"], of_a2,
                                     sign_offset(cfg, hidden), w["turned"])]
        added = slot(sites)
        yield from finish_turn(f"{i} down ", hidden, last=not pick and i == layers - 1)
        yield f"{i} down", matrices((f"{p}.ffn_down.weight", "p0"))
    yield from begin_norm("norm turn", "output_norm.weight", added)
    if pick:
        yield from finish_turn("", width, last=True)
        at, rows, _, _ = group_of(cfg, "output.weight")
        yield "head", [job(f"head{lanes}", (rows // 64, 1), at, w["scores"], w["planes"], rows // 64)]
        yield "pick", [job("pick_max", (rows // ROWS_A_PICK, lanes), w["scores"], w["best"])]
    yield "next", [job(f"{'accept' if pick else 'advance'}{lanes}", 1, w["best"], tokens, w["limit"], position,
                       w["reduce"], w["a"], w["hook_final"], position + 64, position + 192)]


def quiet(following):
    """Whether the step called `following` needs only a plain wait before it."""
    return following is not None and any(following == q or following.endswith(" " + q) for q in QUIET)
