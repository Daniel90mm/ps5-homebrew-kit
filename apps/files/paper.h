// What the program paints on: all 1920 x 1080 dots of the TV, with smooth letters, round boxes and lines. Knows nothing of files.
// Letters come from assets/letters.png and letters.h: scripts/letters.py makes both from a font.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "assets.h"
#include "letters.h"

struct Paper {
    enum { W = 1920, H = 1080 };
    uint32_t dot[W * H];                         // 0xRRGGBB
    int left = 0, top = 0, right = W, bottom = H;    // nothing is painted outside

    void clip(int x, int y, int w, int h) { left = x < 0 ? 0 : x, top = y < 0 ? 0 : y, right = x + w > W ? (int)W : x + w, bottom = y + h > H ? (int)H : y + h; }
    void clip() { clip(0, 0, W, H); }

    static uint32_t mix(uint32_t a, uint32_t b, float t)     // t 0: a, 1: b
    {
        const uint32_t part = t <= 0 ? 0 : t >= 1 ? 256 : (uint32_t)(t * 256);
        const uint32_t rb = ((a & 0xff00ff) * (256 - part) + (b & 0xff00ff) * part) >> 8, g = ((a & 0xff00) * (256 - part) + (b & 0xff00) * part) >> 8;
        return (rb & 0xff00ff) | (g & 0xff00);
    }

    void box(int x, int y, int w, int h, uint32_t color, float strength = 1)
    {
        const int x0 = x > left ? x : left, x1 = x + w < right ? x + w : right;
        for (int j = y > top ? y : top; j < y + h && j < bottom; j++) span(j, x0, x1, color, strength);
    }

    void span(int y, int x0, int x1, uint32_t color, float strength = 1)
    {
        uint32_t *d = dot + y * W;
        if (strength >= 1) { for (int i = x0; i < x1; i++) d[i] = color; return; }
        const uint32_t part = strength <= 0 ? 0 : (uint32_t)(strength * 256), rb = (color & 0xff00ff) * part, g = (color & 0xff00) * part;
        for (int i = x0; i < x1; i++) d[i] = (((d[i] & 0xff00ff) * (256 - part) + rb) >> 8 & 0xff00ff) | (((d[i] & 0xff00) * (256 - part) + g) >> 8 & 0xff00);
    }

    // The distance to the edge gives each dot at the edge its share of the color. The middle of a row is one span: most dots are there.
    void round_box(float x, float y, float w, float h, float r, uint32_t color)
    {
        const float cx = x + w / 2, cy = y + h / 2;
        const int first = from(x, left), end = (int)fminf(ceilf(x + w + 1), (float)right);
        for (int j = from(y, top); j < y + h + 1 && j < bottom; j++) {
            const float dy = fmaxf(fabsf((float)j + 0.5f - cy) - h / 2 + r, 0), aside = fmaxf(r, 1);
            int flat = (int)ceilf(x + aside), after = (int)floorf(x + w - aside);
            flat = flat < first ? first : flat > end ? end : flat, after = after < flat ? flat : after > end ? end : after;
            for (int i = first; i < end; i++) {
                if (i == flat && after > flat) { span(j, flat, after, color, r + 0.5f - dy); i = after - 1; continue; }
                const float dx = fmaxf(fabsf((float)i + 0.5f - cx) - w / 2 + r, 0);
                const float in = r + 0.5f - (dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : fmaxf(dx, dy));
                if (in > 0) dot[j * W + i] = mix(dot[j * W + i], color, in);
            }
        }
    }

    void line(float x0, float y0, float x1, float y1, float thick, uint32_t color)       // with round ends
    {
        const float dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy, r = thick / 2;
        for (int j = from(fminf(y0, y1) - r, top); j < fmaxf(y0, y1) + r + 1 && j < bottom; j++)
            for (int i = from(fminf(x0, x1) - r, left); i < fmaxf(x0, x1) + r + 1 && i < right; i++) {
                const float px = (float)i + 0.5f - x0, py = (float)j + 0.5f - y0, t = length > 0 ? fminf(fmaxf((px * dx + py * dy) / length, 0), 1) : 0;
                const float in = r + 0.5f - hypotf(px - t * dx, py - t * dy);
                if (in > 0) dot[j * W + i] = mix(dot[j * W + i], color, in);
            }
    }

    void ring(float cx, float cy, float radius, float thick, uint32_t color)
    {
        const float out = radius + thick;
        for (int j = from(cy - out, top); j < cy + out && j < bottom; j++)
            for (int i = from(cx - out, left); i < cx + out && i < right; i++) {
                const float in = thick / 2 + 0.5f - fabsf(hypotf((float)i + 0.5f - cx, (float)j + 0.5f - cy) - radius);
                if (in > 0) dot[j * W + i] = mix(dot[j * W + i], color, in);
            }
    }

    // The next letter of UTF-8 text, and moves on. 0: not UTF-8, which is one byte and is shown as a box.
    static uint32_t next(const char *&s)
    {
        const uint8_t *b = (const uint8_t *)s;
        const int more = b[0] < 0x80 ? 0 : b[0] >= 0xc2 && b[0] < 0xe0 ? 1 : b[0] >= 0xe0 && b[0] < 0xf0 ? 2 : b[0] >= 0xf0 && b[0] < 0xf5 ? 3 : -1;
        s++;
        if (more <= 0) return more ? 0 : b[0];
        uint32_t code = b[0] & (0x3fu >> more);
        for (int i = 1; i <= more; i++) {
            if ((b[i] & 0xc0) != 0x80) return 0;
            code = code << 6 | (b[i] & 0x3fu);
        }
        s += more;
        return code;
    }

    static const Letter &find(const Letters &l, uint32_t code)
    {
        int low = 0, high = l.count - 1;
        while (low <= high) {
            const int middle = (low + high) / 2;
            if (l.letter[middle].code == code) return l.letter[middle];
            if (l.letter[middle].code < code) low = middle + 1; else high = middle - 1;
        }
        return l.letter[0];
    }

    static int width(const Letters &l, const char *s, const char *end = nullptr)
    {
        int pen = 0;
        while (*s && (!end || s < end)) pen += find(l, next(s)).step;
        return (pen + 63) >> 6;
    }

    // As much of s as fits in so many dots. Gives where it ends; at least one letter, or a loop over it would never end.
    static const char *fits(const Letters &l, const char *s, int most)
    {
        int pen = 0;
        for (const char *at = s; *at;) {
            const char *start = at;
            pen += find(l, next(at)).step;
            if (pen > most * 64 && start > s) return start;
            if (!*at) return at;
        }
        return s;
    }

    // y: the line that the letters stand on. Gives where the next letter would go.
    int text(int x, int y, const Letters &l, uint32_t color, const char *s, const char *end = nullptr)
    {
        int pen = x * 64;
        while (*s && (!end || s < end)) {
            const Letter &g = find(l, next(s));
            const int gx = ((pen + 32) >> 6) + g.left, gy = y + g.top;
            for (int j = gy < top ? top - gy : 0; j < g.h && gy + j < bottom; j++) {
                const uint32_t *from = picture_letters.dot + (g.y + j) * picture_letters.w + g.x;
                for (int i = gx < left ? left - gx : 0; i < g.w && gx + i < right; i++) {
                    uint32_t &d = dot[(gy + j) * W + gx + i];
                    if (const uint32_t in = from[i] >> 24) d = in == 255 ? color : mix(d, color, (float)in / 255);
                }
            }
            pen += g.step;
        }
        return (pen + 63) >> 6;
    }

    int text_right(int x, int y, const Letters &l, uint32_t color, const char *s) { return text(x - width(l, s), y, l, color, s); }

    int text_short(int x, int y, const Letters &l, uint32_t color, const char *s, int most)      // too long: ends in three dots
    {
        if (width(l, s) <= most) return text(x, y, l, color, s);
        return text(text(x, y, l, color, s, fits(l, s, most - width(l, "…"))), y, l, color, "…");
    }

private:
    static int from(float edge, int limit) { const int i = (int)floorf(edge) - 1; return i > limit ? i : limit; }
};
