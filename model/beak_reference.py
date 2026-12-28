"""Reads tensors from safetensors files."""
import json
import mmap
import struct

import numpy as np


def open_tensors(path):
    """The tensors of a safetensors file, without reading them yet."""
    with path.open("rb") as f:
        data = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    size, = struct.unpack_from("<Q", data, 0)
    header = json.loads(data[8:8 + size])
    header.pop("__metadata__", None)

    def read(name):
        info = header[name]
        start, end = info["data_offsets"]
        raw = np.frombuffer(data, np.uint8, end - start, 8 + size + start)
        if info["dtype"] == "U8":
            return raw.reshape(info["shape"])
        assert info["dtype"] == "BF16", info["dtype"]
        return (raw.view("<u2").astype(np.uint32) << 16).view(np.float32).reshape(info["shape"])
    read.keys = set(header)
    return read


def quantize(x):
    """Each word's values as whole numbers -128..127, and the scale to undo it."""
    scale = 127 / np.maximum(np.abs(x).max(-1, keepdims=True), 1e-5)
    return np.clip(np.round(x * scale), -128, 127), scale


