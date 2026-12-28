"""Jobs for the graphics chip: packets, registers, buffer descriptors, and shaders as code. For the tools of this folder.

Written for GCN 1.1 (gfx704, the PS4's chip); ps5lab.py changes it in place for the PS5's (gfx1013). Shaders are GCN
assembly in model/shaders. Packets and registers: AMD's Southern Islands programming guide and Sea Islands 3D register
reference, compared with OpenGNM and shadPS4.
"""
import os
import re
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SHADERS = ROOT / "model/shaders"
IMAGE = os.environ.get("PS5_IMAGE", "ps5-homebrew:clang-18")   # as in scripts/kit.sh
MODELS = Path(os.environ.get("MODELS", ROOT / "build/models"))
WRITE, READ, SUBMIT, LOAD = 1, 2, 3, 5
CACHED, GPU = 0, 1
MB = 1 << 20

# The start of the cached pool: label, two GPU times, then commands, then shader code.
LABEL, TIME_START, TIME_END, COMMANDS, CODE, DATA = 0, 8, 16, 0x1000, 0x10000, 0x100000


class Lab:
    """Builds jobs. send, receive, base and size come from the class in use: bonsai_bundle.Recorder."""

    @staticmethod
    def request(command, pool=0, offset=0, size=0, timeout_ms=0, data=b""):
        return struct.pack("<IIIIQQ", 0x4B414542, command, pool, timeout_ms, offset, size) + data

    def call(self, *args, **more):
        return self.calls([self.request(*args, **more)])[0]

    def calls(self, requests):
        """Several requests, in order."""
        self.send(requests)
        return [self.receive() for _ in requests]

    def write(self, pool, offset, data):
        self.call(WRITE, pool, offset, len(data), data=data)

    def read(self, pool, offset, size):
        return self.call(READ, pool, offset, size)[1]

    def submit(self, words, timeout_ms=3000):
        """Run a command buffer and return the seconds the CPU waited for it."""
        data = struct.pack(f"<{len(words)}I", *words)
        assert len(data) <= CODE - COMMANDS
        self.write(CACHED, COMMANDS, data)
        return self.call(SUBMIT, CACHED, COMMANDS, len(data), timeout_ms)[0] / self.cpu_hz

    def buffer(self, pool, offset, size):
        """A buffer descriptor (V#): raw 32-bit data, no stride."""
        address = self.base[pool] + offset
        return [address & 0xFFFFFFFF, address >> 32, size, 0x24FAC]

    def everything(self):
        """A descriptor for all GPU memory, for shaders that take byte offsets."""
        return self.buffer(GPU, 0, 0xFFFFFFFF)

    def dispatch(self, code, groups, user, vgprs=24, sgprs=16, threads=64, local_bytes=0, timeout_ms=3000, then=()):
        """Run a shader, then again for each user data in `then`, each after the one before it is done.

        Returns (GPU ticks, CPU seconds)."""
        if threads < 1:
            raise ValueError(f"{threads} threads a group")
        if any(len(more) != len(user) for more in then):
            raise ValueError("the jobs in `then` need as many user words as the first: the count is set once")
        across, down = groups if isinstance(groups, tuple) else (groups, 1)
        run = packet(0x15, [across, down, 1, 1 | 1 << 2], compute=True)
        words = (
            set_registers(0xB858, [0xFFFFFFFF, 0xFFFFFFFF])  # all compute units, both halves
            + set_registers(0xB854, [0x170])                 # wave limit, the driver's own default
            + flush_caches()
            + set_registers(0xB830, [(self.base[CACHED] + CODE) >> 8 & 0xFFFFFFFF, (self.base[CACHED] + CODE) >> 40])
            + set_registers(0xB848, [resource1(vgprs, sgprs), resource2(len(user), local_bytes)])
            + set_registers(0xB860, [0])
            + set_registers(0xB81C, [threads, 1, 1])
            + set_registers(0xB900, user)
            + end_of_pipe(self.base[CACHED] + TIME_START, 3)
            + run
            + sum((next_job() + set_registers(0xB900, more) + run for more in then), [])
            + end_of_pipe(self.base[CACHED] + TIME_END, 3)
            + end_of_pipe(self.base[CACHED] + LABEL, 2, 1)
        )
        self.write(CACHED, CODE, code)       # after the words: a job that is refused sends nothing
        waited = self.submit(words, timeout_ms)
        start, end = struct.unpack("<2Q", self.read(CACHED, TIME_START, 16))
        return end - start, waited


def load_file(lab, path, offset=0):
    """A model file into GPU memory, by its name."""
    path = Path(path)
    name = path.name.encode()
    done, _ = lab.call(LOAD, GPU, offset, len(name), data=name)
    if done != path.stat().st_size:
        raise RuntimeError(f"{path.name}: {done} bytes, expected {path.stat().st_size}")
    return done


def packet(opcode, body, compute=False):
    return [3 << 30 | (len(body) - 1) << 16 | opcode << 8 | compute << 1] + body


def set_registers(address, values):
    return packet(0x76, [(address - 0xB000) >> 2] + values, compute=True)


def flush_caches():
    """SURFACE_SYNC over all memory: instruction, constant, L1 and L2 caches."""
    return packet(0x43, [1 << 29 | 1 << 27 | 1 << 23 | 1 << 22, 0xFFFFFFFF, 0, 10])


def next_job():
    """Wait for the shaders before, then drop the constant and L1 caches. L2 stays: all units share it."""
    return packet(0x46, [7 | 4 << 8]) + packet(0x43, [1 << 27 | 1 << 22, 0xFFFFFFFF, 0, 10])


def flush_only():
    """Wait for the shaders before without dropping caches (dynamic loads use glc)."""
    return packet(0x46, [7 | 4 << 8])


def kcache_sync():
    """Wait for the shaders before and drop the constant cache; TCL1 stays warm for static weights."""
    return packet(0x46, [7 | 4 << 8]) + packet(0x43, [1 << 27, 0xFFFFFFFF, 0, 10])


def end_of_pipe(address, kind, value=0):
    """When earlier work is done and caches are flushed, write value (kind 2) or the GPU clock (3)."""
    event = 0x14 | 5 << 8 | 1 << 16 | 1 << 17
    return packet(0x47, [event, address & 0xFFFFFFFF, address >> 32 | kind << 29, value, 0])


def resource1(vgprs, sgprs):
    return (vgprs - 1) // 4 | (sgprs - 1) // 8 << 6 | 0xC0 << 12 | 1 << 21


def resource2(user, local_bytes=0):
    """User data count, the group numbers x and y in the next two registers, local memory in blocks of 512 bytes."""
    if not 1 <= user <= 16 or not 0 <= local_bytes <= 65536:
        raise ValueError(f"{user} user words (1 to 16) or {local_bytes} bytes of local memory (at most 65536)")
    return user << 1 | 1 << 7 | 1 << 8 | (local_bytes + 511) // 512 << 15


def text_section(elf):
    """The machine code in an object file."""
    table, = struct.unpack_from("<Q", elf, 0x28)
    entry, count, names = struct.unpack_from("<3H", elf, 0x3A)
    sections = [struct.unpack_from("<2I4Q", elf, table + i * entry) for i in range(count)]
    for name, _, _, _, offset, size in sections:
        start = sections[names][4] + name
        if elf[start:elf.index(0, start)] == b".text":
            return elf[offset:offset + size]
    raise ValueError("no .text section")


def source(name):
    """A shader's text; a line .include "x.inc" becomes that file, since the assembler only gets its input."""
    return re.sub(r'^\.include "(.+)"$', lambda m: (SHADERS / m[1]).read_text(), (SHADERS / f"{name}.s").read_text(), flags=re.M)


def assemble(name, **symbols):
    done = subprocess.run(
        ["podman", "run", "--rm", "-i", "--network", "none", IMAGE, "sh", "-c",
         "clang --target=amdgcn -mcpu=gfx704 -c -x assembler \"$@\" - -o /tmp/a.o && cat /tmp/a.o", "sh",
         *(f"-Wa,-defsym,{key}={value}" for key, value in symbols.items())],
        input=source(name).encode(), capture_output=True)
    if done.returncode:
        raise SystemExit(done.stderr.decode())
    return text_section(done.stdout) + struct.pack("<I", 0xBF800000) * 64  # the GPU fetches ahead


