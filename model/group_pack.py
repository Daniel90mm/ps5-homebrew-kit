"""The weight layout sliced_group.s reads, and the same product in numpy to check it against.

For the converter. A matrix is [rows, groups * 128] of -1, 0, 1 (rows = outputs, a multiple of 64) with one scale a
row and group. Columns stay in their natural order. From PQ2_0 (34 bytes for 128 weights: FP16 scale, then 2-bit
codes, low bits first) a weight is code - 1 and the FP16 scale is stored unchanged. pack_group(ternary, scales)
makes the bytes; rows // 64 * tile_bytes(groups) of them, little endian, tiles one after the other:

  a tile (64 rows):  groups // 5 periods, then the rest R = groups % 5
  a period (5 groups, 640 columns, 20 words of 32 columns, 4 units of 5 words), 64 * 140 bytes:
      8 blocks of [64 rows][16 bytes]: block 2u + h holds dwords 4h .. 4h + 3 of unit u
      [64 rows][6 FP16]: the 5 scales and a zero
  the rest, if R > 0: U = ceil(4R / 5) units as 2U such blocks (words past 4R are zero weights),
      then [64 rows][R + R % 2 FP16]: the R scales, and a zero if R is odd
  a unit (5 words x 32 columns = 160 weights in 8 dwords): for column c of the 32, the five weights
      t0 .. t4 (t_i from word i) make one byte, code_table()[81 (t0+1) + 27 (t1+1) + 9 (t2+1) + 3 (t3+1) + (t4+1)];
      dword b has bit b of that byte for the 32 columns, column c in bit c.
  word w of a row is columns 32w .. 32w + 31.

Activations: after signs and hadamard.s, pack.s with NATURAL writes bit planes: a word is 8 dwords, dword b has
bit b of the 32 values, column c in bit c % 32 of word c // 32. A matrix without the transform takes the same planes.
"""
import numpy as np

from beak_engine import code_table


def tile_bytes(groups):
    rest = groups % 5
    return groups // 5 * 64 * 140 + 64 * ((4 * rest + 4) // 5 * 32 + (rest + 1) // 2 * 4)


def pack_group(ternary, scales):
    """[rows, groups * 128] of -1, 0, 1 and [rows, groups] FP16 scales to bytes. rows is a multiple of 64."""
    rows, columns = ternary.shape
    groups = columns // 128
    assert rows % 64 == 0 and columns % 128 == 0 and scales.shape == (rows, groups)
    words = np.zeros((rows, -(-4 * groups // 5) * 5, 32), np.int8)
    words[:, :4 * groups] = ternary.reshape(rows, -1, 32)
    codes = code_table()[np.einsum("rutc,t->ruc", (words + 1).astype(np.uint8).reshape(rows, -1, 5, 32),
                                   np.array([81, 27, 9, 3, 1], np.uint8))]
    planes = np.stack([np.packbits(codes >> b & 1, -1, bitorder="little") for b in range(8)], 2)
    units = planes.reshape(rows, -1, 32).view(np.uint32)  # [rows, units, 8 dwords]
    halves = np.ascontiguousarray(scales, np.float16)
    out = []
    for tile in range(rows // 64):
        u, s = units[tile * 64:][:64], halves[tile * 64:][:64]
        for first in range(0, groups, 5):
            count = min(5, groups - first)
            part = u[:, first // 5 * 4:][:, :(4 * count + 4) // 5]
            out.append(part.reshape(64, -1, 4).transpose(1, 0, 2).tobytes())
            # A whole period has 3 dwords a row; the rest only as many as its scales need.
            width = 6 if count == 5 else count + count % 2
            row = np.zeros((64, width), np.float16)
            row[:, :count] = s[:, first:first + count]
            out.append(row.tobytes())
    data = b"".join(out)
    assert len(data) == rows // 64 * tile_bytes(groups)
    return data


