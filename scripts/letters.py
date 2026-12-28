#!/usr/bin/env python3
"""Make sharp letters for the TV from any font: a sheet with every letter, and a table of where each one is.

  uv run --no-project --with pillow scripts/letters.py FOLDER NAME=FONT:SIZE [NAME=FONT:SIZE ...]
  letters.py -h                          this text

FOLDER: your program's, such as apps/files. NAME: the letters' name in the code. FONT: an .otf or .ttf file. SIZE: in the TV's dots.
Writes FOLDER/assets/letters.png, which the build puts into the program, and FOLDER/letters.h, which apps/files/paper.h reads.
Has the letters of western Europe. The font's licence must allow it, and its text belongs beside the sheet: LICENCES.md.
"""
import sys
from pathlib import Path

CODES = [0, *range(0x20, 0x7F), *range(0xA1, 0x100), 0x2026]      # 0: the sign for a letter that is not here
WIDTH = 1024


def draw(font, code):
    """One letter: its picture without empty edges, and where that goes from the pen on the line."""
    from PIL import Image, ImageDraw
    if not code:
        w, h = round(font.size * 0.5), round(font.size * 0.7)
        box = Image.new("L", (w, h))
        ImageDraw.Draw(box).rectangle((1, 1, w - 2, h - 2), outline=255, width=max(2, font.size // 16))
        return box, 1, -h, w + 2
    left, top, right, bottom = font.getbbox(chr(code), anchor="ls")
    picture = Image.new("L", (max(1, right - left), max(1, bottom - top)))
    ImageDraw.Draw(picture).text((-left, -top), chr(code), font=font, fill=255, anchor="ls")
    return picture, left, top, font.getlength(chr(code))


def make(folder, wanted):
    from PIL import Image, ImageFont
    sheet, x, y, row = Image.new("L", (WIDTH, 8192)), 0, 0, 0
    lines = ["// Made by scripts/letters.py. Do not edit.", "#pragma once", "#include <stdint.h>",
             "// Where a letter is on the sheet, where it goes from the pen, and how far the pen moves, in 64ths of a dot.",
             "struct Letter { uint16_t code, x, y, w, h; int16_t left, top, step; };",
             "struct Letters { const Letter *letter; int count, size; };"]
    for word in wanted:
        name, font = word.split("=")
        path, size = font.rsplit(":", 1)
        font = ImageFont.truetype(path, int(size))
        rows = []
        for code in CODES:
            picture, left, top, step = draw(font, code)
            if x + picture.width + 1 > WIDTH:
                x, y, row = 0, y + row + 1, 0
            sheet.paste(picture, (x, y))
            rows.append(f"{{{code},{x},{y},{picture.width},{picture.height},{left},{top},{round(step * 64)}}}")
            x, row = x + picture.width + 1, max(row, picture.height)
        lines.append(f"static const Letter {name}_letter[] = {{")
        lines += ["    " + ", ".join(rows[i:i + 5]) + "," for i in range(0, len(rows), 5)]
        lines += ["};", f"static const Letters {name} = {{{name}_letter, {len(rows)}, {size}}};"]
    sheet = sheet.crop((0, 0, WIDTH, y + row))
    (folder / "assets").mkdir(exist_ok=True)
    Image.merge("LA", (Image.new("L", sheet.size, 255), sheet)).save(folder / "assets/letters.png", optimize=True)
    (folder / "letters.h").write_text("\n".join(lines) + "\n")
    print(f"{folder}/assets/letters.png: {sheet.width} x {sheet.height}, and letters.h")


if __name__ == "__main__":
    if sys.argv[1:] in (["-h"], ["--help"]) or len(sys.argv) < 3 or not all("=" in w and ":" in w for w in sys.argv[2:]):
        print(__doc__)
        sys.exit(0 if sys.argv[1:] in (["-h"], ["--help"]) else 2)
    make(Path(sys.argv[1]), sys.argv[2:])
