#!/usr/bin/env python3
"""Build words_font.h: a multi-channel signed distance font table for words.h.

  uv run --with fonttools --with numpy words_font.py words_font.h

The font is Spectral Regular (weight 400), by Production Type, under the SIL Open Font License 1.1.
Copyright 2017 The Spectral Project Authors (https://github.com/productiontype/Spectral).
It is fetched from the public Google Fonts repository and never committed; only this generated
header is committed. Both files are checked against the recorded SHA-256 sums before use.

  Font URL:    https://raw.githubusercontent.com/google/fonts/d50d12f162efc7bde4ce60f64b03949c56c9f317/ofl/spectral/Spectral-Regular.ttf
  Font SHA:    c89021dc20720c8d0dcf40b0b2f6e00c13665fa8041717f581396f51b8c78f5d
  OFL URL:     https://raw.githubusercontent.com/google/fonts/d50d12f162efc7bde4ce60f64b03949c56c9f317/ofl/spectral/OFL.txt
  OFL SHA:     501d6ceca8e552630fe3aa9442b9a818565680a1a2f79f3fb8c13d6f309a9e98

The table covers U+0020 to U+007E and the Latin letters in U+00A0 to U+017F, which includes
the Danish letters AE, OE, AA and their lower case forms. Each glyph is an RGB signed distance
field (three-channel MSDF, median reconstruction) at 32 pixels per em with a 3.5 pixel spread and
4 pixels of padding. Kerning pairs come from the font's Latin GPOS kern feature.
"""
import hashlib
import sys
import tempfile
import unicodedata
import urllib.request
from pathlib import Path

FONT_URL = "https://raw.githubusercontent.com/google/fonts/d50d12f162efc7bde4ce60f64b03949c56c9f317/ofl/spectral/Spectral-Regular.ttf"
FONT_SHA = "c89021dc20720c8d0dcf40b0b2f6e00c13665fa8041717f581396f51b8c78f5d"
OFL_URL = "https://raw.githubusercontent.com/google/fonts/d50d12f162efc7bde4ce60f64b03949c56c9f317/ofl/spectral/OFL.txt"
OFL_SHA = "501d6ceca8e552630fe3aa9442b9a818565680a1a2f79f3fb8c13d6f309a9e98"

GRID = 32          # distance field pixels per em
SPREAD = 3.5       # distance pixels from the edge to 0 or 1
PAD = 4            # padding around the outline in grid pixels
QUAD_STEPS = 8
CUBIC_STEPS = 10


def fetch(url, expected, folder, name):
    """Fetch one source file and refuse anything whose SHA-256 is not the recorded one."""
    path = folder / name
    try:
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read()
    except OSError as error:
        raise SystemExit(f"cannot fetch {url}: {error}")
    actual = hashlib.sha256(data).hexdigest()
    if actual != expected:
        raise SystemExit(f"{url}: SHA-256 is {actual}, expected {expected}")
    path.write_bytes(data)
    return path


def wanted_codes(cmap):
    codes = [cp for cp in range(0x20, 0x7F) if cp in cmap]
    for cp in range(0xA0, 0x180):
        if cp in cmap and unicodedata.category(chr(cp)).startswith("L"):
            codes.append(cp)
    return sorted(set(codes))


def decode_glyph(ttfont, code, upem):
    """Record one glyph as contours of edges: ('line', p0, p1), ('quad', p0, c, p1), ('cubic', ...)."""
    from fontTools.pens.recordingPen import DecomposingRecordingPen

    name = ttfont.getBestCmap()[code]
    glyph_set = ttfont.getGlyphSet()
    pen = DecomposingRecordingPen(glyph_set)
    glyph_set[name].draw(pen)
    k = 1000.0 / upem
    contours = []
    edges = []
    current = None
    started = None

    def point(p):
        return (p[0] * k, p[1] * k)

    def finish():
        nonlocal edges, current, started
        if edges:
            if current is not None and started is not None:
                if abs(current[0] - started[0]) > 1e-6 or abs(current[1] - started[1]) > 1e-6:
                    edges.append(("line", current, started))
            contours.append(edges)
        edges = []
        current = None
        started = None

    for op, args in pen.value:
        if op == "moveTo":
            if edges:
                finish()
            started = point(args[0])
            current = started
        elif op == "lineTo":
            p = point(args[0])
            edges.append(("line", current, p))
            current = p
        elif op == "qCurveTo":
            pts = list(args)
            if pts[-1] is None:
                ctrl = [point(p) for p in pts[:-1]]
                if not ctrl:
                    continue
                end = ((ctrl[-1][0] + ctrl[0][0]) * 0.5, (ctrl[-1][1] + ctrl[0][1]) * 0.5)
                if current is None:
                    current = end
                    started = end
                run = ctrl + [ctrl[0]]
            else:
                end = point(pts[-1])
                ctrl = [point(p) for p in pts[:-1]]
                run = ctrl
            p0 = current
            for i, c in enumerate(run):
                if i < len(run) - 1:
                    nxt = run[i + 1]
                    p1 = ((c[0] + nxt[0]) * 0.5, (c[1] + nxt[1]) * 0.5)
                else:
                    p1 = end
                edges.append(("quad", p0, c, p1))
                p0 = p1
            current = end
        elif op == "curveTo":
            c1, c2, end = (point(p) for p in args)
            edges.append(("cubic", current, c1, c2, end))
            current = end
        elif op == "closePath":
            finish()
        elif op == "endPath":
            finish()
    if edges:
        finish()
    return contours


def flatten(edge):
    kind = edge[0]
    if kind == "line":
        return [edge[1], edge[2]]
    if kind == "quad":
        _, p0, c, p1 = edge
        out = []
        for i in range(QUAD_STEPS + 1):
            t = i / QUAD_STEPS
            u = 1.0 - t
            out.append((u * u * p0[0] + 2 * u * t * c[0] + t * t * p1[0],
                        u * u * p0[1] + 2 * u * t * c[1] + t * t * p1[1]))
        return out
    _, p0, c1, c2, p1 = edge
    out = []
    for i in range(CUBIC_STEPS + 1):
        t = i / CUBIC_STEPS
        u = 1.0 - t
        out.append((u * u * u * p0[0] + 3 * u * u * t * c1[0] + 3 * u * t * t * c2[0] + t * t * t * p1[0],
                    u * u * u * p0[1] + 3 * u * u * t * c1[1] + 3 * u * t * t * c2[1] + t * t * t * p1[1]))
    return out


def unit(dx, dy):
    length = (dx * dx + dy * dy) ** 0.5
    if length < 1e-9:
        return (0.0, 0.0)
    return (dx / length, dy / length)


def edge_tangents(edge):
    if edge[0] == "line":
        p0, p1 = edge[1], edge[2]
        u = unit(p1[0] - p0[0], p1[1] - p0[1])
        return u, u
    if edge[0] == "quad":
        _, p0, c, p1 = edge
        return unit(c[0] - p0[0], c[1] - p0[1]), unit(p1[0] - c[0], p1[1] - c[1])
    _, p0, c1, c2, p1 = edge
    return unit(c1[0] - p0[0], c1[1] - p0[1]), unit(p1[0] - c2[0], p1[1] - c2[1])


def corner_angle(e0, e1):
    _, out0 = edge_tangents(e0)
    in1, _ = edge_tangents(e1)
    dot = max(-1.0, min(1.0, out0[0] * in1[0] + out0[1] * in1[1]))
    return dot < 0.8660254  # more than 30 degrees


PAIR_COLORS = (0x3, 0x6, 0x5)  # RG, GB, RB: every edge carries two channels


def color_contours(contours, seed):
    """Give each edge two channels, changing the pair at each edge so corners stay distinct."""
    colored = []
    for ci, edges in enumerate(contours):
        if not edges:
            continue
        n = len(edges)
        colors = []
        index = (seed + ci) % 3
        for i in range(n):
            if i == n - 1 and n > 1:
                next_index = (index + 1) % 3
                if corner_angle(edges[-1], edges[0]) and PAIR_COLORS[next_index] == colors[0]:
                    next_index = (index + 2) % 3
                index = next_index
            elif i > 0:
                index = (index + 1) % 3
            colors.append(PAIR_COLORS[index])
        colored.append(list(zip(edges, colors)))
    return colored


def glyph_sdf(contours, seed):
    """Return (left, top, width, height, bytes) for one glyph in grid pixels, RGB packed in rows."""
    import numpy as np

    colored = color_contours(contours, seed)
    segments = []  # (a, b, color)
    lines = []
    all_points = []
    for edges in colored:
        for edge, color in edges:
            poly = flatten(edge)
            for a, b in zip(poly[:-1], poly[1:]):
                segments.append((a, b, color))
                lines.append((a, b))
                all_points.append(a)
    if not segments:
        return 0, 0, 0, 0, []
    xs = [p[0] for p in all_points]
    ys = [p[1] for p in all_points]
    gx0 = min(xs) * GRID / 1000.0
    gx1 = max(xs) * GRID / 1000.0
    gy0 = min(ys) * GRID / 1000.0
    gy1 = max(ys) * GRID / 1000.0
    left = int(np.floor(gx0)) - PAD
    right = int(np.ceil(gx1)) + PAD
    bottom = int(np.floor(gy0)) - PAD
    top = int(np.ceil(gy1)) + PAD
    width = max(1, right - left)
    height = max(1, top - bottom)
    gxs = (np.arange(width, dtype=np.float64) + left) * (1000.0 / GRID)
    gys = (top - np.arange(height, dtype=np.float64)) * (1000.0 / GRID)
    px, py = np.meshgrid(gxs, gys)
    pts = np.stack([px.ravel(), py.ravel()], axis=1)

    # Nonzero winding for inside test, using all flattened segments.
    winding = np.zeros(len(pts), dtype=np.int32)
    for (ax, ay), (bx, by) in lines:
        upward = (ay <= pts[:, 1]) & (by > pts[:, 1])
        downward = (ay > pts[:, 1]) & (by <= pts[:, 1])
        cross = (bx - ax) * (pts[:, 1] - ay) - (by - ay) * (pts[:, 0] - ax)
        winding += np.where(upward & (cross > 0), 1, 0).astype(np.int32)
        winding -= np.where(downward & (cross < 0), 1, 0).astype(np.int32)
    inside = winding != 0

    seg_a = np.array([s[0] for s in segments], dtype=np.float64)
    seg_b = np.array([s[1] for s in segments], dtype=np.float64)
    seg_c = np.array([s[2] for s in segments], dtype=np.int32)
    ab = seg_b - seg_a
    ab_len2 = np.maximum((ab * ab).sum(axis=1), 1e-12)
    channels = []
    for color in range(3):
        mask = (seg_c & (1 << color)) != 0
        if not mask.any():
            mask = np.ones(len(segments), dtype=bool)
        a = seg_a[mask]
        b = ab[mask]
        len2 = ab_len2[mask]
        min_sq = np.full(len(pts), np.inf, dtype=np.float64)
        for i in range(len(a)):
            ap = pts - a[i]
            t = np.clip((ap @ b[i]) / len2[i], 0.0, 1.0)
            diff = ap - t[:, None] * b[i]
            d2 = (diff * diff).sum(axis=1)
            np.minimum(min_sq, d2, out=min_sq)
        dist = np.sqrt(min_sq)
        signed = np.where(inside, dist, -dist) * (GRID / 1000.0)
        encoded = 0.5 - signed / (2.0 * SPREAD)
        channels.append(np.clip(np.rint(encoded * 255.0), 0, 255).astype(np.uint8))
    packed = (channels[0].astype(np.uint32) |
              (channels[1].astype(np.uint32) << 8) |
              (channels[2].astype(np.uint32) << 16)).astype(np.uint32)
    return left, top, width, height, [int(v) for v in packed.tolist()]


def latin_kern_lookups(ttfont):
    gpos = ttfont["GPOS"].table
    latn = None
    for script in gpos.ScriptList.ScriptRecord:
        if script.ScriptTag == "latn":
            latn = script.Script
            break
    if latn is None:
        raise SystemExit("font has no Latin script in GPOS")
    records = gpos.FeatureList.FeatureRecord
    indices = []
    lang = latn.DefaultLangSys
    if lang is not None:
        for fi in lang.FeatureIndex:
            if records[fi].FeatureTag == "kern":
                for li in records[fi].Feature.LookupListIndex:
                    if li not in indices:
                        indices.append(li)
    if not indices:
        raise SystemExit("font has no Latin kern feature in GPOS")
    return indices


def kerning(ttfont, wanted):
    """Collect Latin kern pairs for wanted codepoints, in 1000 units per em."""
    from fontTools.ttLib.tables import otTables

    cmap = ttfont.getBestCmap()
    upem = ttfont["head"].unitsPerEm
    scale = 1000.0 / upem
    name_of = {cp: cmap[cp] for cp in wanted if cp in cmap}
    glyphs = set(name_of.values())
    pairs = {}
    gpos = ttfont["GPOS"].table
    for li in latin_kern_lookups(ttfont):
        lookup = gpos.LookupList.Lookup[li]
        for sub in lookup.SubTable:
            table = sub
            if lookup.LookupType == 9:
                table = sub.ExtSubTable
            if not isinstance(table, otTables.PairPos):
                continue
            coverage = set(table.Coverage.glyphs)
            if table.Format == 1:
                for glyph_name, pair_set in zip(table.Coverage.glyphs, table.PairSet):
                    if glyph_name not in glyphs:
                        continue
                    for record in pair_set.PairValueRecord:
                        if record.SecondGlyph not in glyphs or record.Value1 is None:
                            continue
                        value = record.Value1.XAdvance or 0
                        if value:
                            key = (glyph_name, record.SecondGlyph)
                            pairs[key] = pairs.get(key, 0) + value
            else:
                class1 = table.ClassDef1.classDefs
                class2 = table.ClassDef2.classDefs
                for left in glyphs:
                    if left not in coverage:
                        continue
                    c1 = class1.get(left, 0)
                    if c1 >= len(table.Class1Record):
                        continue
                    record1 = table.Class1Record[c1]
                    for right in glyphs:
                        c2 = class2.get(right, 0)
                        if c2 >= len(record1.Class2Record):
                            continue
                        v1 = record1.Class2Record[c2].Value1
                        if v1 is not None and v1.XAdvance:
                            key = (left, right)
                            pairs[key] = pairs.get(key, 0) + v1.XAdvance
    reverse = {name: cp for cp, name in name_of.items()}
    result = []
    for (left, right), value in pairs.items():
        if left in reverse and right in reverse:
            scaled = int(round(value * scale))
            if scaled:
                result.append((reverse[left], reverse[right], scaled))
    result.sort(key=lambda item: (item[0] << 16) | item[1])
    return result


def build(font_path):
    from fontTools.ttLib import TTFont

    font = TTFont(str(font_path))
    upem = font["head"].unitsPerEm
    cmap = font.getBestCmap()
    wanted = wanted_codes(cmap)
    hmtx = font["hmtx"].metrics
    glyphs = []
    atlas = []
    for code in wanted:
        name = cmap[code]
        advance = int(round(hmtx[name][0] * 1000.0 / upem))
        contours = decode_glyph(font, code, upem)
        left, top, width, height, bits = glyph_sdf(contours, code % 3)
        at = len(atlas)
        atlas += bits
        glyphs.append((code, advance, left, top, width, height, at))
    return glyphs, atlas, kerning(font, wanted)


def write_header(path, glyphs, atlas, kern):
    lines = []
    lines.append("/* Generated by words_font.py. Do not edit. */")
    lines.append("/* Font: Spectral Regular (weight 400), by Production Type. */")
    lines.append("/* Copyright 2017 The Spectral Project Authors (https://github.com/productiontype/Spectral). */")
    lines.append(f"/* Source: {FONT_URL} */")
    lines.append(f"/* Font SHA-256: {FONT_SHA} */")
    lines.append(f"/* License: SIL Open Font License 1.1 (OFL.txt). {OFL_URL} */")
    lines.append(f"/* OFL.txt SHA-256: {OFL_SHA} */")
    lines.append(f"/* Coverage: U+0020..U+007E and Latin letters in U+00A0..U+017F, including Danish. */")
    lines.append(f"/* MSDF: {GRID} grid pixels per em, spread {SPREAD:g} pixels, {PAD} pixels padding, RGB in low 24 bits. */")
    lines.append("#pragma once")
    lines.append("")
    lines.append("typedef struct WordsGlyph {")
    lines.append("    unsigned code;")
    lines.append("    short advance;   /* 1/1000 em */")
    lines.append("    short left, top; /* padded quad corner in grid pixels, y up */")
    lines.append("    unsigned short width, height;")
    lines.append("    unsigned at;     /* first texel in WORDS_ATLAS */")
    lines.append("} WordsGlyph;")
    lines.append("")
    lines.append("typedef struct WordsKern {")
    lines.append("    unsigned pair;   /* left code << 16 | right code */")
    lines.append("    short value;     /* 1/1000 em, added to the left advance */")
    lines.append("} WordsKern;")
    lines.append("")
    lines.append("#ifdef __OPENCL_C_VERSION__")
    lines.append("#define WORDS_TABLE __constant")
    lines.append("#else")
    lines.append("#define WORDS_TABLE static const __attribute__((unused))")
    lines.append("#endif")
    lines.append("")
    lines.append(f"#define WORDS_GRID {GRID}")
    lines.append(f"#define WORDS_SPREAD {SPREAD:.1f}f")
    lines.append("")
    lines.append("WORDS_TABLE WordsGlyph WORDS_GLYPHS[] = {")
    for code, advance, left, top, width, height, at in glyphs:
        lines.append(f"    {{{code},{advance},{left},{top},{width},{height},{at}}},")
    lines.append("};")
    lines.append(f"#define WORDS_GLYPH_COUNT {len(glyphs)}")
    lines.append("")
    lines.append("#ifndef __OPENCL_C_VERSION__")
    lines.append("WORDS_TABLE WordsKern WORDS_KERN[] = {")
    for left, right, value in kern:
        lines.append(f"    {{0x{(left << 16) | right:08x}u,{value}}},")
    lines.append("};")
    lines.append(f"#define WORDS_KERN_COUNT {len(kern)}")
    lines.append("#endif")
    lines.append("")
    lines.append("WORDS_TABLE unsigned int WORDS_ATLAS[] = {")
    for i in range(0, len(atlas), 10):
        lines.append("    " + ",".join(f"0x{v:06x}" for v in atlas[i:i + 10]) + ",")
    lines.append("};")
    lines.append(f"#define WORDS_ATLAS_COUNT {len(atlas)}")
    lines.append("")
    path.write_text("\n".join(lines), encoding="ascii")
    return len(glyphs), len(atlas), len(kern)


def main():
    if len(sys.argv) != 2 or sys.argv[1].startswith("-"):
        print(__doc__)
        return 0 if sys.argv[1:] in (["-h"], ["--help"]) else 2
    out = Path(sys.argv[1])
    with tempfile.TemporaryDirectory(prefix="words-font-") as tmp:
        folder = Path(tmp)
        font_path = fetch(FONT_URL, FONT_SHA, folder, "Spectral-Regular.ttf")
        fetch(OFL_URL, OFL_SHA, folder, "OFL.txt")
        glyphs, atlas, kern = build(font_path)
    count, texels, pairs = write_header(out, glyphs, atlas, kern)
    print(f"{out}: {count} glyphs, {texels} MSDF texels ({texels * 4} bytes), {pairs} kerning pairs")
    return 0


if __name__ == "__main__":
    sys.exit(main())
