#!/usr/bin/env python3
"""Write hearing.bin or small.bin, the speech model that whisper.cpp in this folder reads. Never commit it.

  whisper_file.py [--model FOLDER] [--small FOLDER] [OUT]   OUT: build/models/hearing.bin, or small.bin, if not given
  whisper_file.py -h                                        this text

--model: OpenAI's whisper-tiny as model.safetensors, config.json, vocab.json, generation_config.json and preprocessor_config.json;
if not given, the copy in the Hugging Face cache. --small: whisper-small, six times as large, from model.bin of
Systran/faster-whisper-small; the words and the sound bands are tiny's, which are the same. Licences: LICENCES.md. Needs numpy.

Little endian: HEADER, the ids never to say, the letters of each token (a length byte, then the bytes; none for marks), the 80
sound bands, then the numbers of the model in the order of model() below. A matrix is its rows as 8-bit numbers, after the
floats to multiply them with, one for each 48 numbers of a row. All else is floats. Each part begins at a multiple of 64 bytes.
"""
import argparse
import json
import struct
from pathlib import Path

import numpy as np

CACHE = Path.home() / ".cache/huggingface/hub/models--openai--whisper-tiny/snapshots"
OUT = Path(__file__).resolve().parents[2] / "build/models"
MAGIC = b"HEARING2"
HEADER = struct.Struct("<8s12I")
BLOCK = 48


def tensors(path):
    """name to numpy array, of a safetensors file"""
    raw = np.memmap(path, np.uint8, "r")
    size = int.from_bytes(raw[:8].tobytes(), "little")
    kinds = {"F32": np.float32, "F16": np.float16}
    found = {}
    for name, one in json.loads(raw[8:8 + size].tobytes()).items():
        if name != "__metadata__":
            a, b = one["data_offsets"]
            found[name] = raw[8 + size + a:8 + size + b].view(kinds[one["dtype"]]).reshape(one["shape"]).astype(np.float32)
    return found


def small_tensors(path):
    """The same names from CTranslate2's model.bin, which keeps questions, keys and values of an attention in one matrix."""
    raw, at, t = np.memmap(path, np.uint8, "r"), 0, {}

    def number(size):
        nonlocal at
        at += size
        return int.from_bytes(raw[at - size:at].tobytes(), "little")

    def name():
        nonlocal at
        size = number(2)
        at += size
        return raw[at - size:at - 1].tobytes().decode()
    assert number(4) == 6 and name() == "WhisperSpec"
    number(4)
    for _ in range(number(4)):
        one, shape = name(), [number(4) for _ in range(number(1))]
        kind, size = number(1), number(4)
        if kind == 4:                       # 16-bit floats: all that is a weight
            t[one] = raw[at:at + size].view(np.float16).reshape(shape).astype(np.float32)
        at += size
    found = {}

    def put(new, old, weight="weight", bias="bias"):
        found[new + ".weight"], found[new + ".bias"] = t[f"{old}/{weight}"], t[f"{old}/{bias}"]

    def norm(new, old): put(new, old, "gamma", "beta")

    def parts(new, old, names):
        for part, value in (("weight", t[old + "/weight"]), ("bias", t[old + "/bias"])):
            for letter, piece in zip(names, np.split(value, len(names)), strict=True):
                found[f"{new}.{letter}_proj.{part}"] = piece
    layers = sum(n.startswith("encoder/layer_") and n.endswith("/ffn/linear_0/bias") for n in t)
    for side in "encoder", "decoder":
        m = f"model.{side}."
        found[m + "embed_positions.weight"] = t[side + "/position_encodings/encodings"]
        norm(m + "layer_norm", side + "/layer_norm")
        for i in range(layers):
            new, old = f"{m}layers.{i}.", f"{side}/layer_{i}/"
            norm(new + "self_attn_layer_norm", old + "self_attention/layer_norm")
            parts(new + "self_attn", old + "self_attention/linear_0", "qkv")
            put(new + "self_attn.out_proj", old + "self_attention/linear_1")
            if side == "decoder":
                norm(new + "encoder_attn_layer_norm", old + "attention/layer_norm")
                parts(new + "encoder_attn", old + "attention/linear_0", "q")
                parts(new + "encoder_attn", old + "attention/linear_1", "kv")
                put(new + "encoder_attn.out_proj", old + "attention/linear_2")
            norm(new + "final_layer_norm", old + "ffn/layer_norm")
            put(new + "fc1", old + "ffn/linear_0")
            put(new + "fc2", old + "ffn/linear_1")
    for conv in "conv1", "conv2":
        put("model.encoder." + conv, "encoder/" + conv)
    found["model.decoder.embed_tokens.weight"] = t["decoder/embeddings/weight"]
    return found


def token_letters(vocab, size):
    """The bytes of each token; GPT-2 writes every byte as a letter."""
    plain = [*range(33, 127), *range(161, 173), *range(174, 256)]
    letters = {chr(b): b for b in plain}
    letters |= {chr(256 + i): b for i, b in enumerate(b for b in range(256) if b not in plain)}
    words = [b""] * size
    for word, i in vocab.items():
        if i < 50257:
            words[i] = bytes(letters[c] for c in word)
    return b"".join(bytes([len(w)]) + w for w in words)


def pad(data):
    return data + bytes(-len(data) % 64)


def matrix(rows):
    scale = np.maximum.reduceat(np.abs(rows), np.arange(0, rows.shape[1], BLOCK), axis=1) / 127
    scale[scale == 0] = 1
    whole = np.clip(np.rint(rows / np.repeat(scale, BLOCK, 1)[:, :rows.shape[1]]), -127, 127).astype(np.int8)
    return pad(scale.astype("<f4").tobytes()) + pad(whole.tobytes())


def model(t, layers):
    """The parts in the order in which whisper.cpp reads them."""
    def floats(name): return pad(t[name].astype("<f4").tobytes())
    def linear(name, bias=True): return matrix(t[name + ".weight"]) + (floats(name + ".bias") if bias else b"")
    def norm(name): return floats(name + ".weight") + floats(name + ".bias")
    def attention(name): return linear(name + ".q_proj") + linear(name + ".k_proj", False) + linear(name + ".v_proj") + linear(name + ".out_proj")

    def slide(name):                        # out, in, 3 places: as a matrix on three places in a row
        w = t[name + ".weight"]
        return matrix(w.transpose(0, 2, 1).reshape(len(w), -1)) + floats(name + ".bias")
    e, d = "model.encoder.", "model.decoder."
    yield slide(e + "conv1") + slide(e + "conv2") + floats(e + "embed_positions.weight")
    for i in range(layers):
        n = f"{e}layers.{i}."
        yield norm(n + "self_attn_layer_norm") + attention(n + "self_attn") + norm(n + "final_layer_norm") + linear(n + "fc1") + linear(n + "fc2")
    yield norm(e + "layer_norm") + matrix(t[d + "embed_tokens.weight"]) + floats(d + "embed_positions.weight")
    for i in range(layers):
        n = f"{d}layers.{i}."
        yield (norm(n + "self_attn_layer_norm") + attention(n + "self_attn") + norm(n + "encoder_attn_layer_norm") + attention(n + "encoder_attn")
               + norm(n + "final_layer_norm") + linear(n + "fc1") + linear(n + "fc2"))
    yield norm(d + "layer_norm")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", type=Path)
    parser.add_argument("out", type=Path, nargs="?")
    parser.add_argument("--small", type=Path)
    a = parser.parse_args()
    folder = a.model or next((f.parent for f in CACHE.glob("*/model.safetensors")), None)
    if not folder:
        parser.error("no whisper-tiny in the Hugging Face cache: give its folder with --model")
    config, rules, sound = (json.loads((folder / f"{n}.json").read_text()) for n in ("config", "generation_config", "preprocessor_config"))
    vocab = json.loads((folder / "vocab.json").read_text())
    assert config["encoder_layers"] == config["decoder_layers"] and config["activation_function"] == "gelu"
    width, layers = config["d_model"], config["encoder_layers"]
    if a.small:
        t = small_tensors(a.small / "model.bin")
        width, layers = t["model.encoder.conv1.bias"].size, 12
    else:
        t = tensors(folder / "model.safetensors")
    out = a.out or OUT / ("small.bin" if a.small else "hearing.bin")
    never = rules["suppress_tokens"]
    words = token_letters(vocab, config["vocab_size"])
    bands = np.array(sound["mel_filters"], "<f4")
    header = HEADER.pack(MAGIC, width, width // 64, 4 * width, layers, config["vocab_size"],
                         config["max_source_positions"], config["max_target_positions"], *bands.shape, len(never), len(words), 0)
    data = b"".join([pad(header), pad(np.array(never, "<u4").tobytes()), pad(words), pad(bands.tobytes()), *model(t, layers)])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    print(f"{out}: {len(data) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
