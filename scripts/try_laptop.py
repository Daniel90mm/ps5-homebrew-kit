#!/usr/bin/env python3
"""Play a game made from apps/starter on your computer, without a console, and look at it.

  try_laptop.py [NAME] [--seconds N]     NAME: the folder in apps (starter). N: play so long, then leave (20)
  try_laptop.py -h                       this text

Compiles main.cpp and game.h with g++ against stand-ins for the console's calls, lets the player in apps/NAME/laptop.h play, and writes
one PNG a second, all of them small on one page (sheet.png), and log.txt to build/try-NAME. What the game saved there stays for the next run. Exit code 0: it played and left cleanly, with the controller and the sound given back.
It shows that the program works, not that the console does. FAULT=nopad (or nosound, refuse) in the environment acts out a fault.
"""
import argparse
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

import assets

ROOT = Path(__file__).resolve().parent.parent


def png(picture):
    head, size, _, rows = picture.split(b"\n", 1)[0], *picture.split(b" ", 3)[1:3], picture.split(b"\n", 1)[1]
    w, h = int(size), int(head.split()[2])

    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    lines = b"".join(b"\0" + rows[y * w * 3:(y + 1) * w * 3] for y in range(h))
    return b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", w, h, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(lines)) + part(b"IEND", b"")


def sheet(pictures, across=4, widest=480):
    """All pictures of one size, made small, side by side and row under row, as one PPM picture."""
    small = []
    for picture in pictures:
        w, h = (int(n) for n in picture.split(b"\n", 1)[0].split()[1:3])
        step, rows = -(-w // widest), picture.split(b"\n", 1)[1]
        lines = []
        for y in range(0, h, step):
            row, line = rows[y * w * 3:(y + 1) * w * 3], bytearray(len(range(0, w, step)) * 3)
            for colour in range(3):
                line[colour::3] = row[colour::3 * step]
            lines.append(bytes(line))
        small.append(lines)
    while len(small) % across:
        small.append([bytes(len(line)) for line in small[0]])
    rows = [b"".join(lines) for start in range(0, len(small), across) for lines in zip(*small[start:start + across])]
    return f"P6 {len(rows[0]) // 3} {len(rows)} 255\n".encode() + b"".join(rows)


def play(name, seconds, out):
    """Builds and runs apps/NAME. Gives (exit code, all that was said)."""
    app = ROOT / "apps" / name
    out.mkdir(parents=True, exist_ok=True)
    for old in (*out.glob("*.png"), *out.glob("*.ppm"), out / "log.txt"):       # not the saves
        old.unlink(missing_ok=True)
    flags = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O2", "-DBEAKLAB_APP_END"]
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        (work / "shaders.h").write_text("".join(f"static const unsigned char {n}_code[4] = {{0}};\n" for n in ("fill", "read", "touch", "clock")))
        try:
            assets.pack(app / "assets", work)
        except ValueError as error:
            return 1, f"{error}\n"
        for command in (
                ["gcc", *flags, "-c", ROOT / "apps/dualsense/check.c", "-o", work / "check.o"],
                ["gcc", *flags, f"-I{work}", f"-I{ROOT}/apps/gpu-memory/laptop", f'-DNAME="{name}"', "-c", ROOT / "apps/island-ps5/leave.c", "-o", work / "leave.o"],
                ["g++", "-std=gnu++17", *flags, f"-I{work}", "-DCHECK", f"-DPLAY_SECONDS={seconds}", f'-DNAME="{name}"', f'-DFOLDER="{out}"', "-Ddlopen=fake_dlopen", "-Ddlsym=fake_dlsym",
                 app / "main.cpp", work / "check.o", work / "leave.o", "-pthread", "-lm", "-o", work / "game"]):
            done = subprocess.run(command, capture_output=True, text=True)
            if done.returncode:
                return done.returncode, done.stderr
        done = subprocess.run([work / "game", "--app-slot"], capture_output=True, text=True, timeout=seconds + 60)
    pictures = sorted(out.glob("*.ppm"))
    if pictures:
        (out / "sheet.png").write_bytes(png(sheet([picture.read_bytes() for picture in pictures])))
    for picture in pictures:
        picture.with_suffix(".png").write_bytes(png(picture.read_bytes()))
        picture.unlink()
    shown = done.stdout.splitlines()             # each line of the program goes to the console's log too, which is stderr here
    said = done.stdout + "".join(line + "\n" for line in done.stderr.splitlines() if line not in shown)
    return done.returncode or ("CHECK FAILED" in said or "fake: all put back" not in said), said


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("name", nargs="?", default="starter")
    parser.add_argument("--seconds", type=int, default=20)
    asked = parser.parse_args()
    if not (ROOT / "apps" / asked.name / "laptop.h").is_file():
        parser.error(f"apps/{asked.name} has no laptop.h: copy apps/starter")
    out = ROOT / "build" / f"try-{asked.name}"
    code, said = play(asked.name, asked.seconds, out)
    print(said, end="")
    print(f"FAILED ({code})" if code else f"It played and left cleanly. Look at the pictures in {out}")
    return 1 if code else 0


if __name__ == "__main__":
    sys.exit(main())
