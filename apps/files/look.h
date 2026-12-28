// What all screens share: the colors, the places, and the small signs.
#pragma once
#include <stdio.h>
#include "paper.h"

// Every color of the program. The bar is the only bright one, so the eye finds it from the sofa.
enum Color : uint32_t { PAPER = 0x0f1a17, RAISED = 0x182723, EDGE = 0x30443d, INK = 0xf3eedf, SOFT = 0xa3b7ad, LEAF = 0x7cc6a2, BAR = 0xf3cf73, ON_BAR = 0x14211d,
    FOLDERS = 0x285946, FILES = 0x2f4c68 };
enum { LEFT = 96, RIGHT = 1824, TOP = 232, HINTS = 1008 };

static void size_words(char *out, size_t room, int64_t bytes)
{
    static const char *const unit[] = {"KB", "MB", "GB", "TB"};
    if (bytes < 1000) { snprintf(out, room, "%d B", (int)bytes); return; }
    double n = (double)bytes / 1000;
    int u = 0;
    while (n >= 999.5 && u < 3) n /= 1000, u++;
    snprintf(out, room, n < 9.95 ? "%.1f %s" : "%.0f %s", n, unit[u]);
}

static void folder_sign(Paper &p, float x, float y, uint32_t color)
{
    p.round_box(x, y, 16, 12, 4, color);
    p.round_box(x, y + 5, 36, 25, 4, color);
}
static void file_sign(Paper &p, float x, float y, uint32_t color)
{
    const float t = 3;
    p.line(x + 6, y, x + 20, y, t, color), p.line(x + 20, y, x + 30, y + 10, t, color), p.line(x + 30, y + 10, x + 30, y + 31, t, color);
    p.line(x + 30, y + 31, x + 6, y + 31, t, color), p.line(x + 6, y + 31, x + 6, y, t, color);
    p.line(x + 13, y + 16, x + 23, y + 16, t, color), p.line(x + 13, y + 23, x + 23, y + 23, t, color);
}

enum Sign { CROSS, CIRCLE, SQUARE, TRIANGLE, SHOULDERS, OPTIONS };
static int hint(Paper &p, int x, Sign sign, const char *words)
{
    const float cx = (float)x + 20, cy = (float)HINTS;
    if (sign == SHOULDERS || sign == OPTIONS) {
        const char *name = sign == OPTIONS ? "hold Options" : "L1 R1";
        const int w = Paper::width(small, name) + 32;
        p.round_box((float)x, cy - 22, (float)w, 44, 12, EDGE);
        p.text(x + 16, HINTS + 9, small, INK, name);
        return p.text(x + w + 14, HINTS + 9, small, SOFT, words) + 48;
    }
    p.round_box(cx - 22, cy - 22, 44, 44, 22, EDGE);
    if (sign == CROSS) p.line(cx - 7, cy - 7, cx + 7, cy + 7, 3.5f, INK), p.line(cx + 7, cy - 7, cx - 7, cy + 7, 3.5f, INK);
    if (sign == CIRCLE) p.ring(cx, cy, 8.5f, 3.5f, INK);
    if (sign == SQUARE) p.line(cx - 8, cy - 8, cx + 8, cy - 8, 3.5f, INK), p.line(cx + 8, cy - 8, cx + 8, cy + 8, 3.5f, INK), p.line(cx + 8, cy + 8, cx - 8, cy + 8, 3.5f, INK), p.line(cx - 8, cy + 8, cx - 8, cy - 8, 3.5f, INK);
    if (sign == TRIANGLE) p.line(cx, cy - 10, cx + 10, cy + 7, 3.5f, INK), p.line(cx + 10, cy + 7, cx - 10, cy + 7, 3.5f, INK), p.line(cx - 10, cy + 7, cx, cy - 10, 3.5f, INK);
    return p.text(x + 56, HINTS + 9, small, SOFT, words) + 48;
}
