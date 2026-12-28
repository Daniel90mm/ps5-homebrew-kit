"""Write the kernels of an amdhsa object file as C arrays, with the settings from the compiler's own descriptors.

Usage: kernel_table.py KERNELS.o FIRST.o KERNELS.s     (build_kernel.sh calls it; FIRST.o drops the constant cache)
"""
import re
import struct
import sys

PROVEN = 0x602C0000             # RSRC1 of every job that has run on the PS5: WGP mode, loads in order, clamp, small 32-bit floats are 0
NOP, CODE_END = 0xBF800000, 0xBF9F0000


def sections(elf):
    table, = struct.unpack_from("<Q", elf, 0x28)
    entry, count, names = struct.unpack_from("<3H", elf, 0x3A)
    heads = [struct.unpack_from("<2I4Q2I2Q", elf, table + i * entry) for i in range(count)]
    text = lambda at: elf[at:elf.index(0, at)].decode()
    return {text(heads[names][4] + h[0]): (i, elf[h[4]:h[4] + h[5]]) for i, h in enumerate(heads) if h[1] != 8}


def symbols(parts):
    names = parts[".strtab"][1]
    for name, _, _, section, value, size in struct.iter_unpack("<IBBHQQ", parts[".symtab"][1]):
        yield names[name:names.index(0, name)].decode(), section, value, size


def settings(name, descriptor):
    """(resource1, resource2, user registers) for the packets, or an error if chip.c cannot give the kernel what it wants."""
    local, private, arguments = struct.unpack_from("<3I", descriptor)
    resource3, resource1, resource2 = struct.unpack_from("<3I", descriptor, 44)
    wants, = struct.unpack_from("<H", descriptor, 56)
    wrong = []
    if private or resource2 & 1 or wants & 0x800:
        wrong.append("a stack")
    if wants & 0x7FF not in (8, 9):         # the arguments' address, alone or after the four words of a stack that is never used
        wrong.append(f"user registers {wants:#x}")
    if arguments != 8:
        wrong.append(f"{arguments} bytes of arguments, not one address")
    if resource1 & ~0x3FF != PROVEN:        # below: the counts of vector and scalar registers; gfx10 has no scalar count
        wrong.append(f"RSRC1 {resource1:#x}")
    if resource3:
        wrong.append(f"RSRC3 {resource3:#x}")
    user = resource2 >> 1 & 31
    if user != (6 if wants & 1 else 2):
        wrong.append(f"{user} user registers")
    if resource2 & ~(31 << 1 | 7 << 7 | 3 << 11):
        wrong.append(f"RSRC2 {resource2:#x}")
    if local > 32768:
        wrong.append(f"{local} bytes of local memory")
    if wrong:
        raise SystemExit(f"{name} wants " + ", ".join(wrong))
    return resource1 & ~0x3C0, resource2 | (local + 511) // 512 << 15, user


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 0 if sys.argv[1:] in (["-h"], ["--help"]) else 2
    parts, first = (sections(open(f, "rb").read()) for f in sys.argv[1:3])
    listing = open(sys.argv[3]).read()
    if ".rela.text" in parts:
        raise SystemExit("the code calls a function or reads a table outside itself")
    if "s_inst_prefetch" in listing or "s_swappc" in listing:
        raise SystemExit("s_inst_prefetch (stops chips of this kind, says LLVM) or a call")
    code, tables = parts[".text"][1], parts[".rodata"][1]
    start = first[".text"][1]
    start += struct.pack("<I", NOP) * ((64 - len(start)) // 4)      # loops stay on the lines the compiler chose
    known = {name: (value, size) for name, _, value, size in symbols(parts)}
    print("// Made by build_kernel.sh. Do not edit.")
    for name in sorted(n[:-3] for n in known if n.endswith(".kd")):
        at, size = known[name]
        place, _ = known[name + ".kd"]
        resource1, resource2, user = settings(name, tables[place:place + 64])
        whole = start + code[at:at + size] + struct.pack("<I", CODE_END) * 64
        body = listing[listing.index(f"\n{name}:"):listing.index(f".amdhsa_kernel {name}\n")]
        count = len(re.findall(r"^\t[vs]_|^\t(?:global|image|buffer|ds)_", body, re.M))
        print(f"static const unsigned char {name}_code[] __attribute__((aligned(4))) = {{" + ",".join(map(str, whole)) + "};")
        print(f'static struct Kernel {name}_kernel = {{"{name}", {name}_code, sizeof {name}_code, {resource1:#x}, {resource2:#x}, {user}, 0}};')
        print(f"{name}: {count} instructions, {(resource1 & 63) * 4 + 4} vector registers, "
              f"{resource2 >> 15 & 511} x 512 bytes of local memory", file=sys.stderr)


if __name__ == "__main__":
    sys.exit(main())
