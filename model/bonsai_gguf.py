"""Read a Bonsai GGUF file as data: metadata, tensor table and the packed weights, with our own code.

A tensor of GGUF dims [in, out] is an array of `out` rows of `in` values. Formats: F32, Q8_0 (32 int8 values
with an fp16 scale), PQ2_0 (type 142) and PTQ1_0 (type 143), PrismML's ternary blocks of 128.
Q4_0 (the 27B's MTP head) is only sized and copied, not unpacked.
"""
import ctypes
import os
import struct

import numpy as np

F32, Q4_0, Q8_0, PQ2_0, PTQ1_0 = 0, 2, 8, 142, 143
BLOCKS = {F32: (1, 4), Q4_0: (32, 18), Q8_0: (32, 34), PQ2_0: (128, 34), PTQ1_0: (128, 28)}  # values, bytes
SCALARS = {0: "<B", 1: "<b", 2: "<H", 3: "<h", 4: "<I", 5: "<i", 6: "<f", 7: "<?", 10: "<Q", 11: "<q", 12: "<d"}


def half(low, high):
    return np.frombuffer(np.stack([low, high], -1).tobytes(), "<f2").astype(np.float32)


def unpack(kind, raw):
    """Packed bytes [blocks, block bytes] to float32 [blocks, block values], in numpy."""
    if kind == Q8_0:
        return raw[:, 2:].view(np.int8).astype(np.float32) * half(raw[:, 0], raw[:, 1])[:, None]
    if kind == PQ2_0:
        q = (raw[:, 2:, None] >> np.array([0, 2, 4, 6], np.uint8)) & 3
        return (q.reshape(len(raw), 128).astype(np.float32) - 1) * half(raw[:, 0], raw[:, 1])[:, None]
    if kind == PTQ1_0:
        parts = []
        for first, count, trits in ((0, 16, 5), (16, 8, 5), (24, 2, 4)):
            power = np.array([1, 3, 9, 27, 81][:trits], np.uint8)
            q = raw[:, first:first + count][:, None, :] * power[None, :, None]  # wraps at 256, as meant
            parts.append(((q.astype(np.uint16) * 3 >> 8).astype(np.float32) - 1).reshape(len(raw), -1))
        return np.concatenate(parts, 1) * half(raw[:, 26], raw[:, 27])[:, None]
    raise ValueError(f"tensor type {kind}")


class GGUF:
    def __init__(self, path):
        with open(path, "rb") as file:
            def number(fmt):
                return struct.unpack(fmt, file.read(struct.calcsize(fmt)))[0]

            def text():
                return file.read(number("<Q")).decode("utf-8", "replace")

            def value(kind):
                if kind == 8:
                    return text()
                if kind == 9:
                    inner, count = number("<I"), number("<Q")
                    return [value(inner) for _ in range(count)]
                return number(SCALARS[kind])

            assert file.read(4) == b"GGUF" and number("<I") == 3
            tensors, keys = number("<Q"), number("<Q")
            self.meta = {}
            for _ in range(keys):
                key = text()
                self.meta[key] = value(number("<I"))
            table = []
            for _ in range(tensors):
                name = text()
                dims = [number("<Q") for _ in range(number("<I"))]
                table.append((name, dims, number("<I"), number("<Q")))
            align = self.meta.get("general.alignment", 32)
            start = -(-file.tell() // align) * align
        self.data = np.memmap(path, np.uint8, "r")
        self.tensors = {}
        for name, dims, kind, offset in table:
            values, size = BLOCKS[kind]
            row, rows = dims[0], int(np.prod(dims[1:]))
            length = rows * row // values * size
            assert start + offset + length <= len(self.data), f"{name}: the file is cut short"
            self.tensors[name] = (kind, rows, row, start + offset, length)
        lib = os.environ.get("BONSAI_DECODE_LIB")
        self.lib = ctypes.CDLL(lib) if lib else None

    def shape(self, name):
        return self.tensors[name][1:3]

    def packed(self, name, first=0, count=None):
        """The bytes of some rows, as [blocks, block bytes], without copying."""
        kind, rows, row, offset, _ = self.tensors[name]
        values, size = BLOCKS[kind]
        count = rows - first if count is None else count
        per_row = row // values * size
        return self.data[offset + first * per_row:offset + (first + count) * per_row].reshape(-1, size)

    def rows(self, name, first=0, count=None):
        """Some rows as float32 [count, row]."""
        kind, _, row, _, _ = self.tensors[name]
        raw = self.packed(name, first, count)
        if kind == F32:
            return np.frombuffer(raw.tobytes(), np.float32).reshape(-1, row)
        if self.lib and kind in (PQ2_0, PTQ1_0):
            out = np.empty((len(raw), 128), np.float32)
            getattr(self.lib, "pq2_0" if kind == PQ2_0 else "ptq1_0")(
                ctypes.c_void_p(raw.ctypes.data), ctypes.c_void_p(out.ctypes.data), ctypes.c_long(len(raw)))
        else:
            out = unpack(kind, np.asarray(raw))
        return out.reshape(-1, row)
