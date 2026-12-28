"""The PS5's form of beaklab.py. Import it before any engine: it changes beaklab in place (packets, descriptors, assembler,
Lab), so beaklab's own functions and the engines then write jobs for the PS5.

barrier "release" (the one in use): RELEASE_MEM drops caches, then WAIT_REG_MEM waits for it. RELEASE_MEM cannot drop the
constant cache, so shaders that load constants do that themselves. barrier "acquire": ACQUIRE_MEM drops caches in one
packet; we know of no PS5 it has run on.

The word layout of the packets is that of apps/gpu-memory/gpu.h, which ran on a PS5.
"""
import functools
import itertools
import re
import struct
import sys
import zlib

import beaklab
import gfx10_check
import gfx10_port  # noqa: F401  the tests reach it through here
from beaklab import CACHED, COMMANDS, DATA, LABEL

if "beak_engine" in sys.modules:
    raise ImportError("import ps5lab before the engines: they keep the PS4's packets otherwise")

FENCE = 0x40                   # in the shared pool, between beaklab's two times and its commands; the engines leave it free
FIRST_CODE = beaklab.CODE
barrier = "release"
fence_at = None                # address of FENCE, set by bonsai_bundle.Recorder
fences = itertools.count(1)

SET_REGISTERS, DISPATCH, EVENT, RELEASE, ACQUIRE, WAIT = 0x76, 0x15, 0x46, 0x49, 0x58, 0x93

# GCR_CNTL of ACQUIRE_MEM on gfx10, written from memory of Mesa's sid.h (R_586_GCR_CNTL) and Linux's nvd.h, not checked
# against the files. One thing speaks for bits 8 to 15: moved up by 6 they are the cache bits of the RELEASE_MEM that
# ran on the PS5 (0x0030c000).
INSTRUCTIONS = 1 << 0          # GLI_INV, value 1: all
CONSTANTS = 1 << 7             # GLK_INV
VECTORS = 1 << 8               # GLV_INV, the cache of each compute unit (L0)
SHARED_L1 = 1 << 9             # GL1_INV, new on gfx10: one for each group of compute units, in front of L2
L2 = 1 << 14 | 1 << 15         # GL2_INV and GL2_WB

# Registers that a gfx10 job wants in another form. A list starts with 0xB854, so the registers that only the recorded
# PS5 job sets go there: first group, the other shader engines' compute units, user accumulators, third resource word.
REPLACED = {
    0xB854: [(0xB854, [0]),    # no limits: the PS4 driver's 0x170 counts the PS4's waves
             (0xB810, [0, 0, 0]), (0xB864, [0, 0]), (0xB890, [0, 0, 0, 0]), (0xB8A0, [0])],
    0xB860: [],                # scratch memory: resource2 turns it off, and the recorded job leaves the register alone
}


def packet(opcode, body, compute=False):
    """compute is the PS4's shader type bit, which the PS5's packets do not carry."""
    if not 1 <= len(body) <= 1 << 14 or opcode == DISPATCH and len(body) != 4:
        raise ValueError(f"packet {opcode:#x} with {len(body)} words")
    if opcode == DISPATCH:
        body = [*body[:3], 0x41]  # waves of 64; the first group comes from 0xB810
    elif opcode not in (SET_REGISTERS, EVENT, RELEASE, ACQUIRE, WAIT):
        raise ValueError(f"packet {opcode:#x} has no tested PS5 form")  # 0x3F, INDIRECT_BUFFER, froze a console
    return [3 << 30 | (len(body) - 1) << 16 | opcode << 8] + body


def set_registers(address, values):
    return sum((packet(SET_REGISTERS, [(at - 0xB000) >> 2] + v) for at, v in REPLACED.get(address, [(address, values)])), [])


def release(caches, select, address, value):
    """When earlier work is done: write back and drop caches, then write to memory."""
    return packet(RELEASE, [0x528 | caches >> 8 << 14, select, address & 0xFFFFFFFF, address >> 32, value, 0, 0])


def drop(caches):
    """Drop caches before the next packet starts."""
    if barrier == "acquire":
        return packet(ACQUIRE, [0, 0xFFFFFFFF, 0xFFFFFF, 0, 0, 10, caches])  # all memory; the prefetcher waits too
    if fence_at is None:
        raise RuntimeError("no fence yet: make a bonsai_bundle.Recorder first")
    value = next(fences)
    at = [fence_at & 0xFFFFFFFF, fence_at >> 32]
    return release(caches, 0x20000000, fence_at, value) + packet(WAIT, [0x06000113, *at, value, 0, 0xFFFFFFFF, 0, 0x40])


def flush_caches():
    return drop(INSTRUCTIONS | CONSTANTS | VECTORS | SHARED_L1 | L2)


def wait_for_shaders():
    return packet(EVENT, [0x407])


def next_job():
    """Wait for the shaders before, then drop the constant and vector caches. L2 stays: all units share it."""
    return wait_for_shaders() + drop(CONSTANTS | VECTORS | SHARED_L1)


def kcache_sync():
    """Wait for the shaders before and drop the constant cache. It is filled through the shared L1, so that goes too."""
    return wait_for_shaders() + drop(CONSTANTS | SHARED_L1)


def flush_only():
    """Wait for the shaders before without dropping caches. Loads of what they wrote have glc, and gfx10_port adds dlc,
    which passes the shared L1 as glc passes the vector cache."""
    return wait_for_shaders()


def end_of_pipe(address, kind, value=0):
    """When earlier work is done and caches are flushed, write value (kind 2) or the 100 MHz GPU clock (3)."""
    words = release(VECTORS | SHARED_L1 | L2, {2: 0x20000000, 3: 0x63000000}[kind], address, value)
    if kind == 2 and barrier == "release" and fence_at is not None:
        # The end of a list, which may be sent again: its waits must not find the values of the last time.
        words = release(VECTORS | SHARED_L1 | L2, 0x20000000, fence_at, 0) + words
    # Wait for the shaders first, as gpu.h does: it is not known that this event alone waits for compute work. The PS5
    # gave the same speeds with and without this wait on 25 December.
    return wait_for_shaders() + words


def resource1(vgprs, sgprs):
    """gfx10 gives every wave all scalar registers. Vector registers go out in fours to waves of 64."""
    if not 1 <= vgprs <= 256:
        raise ValueError(f"{vgprs} vector registers")
    return 0x602C0000 | (vgprs - 1) // 4


@functools.cache
def constants_first():
    """RELEASE_MEM has no bit for the constant cache, so a shader that loads constants begins with this."""
    code, = gfx10_check.assemble([("gfx1013", "s_dcache_inv\ns_waitcnt lgkmcnt(0)\n", {})])
    return code


def assemble(name, **symbols):
    """A shader as gfx1013 code for waves of 64. gfx10_check must find that it asks for what the PS4's code asks."""
    source = beaklab.source(name)
    try:
        code, wrong = gfx10_check.fewest_waits(source, symbols)
    except ValueError as error:
        raise SystemExit(f"{name}: {error}")
    if wrong:
        raise SystemExit(f"{name}: not safe to send to the PS5: " + "; ".join(wrong[:6]))
    if barrier == "release" and re.search(r"\bs_(buffer_)?load_", source):
        code = constants_first() + code
    return code + struct.pack("<I", 0xBF9F0000) * 64  # s_code_end: the GPU fetches ahead


class Lab(beaklab.Lab):
    def buffer(self, pool, offset, size):
        return super().buffer(pool, offset, size)[:3] + [0x31016FAC]

    def submit(self, words, timeout_ms=3000):
        assert len(words) * 4 <= FIRST_CODE - COMMANDS
        at, marker, ends = 0, self.base[CACHED] + LABEL, []
        while at < len(words):
            end = at + 2 + (words[at] >> 16 & 0x3FFF)
            if words[at] >> 30 != 3 or end > len(words):
                raise ValueError(f"word {at} of the list does not start a whole packet")
            if words[at] >> 8 & 0xFF == RELEASE and list(words[at + 3:at + 5]) == [marker & 0xFFFFFFFF, marker >> 32]:
                ends.append(end)
            at = end
        if ends != [len(words)]:
            raise ValueError("the list must have one end marker, as its last packet")
        return super().submit(words, timeout_ms)

    def dispatch(self, code, *args, **more):
        """Each shader has its own place, made from its bytes: another shader's old code may still be in the
        instruction cache, which RELEASE_MEM cannot drop. If a shader of this Lab is there, the next free place.
        With no free place left, the shaders used longest ago give way: the cache is the least likely to hold them."""
        count = (DATA - FIRST_CODE - len(code)) // 256
        if count < 1:
            raise ValueError(f"no room for a shader of {len(code)} bytes")
        if code in self.places:
            self.places[code] = self.places.pop(code)  # the last one is the newest
        while code not in self.places:
            first = zlib.crc32(code) % count
            for i in range(count):
                at = FIRST_CODE + (first + i) % count * 256
                if all(at + len(code) <= other or other + len(old) <= at for old, other in self.places.items()):
                    self.places[code] = at
                    break
            else:
                del self.places[next(iter(self.places))]
        beaklab.CODE = self.places[code]
        return super().dispatch(code, *args, **more)


for changed in (packet, set_registers, flush_caches, next_job, kcache_sync, flush_only, end_of_pipe, resource1, assemble, Lab):
    setattr(beaklab, changed.__name__, changed)


