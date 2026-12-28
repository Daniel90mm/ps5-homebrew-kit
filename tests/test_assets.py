"""Your own pictures and sounds: scripts/assets.py, Canvas::picture and the sounds and music of apps/starter/tones.h.

Usage: uv run --no-project --with pytest pytest tests/test_assets.py
The last tests need gcc and g++."""
import shutil
import struct
import subprocess
import sys
import wave
import zlib
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import assets  # noqa: E402
import try_laptop  # noqa: E402

needs_gcc = pytest.mark.skipif(not shutil.which("g++"), reason="needs g++")


def make_png(w, h, bits, color, rows, extra=(), interlaced=0):
    """rows: (filter, the row's bytes before filtering). The filters are written out here as the PNG standard has them."""
    step = max(1, {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color] * bits // 8)
    raw, before = b"", bytes(len(rows[0][1]))
    for how, row in rows:
        raw += bytes([how])
        for i, v in enumerate(row):
            a, b, c = row[i - step] if i >= step else 0, before[i], before[i - step] if i >= step else 0
            pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
            paeth = a if pa <= pb and pa <= pc else b if pb <= pc else c
            raw += bytes([v - (0, a, b, (a + b) // 2, paeth)[how] & 255])
        before = row

    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", w, h, bits, color, 0, 0, interlaced)) + b"".join(part(*e) for e in extra)
            + part(b"IDAT", zlib.compress(raw)) + part(b"IEND", b""))


def make_wav(path, samples, channels=1, rate=48000, width=2):
    with wave.open(str(path), "wb") as f:
        f.setnchannels(channels), f.setsampwidth(width), f.setframerate(rate)
        f.writeframes(struct.pack(f"<{len(samples)}h", *samples) if width == 2 else bytes(samples))


def test_every_row_filter_with_see_through_dots():
    rows = [(how, bytes((x * 37 + how * 91 + k * 53) % 256 for x in range(7) for k in range(4))) for how in (0, 1, 2, 3, 4, 4, 3)]
    w, h, dots = assets.png(make_png(7, 7, 8, 6, rows))
    assert (w, h) == (7, 7)
    assert dots == b"".join(bytes((r[i + 2], r[i + 1], r[i], r[i + 3])) for _, r in rows for i in range(0, 28, 4))


def test_the_other_kinds_of_png():
    assert assets.png(make_png(2, 1, 8, 2, [(0, bytes([1, 2, 3, 4, 5, 6]))]))[2] == bytes([3, 2, 1, 255, 6, 5, 4, 255])
    assert assets.png(make_png(2, 1, 8, 4, [(0, bytes([9, 8, 7, 6]))]))[2] == bytes([9, 9, 9, 8, 7, 7, 7, 6])
    assert assets.png(make_png(3, 1, 1, 0, [(0, bytes([0b10100000]))]))[2] == bytes([255] * 4 + [0, 0, 0, 255] + [255] * 4)
    table = [(b"PLTE", bytes([10, 20, 30, 40, 50, 60, 70, 80, 90])), (b"tRNS", bytes([0, 128]))]
    assert assets.png(make_png(3, 1, 2, 3, [(0, bytes([0b00011000]))], table))[2] == bytes([30, 20, 10, 0, 60, 50, 40, 128, 90, 80, 70, 255])


@pytest.mark.parametrize("name, data, says", [
    ("a.png", b"not a picture", "not a PNG"),
    ("a.png", make_png(1, 1, 8, 2, [(0, b"abc")], interlaced=1), "without interlacing"),
    ("a.png", make_png(1, 1, 8, 2, [(0, b"abc")])[:-30], "damaged"),
    ("a.wav", b"RIFF", "ffmpeg"),
    ("Boat 1.png", b"", "small letters"),
    ("a.jpg", b"", "only NAME.png and NAME.wav")])
def test_a_file_that_cannot_be_used_says_why(tmp_path, name, data, says):
    (tmp_path / name).write_bytes(data)
    with pytest.raises(ValueError, match=says) as error:
        assets.pack(tmp_path, tmp_path)
    assert name in str(error.value)


def test_a_sound_of_another_kind_says_how_to_change_it(tmp_path):
    make_wav(tmp_path / "a.wav", [1, 2], rate=44100)
    with pytest.raises(ValueError, match="44100 Hz; .*ffmpeg"):
        assets.pack(tmp_path, tmp_path)


CHECK = r"""
#include <assert.h>
#include "canvas.h"
#include "tones.h"
static struct { uint32_t before[4 * Canvas::W]; Canvas c; uint32_t after[4 * Canvas::W]; } room;      // before and after must stay 0
static Canvas &c = room.c;
static Tones t;
int main()
{
    c.box(0, 0, c.W, c.H, 0x000064);
    c.picture(10, 10, picture_two);
    assert(c.dot[10 * c.W + 10] == 0xff0000 && c.dot[10 * c.W + 11] == 0x000064);      // solid, and see-through
    assert(c.dot[11 * c.W + 10] == 0x640031 && c.dot[11 * c.W + 11] == 0x00ff00);      // half of each: red 200, blue 100, cut to whole numbers
    c.picture(20, 10, picture_two, true);
    assert(c.dot[10 * c.W + 21] == 0xff0000 && c.dot[10 * c.W + 20] == 0x000064);
    for (int x = -3; x <= c.W + 1; x++) for (int y = -3; y <= c.H + 1; y++) c.picture(x, y, picture_two);
    for (uint32_t v : room.before) assert(!v);
    for (uint32_t v : room.after) assert(!v);
    int16_t out[2 * 8];
    t.play(1);                                   // CAUGHT: assets/catch.wav, here 3 frames
    t.fill(out, 2);
    assert(out[0] == 100 && out[1] == 100 && out[2] == 200);
    t.fill(out, 8);                              // goes on where it was, and ends
    assert(out[0] == 30000 && out[2] == 0 && out[14] == 0);
    t.music = &sound_round, t.turn = 0;
    t.play(1);
    t.fill(out, 8);                              // two frames, round and round, at half
    assert(out[0] == 100 + 10000 && out[1] == 100 - 10000 && out[2] == 200 + 5 && out[4] == 32767 && out[6] == 5 && out[8] == 10000);
}
"""


@needs_gcc
def test_drawn_and_heard(tmp_path):
    folder = tmp_path / "assets"
    folder.mkdir()
    (folder / "two.png").write_bytes(make_png(2, 2, 8, 6, [(0, bytes([255, 0, 0, 255, 1, 2, 3, 0])), (0, bytes([200, 0, 0, 128, 0, 255, 0, 255]))]))
    make_wav(folder / "catch.wav", [100, 200, 30000])
    make_wav(folder / "round.wav", [20000, -20000, 10, 10], channels=2)
    assets.pack(folder, tmp_path)
    (tmp_path / "check.cpp").write_text(CHECK)
    done = subprocess.run(["g++", "-std=gnu++17", "-Wall", "-Wextra", "-Werror", f"-I{tmp_path}", f"-I{ROOT}/apps/starter",
                           tmp_path / "check.cpp", "-o", tmp_path / "check"], capture_output=True, text=True)
    assert not done.returncode, done.stderr
    done = subprocess.run([tmp_path / "check"], capture_output=True, text=True)
    assert not done.returncode, done.stderr


@needs_gcc
def test_a_bad_file_stops_the_game_from_being_built(tmp_path, monkeypatch):
    shutil.copytree(ROOT / "apps", tmp_path / "apps")
    (tmp_path / "apps/starter/assets/boat.png").write_bytes(b"x")
    monkeypatch.setattr(try_laptop, "ROOT", tmp_path)
    code, said = try_laptop.play("starter", 1, tmp_path / "out")
    assert code and "boat.png" in said and "not a PNG" in said
