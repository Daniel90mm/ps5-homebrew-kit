"""Proves, instruction by instruction, that a translated shader asks the PS5's chip for what the first one asks.

Each shader is assembled twice, the original for gfx704 and gfx10_port.translate's text for gfx1013. Both are disassembled:
the first by gcn_decode.py (LLVM cannot read that chip's code), the second by this computer's libLLVM. Then:
  1. Every instruction must have its partner with the same operands, by the table PAIRS. A form that is not there fails.
  2. All paths through the gfx1013 code are followed for waits that are missing and for gfx10.1's hazards, which the
     assembler does not mend: the rules are those of LLVM's GCNHazardRecognizer for gfx10.1.
"""
import ctypes
import functools
import glob
import re
import subprocess
import tempfile
import threading
from collections import namedtuple
from pathlib import Path

import beaklab
import gfx10_port

import gcn_decode

SCALARS = 106  # s0 .. s105; the PS4 has two fewer
NEVER = 1 << 20

# What is known about a pair. EXACT: whole numbers, bits, moves, or floats that both chips round by the same rule.
EXACT = "exact"
CLOSE = "the last bit may differ: both chips approximate, each with its own table"
TINY = "gfx10 takes a number below 1.2e-38 as 0, the PS4 keeps it"
HALF = "how the format unit rounds a float32 to a float16 is not known for gfx10"
PAIRS = {
    **dict.fromkeys("""s_add_u32 s_addc_u32 s_sub_u32 s_mul_i32 s_and_b32 s_and_b64 s_or_b32 s_or_b64 s_xor_b64 s_lshl_b32
        s_lshl_b64 s_lshr_b32 s_min_i32 s_min_u32 s_max_u32 s_mov_b32 s_mov_b64 s_movk_i32 s_cselect_b32 s_ff1_i32_b64
        s_and_saveexec_b64 s_cmp_eq_u32 s_cmp_lg_u32 s_cmp_ge_u32 s_cmp_gt_u32 s_cmp_lt_u32 s_cmp_le_i32
        s_branch s_cbranch_scc0 s_cbranch_scc1 s_cbranch_execz s_barrier s_waitcnt s_endpgm
        s_load_dwordx16 s_buffer_load_dword s_buffer_load_dwordx4 s_buffer_load_dwordx8 s_buffer_load_dwordx16
        buffer_load_dword buffer_load_dwordx2 buffer_load_dwordx3 buffer_load_dwordx4 buffer_load_ushort
        buffer_store_dword buffer_store_dwordx2 buffer_store_dwordx4
        buffer_atomic_add buffer_atomic_umax buffer_atomic_umax_x2 tbuffer_load_format_xyzw
        ds_read_b32 ds_read_b64 ds_read_i16 ds_read2_b32 ds_write_b16 ds_write_b32 ds_write_b64 ds_swizzle_b32
        v_mov_b32 v_readlane_b32 v_readfirstlane_b32 v_writelane_b32 v_cndmask_b32 v_add_i32 v_sub_i32 v_subrev_i32
        v_and_b32 v_or_b32 v_xor_b32 v_bfi_b32 v_bfe_i32 v_bfe_u32 v_alignbit_b32 v_bcnt_u32_b32 v_lshlrev_b32
        v_lshrrev_b32 v_ashrrev_i32 v_max_u32 v_min_u32 v_mul_lo_u32 v_mul_i32_i24 v_mul_u32_u24 v_mad_i32_i24
        v_mad_u32_u24 v_cmp_eq_u32 v_cmp_ge_u32 v_cmp_gt_u32 v_cmp_le_u32 v_cmp_lt_u32 v_cmp_gt_f32 v_cmp_le_f32
        v_cmp_lt_f32 v_add_f32 v_sub_f32 v_mul_f32 v_mac_f32 v_mad_f32 v_mac_legacy_f32 v_rndne_f32 v_cvt_f32_i32
        v_cvt_f32_u32 v_cvt_i32_f32 v_cvt_f32_f16""".split(), EXACT),
    **dict.fromkeys("v_exp_f32 v_log_f32 v_rcp_f32 v_rsq_f32 v_sqrt_f32".split(), CLOSE),
    "v_max_f32": TINY,
    "tbuffer_store_format_x": HALF,
}
ADDED = {gfx10_port.READ_NOW, "s_waitcnt_vscnt null, 0x0"}  # what translate puts in, as the disassembler writes it

New = namedtuple("New", "at text word")               # one gfx1013 instruction, its first 32 bits as word
Step = namedtuple("Step", "at text old target wait")  # the same with its PS4 partner (None for one that was added)
ONE_AT_A_TIME = threading.Lock()  # llvm's reader keeps state; the engines assemble in four threads
State = namedtuple("State", "loads stores local written vector scalar last branched")


@functools.cache
def llvm():
    places = "/usr/lib64/libLLVM.so.*", "/usr/lib/x86_64-linux-gnu/libLLVM[.-]*", "/usr/lib/llvm-*/lib/libLLVM[.-]*", "/usr/lib/libLLVM.so.*"
    found = next((f for f in map(sorted, map(glob.glob, places)) if f), None)
    if not found:
        raise SystemExit("libLLVM is missing: no gfx1013 disassembler")
    library = ctypes.CDLL(found[-1])
    for part in ("TargetInfo", "TargetMC", "Disassembler"):
        getattr(library, f"LLVMInitializeAMDGPU{part}")()
    library.LLVMCreateDisasmCPUFeatures.restype = ctypes.c_void_p
    library.LLVMDisasmInstruction.restype = ctypes.c_size_t
    library.LLVMDisasmInstruction.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_uint64, ctypes.c_uint64,
                                              ctypes.c_char_p, ctypes.c_size_t]
    reader = library.LLVMCreateDisasmCPUFeatures(b"amdgcn--", b"gfx1013", b"+wavefrontsize64", None, 0, None, None)
    return library, reader


def disassemble(code, tool):
    library, reader = tool
    out, at, text = [], 0, ctypes.create_string_buffer(400)
    while at < len(code):
        with ONE_AT_A_TIME:
            size = library.LLVMDisasmInstruction(reader, code[at:at + 20], len(code[at:at + 20]), at, text, len(text))
        if not size:
            raise ValueError(f"byte {at:#x} is not a gfx1013 instruction: {code[at:at + 8].hex()}")
        out.append(New(at, re.sub(r"^(\w+?)_e(?:32|64)\b", r"\1", " ".join(text.value.decode().split())),
                       int.from_bytes(code[at:at + 4], "little")))
        at += size
    return out


def old_wait(bits):
    """(vector memory, local memory and constants): how many may still be on their way. The largest field: any number."""
    return tuple(NEVER if n == top else n for n, top in ((bits & 15, 15), (bits >> 8 & 15, 15)))


def new_wait(text):
    counts = dict(re.findall(r"(\w+)\((\d+)\)", text))
    return tuple(int(counts.get(name, NEVER)) for name in ("vmcnt", "lgkmcnt"))


def expected(inst):
    """The gfx1013 text that means the same as this PS4 instruction."""
    text = re.sub(r"^(\w+?)_e(?:32|64)\b", r"\1", gcn_decode.text(inst))
    name = inst.name
    if name in gfx10_port.RENAMED:
        text = text.replace(name, gfx10_port.RENAMED[name], 1)
    if inst.kind == "DS":
        text = re.sub(r" offset[01]?:0\b", "", text)
    if inst.kind == "MTBUF":
        text = re.sub(r"dfmt:(\d+), nfmt:(\d+), (\S+)", lambda m: f"{m[3]} format:[{gfx10_port.FORMATS[m[1], m[2]]}]", text)
    if inst.kind in ("MUBUF", "MTBUF") and "load" in name and inst.f["glc"]:
        text += " dlc"
    if inst.kind == "SMRD" and (inst.f["imm"] or inst.f["offset"] == gcn_decode.LITERAL):
        offset = inst.f["offset"] if inst.f["imm"] else inst.literal  # dwords there, bytes here; 0 is written as null
        text = f"{text.rsplit(' ', 1)[0]} {f'{offset * 4:#x}' if offset else 'null'}"
    return text


def pair(old, new):
    """The PS4 instructions beside their gfx1013 partners, as steps, and what does not match."""
    steps, wrong, place, where = [], [], {}, 0
    for n, item in enumerate(new):
        after_branch = n and "branch" in new[n - 1].text
        if item.text in ADDED or (item.text == "s_nop 0" and after_branch):  # the nop: the assembler's, for Offset3fBug
            steps.append(Step(item.at, item.text, None, None, None))
            continue
        if where == len(old):
            wrong.append(f"byte {item.at:#x}: {item.text}: the PS4 code has ended")
            break
        inst, where = old[where], where + 1
        # A branch may also land on the waits that were put before its target.
        first = len(steps)
        while first and steps[first - 1].old is None:
            first -= 1
        place[inst.at] = {s.at for s in steps[first:]} | {item.at}
        target = wait = None
        if inst.name not in PAIRS:
            wrong.append(f"{inst}: no rule in PAIRS")
        elif "branch" in inst.name:
            target = item.at + 4 + 4 * gcn_decode.signed16(item.word & 0xFFFF)
            if item.text.split()[0] != inst.name:
                wrong.append(f"{inst} became {item.text}")
            if item.word & 0xFFFF == 0x3F:
                wrong.append(f"byte {item.at:#x}: {item.text}: a branch over 63 words goes wrong on gfx10.1 (Offset3fBug)")
        elif inst.name == "s_waitcnt":
            was, wait = old_wait(inst.f["imm"]), new_wait(item.text)
            if not item.text.startswith("s_waitcnt ") or wait != (was[0], 0 if was[1] < NEVER else NEVER):
                wrong.append(f"{inst} (waits for {was}) became {item.text}")
        else:
            text = item.text
            if inst.name == "ds_swizzle_b32":  # the disassembler names the pattern; the number is in the same bits
                text = re.sub(r"offset:(swizzle\(.*?\)|\S+)", f"offset:{item.word & 0xFFFF}", text)
            if text != expected(inst):
                wrong.append(f"{inst} became {item.text}, not {expected(inst)}")
        steps.append(Step(item.at, item.text, inst, target, wait))
    if where < len(old):
        wrong.append(f"{old[where]}: the gfx1013 code has ended")
    for step in steps:
        if step.target is not None and step.target not in place.get(step.old.target, ()):
            wrong.append(f"byte {step.at:#x}: {step.text} goes to another place than on the PS4")
    return steps, wrong


def scan(steps):
    """Missing waits and gfx10.1 hazards on any path. loads: the registers each vector load still on its way will write,
    oldest first. local: the same for local memory and constants, in no order. stores, written: may a store to other or to
    local memory be on its way. vector and scalar: scalar registers that memory and constant loads may not have read yet. last, branched: the last memory kind,
    and whether a branch came after it."""
    index = {s.at: i for i, s in enumerate(steps)}
    wrong, seen = {}, set()
    todo = [(0, State((), False, frozenset(), False, frozenset(), frozenset(), None, False))]
    while todo:
        i, now = todo.pop()
        while (i, now) not in seen:
            seen.add((i, now))
            step = steps[i]
            inst = step.old

            def report(text):
                wrong[step.at, text] = f"byte {step.at:#x}: {step.text}: {text}"

            if inst is None:
                if step.text == gfx10_port.READ_NOW:
                    now = now._replace(vector=frozenset())
                elif step.text.startswith("s_waitcnt_vscnt"):
                    now = now._replace(stores=False, last=None, branched=False)
                i += 1
                continue
            sr, sw, vr, vw = gcn_decode.uses(inst)
            touched = {("s", r) for r in sr | sw} | {("v", r) for r in vr | vw}
            if inst.kind == "DS":  # local memory answers in order: a second load into the same register is safe
                touched -= {("v", r) for r in vw - vr}
            if touched & now.local or any(touched & load for load in now.loads):
                report("uses a register whose load has not been waited for")
                # Told once: these loads are forgotten, or a loop would add them again without end.
                now = now._replace(loads=tuple(load for load in now.loads if not touched & load), local=now.local - touched)
            if inst.name == "s_barrier" and now.written:  # other stores may be on their way: so they are on the PS4
                report("a store to local memory before it has not been waited for")
            memory = inst.kind if inst.kind == "DS" else "buffer" if inst.kind in ("MUBUF", "MTBUF") else None
            if memory:
                if now.last not in (None, memory) and now.branched:
                    report("local and other memory with only a branch between (LdsBranchVmemWARHazard)")
                now = now._replace(last=memory, branched=False, vector=now.vector | (sr - {gcn_decode.M0}))
                if memory == "DS":
                    now = now._replace(local=now.local | {("v", r) for r in vw}, written=now.written or not vw)
                elif vw:
                    now = now._replace(loads=(*now.loads, frozenset(("v", r) for r in vw)))
                else:
                    now = now._replace(stores=True)
            elif inst.kind.startswith("V"):
                if sw & now.scalar:
                    report("writes a scalar register that a constant load may not have read (SMEMtoVectorWriteHazard)")
                now = now._replace(vector=frozenset())
            elif step.wait:
                vector, constants = step.wait
                if vector < NEVER:
                    now = now._replace(loads=now.loads[len(now.loads) - vector:] if len(now.loads) > vector else now.loads)
                if vector == 0 and now.stores and not steps[i + 1].text.startswith("s_waitcnt_vscnt"):
                    report("waited for the stores too on the PS4")
                if constants == 0:
                    now = now._replace(local=frozenset(), written=False, scalar=frozenset())
            elif inst.kind != "SOPP":
                if sw & now.vector:
                    report("overwrites a scalar register that memory may not have read (VMEMtoScalarWriteHazard)")
                if inst.kind == "SMRD":
                    now = now._replace(local=now.local | {("s", r) for r in sw}, scalar=now.scalar | sr)
                else:
                    now = now._replace(scalar=frozenset())
            if inst.name == "s_endpgm":
                break
            if step.target is not None:
                now = now._replace(branched=True)
                if step.target not in index:
                    break  # pair has reported it
                todo.append((index[step.target], now))
                if inst.name == "s_branch":
                    break
            i += 1
    return list(wrong.values())


def check(old_code, new_code, tool):
    """What is wrong, and the PS4 instructions."""
    old = gcn_decode.decode(old_code)
    steps, wrong = pair(old, disassemble(new_code, tool))
    return wrong or scan(steps), old


def assemble(jobs):
    """Machine code, or the assembler's errors, for each (chip, text, symbols), in one run of the container."""
    with tempfile.TemporaryDirectory() as folder:
        for i, (chip, text, symbols) in enumerate(jobs):
            Path(folder, f"{i}.s").write_text(text)
            Path(folder, f"{i}.options").write_text(" ".join(
                [f"-mcpu={chip}", *(["-mwavefrontsize64"] if chip == "gfx1013" else []),
                 *(f"-Wa,-defsym,{k}={v}" for k, v in symbols.items())]))
        subprocess.run(
            ["podman", "run", "--rm", "--network", "none", "--security-opt", "label=disable", "-v", f"{folder}:/work",
             "-w", "/work", beaklab.IMAGE, "sh", "-c",
             "seq 0 $1 | xargs -P 8 -I N sh -c 'clang --target=amdgcn $(cat N.options) -c -x assembler N.s -o N.o 2>N.errors'"
             " || true", "sh", str(len(jobs) - 1)], check=True)
        return [beaklab.text_section(Path(folder, f"{i}.o").read_bytes()) if Path(folder, f"{i}.o").exists()
                else Path(folder, f"{i}.errors").read_text() for i in range(len(jobs))]


def fewest_waits(source, symbols):
    """The gfx1013 code of a PS4 shader and what is wrong with it. Of the waits that gfx10_port.guard puts in only those
    stay without which check finds a hazard: guard reads the text before it is expanded, and puts many into the hot loops."""
    lines = gfx10_port.translate(source).split("\n")
    waits = [i for i, line in enumerate(lines) if line.strip() == gfx10_port.READ_NOW]

    def without(*drops):
        made = assemble([("gfx704", source, symbols), *(
            ("gfx1013", "\n".join(line for i, line in enumerate(lines) if i not in drop), symbols) for drop in drops)])
        if errors := [m for m in made if isinstance(m, str)]:
            raise ValueError(errors[0])
        return [(code, check(made[0], code, llvm())[0]) for code in made[1:]]

    full, none = without((), waits)
    if full[1] or not none[1]:
        return full if full[1] else none
    needless = [i for i, (_, wrong) in zip(waits, without(*((i,) for i in waits))) if not wrong]
    last, = without(needless)
    return full if last[1] else last


