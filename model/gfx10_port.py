"""Translates shaders written for GCN 2 (gfx704) to the PS5's chip (gfx1013). gfx10_check.py checks the result."""
import re


# The *_co_ forms write the carry to vcc, as the PS4 instructions did.
RENAMED = {"v_add_i32": "v_add_co_u32", "v_sub_i32": "v_sub_co_u32", "v_subrev_i32": "v_subrev_co_u32"}
FORMATS = {("2", "7"): "BUF_FMT_16_FLOAT", ("12", "7"): "BUF_FMT_16_16_16_16_FLOAT"}
CODE = r"(?:[^/\n]|/(?!/))*"  # the rest of a line up to its comment
SCALAR = r"\s*s_(?!cmp_|cbranch_|branch|waitcnt|barrier|endpgm|nop)(\w+)\s+([^,/]+)"  # an instruction that writes a register
READ_NOW = "s_waitcnt_depctr 0xffe3"  # wait until earlier memory instructions have read their registers
STORES_DONE = "s_waitcnt_vscnt null, 0"


def scalars(operand):
    """The numbers of the scalar registers an operand names; None when only the assembler can know them."""
    if re.fullmatch(r"s\d+", operand):
        return {int(operand[1:])}
    if span := re.fullmatch(r"s\[(\d+)(?::(\d+))?\]", operand):
        return set(range(int(span[1]), int(span[2] or span[1]) + 1))
    return None if "\\" in operand or operand.startswith("s[") else set()


def guard(text):
    """Put waits where gfx10.1 needs one and the PS4 did not (names as in LLVM's GCNHazardRecognizer).

    VMEMtoScalarWriteHazard: a scalar instruction can overwrite a register, or exec, that an earlier memory instruction
    has not read yet. A vector instruction between the two prevents that.
    LdsBranchVmemWARHazard: local memory, a branch, then other memory (or the reverse) needs a wait for the stores.

    This sees the text before the assembler repeats and expands it, so it waits wherever it cannot be sure."""
    memory = [re.sub(r"v\[[^\]]*\]", "", m) for m in re.findall(rf"^\s*t?buffer_\w+\s+({CODE})", text, flags=re.M)]
    read = [scalars(o) for m in memory for o in re.findall(r"(?<![\w\\])(?:s\[[^\]]*\]|s\d+|\\\w+)", m)]
    known = set().union(*(r for r in read if r))
    both = memory and re.search(r"^\s*ds_", text, flags=re.M)
    out, was_read, stored = [], True, True  # was_read, stored: no memory instruction since the last thing that waits
    for line in text.split("\n"):
        if found := re.match(SCALAR, line):
            target = found[2].strip()
            written = scalars(target)
            if not was_read and ("exec" in target or "saveexec" in found[1] or written is None or written & known
                                 or (written and None in read)):
                out.append("  " + READ_NOW)
                was_read = True
        elif re.match(r"\s*s_c?branch", line):
            if both and not stored:
                out.append("  " + STORES_DONE)
                stored = True
        elif re.match(r"\s*v_", line):
            was_read = True
        elif line.strip() == STORES_DONE:
            stored = True
        elif re.match(CODE, line)[0].strip() and not re.match(r"\s*(s_|\.set\b)", line):
            was_read = stored = False  # memory, a label, or a line the assembler expands
        out.append(line)
    return "\n".join(out)


def bytes_for_dwords(found):
    """A scalar load whose constant offset, a number or an expression, counts bytes. A register stays."""
    offset = found[2]
    if re.fullmatch(r"s\d+|s\[.*\]|m0|vcc_lo|vcc_hi", offset):
        return found[0]
    return found[1] + (str(int(offset) * 4) if offset.isdecimal() else f"({offset})*4")


def translate(text):
    """PS4 shader text as gfx10 text. guides/language-model.md has the reason for each step. What it does not see, gfx10_check
    finds: ps5lab.assemble sends no shader that has not passed it."""
    if found := re.search(rf"^{CODE}(?:;|/\*).*", text, flags=re.M):
        raise ValueError(f"only // starts a comment here: {found[0].strip()}")
    text = re.sub(r"^(\s*[\w.$\\@]+:)[ \t]*(?=[^\s/])", r"\1\n  ", text, flags=re.M)  # a label gets a line of its own
    for old, new in RENAMED.items():
        text = re.sub(rf"^(\s*){old}\b", rf"\1{new}", text, flags=re.M)
    text = re.sub(r"dfmt:(\d+), *nfmt:(\d+), *(\S+)", lambda m: f"{m[3]} format:[{FORMATS[m[1], m[2]]}]", text)
    # gfx10 has one more cache, between a unit's own and the shared one. A load that must see other units' stores passes both.
    text = re.sub(rf"^(\s*t?buffer_load_{CODE}\bglc\b)", r"\1 dlc", text, flags=re.M)
    # A constant offset counts dwords on the PS4 and bytes here.
    text = re.sub(rf"^(\s*s_(?:buffer_)?load_\w+{CODE},[ \t]*)((?:[^\s,/]|/(?!/)|[ \t]+(?![ \t]|//|$))+)", bytes_for_dwords, text, flags=re.M)
    # Scalar loads may come back in any order, so only a wait for all of them says which are there.
    text = re.sub(r"\blgkmcnt\([^0)][^)]*\)", "lgkmcnt(0)", text)
    # gfx10 counts stores apart from loads, so a wait for all memory must also wait for the stores. Only a plain number
    # above 0 is surely not such a wait.
    text = re.sub(rf"^([ \t]*)(s_waitcnt\b{CODE}\bvmcnt\((?!0*[1-9]\d*\)).*)$", rf"\1\2\n\1{STORES_DONE}", text, flags=re.M)
    return guard(text)
