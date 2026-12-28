// Smooth text, boxes and signs at the TV's own 1920 x 1080, drawn by the processor into a page that lies over the picture
// (scene_finish in scene.h blends it in). The font is Spectral, words_font.h (SIL Open Font License 1.1).
// Each picture gives the whole list of what is to be seen: begin(), box(), text(), sign(), then paint(). Only tiles where the
// list differs from the last one are painted again, so a page that stands still costs no painting.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include "words.h"

namespace light {

enum Size { SMALL, BODY, LINE, HEAD, HUGE_, SIZES };
static const float PIXELS[SIZES] = {30, 36, 42, 58, 150};    // em heights; under 30 nobody reads from three metres
enum Sign { CROSS, CIRCLE, SQUARE, TRIANGLE, DISC, HEART, TICK, UP, DOWN, LENS_, GEAR_, DROP };

struct Letters {
    enum { WIDE = 1920, HIGH = 1080, TILE_W = 64, TILE_H = 60, ACROSS = WIDE / TILE_W, DOWN_ = HIGH / TILE_H, MOST = 2048, PHASES = 4 };
    enum Kind : uint8_t { BOX, LETTER, SIGN };
    struct Item { uint32_t color; int16_t x, y, w, h; uint16_t what; uint8_t kind, round, phase, size; uint16_t spare; };     // color: 0xAARRGGBB; no holes, so memcmp works
    struct Glyph { uint8_t *cover; int16_t left, top, w, h; bool made; };
    struct Line { int from, to; };
    Item items[2][MOST];
    int count[2] = {}, now = 0, painted = 0;                  // painted: tiles of the last picture
    Glyph glyphs[SIZES][WORDS_GLYPH_COUNT][PHASES] = {};
    int16_t ascii[128], kern[96][96];
    bool dry = false;                                         // only measure

    void open()
    {
        for (int c = 0; c < 128; c++) ascii[c] = words_find_glyph(c < 32 ? '?' : c);
        for (int l = 0; l < 96; l++) for (int r = 0; r < 96; r++) kern[l][r] = words_kern_value(l + 32, r + 32);
        for (int s = 0; s < HUGE_; s++) for (int c = 32; c < 127; c++) for (int p = 0; p < PHASES; p++) glyph(s, ascii[c], p);  // now, so that no picture has to wait for them
        for (const char *c = "ISLAND"; *c; c++) glyph(HUGE_, ascii[(int)*c], 0);
    }

    // ---- The list ----
    void begin() { now ^= 1, count[now] = 0; }
    void add(const Item &i) { if (!dry && count[now] < MOST) items[now][count[now]++] = i; }
    void box(float x, float y, float w, float h, int round, uint32_t color)
    {
        add({color, (int16_t)lroundf(x), (int16_t)lroundf(y), (int16_t)lroundf(w), (int16_t)lroundf(h), 0, BOX, (uint8_t)round, 0, 0, 0});
    }
    void sign(Sign what, float middleX, float middleY, float size, uint32_t color)
    {
        add({color, (int16_t)lroundf(middleX - size / 2), (int16_t)lroundf(middleY - size / 2), (int16_t)size, (int16_t)size, (uint16_t)what, SIGN, 0, 0, 0, 0});
    }
    // One letter of s; what the font has not becomes a question mark.
    static unsigned letter(const std::string &s, size_t &at)
    {
        int used = 1;
        unsigned code = '?';
        if (words_decode((const unsigned char *)s.c_str() + at, &used, &code) != 1) used = 1, code = '?';
        at += used;
        return code;
    }
    int find(unsigned code) const { if (code < 128) return ascii[code]; const int g = words_find_glyph(code); return g < 0 ? ascii['?'] : g; }
    int kerning(unsigned l, unsigned r) const { return !l ? 0 : l < 128 && r < 128 ? l < 32 || r < 32 ? 0 : kern[l - 32][r - 32] : words_kern_value(l, r); }
    // Letters from..to of s with their baseline at y; ink(i): the colour of the letter at byte i. Returns the width.
    template <class Ink> float letters(const std::string &s, int from, int to, float x, float y, Size size, Ink ink)
    {
        const float em = PIXELS[size] / 1000, start = x;
        unsigned before = 0;
        for (size_t at = from; at < (size_t)to && at < s.size();) {
            const int i = (int)at;
            const unsigned code = letter(s, at);
            const int g = find(code);
            x += kerning(before, code) * em, before = code;
            const int quarter = (int)floorf(x * PHASES + 0.5f);
            if (WORDS_GLYPHS[g].width && !dry) add({ink(i), (int16_t)(quarter >> 2), (int16_t)lroundf(y), 0, 0, (uint16_t)g, LETTER, 0, (uint8_t)(quarter & 3), (uint8_t)size, 0});
            x += WORDS_GLYPHS[g].advance * em;
        }
        return x - start;
    }
    float text(const std::string &s, float x, float y, Size size, uint32_t color) { return letters(s, 0, (int)s.size(), x, y, size, [=](int) { return color; }); }
    float width(const std::string &s, Size size, int from = 0, int to = 1 << 30)
    {
        const bool was = dry;
        dry = true;
        const float w = letters(s, from, to, 0, 0, size, [](int) { return 0u; });
        dry = was;
        return w;
    }
    // Breaks s into lines of at most 'wide' pixels; returns how many there are and gives at most 'most' of them.
    int wrap(const std::string &s, Size size, float wide, Line *lines, int most) const
    {
        const float em = PIXELS[size] / 1000;
        int n = 0;
        for (size_t at = 0; at < s.size();) {
            while (at < s.size() && s[at] == ' ') at++;
            if (at >= s.size()) break;
            const size_t from = at;
            size_t space = 0, to = s.size();
            float x = 0;
            unsigned before = 0;
            for (size_t next = at; next < s.size();) {
                const size_t here = next;
                const unsigned code = letter(s, next);
                if (code == ' ') space = here;
                x += (kerning(before, code) + WORDS_GLYPHS[find(code)].advance) * em, before = code;
                if (x > wide && code != ' ' && here > from) { to = space > from ? space : here; break; }
            }
            if (n < most) lines[n] = {(int)from, (int)to};
            n++, at = to;
        }
        return n;
    }

    // The narrowest width that gives no more lines than 'wide' does, so that no word is left alone on the last one.
    float even(const std::string &s, Size size, float wide) const
    {
        const int n = wrap(s, size, wide, nullptr, 0);
        float low = wide / 2;
        if (n < 2) return wide;
        while (wide - low > 8) { const float half = (low + wide) / 2; if (wrap(s, size, half, nullptr, 0) > n) low = half; else wide = half; }
        return wide;
    }

    // ---- Painting ----
    // The page: 0xAARRGGBB, colours already multiplied by A. ready(from, bytes) hears of each row of a tile that is written.
    template <class Ready> void paint(uint32_t *page, Ready ready)
    {
        bool torn[DOWN_][ACROSS] = {};
        const Item *a = items[now], *b = items[now ^ 1];
        const int n = count[now], m = count[now ^ 1];
        for (int i = 0; i < std::max(n, m); i++) {
            if (i < n && i < m && !memcmp(a + i, b + i, sizeof *a)) continue;
            if (i < n) tear(torn, a[i]);
            if (i < m) tear(torn, b[i]);
        }
        painted = 0;
        for (int ty = 0; ty < DOWN_; ty++)
            for (int tx = 0; tx < ACROSS; tx++) {
                if (!torn[ty][tx]) continue;
                int end = tx;
                while (end < ACROSS && torn[ty][end]) end++;
                const int x0 = tx * TILE_W, x1 = end * TILE_W, y0 = ty * TILE_H, y1 = y0 + TILE_H;
                for (int y = y0; y < y1; y++) memset(page + y * WIDE + x0, 0, (x1 - x0) * 4);
                for (int i = 0; i < n; i++) draw(page, a[i], x0, y0, x1, y1);
                for (int y = y0; y < y1; y++) ready(page + y * WIDE + x0, (size_t)(x1 - x0) * 4);
                painted += end - tx, tx = end;
            }
    }

private:
    struct Area { int x0, y0, x1, y1; };
    Area area(const Item &i)
    {
        if (i.kind != LETTER) return {i.x, i.y, i.x + i.w, i.y + i.h};
        const Glyph &g = glyph(i.size, i.what, i.phase);
        return {i.x + g.left, i.y - g.top, i.x + g.left + g.w, i.y - g.top + g.h};
    }
    void tear(bool (&torn)[DOWN_][ACROSS], const Item &i)
    {
        const Area r = area(i);
        if (r.x1 <= r.x0 || r.y1 <= r.y0) return;
        for (int y = std::max(0, r.y0 / TILE_H); y <= std::min<int>(DOWN_ - 1, (r.y1 - 1) / TILE_H); y++)
            for (int x = std::max(0, r.x0 / TILE_W); x <= std::min<int>(ACROSS - 1, (r.x1 - 1) / TILE_W); x++) torn[y][x] = true;
    }
    // How much of each pixel a letter covers, made once for each size and each quarter of a pixel.
    const Glyph &glyph(int size, int what, int phase)
    {
        Glyph &g = glyphs[size][what][phase];
        if (g.made) return g;
        g.made = true;
        const WordsGlyph &f = WORDS_GLYPHS[what];
        if (!f.width) return g;
        const float scale = PIXELS[size] / WORDS_GRID, sub = phase / (float)PHASES;
        const float heavy = size < HEAD ? 0.22f : size == HUGE_ ? 1.1f : 0;          // light letters on a dark ground look thinner than they are
        g.left = (int16_t)floorf(f.left * scale + sub), g.top = (int16_t)ceilf(f.top * scale);
        g.w = (int16_t)(ceilf((f.left + f.width) * scale + sub) - g.left), g.h = (int16_t)(ceilf(f.height * scale) + 1);
        g.cover = (uint8_t *)malloc(g.w * g.h);
        if (!g.cover) { g.w = g.h = 0; return g; }
        for (int y = 0; y < g.h; y++)
            for (int x = 0; x < g.w; x++) {
                const float u = (g.left + x + 0.5f - sub) / scale, v = (g.top - y - 0.5f) / scale;
                float d = w_field(what, u, v);
                if (size == HUGE_) {                          // far over the table's 32 steps: the mean of the field hides its steps
                    d = 0;
                    for (int k = 0; k < 25; k++) d += w_field(what, u + (k % 5 - 2) * 0.2f, v + (k / 5 - 2) * 0.2f) / 25;
                }
                d *= scale;
                g.cover[y * g.w + x] = (uint8_t)(255 * g_smooth(0, 1, g_sat(0.5f + (d + heavy) / WORDS_AA_PX)) + 0.5f);
            }
        return g;
    }
    static uint32_t parts(uint32_t pair, uint32_t a) { pair = (pair & 0xff00ff) * a + 0x800080; return (pair + (pair >> 8 & 0xff00ff)) >> 8 & 0xff00ff; }  // two colours times a / 255
    static uint32_t times(uint32_t c, uint32_t a) { return parts(c, a) | parts(c >> 8, a) << 8; }
    static uint32_t ready_(uint32_t color, uint32_t cover) { const uint32_t a = ((color >> 24) * cover + 127) / 255; return times((color & 0xffffff) | 0xff000000, a); }
    static void lay(uint32_t &to, uint32_t c) { to = c + (c >> 24 == 255 ? 0 : times(to, 255 - (c >> 24))); }
    void draw(uint32_t *page, const Item &i, int x0, int y0, int x1, int y1)
    {
        const Area r = area(i);
        x0 = std::max(x0, r.x0), y0 = std::max(y0, r.y0), x1 = std::min(x1, r.x1), y1 = std::min(y1, r.y1);
        if (x0 >= x1 || y0 >= y1 || !(i.color >> 24)) return;
        const uint32_t whole = ready_(i.color, 255);
        const Glyph *g = i.kind == LETTER ? &glyph(i.size, i.what, i.phase) : nullptr;
        const float round = i.round, half = i.w / 2.0f;
        for (int y = y0; y < y1; y++) {
            uint32_t *row = page + y * WIDE;
            if (i.kind == BOX) {
                const float dy = std::max(r.y0 + round - y - 0.5f, y + 0.5f - r.y1 + round);
                for (int x = x0; x < x1; x++) {
                    const float dx = std::max(r.x0 + round - x - 0.5f, x + 0.5f - r.x1 + round);
                    if (dy <= 0 || dx <= 0) { lay(row[x], whole); continue; }
                    const float cover = g_sat(round + 0.5f - sqrtf(dx * dx + dy * dy));
                    if (cover > 0) lay(row[x], ready_(i.color, (uint32_t)(cover * 255 + 0.5f)));
                }
            } else if (g) {
                const uint8_t *cover = g->cover + (y - r.y0) * g->w - r.x0;
                for (int x = x0; x < x1; x++) if (cover[x]) lay(row[x], ready_(i.color, cover[x]));
            } else
                for (int x = x0; x < x1; x++) {
                    const float cover = g_sat(0.5f + half * inside((Sign)i.what, (x + 0.5f - r.x0) / half - 1, (y + 0.5f - r.y0) / half - 1));
                    if (cover > 0) lay(row[x], ready_(i.color, (uint32_t)(cover * 255 + 0.5f)));
                }
        }
    }
    static float stroke(float x, float y, float ax, float ay, float bx, float by, float thick)
    {
        const float dx = bx - ax, dy = by - ay, t = g_sat(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy));
        return thick - hypotf(x - ax - dx * t, y - ay - dy * t);
    }
    // How far inside a sign a point is; the sign lies in -1 to 1, y down.
    static float inside(Sign what, float x, float y)
    {
        const float r = hypotf(x, y);
        switch (what) {
        case CROSS: return std::max(stroke(x, y, -0.7f, -0.7f, 0.7f, 0.7f, 0.14f), stroke(x, y, 0.7f, -0.7f, -0.7f, 0.7f, 0.14f));
        case CIRCLE: return 0.14f - fabsf(r - 0.78f);
        case SQUARE: return 0.14f - fabsf(std::max(fabsf(x), fabsf(y)) - 0.70f);
        case TRIANGLE: return std::max(std::max(stroke(x, y, 0, -0.8f, 0.82f, 0.62f, 0.14f), stroke(x, y, 0, -0.8f, -0.82f, 0.62f, 0.14f)), stroke(x, y, -0.82f, 0.62f, 0.82f, 0.62f, 0.14f));
        case DISC: return 0.98f - r;
        case HEART: {
            const float u = fabsf(x) * 0.62f, v = (0.88f - y) * 0.62f;           // two rounds and a point
            const float d = u + v > 1 ? hypotf(u - 0.25f, v - 0.75f) - 0.35355f : std::min(hypotf(u, v - 1), hypotf(u - 0.5f * std::max(u + v, 0.0f), v - 0.5f * std::max(u + v, 0.0f))) * (u > v ? 1.0f : -1.0f);
            return -d / 0.62f;
        }
        case TICK: return std::max(stroke(x, y, -0.7f, 0.05f, -0.2f, 0.55f, 0.13f), stroke(x, y, -0.2f, 0.55f, 0.75f, -0.5f, 0.13f));
        case UP: y = -y;                                                          // fall through
        case DOWN: return std::max(stroke(x, y, -0.65f, -0.3f, 0, 0.35f, 0.14f), stroke(x, y, 0, 0.35f, 0.65f, -0.3f, 0.14f));
        case LENS_: return std::max(0.11f - fabsf(r - 0.82f), stroke(x, y, -0.42f, 0.02f, 0.02f, -0.42f, 0.10f));
        case GEAR_: { const float teeth = 0.70f + 0.20f * g_sat(0.5f + 2.2f * cosf(atan2f(y, x) * 8)); return std::min(teeth - r, r - 0.30f); }
        case DROP: { const float d = 0.60f - hypotf(x, y - 0.32f), up = (y + 0.95f) * 0.44f - fabsf(x) * 0.90f; return y < 0.05f ? std::min(up, 0.6f) : d; }
        }
        return -1;
    }
};

}  // namespace light
