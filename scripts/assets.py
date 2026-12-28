#!/usr/bin/env python3
"""Put a game's own pictures and sounds into its program. The build scripts and try_laptop.py run this; you only add files.

  assets.py FOLDER OUT [SEEN]     FOLDER: apps/NAME/assets, may be missing. OUT: gets assets.h and the raw data.
                                  SEEN: OUT's path as the compiler sees it, if that differs (in the container: /work)
  assets.py -h                    this text

boat.png becomes picture_boat, for canvas.picture(). catch.wav becomes sound_catch, for tones.h.
PNG: 1 to 8 bits a channel, not interlaced; see-through parts are kept. WAV: 16 bits, 48000 Hz, one or two channels.
Names: small letters, digits and _. Exit code 1: a file cannot be used, and the line says why and what to do.
"""
import argparse
import re
import struct
import sys
import wave
import zlib
from pathlib import Path

RATE = 48000
HEAD = """// Made by scripts/assets.py from the game's assets folder: do not change it here.
#pragma once
#include <stdint.h>
struct Picture { int w, h; const uint32_t *dot; };              // 0xAARRGGBB in rows; AA 0 is see-through
struct Sound { int frames; const int16_t *stereo; };            // 48000 a second, left and right in turn
"""


def png(data):
    """(width, height, the dots as bytes: blue, green, red, how solid)"""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("this is not a PNG file")
    at, parts = 8, {}
    while at + 8 <= len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        parts[kind] = parts.get(kind, b"") + data[at + 8:at + 8 + size]
        at += 12 + size
    w, h, bits, color, _, _, interlaced = struct.unpack(">2I5B", parts[b"IHDR"])
    if bits > 8 or interlaced:
        raise ValueError("save it with 8 bits a channel and without interlacing")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]
    clear = parts.get(b"tRNS", b"")
    if clear and color != 3:
        raise ValueError("one colour is marked as see-through: save it with an alpha channel (RGBA)")
    raw, step, line = zlib.decompress(parts[b"IDAT"]), max(1, channels * bits // 8), (w * channels * bits + 7) // 8
    if len(raw) != h * (line + 1):
        raise ValueError("the file is damaged: its size is wrong")
    before, out = bytes(line), bytearray()
    for y in range(h):
        how, now = raw[y * (line + 1)], bytearray(raw[y * (line + 1) + 1:(y + 1) * (line + 1)])
        for i in range(line if how else 0):
            left, up, corner = now[i - step] if i >= step else 0, before[i], before[i - step] if i >= step else 0
            if how == 4:                         # Paeth: the neighbour nearest to left + up - corner
                guess = left + up - corner
                add = min((left, up, corner), key=lambda n: abs(guess - n))
            else:
                add = {1: left, 2: up, 3: (left + up) // 2}[how]
            now[i] = now[i] + add & 255
        before = now
        if bits < 8:
            now = [now[x * bits // 8] >> 8 - bits - x * bits % 8 & (1 << bits) - 1 for x in range(w)]
        for x in range(w):
            v = now[x * channels:(x + 1) * channels]
            if color == 3:
                red, green, blue = parts[b"PLTE"][3 * v[0]:3 * v[0] + 3]
                solid = clear[v[0]] if v[0] < len(clear) else 255
            else:
                solid = v[-1] if color in (4, 6) else 255
                red, green, blue = v[:3] if channels > 2 else [v[0] * 255 // ((1 << bits) - 1)] * 3
            out += bytes((blue, green, red, solid))
    return w, h, bytes(out)


def wav(path):
    """(frames, the sound as 16 bits, left and right in turn)"""
    fix = f"make it right with: ffmpeg -i {path.name} -ar {RATE} -c:a pcm_s16le -map_metadata -1 -fflags +bitexact new.wav"
    try:
        with wave.open(str(path)) as f:
            kind, data = (f.getnchannels(), f.getsampwidth(), f.getframerate()), f.readframes(f.getnframes())
    except (wave.Error, EOFError) as error:
        raise ValueError(f"{error}; {fix}") from None
    if kind[0] not in (1, 2) or kind[1:] != (2, RATE):
        raise ValueError(f"{kind[0]} channels, {8 * kind[1]} bits, {kind[2]} Hz; {fix}")
    if kind[0] == 1:
        data = b"".join(data[i:i + 2] * 2 for i in range(0, len(data), 2))
    return len(data) // 4, data


def pack(folder, out, seen=None):
    """Writes assets.h and the data to OUT. ValueError: a file that cannot be used."""
    folder, out, text = Path(folder), Path(out), HEAD
    for path in sorted(folder.iterdir()) if folder.is_dir() else ():
        kind = {".png": "picture", ".wav": "sound"}.get(path.suffix)
        try:
            if not kind or not re.fullmatch(r"[a-z0-9_]+", path.stem):
                raise ValueError("only NAME.png and NAME.wav, with small letters, digits and _ in the name")
            size, data = (lambda w, h, dots: (f"{w}, {h}", dots))(*png(path.read_bytes())) if kind == "picture" else wav(path)
        except (ValueError, KeyError, IndexError, struct.error, zlib.error) as error:
            raise ValueError(f"{path}: {error if isinstance(error, ValueError) else 'the file is damaged'}") from None
        name = f"{kind}_{path.stem}"
        (out / f"{name}.raw").write_bytes(data)
        text += (f'asm(".section .rodata\\n.balign 16\\n.globl {name}_data\\n.hidden {name}_data\\n{name}_data: .incbin \\"{seen or out}/{name}.raw\\"\\n.text");\n'
                 f'extern "C" __attribute__((visibility("hidden"))) const {"uint32_t" if kind == "picture" else "int16_t"} {name}_data[];\n'
                 f"[[maybe_unused]] static constexpr {kind.capitalize()} {name} = {{{size}, {name}_data}};\n")
    (out / "assets.h").write_text(text)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("seen", nargs="?")
    asked = parser.parse_args()
    try:
        pack(asked.folder, asked.out, asked.seen)
    except ValueError as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
