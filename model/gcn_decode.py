"""Read GCN 1.1 (Sea Islands, gfx704) machine code: the fields, the registers and the text of each instruction.

Source: AMD, "Sea Islands Series Instruction Set Architecture", revision 1.3, December 2013: chapter 13 for the
encodings and opcode numbers, chapter 12 for the operands.
"""
import struct
from dataclasses import dataclass, field

VCC, M0, EXEC, SCC, LITERAL = 106, 124, 126, 253, 255


def numbered(first, names):
    return {first + i: name for i, name in enumerate(names.split()) if name != "-"}


def pairs(first, names):
    """Opcodes that come as a 32-bit and a 64-bit one."""
    return {first + 2 * i + wide: name + size for i, name in enumerate(names.split())
            for wide, size in enumerate(("_b32", "_b64"))}


SOP2 = {**numbered(0, "s_add_u32 s_sub_u32 s_add_i32 s_sub_i32 s_addc_u32 s_subb_u32 s_min_i32 s_min_u32 s_max_i32 "
                      "s_max_u32"),
        **pairs(10, "s_cselect"), **pairs(14, "s_and s_or s_xor s_andn2 s_orn2 s_nand s_nor s_xnor s_lshl s_lshr"),
        **numbered(34, "s_ashr_i32 s_ashr_i64 s_bfm_b32 s_bfm_b64 s_mul_i32 s_bfe_u32 s_bfe_i32 s_bfe_u64 s_bfe_i64 "
                       "- s_absdiff_i32")}
SOPK = numbered(0, "s_movk_i32 - s_cmovk_i32 s_cmpk_eq_i32 s_cmpk_lg_i32 s_cmpk_gt_i32 s_cmpk_ge_i32 s_cmpk_lt_i32 "
                   "s_cmpk_le_i32 s_cmpk_eq_u32 s_cmpk_lg_u32 s_cmpk_gt_u32 s_cmpk_ge_u32 s_cmpk_lt_u32 s_cmpk_le_u32 "
                   "s_addk_i32 s_mulk_i32")
SOP1 = {**pairs(3, "s_mov s_cmov s_not s_wqm s_brev"),
        **numbered(13, "s_bcnt0_i32_b32 s_bcnt0_i32_b64 s_bcnt1_i32_b32 s_bcnt1_i32_b64 s_ff0_i32_b32 s_ff0_i32_b64 "
                       "s_ff1_i32_b32 s_ff1_i32_b64 s_flbit_i32_b32 s_flbit_i32_b64 s_flbit_i32 s_flbit_i32_i64 "
                       "s_sext_i32_i8 s_sext_i32_i16 s_bitset0_b32 s_bitset0_b64 s_bitset1_b32 s_bitset1_b64 "
                       "s_getpc_b64 s_setpc_b64 s_swappc_b64 - - s_and_saveexec_b64 s_or_saveexec_b64 "
                       "s_xor_saveexec_b64 s_andn2_saveexec_b64 s_orn2_saveexec_b64 s_nand_saveexec_b64 "
                       "s_nor_saveexec_b64 s_xnor_saveexec_b64 s_quadmask_b32 s_quadmask_b64 s_movrels_b32 "
                       "s_movrels_b64 s_movreld_b32 s_movreld_b64 - - s_abs_i32")}
SOPC = numbered(0, " ".join(f"s_cmp_{how}_{kind}" for kind in ("i32", "u32") for how in "eq lg gt ge lt le".split())
                + " s_bitcmp0_b32 s_bitcmp1_b32 s_bitcmp0_b64 s_bitcmp1_b64")
SOPP = {**numbered(0, "s_nop s_endpgm s_branch - s_cbranch_scc0 s_cbranch_scc1 s_cbranch_vccz s_cbranch_vccnz "
                      "s_cbranch_execz s_cbranch_execnz s_barrier - s_waitcnt"), 22: "s_ttracedata"}
SMRD = {**{i: f"s_load_dword{n}" for i, n in enumerate(("", "x2", "x4", "x8", "x16"))},
        **{8 + i: f"s_buffer_load_dword{n}" for i, n in enumerate(("", "x2", "x4", "x8", "x16"))},
        30: "s_memtime", 31: "s_dcache_inv"}
VOP2 = numbered(0, "v_cndmask_b32 v_readlane_b32 v_writelane_b32 v_add_f32 v_sub_f32 v_subrev_f32 v_mac_legacy_f32 "
                   "v_mul_legacy_f32 v_mul_f32 v_mul_i32_i24 v_mul_hi_i32_i24 v_mul_u32_u24 v_mul_hi_u32_u24 "
                   "v_min_legacy_f32 v_max_legacy_f32 v_min_f32 v_max_f32 v_min_i32 v_max_i32 v_min_u32 v_max_u32 "
                   "v_lshr_b32 v_lshrrev_b32 v_ashr_i32 v_ashrrev_i32 v_lshl_b32 v_lshlrev_b32 v_and_b32 v_or_b32 "
                   "v_xor_b32 v_bfm_b32 v_mac_f32 v_madmk_f32 v_madak_f32 v_bcnt_u32_b32 v_mbcnt_lo_u32_b32 "
                   "v_mbcnt_hi_u32_b32 v_add_i32 v_sub_i32 v_subrev_i32 v_addc_u32 v_subb_u32 v_subbrev_u32 "
                   "v_ldexp_f32 v_cvt_pkaccum_u8_f32 v_cvt_pknorm_i16_f32 v_cvt_pknorm_u16_f32 v_cvt_pkrtz_f16_f32 "
                   "v_cvt_pk_u16_u32 v_cvt_pk_i16_i32")
VOP1 = {**numbered(0, "v_nop v_mov_b32 v_readfirstlane_b32 v_cvt_i32_f64 v_cvt_f64_i32 v_cvt_f32_i32 v_cvt_f32_u32 "
                      "v_cvt_u32_f32 v_cvt_i32_f32 - v_cvt_f16_f32 v_cvt_f32_f16 v_cvt_rpi_i32_f32 "
                      "v_cvt_flr_i32_f32 v_cvt_off_f32_i4 v_cvt_f32_f64 v_cvt_f64_f32 v_cvt_f32_ubyte0 "
                      "v_cvt_f32_ubyte1 v_cvt_f32_ubyte2 v_cvt_f32_ubyte3"),
        **numbered(32, "v_fract_f32 v_trunc_f32 v_ceil_f32 v_rndne_f32 v_floor_f32 v_exp_f32 v_log_clamp_f32 "
                       "v_log_f32 v_rcp_clamp_f32 v_rcp_legacy_f32 v_rcp_f32 v_rcp_iflag_f32 v_rsq_clamp_f32 "
                       "v_rsq_legacy_f32 v_rsq_f32"),
        51: "v_sqrt_f32", 53: "v_sin_f32", 54: "v_cos_f32",
        **numbered(55, "v_not_b32 v_bfrev_b32 v_ffbh_u32 v_ffbl_b32 v_ffbh_i32"),
        **numbered(66, "v_movreld_b32 v_movrels_b32 v_movrelsd_b32")}
VOPC = {}
for first, prefix in ((0, "v_cmp"), (16, "v_cmpx")):
    VOPC.update(numbered(first, " ".join(f"{prefix}_{how}_f32" for how in
                                         "f lt eq le gt lg ge o u nge nlg ngt nle neq nlt tru".split())))
    for kind, base in (("i32", 128), ("u32", 192)):
        VOPC.update(numbered(base + first, " ".join(f"{prefix}_{how}_{kind}" for how in "f lt eq le gt ne ge t".split())))
    VOPC[136 + first] = f"{prefix}_class_f32"
VOP3 = {**VOPC, **{256 + k: v for k, v in VOP2.items()}, **{384 + k: v for k, v in VOP1.items()},
        **numbered(320, "v_mad_legacy_f32 v_mad_f32 v_mad_i32_i24 v_mad_u32_u24 - - - - v_bfe_u32 v_bfe_i32 v_bfi_b32 "
                        "v_fma_f32 - v_lerp_u8 v_alignbit_b32 v_alignbyte_b32 v_mullit_f32 v_min3_f32 v_min3_i32 "
                        "v_min3_u32 v_max3_f32 v_max3_i32 v_max3_u32 v_med3_f32 v_med3_i32 v_med3_u32 v_sad_u8 "
                        "v_sad_hi_u8 v_sad_u16 v_sad_u32"),
        **numbered(353, "v_lshl_b64 v_lshr_b64 v_ashr_i64"),
        **numbered(361, "v_mul_lo_u32 v_mul_hi_u32 v_mul_lo_i32 v_mul_hi_i32")}
DS_ATOMICS = "add_u32 sub_u32 rsub_u32 inc_u32 dec_u32 min_i32 max_i32 min_u32 max_u32 and_b32 or_b32 xor_b32"
DS = {**{i: "ds_" + name for i, name in enumerate(DS_ATOMICS.split())},
      **{32 + i: "ds_" + name.replace("_", "_rtn_") for i, name in enumerate(DS_ATOMICS.split())},
      13: "ds_write_b32", 14: "ds_write2_b32", 15: "ds_write2st64_b32", 30: "ds_write_b8", 31: "ds_write_b16",
      **numbered(53, "ds_swizzle_b32 ds_read_b32 ds_read2_b32 ds_read2st64_b32 ds_read_i8 ds_read_u8 ds_read_i16 "
                     "ds_read_u16"),
      77: "ds_write_b64", 78: "ds_write2_b64", 79: "ds_write2st64_b64",
      118: "ds_read_b64", 119: "ds_read2_b64", 120: "ds_read2st64_b64"}
ATOMICS = "swap cmpswap add sub - smin umin smax umax and or xor inc dec"
MUBUF = {**numbered(8, "buffer_load_ubyte buffer_load_sbyte buffer_load_ushort buffer_load_sshort buffer_load_dword "
                       "buffer_load_dwordx2 buffer_load_dwordx4 buffer_load_dwordx3"),
         24: "buffer_store_byte", 26: "buffer_store_short",
         **numbered(28, "buffer_store_dword buffer_store_dwordx2 buffer_store_dwordx4 buffer_store_dwordx3"),
         **{48 + i: f"buffer_atomic_{n}" for i, n in enumerate(ATOMICS.split()) if n != "-"},
         **{80 + i: f"buffer_atomic_{n}_x2" for i, n in enumerate(ATOMICS.split()) if n != "-"}}
MTBUF = numbered(0, " ".join(f"tbuffer_{way}_format_{'xyzw'[:n]}" for way in ("load", "store") for n in (1, 2, 3, 4)))
CARRY_OUT = {"v_add_i32", "v_sub_i32", "v_subrev_i32", "v_addc_u32", "v_subb_u32", "v_subbrev_u32"}
CARRY_IN = {"v_addc_u32", "v_subb_u32", "v_subbrev_u32", "v_cndmask_b32"}
THREE = {name for code, name in VOP3.items() if 320 <= code < 353}
FLOATS = [0.5, -0.5, 1.0, -1.0, 2.0, -2.0, 4.0, -4.0]


class BadCode(ValueError):
    pass


@dataclass(slots=True)
class Inst:
    at: int                  # byte offset in the code
    size: int                # 4 or 8 bytes
    kind: str                # SOP2, VOP3, MUBUF ...
    name: str                # without _e32 and _e64
    dst: int = 0             # number of the first register written; what it is depends on the kind
    src: tuple = ()          # operand numbers as in chapter 13: 0..255 scalar and constants, 256.. vector registers
    literal: int = 0
    f: dict = field(default_factory=dict)  # the other fields

    @property
    def next(self):
        return self.at + self.size

    @property
    def target(self):
        """Where a branch goes: 12.5 SOPP, PC = PC + signext(SIMM16 * 4) + 4."""
        return self.next + 4 * signed16(self.f["imm"])

    def __str__(self):
        return text(self)


def signed16(value):
    return value - 0x10000 if value & 0x8000 else value


def decode_one(code, at):
    w, = struct.unpack_from("<I", code, at)
    w2 = struct.unpack_from("<I", code, at + 4)[0] if at + 8 <= len(code) else None

    def look(table, op, kind):
        if op not in table:
            raise BadCode(f"unknown {kind} opcode {op} at byte {at:#x} ({w:#010x})")
        return table[op]

    def made(size, kind, name, dst=0, src=(), **fields):
        extra = size == 4 and (LITERAL in src or name in ("v_madmk_f32", "v_madak_f32")
                               or kind == "SMRD" and not fields["imm"] and fields["offset"] == LITERAL)
        if (extra or size == 8) and w2 is None:
            raise BadCode(f"the code ends inside the instruction at byte {at:#x}")
        return Inst(at, 8 if extra else size, kind, name, dst, tuple(src), w2 if extra else 0, fields)

    if w >> 23 == 0b101111111:
        return made(4, "SOPP", look(SOPP, w >> 16 & 127, "SOPP"), imm=w & 0xFFFF)
    if w >> 23 == 0b101111110:
        return made(4, "SOPC", look(SOPC, w >> 16 & 127, "SOPC"), src=(w & 255, w >> 8 & 255))
    if w >> 23 == 0b101111101:
        return made(4, "SOP1", look(SOP1, w >> 8 & 255, "SOP1"), w >> 16 & 127, (w & 255,))
    if w >> 28 == 0b1011:
        return made(4, "SOPK", look(SOPK, w >> 23 & 31, "SOPK"), w >> 16 & 127, imm=w & 0xFFFF)
    if w >> 30 == 0b10:
        return made(4, "SOP2", look(SOP2, w >> 23 & 127, "SOP2"), w >> 16 & 127, (w & 255, w >> 8 & 255))
    if w >> 27 == 0b11000:
        return made(4, "SMRD", look(SMRD, w >> 22 & 31, "SMRD"), w >> 15 & 127,
                    base=(w >> 9 & 63) * 2, imm=w >> 8 & 1, offset=w & 255)
    if w >> 25 == 0b0111111:
        return made(4, "VOP1", look(VOP1, w >> 9 & 255, "VOP1"), w >> 17 & 255, (w & 511,))
    if w >> 25 == 0b0111110:
        return made(4, "VOPC", look(VOPC, w >> 17 & 255, "VOPC"), VCC, (w & 511, 256 + (w >> 9 & 255)))
    if w >> 31 == 0:
        name = look(VOP2, w >> 25 & 63, "VOP2")
        lane = name in ("v_readlane_b32", "v_writelane_b32")
        return made(4, "VOP2", name, w >> 17 & 255, (w & 511, (w >> 9 & 255) + (0 if lane else 256)))
    if w >> 26 == 0b110100:
        op = w >> 17 & 511
        name = look(VOP3, op, "VOP3")
        if w2 is None:
            raise BadCode(f"the code ends inside the instruction at byte {at:#x}")
        src = (w2 & 511, w2 >> 9 & 511, w2 >> 18 & 511)
        carry = name in CARRY_OUT
        count = 3 if op >= 320 and op < 353 or name in CARRY_IN else 1 if op >= 384 else 2
        if LITERAL in src[:count]:
            raise BadCode(f"{name} at byte {at:#x} asks for a literal, which VOP3 cannot have")
        return made(8, "VOP3", name, w & 255, src[:count], sdst=w >> 8 & 127 if carry else None,
                    abs=0 if carry else w >> 8 & 7, clamp=0 if carry else w >> 11 & 1,
                    omod=w2 >> 27 & 3, neg=w2 >> 29, compare=op < 256)
    if w >> 26 == 0b110110:
        return made(8, "DS", look(DS, w >> 18 & 255, "DS"), (w2 or 0) >> 24, offset0=w & 255, offset1=w >> 8 & 255,
                    offset=w & 0xFFFF, gds=w >> 17 & 1, addr=(w2 or 0) & 255, data0=(w2 or 0) >> 8 & 255,
                    data1=(w2 or 0) >> 16 & 255)
    if w >> 26 in (0b111000, 0b111010):
        typed = w >> 26 == 0b111010
        name = look(MTBUF, w >> 16 & 7, "MTBUF") if typed else look(MUBUF, w >> 18 & 127, "MUBUF")
        more = {"dfmt": w >> 19 & 15, "nfmt": w >> 23 & 7} if typed else {"lds": w >> 16 & 1}
        w2 = w2 or 0
        return made(8, "MTBUF" if typed else "MUBUF", name, w2 >> 8 & 255, offset=w & 0xFFF, offen=w >> 12 & 1,
                    idxen=w >> 13 & 1, glc=w >> 14 & 1, addr64=w >> 15 & 1, vaddr=w2 & 255, base=(w2 >> 16 & 31) * 4,
                    slc=w2 >> 22 & 1, tfe=w2 >> 23 & 1, soffset=w2 >> 24, **more)
    raise BadCode(f"no encoding of chapter 13 fits {w:#010x} at byte {at:#x}")


def decode(code):
    """The instructions up to the last one that can be reached: after s_endpgm or s_branch only branch targets count."""
    out, at, furthest = [], 0, 0
    while True:
        # beaklab.assemble puts 64 s_nop behind the code; whoever gets there has left the shader.
        if at + 4 > len(code) or code[at:at + 256] == b"\0\0\x80\xbf" * 64:
            raise BadCode("the code ends without s_endpgm")
        inst = decode_one(code, at)
        out.append(inst)
        at = inst.next
        if inst.kind == "SOPP" and "branch" in inst.name:
            if not 0 <= inst.target < len(code):
                raise BadCode(f"{inst} at byte {inst.at:#x} jumps out of the code")
            furthest = max(furthest, inst.target)
        if inst.name in ("s_endpgm", "s_branch") and at > furthest:
            break
    starts = {inst.at for inst in out}
    for inst in out:
        if inst.kind == "SOPP" and "branch" in inst.name and inst.target not in starts:
            raise BadCode(f"{inst} at byte {inst.at:#x} jumps into the middle of an instruction")
    return out


# How many registers a memory instruction moves, and which registers each instruction reads and writes.

def dwords(inst):
    """32-bit registers of data in a memory instruction."""
    name = inst.name
    if inst.kind == "MTBUF":
        return len(name.rsplit("_", 1)[1])
    if name.startswith("buffer_atomic"):
        return (2 if name.endswith("x2") else 1) * (2 if "cmpswap" in name else 1)
    tail = name.rsplit("x", 1)[1] if "dwordx" in name else "1"
    return int(tail)


def scalar_sizes(inst):
    """Registers of the result and of each source of a scalar instruction."""
    name = inst.name
    wide = 2 if name.endswith(("64",)) else 1
    if name.startswith(("s_bcnt", "s_ff", "s_flbit")):
        return 1, (wide,)
    if name.startswith(("s_lshl", "s_lshr", "s_ashr", "s_bfe")):
        return wide, (wide, 1)
    if name.startswith(("s_bfm", "s_bitset")):
        return wide, (1, 1)[:len(inst.src)]
    if name.startswith("s_bitcmp"):
        return 0, (wide, 1)
    if name.startswith("s_cmp"):
        return 0, (1, 1)[:len(inst.src)]
    if name == "s_getpc_b64":
        return 2, ()
    if name == "s_setpc_b64":
        return 0, (2,)
    return wide, (wide,) * len(inst.src)


SCC_READ = ("s_addc", "s_subb", "s_cselect", "s_cmov", "s_cbranch_scc")
SCC_KEPT = ("s_mov", "s_cmov", "s_mul", "s_bfm", "s_cselect", "s_brev", "s_ff", "s_flbit", "s_sext", "s_getpc", "s_setpc",
            "s_swappc", "s_bitset")


def uses(inst):
    """(scalar registers read, scalar written, vector read, vector written) as sets; VCC, M0, EXEC and SCC count as
    scalar registers by their operand number."""
    sr, sw, vr, vw = set(), set(), set(), set()
    name, f = inst.name, inst.f

    def read(code, count=1):
        for c in range(code, code + count):
            if c >= 256:
                vr.add(c - 256)
            elif c < 128:
                sr.add(c)
            elif c == 251:
                sr.update((VCC, VCC + 1))
            elif c == 252:
                sr.update((EXEC, EXEC + 1))
            elif c == SCC:
                sr.add(SCC)

    if inst.kind in ("SOP1", "SOP2", "SOPC"):
        result, sources = scalar_sizes(inst)
        for code, count in zip(inst.src, sources):
            read(code, count)
        sw.update(range(inst.dst, inst.dst + result))
        if "saveexec" in name:
            read(EXEC, 2)
            sw.update((EXEC, EXEC + 1))
    elif inst.kind == "SOPK":
        (sr if name.startswith("s_cmpk") else sw).add(inst.dst)
        if name in ("s_addk_i32", "s_mulk_i32"):
            sr.add(inst.dst)
    elif inst.kind == "SMRD":
        if "load" in name:
            sr.update(range(f["base"], f["base"] + (4 if "buffer" in name else 2)))
            if not f["imm"] and f["offset"] != LITERAL:
                sr.add(f["offset"])
        sw.update(range(inst.dst, inst.dst + (dwords(inst) if "load" in name else 2 * (name == "s_memtime"))))
    elif inst.kind == "SOPP":
        if "vcc" in name:
            sr.update((VCC, VCC + 1))
        elif "exec" in name:
            sr.update((EXEC, EXEC + 1))
    elif inst.kind in ("VOP1", "VOP2", "VOPC", "VOP3"):
        masks = name in CARRY_IN
        for i, code in enumerate(inst.src):
            read(code, 2 if masks and i == 2 or name.endswith("64") and i == 0 else 1)
        if masks and inst.kind == "VOP2":
            sr.update((VCC, VCC + 1))
        if name.startswith("v_mac_"):
            vr.add(inst.dst)
        if name == "v_writelane_b32":
            vr.add(inst.dst)
        if name in ("v_readlane_b32", "v_readfirstlane_b32"):
            sw.add(inst.dst)
        elif name.startswith("v_cmp"):
            sw.update((inst.dst, inst.dst + 1))
            if name.startswith("v_cmpx"):
                sw.update((EXEC, EXEC + 1))
        elif name != "v_nop":
            vw.update(range(inst.dst, inst.dst + (2 if name.endswith("64") else 1)))
        if name in CARRY_OUT:
            first = VCC if inst.kind == "VOP2" else f["sdst"]
            sw.update((first, first + 1))
        if name not in ("v_readlane_b32", "v_writelane_b32"):
            sr.update((EXEC, EXEC + 1))
    elif inst.kind == "DS":
        sr.update((EXEC, EXEC + 1))
        wide = 2 if name.endswith("64") else 1
        vr.add(f["addr"])
        if name == "ds_swizzle_b32":
            vw.add(inst.dst)
        else:
            sr.add(M0)
            if "read" in name:
                vw.update(range(inst.dst, inst.dst + wide * (2 if "read2" in name else 1)))
            else:
                vr.update(range(f["data0"], f["data0"] + wide))
                if "write2" in name:
                    vr.update(range(f["data1"], f["data1"] + wide))
                if "_rtn_" in name:
                    vw.add(inst.dst)
    else:
        sr.update((EXEC, EXEC + 1), range(f["base"], f["base"] + 4))
        read(f["soffset"])
        vr.update(range(f["vaddr"], f["vaddr"] + (2 if f["addr64"] else f["offen"] + f["idxen"])))
        data = range(inst.dst, inst.dst + dwords(inst))
        if "load" in name:
            vw.update(data)
        else:
            vr.update(data)
            if "atomic" in name and f["glc"]:
                vw.update(data[:len(data) // 2] if "cmpswap" in name else data)
    if name.startswith(SCC_READ):
        sr.add(SCC)
    if inst.kind == "SOPC" or name.startswith("s_cmpk") or name == "s_addk_i32" or (
            inst.kind in ("SOP1", "SOP2") and not name.startswith(SCC_KEPT)):
        sw.add(SCC)
    return sr, sw, vr, vw


# Text

def register(code, count=1):
    names = {VCC: ("vcc_lo", "vcc"), VCC + 1: ("vcc_hi",), M0: ("m0",), EXEC: ("exec_lo", "exec"), EXEC + 1: ("exec_hi",),
             251: ("src_vccz",) * 2, 252: ("src_execz",) * 2, SCC: ("src_scc",) * 2, 254: ("src_lds_direct",)}
    if code in names:
        return names[code][min(count, len(names[code])) - 1]
    letter, code = ("v", code - 256) if code >= 256 else ("s", code)
    return f"{letter}{code}" if count == 1 else f"{letter}[{code}:{code + count - 1}]"


def operand(inst, code, count=1):
    if code == LITERAL:
        return f"{inst.literal:#x}"
    if 128 <= code <= 192:
        return str(code - 128)
    if 193 <= code <= 208:
        return str(192 - code)
    if 240 <= code <= 247:
        return str(FLOATS[code - 240])
    return register(code, count)


def text(inst):
    name, f, dst = inst.name, inst.f, inst.dst
    if inst.kind in ("SOP1", "SOP2", "SOPC"):
        result, sizes = scalar_sizes(inst)
        parts = ([register(dst, result)] if result else []) + [operand(inst, c, n) for c, n in zip(inst.src, sizes)]
        return f"{name} {', '.join(parts)}"
    if inst.kind == "SOPK":
        return f"{name} {register(dst)}, {f['imm']:#x}"
    if inst.kind == "SOPP":
        return name if name in ("s_endpgm", "s_barrier", "s_ttracedata") else f"{name} {signed16(f['imm']) if 'branch' in name else f['imm']}"
    if inst.kind == "SMRD":
        if "load" not in name:
            return f"{name} {register(dst, 2)}" if name == "s_memtime" else name
        offset = f"{f['offset']:#x}" if f["imm"] else f"{inst.literal:#x}" if f["offset"] == LITERAL else register(f["offset"])
        return f"{name} {register(dst, dwords(inst))}, {register(f['base'], 4 if 'buffer' in name else 2)}, {offset}"
    if inst.kind in ("VOP1", "VOP2", "VOPC", "VOP3"):
        if name == "v_nop":
            return name
        long = inst.kind == "VOP3"
        parts = []
        if name in ("v_readlane_b32", "v_readfirstlane_b32"):
            parts.append(register(dst))
        elif name.startswith("v_cmp"):
            parts.append(register(dst, 2))
        elif name != "v_nop":
            parts.append(register(256 + dst, 2 if name.endswith("64") else 1))
        if name in CARRY_OUT:
            parts.append(register(f["sdst"] if long else VCC, 2))
        for i, code in enumerate(inst.src):
            s = operand(inst, code, 2 if name in CARRY_IN and i == 2 or name.endswith("64") and i == 0 else 1)
            if long and f["abs"] >> i & 1:
                s = f"|{s}|"
            if long and f["neg"] >> i & 1:
                s = f"-{s}"
            parts.append(s)
        if name == "v_madmk_f32":
            parts.insert(2, f"{inst.literal:#x}")
        elif name == "v_madak_f32":
            parts.append(f"{inst.literal:#x}")
        elif not long and name in CARRY_IN:
            parts.append("vcc")
        only = long and name not in THREE and VOP3_ONLY.get(name) is None
        end = ("_e64" if only else "") if long else "_e32"
        tail = (" clamp" if f["clamp"] else "") + ("", " mul:2", " mul:4", " div:2")[f["omod"]] if long else ""
        return f"{name}{end} {', '.join(parts)}{tail}".rstrip()
    if inst.kind == "DS":
        wide = 2 if name.endswith("64") else 1
        two = "read2" in name or "write2" in name
        parts = []
        if "read" in name or "_rtn_" in name or "swizzle" in name:
            parts.append(register(256 + dst, wide * (1 + two)))
        parts.append(register(256 + f["addr"]))
        if "read" not in name and "swizzle" not in name:
            parts.append(register(256 + f["data0"], wide))
            if two:
                parts.append(register(256 + f["data1"], wide))
        offsets = f" offset0:{f['offset0']} offset1:{f['offset1']}" if two else f" offset:{f['offset']}"
        return f"{name} {', '.join(parts)}{offsets}{' gds' if f['gds'] else ''}"
    address = f["offen"] + f["idxen"] + 2 * f["addr64"]
    parts = [register(256 + dst, dwords(inst)), register(256 + f["vaddr"], address) if address else "off",
             register(f["base"], 4)]
    if inst.kind == "MTBUF":
        parts += [f"dfmt:{f['dfmt']}", f"nfmt:{f['nfmt']}"]
    parts.append(operand(inst, f["soffset"]))
    flags = "".join(f" {flag}" for flag in ("idxen", "offen", "addr64") if f[flag])
    flags += f" offset:{f['offset']}" if f["offset"] else ""
    flags += "".join(f" {flag}" for flag in ("glc", "slc", "tfe", "lds") if f.get(flag))
    return f"{name} {', '.join(parts)}{flags}"


VOP3_ONLY = {name: code for code, name in VOP3.items() if 320 <= code < 384}
