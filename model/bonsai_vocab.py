#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy", "tokenizers<1"]
# ///
"""Write the vocabulary file that apps/mind/tokens.h reads on the console, from a GGUF's metadata.

  bonsai_vocab.py [--model GGUF] [--out FILE]     default: mind.vocab, beside the model. Never commit it.

The file, all little endian: MAGIC, a checksum of everything after it (CRC-32 in 8 bytes), the number of tokens, merges,
character ranges and text bytes; for each of the 256 bytes its token; the merges in order of rank (left, right, result);
the ranges (first, last, class); the length of each token's text (2 bytes); whether it is special (1 byte); the texts,
as the real bytes and not in the GGUF's byte letters.
"""
import argparse
import os
import zlib
from pathlib import Path

import numpy as np

from bonsai_gguf import GGUF

MAGIC = b"BEAKVOC1"
DEFAULT_MODEL = Path(os.environ.get("MODELS", Path(__file__).resolve().parent.parent / "build/models")) / "Ternary-Bonsai-2-9B-PQ2_0-MTP-Q8_0.gguf"
# The pattern of bonsai_tokens.py treats letters and marks alike: a mark may also stand before a word, and then it is
# part of the same run. Line ends come last, because they are spaces too.
CLASSES = (r"[\p{L}\p{M}]", 1), (r"\p{N}", 2), (r"\s", 3), (r"[\r\n]", 4)


def byte_letters():
    """GPT-2's letter for each byte, as the vocabulary writes them: printable ones are themselves."""
    plain = [*range(33, 127), *range(161, 173), *range(174, 256)]
    other = [b for b in range(256) if b not in plain]
    return {chr(b): b for b in plain} | {chr(256 + n): b for n, b in enumerate(other)}


def character_ranges():
    """(first, last, class) in order, from the same regex engine that the tokenizers library splits with."""
    from tokenizers import Regex, pre_tokenizers
    codes = np.array([c for c in range(0x110000) if not 0xD800 <= c < 0xE000])
    text = "".join(map(chr, codes))
    kinds = np.zeros(0x110000, np.uint8)
    for pattern, kind in CLASSES:
        inside = np.ones(len(codes), bool)
        for _, (start, end) in pre_tokenizers.Split(Regex(pattern), behavior="removed").pre_tokenize_str(text):
            inside[start:end] = False
        kinds[codes[inside]] = kind
    edges = [0, *(np.flatnonzero(np.diff(kinds)) + 1), len(kinds)]
    return [(a, b - 1, kinds[a]) for a, b in zip(edges, edges[1:]) if kinds[a]]


def vocabulary(meta):
    """The bytes of the file."""
    assert meta["tokenizer.ggml.pre"] == "qwen35", "tokens.h splits words as this one does"
    words, kinds, letters = meta["tokenizer.ggml.tokens"], meta["tokenizer.ggml.token_type"], byte_letters()
    ids = {w: i for i, w in enumerate(words) if kinds[i] == 1}
    texts = [bytes(letters[c] for c in w) if kinds[i] == 1 else w.encode() for i, w in enumerate(words)]
    assert max(map(len, texts)) < 1 << 16
    pairs = [m.split(" ", 1) for m in meta["tokenizer.ggml.merges"]]
    merges = [(ids[a], ids[b], ids[a + b]) for a, b in pairs]
    single = {b: ids[c] for c, b in letters.items()}
    ranges = character_ranges()

    def pack(values, kind="<u4"):
        return np.array(values, kind).tobytes()

    body = b"".join([
        pack([len(words), len(merges), len(ranges), sum(map(len, texts))]),
        pack([single[b] for b in range(256)]), pack(merges), pack(ranges),
        pack([len(t) for t in texts], "<u2"), bytes(k != 1 for k in kinds), *texts])
    return MAGIC + zlib.crc32(body).to_bytes(8, "little") + body


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", type=Path, default=DEFAULT_MODEL)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    out = args.out or args.model.with_name("mind.vocab")
    data = vocabulary(GGUF(args.model).meta)
    out.write_bytes(data)
    print(f"{out}: {len(data) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()