// What the game looks like: a 480 x 270 picture of colour numbers, shown 4 times as large. The hour of
// the day is only a change of palette, and lamps keep their own. No PS4 calls.
#pragma once
#include <stdlib.h>
#include "art.h"
#include "guide.h"
#include "weather.h"
#include "story_view.h"
#include "chronicle.h"
#include "modes.h"
#include "inspect.h"

namespace isle {

static const int LOW_W = 480, LOW_H = 270, SCALE = 4;

static const int LAND_W_ = MAP_W * TILE, LAND_H_ = MAP_H * TILE;
struct View;
// feel.h, at the end
static void mist(View &v, const Game &g, float much);
static void rain(View &v, const Game &g, const Weather &w);
static void puddles(View &v, const Game &g, const Weather &w);
static void reflections(View &v, const Game &g);
static void playerPrints(View &v, const Game &g);
static void lighthouseBeam(View &v, const Game &g);
static void gusts(View &v, const Game &g, const Weather &w);
static void glitter(View &v, const Game &g);
static void coming(View &v, const Game &g);
static void develop(const View &v, uint32_t *out);
static void bench_(View &v, int x, int y);
static void work(View &v, const Game &g, int who, int x, int y);
static void sung(View &v, const std::string &s, int x, int y, float now, char color, char lit, int columns);
static void singing(View &v, const Game &g);
static void whistled(View &v, const Game &g);
static void map(View &v, const Game &g, int x, int y);
static void staff(View &v, const Game &g, int x, int y);

struct View {
    Weather air;                                   // of this picture
    uint8_t px[LOW_H][LOW_W], light[LOW_H][LOW_W];  // light: lamps, shadow and fog, see below
    int camX = 0, camY = 0;
    bool safeZone = false;                         // 5% TV overscan action-safe inset (true on PS4)
    bool over = false;                             // the platform draws the island itself (platform.h), and this drawing lies over it:
    bool empty = false;                            // a pixel that nothing was drawn on has 0 in its top byte, a dimmed one 0x80
    bool pages = false;                            // with 'over': the platform also writes the words, choices and menus over its island
    bool skip3dBadge = false;                      // internal: relocate view3d.h corner badge when safeZone is active
    int safeX() const { return safeZone ? 24 : 0; }
    int safeY() const { return safeZone ? 14 : 0; }

    // ---- Drawing in colour numbers ----
    void dot(int x, int y, uint8_t c)
    {
        if (x >= 0 && y >= 0 && x < LOW_W && y < LOW_H) px[y][x] = c, light[y][x] &= 15;  // what is drawn stands out of the shadow
    }
    void box(int x, int y, int w, int h, char c)
    {
        const uint8_t v = ink(c);
        for (int j = std::max(0, y); j < std::min(LOW_H, y + h); j++)
            for (int i = std::max(0, x); i < std::min(LOW_W, x + w); i++) px[j][i] = v, light[j][i] &= 15;
    }
    static char darker(char c)
    {
        static const char *const PAIRS = "iQbdpUFlyqgDuQkjjbqZwVdn";
        for (const char *p = PAIRS; *p; p += 2) if (*p == c) return p[1];
        return c;
    }
    // A text pixel map; a look replaces letters (a person's own colours) and shades them on the right.
    // edge: everything in this one ink.
    void blit(const char *const *rows, int n, int x, int y, int scale = 1, bool mirror = false, const Look *look = NULL, char edge = 0)
    {
        for (int j = 0; j < n; j++) {
            const int w = strlen(rows[j]);
            for (int i = 0; i < w; i++) {
                char c = rows[j][mirror ? w - 1 - i : i];
                if (c == '.') continue;
                if (edge) c = edge;
                else if (look && strchr("hxzk", c)) {
                    const bool side = i + 1 >= w || rows[j][mirror ? w - 2 - i : i + 1] == '.';
                    c = c == 'h' ? look->hair : c == 'x' ? look->shirt : c == 'z' ? look->legs : look->skin;
                    if (side) c = darker(c);
                }
                if (scale == 1) dot(x + i, y + j, ink(c));
                else box(x + i * scale, y + j * scale, scale, scale, c);
            }
        }
    }
    template <int N> void art(const char *const (&rows)[N], int x, int y, int scale = 1, bool mirror = false) { blit(rows, N, x, y, scale, mirror); }

    static int tail(char c) { return c && strchr("gjpqy,;", c) ? 2 : 0; }
    void text(const char *s, int n, int x, int y, char color, int scale = 1)
    {
        if (skip3dBadge && n == 9 && x == LOW_W - 64 && (y == 25 || y == 7) && scale == 1) return;
        for (int i = 0; i < n && s[i]; i++, x += 6 * scale) {
            const int c = (unsigned char)s[i];
            const char *g = FONT[c >= 32 && c < 127 ? c - 32 : '?' - 32];
            for (int row = 0; row < 7; row++)
                for (int col = 0; col < 5; col++)
                    if (g[row * 6 + col] == '#') box(x + col * scale, y + (row + tail(c)) * scale, scale, scale, color);
        }
    }
    void text(const std::string &s, int x, int y, char color, int scale = 1) { text(s.c_str(), s.size(), x, y, color, scale); }
    void middle(const std::string &s, int y, char color, int scale = 1)
    {
        text(s, (LOW_W - (int)s.size() * 6 * scale) / 2, y, color, scale);
    }
    // Words in lines of at most 'columns': the first 'shown' letters, lines skip to skip + most. Returns the lines.
    int wrap(const std::string &s, int x, int y, int columns, char color, int shown = 1 << 30, int most = 99, int skip = 0)
    {
        int line = 0;
        for (size_t at = 0; at < s.size(); line++) {
            while (at < s.size() && s[at] == ' ') at++;
            size_t end = std::min(s.size(), at + columns);
            if (end < s.size()) {
                const size_t space = s.rfind(' ', end);
                if (space != std::string::npos && space > at) end = space;
            }
            if (line >= skip && line < skip + most && (int)at < shown)
                text(s.c_str() + at, std::min<int>(end - at, shown - at), x, y + (line - skip) * 11, color);
            at = end;
        }
        return line;
    }
    void panel(int x, int y, int w, int h)
    {
        if (skip3dBadge && x == LOW_W - 68 && w == 64 && h == 13 && (y == 22 || y == 4)) return;
        box(x + 2, y, w - 4, h, 'N'), box(x, y + 2, w, h - 4, 'N');
        box(x + 2, y + 1, w - 4, 1, 'E'), box(x + 2, y + h - 2, w - 4, 1, 'E');
        box(x + 1, y + 2, 1, h - 4, 'E'), box(x + w - 2, y + 2, 1, h - 4, 'E');
    }

    // ---- Light: the low 4 bits say how much a lamp gives, the next 2 how deep a shadow lies, the top 2 how thick the fog is ----
    static float dither(int x, int y)
    {
        static const uint8_t ORDER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        return (ORDER[y & 3][x & 3] + 0.5f) / 16;
    }
    void shine(int x, int y, float level)  // 0 to 1
    {
        if (x < 0 || y < 0 || x >= LOW_W || y >= LOW_H) return;
        const int l = std::min(15, (int)(level * 7 + dither(x + camX, y + camY)) * 2);  // few steps, dithered
        if (l > (light[y][x] & 15)) light[y][x] = (light[y][x] & 48) | l;
    }
    void glow(int cx, int cy, int r, float strong = 1.1f)
    {
        for (int y = cy - r; y < cy + r; y++)
            for (int x = cx - r; x < cx + r; x++) {
                const float d = ((x - cx) * (x - cx) + (y - cy) * (y - cy) * 2) / (float)(r * r);
                if (d < 1) shine(x, y, (1 - d) * strong);
            }
    }
    void shadow(int x, int y, int depth = 2)
    {
        if (x >= 0 && y >= 0 && x < LOW_W && y < LOW_H && light[y][x] >> 4 < depth) light[y][x] = (light[y][x] & 15) | depth << 4;
    }
    void shadowSpot(int cx, int cy, int rx, int ry)
    {
        for (int y = -ry; y <= ry; y++)
            for (int x = -rx; x <= rx; x++)
                if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry) shadow(cx + x, cy + y);
    }
    // What stands on the ground from x0 to x1 and is 'tall' leans its shadow away from the sun, thinner by 'taper' a row.
    void shadowOf(const Game &g, int x0, int x1, int y, int tall, float taper = 0)
    {
        const float lean = g.dark() ? 0 : std::max(-1.0f, std::min(1.0f, (float)(g.hour() - 12.5) / 5));
        for (int k = 0; k < tall; k++)
            for (int x = (int)(x0 + lean * k + taper * k); x < (int)(x1 + lean * k - taper * k); x++) shadow(x, y + k * 2 / 5);
    }

    // ---- The island ----
    static uint32_t mix(int x, int y) { uint32_t h = x * 374761393u + y * 668265263u; return (h ^ h >> 13) * 1274126177u >> 16; }
    static float noise(int x, int y, int size, int seed, int around = 1 << 20)  // smooth, 0 to 1; repeats after 'around' cells
    {
        const int cx = x / size, cy = y / size;
        float fx = x % size / (float)size, fy = y % size / (float)size;
        fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
        const auto at = [&](int i, int j) { return (mix((cx + i) % around + seed * 57, (cy + j) % around + seed * 131) & 1023) / 1023.0f; };
        return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy;
    }

    // The ground is painted once, for the whole island. The game walks on tiles; the eye sees soft edges.
    static const int LAND_W = LAND_W_, LAND_H = LAND_H_;
    uint8_t land[LAND_H][LAND_W];
    uint8_t sea[LAND_H][LAND_W];   // pixels to the nearest land, 0 on land
    uint8_t cloud[128][128];
    struct Leaves { int w, h; uint8_t px[60 * 60]; } trees[8], bigTree;

    View()
    {
#ifndef __ORBIS__
        if (const char *sz = getenv("ISLAND_SAFE_ZONE"))
            safeZone = (sz[0] == '1' || sz[0] == 't' || sz[0] == 'T' || sz[0] == 'y' || sz[0] == 'Y');
#endif
        World w;
        paint(w);
        for (int y = 0; y < 128; y++)
            for (int x = 0; x < 128; x++) cloud[y][x] = (uint8_t)(255 * (0.65f * noise(x, y, 32, 5, 4) + 0.35f * noise(x, y, 16, 6, 8)));
        for (int i = 0; i < 8; i++) i % 4 == 3 ? pine(trees[i], i) : tree(trees[i], 26, 32, i, i % 4 == 1 ? "322H1" : "3DgP4");
        tree(bigTree, 54, 58, 40, "3DgH4");
    }

    enum Kind : uint8_t { WET, BEACH, LAWN, TRACK, STONES, SLABS };
    static bool cobbled(int tx, int ty) { return tx >= 26 && tx <= 35 && ty >= 18 && ty <= 26; }  // the village square
    static const int PAVED = 34;                   // up to this row the roads are laid with stone; the way down to the beach is not

    void paint(const World &w)
    {
        static uint8_t kind[LAND_H][LAND_W], inland[LAND_H][LAND_W];
        const auto tile = [&](int tx, int ty) { return w.inside(tx, ty) ? w.ground[ty][tx] : (uint8_t)SEA; };
        for (int y = 0; y < LAND_H; y++)
            for (int x = 0; x < LAND_W; x++) {
                const int tx = (x + 8) / TILE - 1, ty = (y + 8) / TILE - 1;
                const float fx = ((x + 8) % TILE + 0.5f) / TILE, fy = ((y + 8) % TILE + 0.5f) / TILE;
                float wet = 0, sand = 0, road = 0, stone = 0, slab = 0;
                for (int k = 0; k < 4; k++) {
                    const int i = tx + k % 2, j = ty + k / 2;
                    const float part = (k % 2 ? fx : 1 - fx) * (k / 2 ? fy : 1 - fy);
                    const uint8_t t = tile(i, j);
                    if (t == SEA || t == DOCK) wet += part;
                    if (t == SEA || t == DOCK || t == SAND) sand += part;
                    if (cobbled(i, j)) stone += part;
                    else if (t == ROAD) (j <= PAVED ? slab : road) += part;
                }
                const float rough = (noise(x, y, 11, 1) - 0.5f) * 0.5f + (noise(x, y, 4, 2) - 0.5f) * 0.25f;
                kind[y][x] = wet + rough * 0.7f > 0.5f ? WET : stone + rough * 0.3f > 0.5f ? STONES
                             : road + stone + slab + rough * 0.6f > 0.5f ? (slab > road ? SLABS : TRACK)
                             : sand + rough * 0.8f > 0.5f ? BEACH : LAWN;
            }
        for (int pass = 0; pass < 2; pass++)                               // how far each pixel is from the coast, both ways
            for (int n = 0; n < LAND_W * LAND_H; n++) {
                const int at = pass ? LAND_W * LAND_H - 1 - n : n, x = at % LAND_W, y = at / LAND_W, step = pass ? 1 : -1;
                const bool water = kind[y][x] == WET;
                uint8_t (&mine)[LAND_H][LAND_W] = water ? sea : inland, (&other)[LAND_H][LAND_W] = water ? inland : sea;
                other[y][x] = 0;
                int best = pass ? mine[y][x] : 250;
                if (x + step >= 0 && x + step < LAND_W) best = std::min(best, mine[y][x + step] + 1);
                if (y + step >= 0 && y + step < LAND_H) best = std::min(best, mine[y + step][x] + 1);
                mine[y][x] = best;
            }
        for (int y = 0; y < LAND_H; y++)
            for (int x = 0; x < LAND_W; x++) {
                const Kind k = (Kind)kind[y][x];
                const float d = dither(x, y) - 0.5f, wide = noise(x, y, 46, 3) * 0.6f + noise(x, y, 13, 4) * 0.4f;
                const auto lawn = [&](int up) { return y + up >= 0 && y + up < LAND_H && kind[y + up][x] == LAWN; };
                char c;
                if (k == WET) {
                    const float deep = sea[y][x] * (0.75f + wide * 0.5f) * (1 + d * 0.5f);
                    c = deep < 5 ? '7' : deep < 15 ? '6' : deep < 36 ? 'A' : deep < 78 ? 'a' : '5';
                } else if (k == BEACH) {
                    c = inland[y][x] < 4 + wide * 5 ? '8' : wide + d * 0.2f > 0.62f ? '9' : mix(x, y) % 61 == 0 ? 'T' : 'S';
                    if (lawn(-1) || lawn(-2)) c = 'T';
                } else if (k == TRACK) {
                    c = wide + d * 0.25f > 0.66f ? 'S' : mix(x / 2, y) % 47 == 0 ? '0' : 'T';
                    if (lawn(-1) || lawn(-2)) c = '0';
                } else if (k == SLABS) {                                   // flat stones of all shapes, with grass between them
                    int best = 1 << 30, next = 1 << 30, which = 0, upper = 0;
                    for (int n = 0; n < 9; n++) {
                        const int cx = x / 8 + n % 3 - 1, cy = y / 6 + n / 3 - 1, r = mix(cx + 64, cy + 64);
                        const int u = x - cx * 8 - 1 - (r & 1023) % 6, w_ = y - cy * 6 - 1 - (r >> 10 & 1023) % 4, far_ = u * u + w_ * w_ * 2;
                        if (far_ < best) next = best, best = far_, which = r >> 20 & 7, upper = u + 2 * w_;
                        else next = std::min(next, far_);
                    }
                    c = sqrtf(next) - sqrtf(best) < 1.3f ? (mix(x / 3, y / 2) % 3 ? '0' : 'D') : upper < -5 ? 'X' : which < 2 ? 'V' : which < 3 ? 't' : 'w';
                    if (lawn(-1)) c = '0';
                } else if (k == STONES) {
                    const int row = y / 5, along = x + row % 2 * 4 + mix(row, 7) % 3, stone = mix(along / 8, row) % 9;
                    c = y % 5 == 4 || along % 8 == 7 ? '0' : y % 5 == 0 && stone > 2 ? 'X' : stone == 0 ? 't' : stone < 4 ? 'V' : 'w';
                    if (lawn(-1)) c = '0';
                } else {
                    c = wide + d * 0.16f < 0.36f ? '2' : wide + d * 0.16f > 0.62f ? 'H' : 'G';
                    if (!lawn(1)) c = 'D';
                    else if (!lawn(-1)) c = '1';
                }
                land[y][x] = ink(c);
            }
        const auto put = [&](int x, int y, char c) { if (x >= 0 && y >= 0 && x < LAND_W && y < LAND_H && kind[y][x] == LAWN) land[y][x] = ink(c); };
        for (int ty = 0; ty < MAP_H; ty++)
            for (int tx = 0; tx < MAP_W; tx++)
                for (int k = 0; k < 7; k++) {
                    const uint32_t r = mix(tx * 7 + k, ty * 13 + k);
                    const int x = tx * TILE + r % TILE, y = ty * TILE + (r >> 4) % TILE;
                    if (tile(tx, ty) == BLOOM) {                           // flowers, one colour to a patch
                        const char petal = "ceyope"[mix(tx / 3, ty / 3) % 6];
                        put(x, y + 1, 'D'), put(x, y + 2, 'D'), put(x - 1, y, petal), put(x + 1, y, petal), put(x, y - 1, petal);
                        put(x, y, petal == 'y' ? 'o' : 'y');
                    } else if (r % 5 == 0) put(x, y, '1'), put(x, y + 1, 'D'), put(x + 2, y, '1'), put(x + 2, y + 1, 'D'), put(x + 1, y + 1, '2');
                    else if (r % 5 == 1) put(x, y, 'D'), put(x + 1, y + 1, '2');
                }
    }

    // A crown of leaves is a heap of balls, each lit from the upper left. ramp: 5 inks from dark to light.
    static void tree(Leaves &t, int w, int h, int seed, const char *ramp)
    {
        t.w = w, t.h = h;
        memset(t.px, 0, sizeof t.px);
        const auto put = [&](int x, int y, char c) { if (x >= 0 && y >= 0 && x < w && y < h) t.px[y * w + x] = ink(c); };
        const int crown = h * 3 / 4, trunk = w / 10 + 1;
        for (int y = crown - 4; y < h; y++) {
            const int flare = y > h - 3 ? 1 : 0;
            for (int x = -trunk - flare; x <= trunk + flare; x++)
                put(w / 2 + x, y, y < crown + 2 ? 'd' : x < -trunk / 2 ? 'b' : x > trunk / 2 ? 'n' : 'd');
        }
        for (int i = 0; i < 15; i++) {                                     // from the back at the top to the front
            const float a = mix(seed, i) % 628 / 100.0f, out = i < 5 ? 0.62f : 0.5f;
            const float r = w * (0.17f + mix(seed + 3, i) % 60 / 1000.0f);
            const float cx = w / 2.0f + cosf(a) * (w / 2.0f - r) * out * 1.6f * (0.6f + mix(i, seed) % 40 / 100.0f);
            const float cy = r + 1 + (crown - 2 * r - 1) * (i / 14.0f);
            for (int y = (int)(cy - r); y <= cy + r; y++)
                for (int x = (int)(cx - r); x <= cx + r; x++) {
                    const float dx = (x - cx) / r, dy = (y - cy) / r;
                    if (dx * dx + dy * dy > 1 || y >= crown + 1) continue;
                    const float lit = 0.52f - 0.36f * dx - 0.44f * dy - 0.30f * y / crown + 0.12f + (dither(x, y) - 0.5f) * 0.28f;
                    put(x, y, ramp[std::max(0, std::min(4, (int)(lit * 5)))]);
                }
        }
        rim(t);
    }
    static void pine(Leaves &t, int seed)
    {
        const int w = t.w = 22, h = t.h = 38;
        memset(t.px, 0, sizeof t.px);
        for (int y = h - 7; y < h; y++) for (int x = 9; x < 13; x++) t.px[y * w + x] = ink(x < 10 ? 'b' : 'd');
        for (int y = 0; y < h - 5; y++) {
            const int tier = y % 9, half = std::min(10, 1 + y / 5 + tier * 2 / 3);
            for (int x = -half; x < half; x++) {
                const float lit = 0.5f - x / 22.0f - tier / 14.0f + (dither(x + 16, y) - 0.5f) * 0.3f + mix(seed, y) % 10 / 80.0f;
                t.px[y * w + 11 + x] = ink("33D2g"[std::max(0, std::min(4, (int)(lit * 5 + 0.8f)))]);
            }
        }
        rim(t);
    }
    static void rim(Leaves &t)  // a dark edge, so that a tree stands out from the grass
    {
        const Leaves from = t;
        const auto full = [&](int x, int y) { return x >= 0 && y >= 0 && x < t.w && y < t.h && from.px[y * t.w + x]; };
        for (int y = 0; y < t.h; y++)
            for (int x = 0; x < t.w; x++)
                if (full(x, y) && (!full(x + 1, y) || !full(x, y + 1) || !full(x - 1, y))) t.px[y * t.w + x] = ink('3');
    }
    void promptBadge(int cx, int y, const std::string &verb, char color = 'C')
    {
        const std::string keyTag = "[X] ";
        const int wide = (int)(keyTag.size() + verb.size()) * 6 + 8;
        const int bx = std::max(2, std::min(LOW_W - wide - 2, cx - wide / 2));
        const int by = std::max(2, std::min(LOW_H - 15, y));
        panel(bx, by, wide, 13);
        text(keyTag, bx + 4, by + 3, 'Y');
        text(verb, bx + 4 + (int)keyTag.size() * 6, by + 3, color);
    }

    // Leaves move in the wind, and fade to ~40% canopy / ~55% trunk when you walk behind them.
    void stand(const Game &g, const Leaves &t, int x, int y)
    {
        const int left = x - t.w / 2, top = y - t.h + 1, yx = (int)g.s.x - camX, yy = (int)g.s.y - camY - 8;
        const bool hides = (int)g.s.y - camY < y && abs(yx - x) < t.w / 2 + 6 && yy > top - 6;
        for (int j = 0; j < t.h; j++) {
            const int sway = (int)lroundf((sinf(g.time * (1.3f + (int)(air.wind * 4) * 0.8f) + (x + camX) * 0.03f + j * 0.05f) * (0.9f + air.wind * 2.2f) + air.wind * 2.5f) * std::max(0, t.h * 2 / 3 - j) / t.h);
            const bool trunkRow = j >= t.h - 8;
            for (int i = 0; i < t.w; i++) {
                const uint8_t c = t.px[j * t.w + i];
                if (!c) continue;
                const int px_ = left + i + sway, py = top + j;
                if (hides) {
                    const bool isEdge = (i == 0 || j == 0 || i == t.w - 1 || j == t.h - 1 ||
                                         !t.px[j * t.w + i - 1] || !t.px[j * t.w + i + 1] ||
                                         !t.px[(j - 1) * t.w + i] || !t.px[(j + 1) * t.w + i]);
                    const bool inTrunk = trunkRow && abs(i - t.w / 2) <= t.w / 6 + 1;
                    const float b = dither(px_ + camX, py + camY);
                    if (inTrunk) {
                        if (!isEdge && b >= 0.55f) continue;
                    } else if (!isEdge && b >= 0.40f) {
                        continue;
                    } else if (isEdge && b >= 0.78f) {
                        continue;
                    }
                }
                dot(px_, py, c);
            }
        }
    }

    static const int ABOVE = 34;                    // so far the picture may go past the top of the map: the lighthouse is that tall. The sea goes on there.
    void ground(const Game &g)
    {
        const auto row = [&](int y) { return std::max(0, y + camY); };
        for (int y = 0; y < LOW_H; y++) memcpy(px[y], &land[row(y)][camX], LOW_W);
        int swell[64];
        for (int i = 0; i < 64; i++) swell[i] = (int)(3.4f + 2.2f * sinf(g.time * 0.9f + i * 0.19635f) + 0.9f * sinf(g.time * 1.7f - i * 0.3927f));
        const uint8_t foam = ink('f'), pale = ink('7');
        for (int y = 0; y < LOW_H; y++)                                    // waves that come and go along the coast
            for (int x = 0; x < LOW_W; x++) {
                const int d = sea[row(y)][x + camX];
                if (!d || d > 16) continue;
                const int s = swell[((x + camX) / 3 + (y + camY) / 2) & 63];
                if (d <= s && (d >= s - 1 || d == 1)) px[y][x] = foam;
                else if (d == s + 6 && (x + camX + y + camY) % 5) px[y][x] = pale;
            }
        for (int cy = camY / 13; cy <= (camY + LOW_H) / 13; cy++)          // ripples out at sea
            for (int cx = camX / 34 - 1; cx <= (camX + LOW_W) / 34; cx++) {
                const uint32_t r = mix(cx, cy);
                const float t = g.time * 0.35f + r % 100 / 100.0f;
                const float life = sinf((t - floorf(t)) * 3.14159f);
                const int y = cy * 13 + r % 13, x = cx * 34 + (r >> 4) % 34 + (int)(t * 6) % 6, half = (int)(life * 6);
                for (int i = -half; i <= half; i++) {
                    const int lx = x + i, ly = y + (abs(i) > half / 2);
                    if (lx < 0 || ly < 0 || lx >= LAND_W || ly >= LAND_H || sea[ly][lx] < 18) continue;
                    dot(lx - camX, ly - camY, ink(sea[ly][lx] > 60 ? 'a' : r % 7 == 0 ? '7' : '6'));
                }
            }
        glitter(*this, g);
        for (int ty = std::max(0, camY / TILE); ty <= (camY + LOW_H - 1) / TILE; ty++)
            for (int tx = camX / TILE; tx <= (camX + LOW_W - 1) / TILE; tx++) {
                if (g.world.ground[ty][tx] != DOCK) continue;
                const int x = tx * TILE - camX, y = ty * TILE - camY;
                art(PLANKS, x, y), box(x, y, TILE, 1, '0');
                for (int i = 0; i < 4; i++) dot(x + 3 + i * 4, y + 1 + i % 3 * 4, ink('n'));
                if (g.world.inside(tx, ty + 1) && g.world.ground[ty + 1][tx] == SEA) {
                    box(x, y + TILE, TILE, 3, 'd'), box(x, y + TILE + 3, TILE, 3, '5');
                    if (tx % 2) box(x + 6, y + TILE - 2, 4, 10, 'b'), box(x + 9, y + TILE - 2, 1, 10, 'd');
                }
            }
    }

    void clouds(const Game &g)
    {
        if (g.hour() < 7.5 || g.hour() > 18 || air.rain > 0.3f || air.fog > 0.5f) return;
        const int drift = (int)(g.time * 7);
        for (int y = 0; y < LOW_H; y++)
            for (int x = 0; x < LOW_W; x++)
                if (cloud[(y + camY + drift / 3) >> 3 & 127][(x + camX + drift) >> 3 & 127] + dither(x + camX, y + camY) * 26 > 176) shadow(x, y, 1);
    }

    void house(const Game &g, int i)
    {
        static const char ROOF[FOLK] = {'i', 'q', 'r', 'F', 'g'}, EDGE[FOLK] = {'Q', 'Z', 'd', 'l', 'D'}, SUN[FOLK] = {'I', 'J', 'K', 'O', 'P'};
        const int x = HOUSES[i].x * TILE - camX, y = HOUSES[i].y * TILE - camY;
        const bool lamp = (g.hour() >= 18.5 || g.hour() < 6.5) && !g.dead() && (g.s.won || g.hour() < 23.2 + i * 0.16);  // dark, one after the other
        const float near_ = Game::far(g.s.x, g.s.y, HOUSES[i].x * TILE + 32, HOUSES[i].y * TILE + 48);
        for (int j = 0; j < 24; j++)                                       // plaster, darker to the right and under the roof
            for (int k = 0; k < 60; k++) {
                const float lit = 1.1f - k / 90.0f - (j < 7 ? (7 - j) * 0.09f : 0) + (dither(k, j) - 0.5f) * 0.3f;
                dot(x + 2 + k, y + 24 + j, ink(lit > 0.82f ? 'X' : lit > 0.42f ? 'w' : 'V'));
            }
        for (int j = 0; j < 2; j++)                                        // a foot of field stones
            for (int k = 0; k < 10; k++) box(x + 2 + k * 6 + j * 3 - (k ? 0 : j * 3), y + 42 + j * 3, k == 9 && j ? 3 : 5, 2, mix(k + i, j) % 3 ? 't' : 'O');
        for (int k = 0; k < 60; k++) dot(x + 2 + k, y + 47, ink('v'));
        for (int k : {2, 32, 59}) box(x + k, y + 26, 3, 22, 'b'), box(x + k + 2, y + 26, 1, 22, 'd');
        box(x + 47, y - 8, 9, 18, 'v'), box(x + 47, y - 8, 3, 18, 'O'), box(x + 46, y - 10, 11, 3, 't'), box(x + 46, y - 8, 11, 1, 'F');
        for (int j = 0; j < 28; j++) {                                     // shingles
            const int in = j < 12 ? 12 - j : 0, row = j / 4;
            for (int k = -2 + in; k < 66 - in; k++) {
                const int along = k + 8 + row % 2 * 3;
                const bool seam = j % 4 == 3 || along % 6 == 0;
                const float lit = 0.62f - k / 160.0f + (mix(along / 6 + i * 20, row) % 10 - 5) / 22.0f;
                dot(x + k, y + j - 2, ink(j == 0 || (j % 4 == 0 && lit > 0.5f) ? SUN[i] : seam || k > 63 - in ? EDGE[i] : lit > 0.66f ? SUN[i] : ROOF[i]));
            }
        }
        box(x - 2, y + 26, 68, 1, EDGE[i]), box(x - 1, y + 27, 66, 1, 'd');
        box(x + 16, y + 30, 14, 18, 'd'), box(x + 17, y + 31, 12, 17, 'b');
        for (int k : {20, 24}) box(x + k, y + 31, 1, 17, 'd');
        box(x + 17, y + 31, 12, 1, '0'), box(x + 26, y + 40, 2, 2, 'y'), box(x + 14, y + 47, 18, 2, 't'), box(x + 14, y + 49, 18, 1, 'v');
        if (g.s.t.blamed == i) doorScratches(*this, x + 17, y + 31);
        for (int wx : {5, 39, 50}) {
            box(x + wx, y + 31, 9, 10, 'd'), box(x + wx + 1, y + 32, 7, 7, lamp ? 'Y' : 'Q');
            if (!lamp) for (int k = 0; k < 5; k++) dot(x + wx + 2 + k, y + 37 - k, ink('I')), dot(x + wx + 3 + k, y + 38 - k, ink(k < 4 ? 'f' : 'Q'));
            box(x + wx + 4, y + 32, 1, 7, 'd'), box(x + wx + 1, y + 35, 7, 1, 'd');
            box(x + wx - 1, y + 40, 11, 2, 'b');                           // a box of flowers
            for (int k = 0; k < 9; k++) dot(x + wx + k, y + 39 - k % 2, ink(k % 3 ? 'g' : "eycoe"[(i + wx) % 5]));
            if (lamp) glow(x + wx + 4, y + 46, 23 + (int)(sinf(g.time * 7 + wx) + sinf(g.time * 11.3f + i)));
            if (g.dead() && wx == 39 && near_ > 58 && (int)(g.time / 4 + i * 2) % 5 == 0) box(x + wx + 2, y + 33, 5, 6, 'v'), dot(x + wx + 3, y + 35, ink('W')), dot(x + wx + 6, y + 35, ink('W'));  // somebody is looking out
        }
        if (i == BEA) {
            for (int k = 0; k < 32; k++) box(x + 33 + k, y + 28, 1, k % 8 == 3 || k % 8 == 7 ? 4 : 5, k / 4 % 2 ? 'c' : 'R');
            art(LOAF, x + 38, y + 15);
        }
        if (i == OTTO) {
            const float a = g.time * 0.8f;                                 // a big gear that turns, to no purpose
            for (int k = 0; k < 8; k++) box(x + 11 + (int)lroundf(cosf(a + k * 0.7854f) * 6), y + 13 + (int)lroundf(sinf(a + k * 0.7854f) * 6), 2, 2, 'y');
            for (int v = -4; v <= 4; v++) for (int u = -4; u <= 4; u++) if (u * u + v * v < 21) dot(x + 12 + u, y + 14 + v, ink(u * u + v * v < 4 ? 'd' : u + v < -2 ? 'Y' : 'y'));
        }
        if (i == PIP) box(x + 7, y - 18, 1, 18, 'd'), box(x + 8, y - 18 + (int)(g.time * 3) % 2, 9, 3, 'u'), box(x + 8, y - 15 + (int)(g.time * 3) % 2, 9, 2, 'y');
        for (int k = 0; k < 6; k++) {                                      // smoke
            const float t = g.time * 0.28f + k / 6.0f + i * 0.13f, up = t - floorf(t);
            const int cx = x + 51 + (int)(sinf(up * 5 + i) * 3 + up * 12), cy = y - 13 - (int)(up * 30), r = 2 + (int)(up * 4);
            for (int v = -r; v <= r; v++)
                for (int u = -r; u <= r; u++)
                    if (u * u + v * v <= r * r && dither(cx + u, cy + v) > up * 0.95f - 0.15f) dot(cx + u, cy + v, ink(u + v < 0 ? 'c' : 's'));
        }
    }

    void tower(const Game &g)
    {
        const int x = TOWER_AT.x * TILE - camX + 16, bottom = (TOWER_AT.y + 3) * TILE - camY;  // x: the middle
        for (int j = 0; j < 92; j++) {
            const int half = 26 - j / 9;
            for (int k = -half; k < half; k++) {
                const float lit = 0.62f - k * 0.55f / half + (dither(x + k + camX, j) - 0.5f) * 0.3f + (k < -half + 3 ? -0.3f : 0);
                const bool red = (j / 15) % 2;
                dot(x + k, bottom - 1 - j, ink(j < 5 ? (lit > 0.6f ? 't' : 'v') : lit > 0.85f ? (red ? 'K' : 'c') : lit > 0.36f ? (red ? 'R' : 'X') : red ? 'r' : 'V'));
            }
            if (j % 15 == 14) box(x - half + 2, bottom - 1 - j, 2 * half - 4, 1, 'V');
        }
        box(x - 8, bottom - 20, 16, 20, 'v'), box(x - 6, bottom - 18, 12, 18, 'd'), box(x - 4, bottom - 16, 8, 16, 'b'), box(x, bottom - 16, 1, 16, 'd'), dot(x + 2, bottom - 8, ink('y'));
        for (int k : {46, 70}) box(x - 4, bottom - k - 1, 8, 10, 'v'), box(x - 3, bottom - k, 6, 8, g.dark() ? 'Y' : 'Q'), box(x, bottom - k, 1, 8, 'd');
        box(x - 22, bottom - 96, 44, 4, 'F'), box(x - 22, bottom - 96, 44, 1, 'O'), box(x - 20, bottom - 92, 40, 1, 'l');
        for (int i = -20; i <= 20; i += 5) box(x + i, bottom - 103, 1, 7, 'F');
        box(x - 21, bottom - 104, 43, 1, 'O');
        // The lantern house: glass all round under a red dome. The storm broke one of its panes, and the lamp is out.
        for (int j = 0; j < 17; j++)
            for (int k = -14; k <= 14; k++) {
                const int pane = (k + 14) / 7, in = (k + 14) % 7;          // four panes; in 0: the bar between two
                const bool bar = !in || j == 8, sheen = (in + j) % 9 == 2 || (in + j) % 9 == 3;
                const bool hole = !g.s.won && pane == 2 && j < 8 && in + j > 3 && in - j < 5, lamp = abs(k) < 4 && j < 11;
                dot(x + k, bottom - 97 - j, ink(bar ? 'F' : g.s.won ? (abs(k) < 5 && j > 1 && j < 15 ? 'W' : 'Y') : hole ? 'E' : lamp ? (j > 8 ? 'd' : 'O') : sheen ? 'W' : pane == 3 ? 'l' : 'I'));
            }
        box(x - 17, bottom - 115, 35, 2, 'F'), box(x - 17, bottom - 115, 35, 1, 'O');
        for (int j = 0; j < 9; j++) {
            const int half = (int)lroundf(15 * sqrtf(1 - j * j / 90.0f));
            for (int k = -half; k <= half; k++) dot(x + k, bottom - 116 - j, ink(k < -half / 3 && k > -half + 1 ? 'K' : k > half / 2 ? 'r' : 'R'));
        }
        box(x - 1, bottom - 127, 3, 3, 'F'), box(x, bottom - 128, 1, 1, 'O');
        if (g.s.won) glow(x, bottom - 104, 60);
    }

    // ---- What the island does not talk about ----
    // Seen from afar only two eyes; its hands reach the ground.
    void tall(int x, int y, float t, bool eyes = true)
    {
        const int lean = (int)lroundf(sinf(t * 0.7f) * 1.5f), top = y - 47;
        for (int j = 0; j < 11; j++) {                                     // the head, on one side
            const int half = j < 2 || j > 8 ? 2 : j < 7 ? 4 : 3;
            box(x - half + lean + 2 - j / 4, top + j, half * 2, 1, 'N');
        }
        box(x - 1 + lean / 2, top + 10, 2, 5, 'N');
        for (int j = 0; j < 18; j++) box(x - (j < 3 ? 6 - (3 - j) : j < 8 ? 4 : 3), top + 14 + j, (j < 3 ? 6 - (3 - j) : j < 8 ? 4 : 3) * 2, 1, 'N');
        for (int j = 0; j < 31; j++) box(x - 7 - (j > 14) + (j > 26) * 2, top + 15 + j, 2, 1, 'N'), box(x + 5 + (j > 14) - (j > 26) * 2, top + 15 + j, 2, 1, 'N');
        for (int k : {-9, -7, -5, 3, 5, 7}) box(x + k + 1, top + 45, 1, 4, 'N');
        box(x - 3, top + 32, 2, 16, 'N'), box(x + 1, top + 32, 2, 16, 'N');
        if (eyes) dot(x - 1 + lean, top + 5, ink('W')), dot(x + 3 + lean, top + 4, ink('W'));
    }
    void leaves(const Game &g)
    {
        for (int i = 0; i < PAGES; i++) {
            if (g.s.seen & 1 << i) continue;
            const int x = LOG[i].at.x * TILE - camX + 5, y = LOG[i].at.y * TILE - camY + 6;
            glow(x + 3, y + 3, 14 + (int)(sinf(g.time * 2) * 2), 0.8f);
            box(x, y, 7, 8, 'c'), box(x + 1, y + 2, 5, 1, 's'), box(x + 1, y + 4, 4, 1, 's'), dot(x + 6, y, ink('s'));
        }
    }
    void dark(const Game &g)
    {
        const float left = g.screen == CAUGHT ? std::max(0.0f, (-0.7f - g.caught) / 1.1f) : 1;  // your own small lamp, and how it goes out
        if (left > 0.05f) glow((int)g.s.x - camX, (int)g.s.y - camY - 6, 58 * left, 0.62f + 0.03f * sinf(g.time * 9));
        if (g.otherWho >= 0) person(g.otherWho, (int)g.other.x - camX, (int)g.other.y - camY, 1, false, 0);
        if (g.thing.on && (g.stare < g.nerve() - 0.5f || (int)(g.time * 16) % 3)) tall((int)g.thing.x - camX, (int)g.thing.y - camY, g.time, fmodf(g.time, 5.3f) > 0.15f);
    }
    // In the morning: up from the south beach, further in after every night. None go back.
    void footprints(const Game &g)
    {
        const int steps = std::min(4 + g.s.nights * 9, 34);
        for (int i = 0; i < steps && g.s.nights; i++) {
            const int x = 31 * TILE + 6 + i % 2 * 5 - camX, y = 40 * TILE - i * 8 - camY;
            if (g.world.walkable((x + camX) / TILE, (y + camY) / TILE)) box(x, y, 2, 5, 'b'), dot(x, y - 1, ink('b')), dot(x + 1, y - 2, ink('b'));
        }
    }
    // The light works, and shows what it was for.
    void standing(const Game &g)
    {
        if (!g.dark()) return;
        for (int i = 0; i < 26; i++) {
            const float a = i * 0.2417f + mix(i, 5) % 10 / 60.0f;
            float r = 6;
            const auto at = [&](float q) { return Spot{(int)((31 + cosf(a) * q * 1.4f) * TILE), (int)((24 + sinf(a) * q) * TILE)}; };
            const auto wet = [&](Spot p) { return p.x < 8 || p.y < 8 || p.x >= LAND_W - 8 || p.y >= LAND_H - 8 || sea[p.y][p.x] > 22; };
            while (r < 40 && !wet(at(r))) r += 0.25f;
            const Spot p = at(r);
            const int x = p.x - camX, y = p.y - camY;
            if (x < 10 || y < 50 || x > LOW_W - 10 || y > LOW_H - 4) continue;
            if (g.screen != ENDING || g.page < 4) {
                if (g.screen == ENDING || (light[y - 20][x] & 15) < 3) continue;   // only while the beam passes
            }
            tall(x, y + 14, g.time + i);
            for (int k = -9; k < 10; k++) for (int j = 0; j < 6; j++) dot(x + k, y + 11 + j, land[std::min(LAND_H - 1, p.y + 11 + j)][std::max(0, std::min(LAND_W - 1, p.x + k))]);
            box(x - 8, y + 10, 16, 1, 'f');
        }
    }
    void caught(const Game &g)
    {
        if (g.caught < -0.7f) return;                                      // only the lamp goes out
        memset(light, 0, sizeof light);
        box(0, 0, LOW_W, LOW_H, 'N');
        if (g.caught < 0) return;                                          // black, and somebody breathing
        if (g.caught < 0.9f) {                                             // its face, once
            const int sx = (int)(mix((int)(g.caught * 30), 1) % 9) - 4, sy = (int)(mix((int)(g.caught * 30), 2) % 7) - 3;
            const float near_ = 1 + g.caught * 0.35f;
            for (int y = 0; y < LOW_H; y++)
                for (int x = 0; x < LOW_W; x++) {
                    const float u = (x - 240 - sx) / near_, v = (y - 128 - sy) / near_;
                    const float wide = 74 - std::max(0.0f, v) * 0.22f, r = u * u / (wide * wide) + v * v / (132.0f * 132);
                    if (r > 1) continue;
                    float lit = 0.95f - r * 0.75f - u / 420 + (noise(x + 40, y + 40, 9, 11) - 0.5f) * 0.25f;
                    lit -= 0.18f * std::max(0.0f, 1 - fabsf(fabsf(u) - 46 + v * 0.12f) / 9);        // hollow cheeks
                    for (int s : {-1, 1}) {
                        const float ex = (u - s * 31) / 19, ey = (v + 34 + s * 5) / 25, e = ex * ex + ey * ey;
                        lit -= std::max(0.0f, 1.9f - e) * 0.9f;
                        if ((u - s * 31) * (u - s * 31) + (v + 30 + s * 5) * (v + 30 + s * 5) < 5) lit = 2;
                    }
                    const float mw = 25 - fabsf(v - 62) * 0.12f, m = u * u / (mw * mw) + (v - 62) * (v - 62) / (50.0f * 50);   // far too long
                    lit -= std::max(0.0f, 1.35f - m) * 2.2f;
                    const bool teeth = m < 1 && (fabsf(v - 62) > 33 - fabsf(u) * 0.5f) && ((int)(u + 60) % 6) && m > 0.35f;
                    if (teeth) lit = 0.42f - fabsf(u) / 90;
                    const float q = lit + (dither(x, y) - 0.5f) * 0.22f;
                    px[y][x] = ink(q > 1.4f ? 'W' : q > 0.8f ? 'c' : q > 0.62f ? 'w' : q > 0.46f ? 'V' : q > 0.3f ? 'v' : q > 0.14f ? 'l' : 'N');
                }
            return;
        }
        if (g.caught > 2) middle("It has your voice now.", 124, 'C');
        if (g.caught > 3.6f) middle(std::string("Tomorrow night it will knock at ") + g.called(g.last >= 0 && g.last < FOLK ? g.last : MIRA) + "'s door and say it's you.", 142, 'M');
    }
    void leaf(const Game &g)
    {
        const Page &p = LOG[g.page_];
        memset(light, 0, sizeof light);
        box(0, 0, LOW_W, LOW_H, 'N');
        for (int y = 24; y < 236; y++) {
            const int in = (int)(noise(7, y, 5, 21) * 5), out_ = (int)(noise(9, y, 4, 22) * 9);
            for (int x = 82 + in; x < 398 - out_; x++) {
                const float q = noise(x, y, 38, 23) + (dither(x, y) - 0.5f) * 0.25f - (y > 205 ? (y - 205) / 60.0f : 0);
                px[y][x] = ink(q > 0.45f ? 'X' : q > 0.22f ? 'w' : 'V');
            }
        }
        text(p.date, 100, 42, 'r');
        const int lines = wrap(p.text, 100, 64, 46, 'd', 1 << 30, 12);
        wrap(p.last, 100, 64 + lines * 11 + 14, 46, 'n', 1 << 30, 3);
        text("- " + std::to_string(g.page_ + 1) + " of 5 -", 212, 214, 'v');
        middle("X  put it away", 250, 'M');
    }

    void beam(const Game &g)
    {
        const float x = TOWER_AT.x * TILE - camX + 16, y = (TOWER_AT.y + 3) * TILE - camY - 104;
        const float a = g.time * 0.9f;
        for (int side = 0; side < 2; side++) {
            const float ux = cosf(a + side * 3.14159f), uy = sinf(a + side * 3.14159f) * 0.6f;
            const float n = hypotf(ux, uy), dx = ux / n, dy = uy / n;
            for (int r = 14; r < 460; r++)
                for (int w = -r / 7; w <= r / 7; w++)
                    shine((int)(x + dx * r - dy * w), (int)(y + dy * r + dx * w), (1 - r / 460.0f) * (1.15f - abs(w) * 7.0f / r) * (g.dark() ? 1.1f : 0.3f));
        }
    }

    void person(int look, int x, int y, int face, bool moving, float walk)
    {
        const Look &l = LOOKS[look];
        const int left = x - 6, step = moving ? (int)walk % 4 : 0, top = y - 16, bob = moving && step % 2;
        const char *const *body = face == 1 ? BACK : face >= 2 ? SIDE_VIEW : FRONT;
        const char *const *legs = moving ? face >= 2 ? SIDE_LEGS[step] : FRONT_LEGS[step] : body + 14;
        static const int AROUND[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0}};
        for (int k = 0; k < 5; k++) {                                      // four times as a dark edge, then the person
            const int ox = left + AROUND[k][0], oy = top + AROUND[k][1];
            const char edge = k < 4 ? 'l' : 0;
            blit(body, 14, ox, oy - bob, 1, face == 3, &l, edge);
            blit(legs, 3, ox, oy + 14, 1, face == 3, &l, edge);
            blit(l.hat, l.rows, ox, oy - 2 - bob, 1, face == 3, &l, edge);
        }
        if (look == BEA && face != 1) {
            const char *const *frames = face >= 2 ? BEA_GLASSES_SIDE : BEA_GLASSES_FRONT;
            blit(frames, 3, left, top + 3 - bob, 1, face == 3);
        }
        if (moving && face >= 2) {                                          // the arm swings against the leg
            const int swing = (step == 0 ? 2 : step == 2 ? -2 : 0) * (face == 3 ? -1 : 1);
            box(x - 1, top + 9 - bob, 2, 2, darker(l.shirt)), box(x - 1 + swing, top + 11 - bob, 2, 2, l.skin);
        }
    }

    // Translucent silhouette of the previous run's player gazing north at the lighthouse.
    void echoGhost(int x, int y, float t)
    {
        const Look &l = LOOKS[FOLK];
        const int left = x - 6, top = y - 16;
        const int sway = (int)lroundf(sinf(t * 2.1f)) > 0 ? -1 : 0;
        const int phase = (int)(t * 3.0f) & 1;
        auto blitGhost = [&](const char *const *rows, int n, int ox, int oy, bool rim) {
            for (int j = 0; j < n; j++) {
                const int w = (int)strlen(rows[j]);
                for (int i = 0; i < w; i++) {
                    const char src = rows[j][i];
                    if (src == '.') continue;
                    const int px_ = ox + i, py_ = oy + j;
                    if (rim) {
                        if (((i + j + phase) & 1) == 0) dot(px_, py_, ink('Q'));
                        continue;
                    }
                    // Fade gently near the bottom and use alternating checkerboard translucency.
                    const int footFade = (oy + j > y - 4) ? 1 : 0;
                    if (((i + j + phase) & 1) != 0 && footFade) continue;
                    const char inkCh = ((i + j + phase) & 1) ? 'I' : (src == 'h') ? 'a' : (src == 'x') ? 'M' : (src == 'z') ? 'Q' : 'f';
                    dot(px_, py_, ink(inkCh));
                }
            }
        };
        // Faint cool shimmer ring beneath the feet and around the silhouette.
        for (int i = -6; i <= 6; i++)
            if (((i + phase) & 1) == 0) dot(x + i, y + 1, ink('Q'));
        glow(x, y - 6, 20, 0.28f);
        static const int RIM[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (int k = 0; k < 4; k++) {
            blitGhost(BACK, 14, left + RIM[k][0], top + sway + RIM[k][1], true);
            blitGhost(BACK + 14, 3, left + RIM[k][0], top + 14 + RIM[k][1], true);
            blitGhost(l.hat, l.rows, left + RIM[k][0], top - 2 + sway + RIM[k][1], true);
        }
        blitGhost(BACK, 14, left, top + sway, false);
        blitGhost(BACK + 14, 3, left, top + 14, false);
        blitGhost(l.hat, l.rows, left, top - 2 + sway, false);
        // Tiny rising sea-mist wisps.
        for (int k = 0; k < 4; k++) {
            const int wx = x - 4 + k * 3 + ((int)(t * 2 + k) % 2);
            const int wy = top - 3 - ((int)(t * 6 + k * 3) % 7);
            if (((int)(t * 4) + k) % 2 == 0) dot(wx, wy, ink('M'));
        }
    }

    // Small life: butterflies and gulls by day, fireflies by night.
    void creatures(const Game &g)
    {
        if (g.dead()) return;                                              // nothing small is out
        const bool night = g.hour() >= 20 || g.hour() < 5.5;
        for (int i = 0; i < 40; i++) {
            const int hx = 120 + mix(i, 71) % 760, hy = 130 + mix(i, 72) % 460;
            const float t = g.time * 0.5f + i * 2.1f;
            const int x = hx + (int)(sinf(t) * 22 + sinf(t * 2.3f) * 7), y = hy + (int)(cosf(t * 1.3f) * 13);
            if (kindOf(g, hx, hy) || x - camX < 4 || y - camY < 4 || x - camX > LOW_W - 4 || y - camY > LOW_H - 4) continue;
            if (night) {
                if (sinf(t * 3 + i) < 0) continue;
                dot(x - camX, y - camY, ink('Y')), glow(x - camX, y - camY, 9);
            } else if (i % 3 == 0) {
                const uint8_t c = ink("ceoy"[i % 4]);
                if ((int)(g.time * 9 + i) % 2) dot(x - camX - 1, y - camY - 1, c), dot(x - camX + 1, y - camY - 1, c);
                else dot(x - camX - 1, y - camY, c), dot(x - camX + 1, y - camY, c);
                dot(x - camX, y - camY, ink('n'));
            }
        }
        if (night) return;
        for (int i = 0; i < 4; i++) {
            const int x = (int)(g.time * (17 + i * 3) + i * 390) % (LAND_W + 80) - 40 - camX, y = 90 + i * 150 + (int)(sinf(g.time * 0.4f + i) * 26) - camY;
            const int flap = (int)(g.time * 4 + i) % 4 == 0 ? 1 : 0;
            for (int k = 1; k < 6; k++) for (int s : {-1, 1}) dot(x + s * k, y - (k < 4 ? k / 2 : 1) + flap * k / 2, ink(k > 4 ? 'F' : 'c'));
            box(x - 1, y, 3, 2, 'c'), dot(x + 2, y, ink('o'));
        }
    }
    static bool kindOf(const Game &g, int x, int y) { const uint8_t t = g.world.ground[y / TILE][x / TILE]; return t != MEADOW && t != BLOOM; }

    void find_(int i, int x, int y)
    {
        if (i == COG) box(x + 1, y, 4, 6, 'y'), box(x, y + 1, 6, 4, 'y'), box(x + 2, y + 2, 2, 2, 'd');
        else if (i == CRACKER) glow(x + 5, y + 4, 13, 0.55f), art(BISCUIT, x, y);
        else art(SHELL, x, y);
    }

    void kiko(const Game &g)
    {
        const Kiko &k = g.kiko;
        const float ruff = g.director.kikoRuffle;
        const int jitterX = ruff > 0.02f ? (int)lroundf(sinf(g.time * 36.0f) * (ruff > 0.5f ? 1.5f : 1.0f)) : 0;
        const int x = (int)k.x - camX - 5 + jitterX, y = (int)k.y - camY - 6 + (int)(sinf(g.time * (ruff > 0.02f ? 11.0f : 4.0f)) * 2);
        const int frame = ruff > 0.02f ? ((int)(g.time * 16.0f) % 2) : ((int)k.flap % 2);
        for (int s : {-1, 1}) blit(KIWI[frame], 9, x + s, y, 1, !k.left, NULL, 'l'), blit(KIWI[frame], 9, x, y + s, 1, !k.left, NULL, 'l');
        blit(KIWI[frame], 9, x, y, 1, !k.left);
        if (ruff > 0.02f) {
            dot(x + 3, y - 1, ink('R')), dot(x + 6, y - 1, ink('R'));
            if (((int)(g.time * 8.0f) & 1) == 0) {
                dot(x + 1, y - 3, ink('Y')), dot(x + 8, y - 3, ink('Y'));
                if (!k.pointing) text("!", 1, x + 3, y - 10, 'R');
            }
        }
        if (k.mode == 2 && k.target >= 0) find_(k.target, x + 2, y + 8);
        if (k.pointing && (int)(g.time * 3) % 2) text("!", 1, x + 3, y - 10, 'B');
    }

    void world(const Game &g)
    {
        const Saved &s = g.s;
        int fx = (int)s.x, fy = (int)s.y - 20;
        if (g.screen == ENDING) fx = TOWER_DOOR.x * TILE + 8, fy = 6 * TILE;
        fy -= (int)(44 * std::min(1.0f, std::max(0.0f, 3.0f - s.y / (6 * TILE))) * std::min(1.0f, std::max(0.0f, 3.0f - fabsf(s.x - TOWER_AT.x * TILE) / (5 * TILE))));  // look up at the lighthouse from its foot
        if (g.screen == TALK) fy += 50;                                     // stay above the talk box
        if (g.screen == KEYS) fy += 70;
        camX = std::max(0, std::min(MAP_W * TILE - LOW_W, fx - LOW_W / 2));
        camY = std::max(-ABOVE, std::min(MAP_H * TILE - LOW_H, fy - LOW_H / 2));
        ground(g);
        if (air.rain > 0.08f) puddles(*this, g, air);
        reflections(*this, g);
        playerPrints(*this, g);

        struct Thing { int y, kind, x, extra; };
        std::vector<Thing> things;
        for (int ty = std::max(0, camY / TILE - 1); ty < std::min(MAP_H, (camY + LOW_H) / TILE + 3); ty++)
            for (int tx = std::max(0, camX / TILE - 1); tx <= std::min(MAP_W - 1, (camX + LOW_W) / TILE + 1); tx++) {
                const uint8_t t = g.world.ground[ty][tx];
                if (t == TREETILE || t == ROCKTILE || t == LAMPTILE) things.push_back({ty * TILE + 15, t, tx * TILE, ty});
            }
        hull(*this), wreck(*this);
        for (int i = 0; i < FOLK; i++)
            if (s.t.gone == i) emptyPlot(*this, HOUSES[i].x, HOUSES[i].y), vanishedSpecks(*this, HOUSES[i].x, HOUSES[i].y, g.time);
            else things.push_back({(HOUSES[i].y + 3) * TILE - 1, 100, 0, i});
        if (s.t.sixth && g.dead()) things.push_back({(SIXTH.y + 3) * TILE - 1, 108, 0, 0});
        things.push_back({(TOWER_AT.y + 3) * TILE - 1, 101, 0, 0});
        things.push_back({(WELL_AT.y + 2) * TILE - 1, 102, WELL_AT.x * TILE, 0});
        things.push_back({WORK[BEA].y * TILE - 1, 103, (WORK[BEA].x + 1) * TILE + 1, (WORK[BEA].y - 1) * TILE + 6});
        things.push_back({WORK[OTTO].y * TILE - 1, 104, (WORK[OTTO].x + 1) * TILE + 2, (WORK[OTTO].y - 1) * TILE + 8});
        for (int i = 0; i < FINDS; i++)
            if (!(s.found & 1 << i) && !(g.kiko.mode == 2 && g.kiko.target == i))
                things.push_back({g.finds[i].y * TILE + (i == CRACKER ? 17 : 4), 105, g.finds[i].x * TILE + 5, i});
        for (int i = 0; i < FOLK; i++) things.push_back({(int)g.folk[i].y + 1, 106, 0, i});
        if (g.echoOn) things.push_back({(int)Game::centre(ECHO_SPOT.y) + 1, 109, 0, 0});
        things.push_back({RADIO_SPOT.y * TILE + 12, 110, RADIO_SPOT.x * TILE, 0});
        if (secretsBottleVisible(g.secrets, g.s.days))
            things.push_back({g.secrets.bottleSpot.y * TILE + 12, 111, g.secrets.bottleSpot.x * TILE, 0});
        things.push_back({(int)s.y + 1, 107, 0, 0});
        std::stable_sort(things.begin(), things.end(), [](const Thing &a, const Thing &b) { return a.y < b.y; });

        clouds(g);
        const auto feet = [&](float px_, float py) { shadowSpot((int)px_ - camX, (int)py - camY + 1, 6, 2), shadowOf(g, (int)px_ - camX - 4, (int)px_ - camX + 4, (int)py - camY, 13, 0.1f); };
        for (const Thing &t : things) {                                    // all shadows first: they lie on the ground
            const int x = t.x - camX, y = t.y - camY;
            if (t.kind == TREETILE) {
                const bool big = t.x / TILE == BIG_TREE.x && t.extra == BIG_TREE.y;
                const float lean = g.dark() ? 0 : std::max(-1.0f, std::min(1.0f, (float)(g.hour() - 12.5) / 5));
                shadowSpot(x + 8 + (int)(lean * (big ? 20 : 11)), y + 2, big ? 26 : 13, big ? 9 : 5);
            } else if (t.kind == ROCKTILE) shadowOf(g, x + 1, x + 15, y - 1, 8);
            else if (t.kind == LAMPTILE) shadowSpot(x + 8, y, 4, 1), shadowOf(g, x + 7, x + 9, y, 20);
            else if (t.kind == 100) shadowOf(g, HOUSES[t.extra].x * TILE - camX, (HOUSES[t.extra].x + 4) * TILE - camX, y - 6, 34);
            else if (t.kind == 101) shadowOf(g, TOWER_AT.x * TILE - camX - 10, TOWER_AT.x * TILE - camX + 42, y - 4, 92, 0.11f);
            else if (t.kind == 102) shadowOf(g, x, x + 32, y - 3, 24);
            else if (t.kind == 103 || t.kind == 104) shadowOf(g, x, x + 14, y, 8);
            else if (t.kind == 106 && g.inside(t.extra)) continue;
            else if (t.kind == 106) feet(g.folk[t.extra].x, g.folk[t.extra].y);
            else if (t.kind == 107) feet(s.x, s.y);
        }
        shadowSpot((int)g.kiko.x - camX, (int)g.kiko.y - camY + 19, 4, 1);

        const bool lamps = g.hour() >= 18.5 || g.hour() < 6.5;
        // Locate nearest visible streetlamp for the Director's non-lethal lampFlicker cue.
        int flickerLampTx = -1, flickerLampTy = -1;
        if (g.director.lampFlicker > 0.02f) {
            float bestD = 1e9f;
            for (const Thing &t : things) {
                if (t.kind != LAMPTILE) continue;
                const float d = Game::far(g.s.x, g.s.y, (float)(t.x + 8), (float)t.y);
                if (d < bestD) bestD = d, flickerLampTx = t.x / TILE, flickerLampTy = t.extra;
            }
        }
        for (const Thing &t : things) {
            const int x = t.x - camX, y = t.y - camY;
            switch (t.kind) {
            case TREETILE:
                if (t.x / TILE == BIG_TREE.x && t.extra == BIG_TREE.y) stand(g, bigTree, x + 8, y);
                else stand(g, trees[mix(t.x, t.extra) % 8], x + 8, y);
                break;
            case ROCKTILE: art(ROCK, x, y - 13); break;
            case LAMPTILE: {
                art(LAMPPOST, x + 4, y - 13);
                const bool baseLit = lamps && !(g.dead() && g.hour() > 0.1 + mix(t.x, t.extra) % 70 / 100.0 + (int)(g.time * 11) % 3 * 0.02);
                const bool isFlicker = (g.director.lampFlicker > 0.02f && t.x / TILE == flickerLampTx && t.extra == flickerLampTy);
                if (isFlicker) {
                    const float fl = g.director.lampFlicker;
                    const float wave = sinf(g.time * 43.0f) * 0.55f + sinf(g.time * 79.0f) * 0.45f;
                    if (wave < -0.25f * (0.4f + fl)) {
                        box(x + 6, y - 12, 4, 4, 's');
                        glow(x + 8, y - 4, 16, 0.28f);
                    } else {
                        const int r = std::max(22, 46 + (int)lroundf(wave * 10.0f * fl));
                        const float strength = std::max(0.35f, 1.1f - fl * 0.45f + wave * 0.25f * fl);
                        glow(x + 8, y - 4, r, strength);
                        if (wave > 0.25f) dot(x + 7, y - 11, ink('W')), dot(x + 8, y - 10, ink('W'));
                    }
                } else if (baseLit) {
                    glow(x + 8, y - 4, 46);
                } else {
                    box(x + 6, y - 12, 4, 4, 's');
                }
                break;
            }
            case 100: house(g, t.extra); break;
            case 108: sixthHouse(*this, g); break;
            case 101: tower(g); break;
            case 102: art(WELL, x, y - 27, 2); break;
            case 103: art(STALL, x, t.extra - camY); break;
            case 104: art(ANVIL, x, t.extra - camY); break;
            case 105: {
                const int at = g.finds[t.extra].y * TILE - camY;
                find_(t.extra, x, t.extra == CRACKER ? at - 22 : at + 6);
                if (t.extra < COG && (int)(g.time * 2 + t.extra) % 3 == 0) dot(x + 6, at + 4, ink('W'));
                if (t.extra == CRACKER && (int)(g.time * 2) % 3 == 0) box(x + 10, at - 25, 1, 3, 'W'), box(x + 9, at - 24, 3, 1, 'W');
                break;
            }
            case 106: {
                if (g.inside(t.extra)) break;
                const Actor &a = g.folk[t.extra];
                const int ax = (int)a.x - camX, ay = (int)a.y - camY;
                if (t.extra == STEN && a.act == B_WORK && !a.moving && g.screen != ENDING) bench_(*this, ax, ay);
                person(t.extra, ax, ay, a.face, a.moving, a.walk);
                work(*this, g, t.extra, ax, ay);
                if (g.dead() && s.t.brave == t.extra) {
                    box(ax + 6, ay - 7, 4, 5, 'Y'), glow(ax + 8, ay - 5, 66);
                    braveLanternRing(*this, ax, ay, g.time);
                }
                const bool chatting = a.act == B_MEET && !a.moving;
                if (chatting && !(g.drama.active && (t.extra == g.drama.a || t.extra == g.drama.b)) && (int)(g.time + t.extra * 1.7f) % 4 == 0) box(ax + 4, ay - 28, 13, 7, 'C'), text("..", 2, ax + 5, ay - 32, 'N');
                if (g.screen == PLAY && g.nearest() == t.extra && !(g.drama.active && g.drama.frozen && (t.extra == g.drama.a || t.extra == g.drama.b))) {
                    promptBadge(ax, ay - 33, g.called(t.extra).c_str(), 'C');
                }
                break;
            }
            case 107: person(FOLK, (int)s.x - camX, (int)s.y - camY, g.face, g.walking && g.screen == PLAY, g.stride); break;
            case 109: echoGhost((int)Game::centre(ECHO_SPOT.x) - camX, (int)Game::centre(ECHO_SPOT.y) - camY, g.time); break;
            case 110: drawRadioWorld(*this, g); break;
            case 111: drawBottleWorld(*this, g); break;
            }
        }
        int which = 0;
        const int leaf = g.screen == PLAY ? g.pageNear() : -1;
        if (leaf >= 0) {
            const int lx = LOG[leaf].at.x * TILE - camX + 8, ly = LOG[leaf].at.y * TILE - camY - 10;
            promptBadge(lx, ly, "read", 'C');
        }
        if (g.screen == PLAY && !g.secrets.radioOpen && !g.secrets.bottleOpen && g.nearest() < 0 && leaf < 0) {
            if (g.nearRadio())
                promptBadge(RADIO_SPOT.x * TILE - camX + 8, RADIO_SPOT.y * TILE - camY - 18, "radio", 'B');
            if (g.nearBottle())
                promptBadge(g.secrets.bottleSpot.x * TILE - camX + 8, g.secrets.bottleSpot.y * TILE - camY - 11, "bottle", 'C');
        }
        const int touch = g.screen == PLAY && !g.walking && g.fishing <= 0 && !g.secrets.radioOpen && !g.secrets.bottleOpen && g.nearest() < 0 && leaf < 0 && !g.nearRadio() && !g.nearBottle() && (g.otherWho < 0 || Game::far(g.s.x, g.s.y, g.other.x, g.other.y) >= 24) ? g.touching(which) : T_NONE;
        if (touch) {                                                       // what X does here
            promptBadge((int)s.x - camX, (int)s.y - camY + 5, THINGS[touch].verb, 'C');
        }
        // Mira's boat lies beside her quay.
        art(BOAT, 55 * TILE + 6 - camX, 25 * TILE + 13 - camY + (int)(sinf(g.time * 1.3f) * 1.5f));
        if (g.fishing > 0) {                                                // the line and its float
            const int x = (int)s.x - camX, y = (int)s.y - camY;
            const int bx = x + 24, by = y + 4 + (g.fishing >= g.biteAt ? 3 : (int)(sinf(g.time * 3) * 1.2f));
            for (int i = 0; i <= 20; i++) dot(x + 4 + i, y - 14 + (by - y + 14) * i * i / 400, ink('c'));
            art(BOBBER, bx - 3, by - 2);
            if (g.fishing >= g.biteAt && (int)(g.time * 6) % 2) text("!", 1, x - 2, y - 32, 'B', 2);
        }
        if (g.late()) leaves(g);
        if (g.dead()) dark(g);
        else if (g.sign.on) tall((int)g.sign.x - camX, (int)g.sign.y - camY, g.time, false);
        lighthouseBeam(*this, g);
        if (s.won) standing(g), aboveIt(g);
        kiko(g);
        if (g.screen == PLAY) drawDrama(*this, g);
        whistled(*this, g);
        if (air.rain < 0.2f) creatures(g);
        if (air.rain > 0.02f) rain(*this, g, air);
        if (air.wind > 0.35f) gusts(*this, g, air);
        mist(*this, g, g.dead() ? 0.34f : air.fog);
        singing(*this, g);
    }

    // ---- The interface ----
    void list(const std::vector<Choice> &all, int at, int x, int y, int w, int most)
    {
        const int n = all.size(), from = std::max(0, std::min(at - most / 2, n - most));
        for (int i = from; i < std::min(n, from + most); i++) {
            const int row = y + (i - from) * 12;
            if (i == at) box(x, row - 2, w, 12, 'E'), text(">", 1, x + 3, row, 'B');
            const int heard = all[i].heard;
            text(all[i].label, x + 12, row, heard == 2 ? (i == at ? 'M' : 'F') : i == at ? 'C' : 'M');
            const int mark = x + 18 + (int)all[i].label.size() * 6;
            if (heard == 2) for (int k = 0; k < 7; k++) box(mark + k, row + (k < 3 ? 3 + k : 7 - k), 1, 2, 'g');  // done
            else if (heard == 1) text("(try again)", 11, mark, row, 'B');
            else if (heard == 3) text("new", 3, mark, row, 'Y');
        }
        if (from > 0) text("^", 1, x + w - 8, y, 'B');
        if (from + most < n) text("v", 1, x + w - 8, y + (most - 1) * 12, 'B');
    }

    void hud(const Game &g)
    {
        const Saved &s = g.s;
        const int mx = safeX(), my = safeY();
        const int leftX = mx + 4, topY = my + 4, botY = LOW_H - my;
        panel(leftX, topY, 58, 20);
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 10; j++)
                for (int k = 0; k < 10; k++)
                    if (PARTS[i][j][k] != '.') dot(leftX + 6 + i * 17 + k, topY + 5 + j, ink(s.parts & 1 << i ? PARTS[i][j][k] : 'E'));
        char when[32];
        snprintf(when, sizeof when, "%02d:%02d", (int)g.hour(), (int)(g.hour() * 6) % 6 * 10);
        panel(LOW_W - mx - 46, topY, 42, 15), text(when, 5, LOW_W - mx - 40, topY + 4, g.dark() ? 'M' : 'C');
        if (safeZone && g.view3d) {
            const char *badge = g.keyboard ? "3D Tab:2D" : "3D R3:2D";
            const int bn = (int)strlen(badge), bw = bn * 6 + 8;
            const int bx = LOW_W - mx - 4 - bw, by = topY + 17;
            panel(bx, by, bw, 13), text(badge, bn, bx + 4, by + 3, 'B');
        }
        std::string bag;
        if (s.shells) bag += "shells " + std::to_string(s.shells) + ", ";
        if (s.twine) bag += "twine, ";
        if (s.cog) bag += "cog, ";
        if (s.fish) bag += "fish, ";
        if (!bag.empty()) {
            bag.resize(bag.size() - 2);
            panel(leftX, topY + 22, bag.size() * 6 + 10, 15), text(bag, leftX + 5, topY + 26, 'M');
        }
        if (g.aloud.stage) return;                                         // you speak: that box stands here
        // One message at a time, always in this place: the longer news first, then short notes, then the button that helps.
        const bool card = !g.cards.empty();
        if (card || (g.noticeTime > 0 && !g.notice.empty())) {
            const std::string &words = card ? g.cards[0] : g.notice;
            const int cols = 58, lines = wrap(words, 0, -400, cols, 'C');
            const int wide = lines > 1 ? cols * 6 + 22 : (int)words.size() * 6 + 22, x = (LOW_W - wide) / 2, y = botY - 15 - lines * 11;
            panel(x, y, wide, 12 + lines * 11);
            if (card) box(x, y + 2, 3, 8 + lines * 11, g.dead() ? 'R' : 'B');
            wrap(words, x + 11, y + 7, cols, 'C');
            return;
        }
        const std::string now = buttons(g, hint(g));                       // the one button that helps here
        if (now.empty()) return;
        const int wide = std::min(LOW_W - 2 * mx - 8, (int)now.size() * 6 + 14);
        const int x = std::max(mx + 4, std::min(LOW_W - mx - wide - 4, (LOW_W - wide) / 2));
        const int key = std::min(now.find("  "), now.size());
        panel(x, botY - 20, wide, 17), text(now, x + 7, botY - 15, 'C');
        if (key < (int)now.size()) text(now.substr(0, key), x + 7, botY - 15, 'B');
    }

    void backdrop(int feel, int x, int y, bool moody = false);                   // faces.h
    void look(int who, int feel, int x, int y, float time, int open, bool round, bool moody = false, bool thinking = false);
    void portrait(const Game &g, int who, int x, int y)
    {
        const bool thinking = (g.screen == TALK || g.screen == KEYS) && g.c.waiting;
        const bool speaking = g.c.sung < 0 && (g.c.waiting || g.c.shown < g.c.line.size());
        const bool moody = g.dead() || g.hour() < 5 || g.hour() >= 23;
        const int bob = sinf(g.time * (thinking ? 1.4f : 2.1f) + who * 0.9f) > 0.35f ? 1 : 0;
        panel(x, y, 52, 56);
        const char rimC = moody ? 'A' : 'c';
        box(x - 1, y - 1, 54, 1, rimC), box(x - 1, y + 56, 54, 1, moody ? 'Q' : rimC), box(x - 1, y, 1, 56, rimC), box(x + 52, y, 1, 56, moody ? 'Q' : rimC);
        backdrop(g.c.feel, x, y, moody);
        if (g.c.fake) box(x + 2, y + 2, 48, 52, 'N');
        if (who == PARROT_ID) {
            const int nod = bob + (speaking && !thinking && (int)(g.time * 7) % 2);
            art(PARROT, x + 2, y + 2 + nod, 2), look(who, g.c.feel, x, y + nod, g.time, nod, false, moody, thinking);
        } else {
            blit(FACE, 22, x + 4, y + 8 + bob, 2, false, &LOOKS[who]);
            blit(FACES[who].over, FACES[who].rows, x + 4, y + 8 + bob, 2, false, &LOOKS[who]);
            if (g.c.fake) {                                                // nearly right
                for (int i : {15, 29}) box(x + i, y + 21 + bob, 8, 9, 'N'), box(x + i + 3, y + 25 + bob, 1, 1, 'W');
                const int gape = std::min(12, 3 + g.c.step * 3);
                box(x + 21, y + 34 + bob, 10, gape, 'N'), box(x + 19, y + 34 + bob, 2, 2, 'N'), box(x + 31, y + 34 + bob, 2, 2, 'N');
                return;
            }
            bool round = false;
            const std::string &line = g.c.line;
            const int open = speaking && !g.c.waiting && !line.empty() ? mouth(line[std::min<size_t>(g.c.shown, line.size() - 1)], round) : 0;
            look(who, g.c.feel, x, y + bob, g.time, open, round, moody, thinking);
        }
        if (thinking && !g.c.fake) {
            const int litDots = 1 + (int)(g.time * 3.5f) % 3;
            const int px_ = (who == PARROT_ID) ? (x + 5) : (x + 31);
            const int py_ = (who == PARROT_ID) ? (y + 44) : (y + 4);
            box(px_, py_, 17, 7, 'N');
            box(px_ + 1, py_ + 1, 15, 5, moody ? '3' : 'L');
            for (int d = 0; d < 3; d++) {
                const int dx = px_ + 3 + d * 5, dy = py_ + 3 - (d == litDots - 1 ? 1 : 0);
                box(dx, dy, 2, 2, d < litDots ? 'Y' : 'E');
            }
        }
    }

    void talk(const Game &g)
    {
        if (g.low.mode) { lowTalk(g); return; }
        const Conversation &c = g.c;
        const int mx = safeX(), my = safeY();
        const bool typing = g.screen == KEYS, keys = typing && !g.keyboard;  // keys: letters on the screen, the box above them
        const int boxX = safeZone ? mx + 4 : 8, boxW = safeZone ? LOW_W - 2 * mx - 8 : 464;
        const int top = keys ? (safeZone ? my + 4 : 6) : (safeZone ? LOW_H - my - 114 : 150);
        const int from = keys ? (safeZone ? mx + 68 : 72) : (safeZone ? mx + 14 : 20);
        const int columns = keys ? (safeZone ? 58 : 64) : (safeZone ? 66 : 73);
        const int innerW = safeZone ? boxW - 20 : 442;
        const int heartBase = safeZone ? LOW_W - mx - 52 : 424;
        const int rightEdge = safeZone ? LOW_W - mx - 8 : 472;
        panel(boxX, top, boxW, keys ? 68 : 114);
        portrait(g, c.who, safeZone ? boxX + 6 : 14, keys ? top + 6 : top - 60);
        const std::string name = c.fake ? NAME[c.who] : capital(g.called(c.who)), trade = c.fake ? "not sure" : name == NAME[c.who] ? TRADE[c.who] : "";
        text(name, from, top + 8, 'Y');
        text(trade, from + (name.size() + 1) * 6, top + 8, 'M');
        if (!c.result.empty() && !c.waiting) text("(" + c.result + ")", from + (name.size() + trade.size() + 2) * 6, top + 8, 'B');
        const int hearts = g.s.mood[c.who];                                 // how they feel about you
        for (int i = 0; i < 5 && c.who < FOLK && !c.fake; i++) {
            const bool neg = hearts < 0 && i < abs(hearts);
            const char tone = i < abs(hearts) ? (hearts > 0 ? 'B' : 'R') : 'E';
            const int x = heartBase + i * 8;
            box(x, top + 8, 2, 1, tone), box(x + 3, top + 8, 2, 1, tone), box(x, top + 9, 5, 2, tone);
            box(x + 1, top + 11, 3, 1, tone), box(x + 2, top + 12, 1, 1, tone);
            if (neg) dot(x + 2, top + 9, ink('N')), dot(x + 1, top + 10, ink('N')), dot(x + 2, top + 11, ink('N'));  // cracked red heart
        }
        const std::string line = buttons(g, c.line);
        const int shown = (int)std::min(c.shown, 1e6f), lines = wrap(line, from, top + 22, columns, 'C', 0);
        wrap(line, from, top + 22, columns, 'C', shown, 4, std::max(0, lines - 4));
        if (c.waiting && c.line.empty()) text(capital(g.called(c.who)) + " is thinking" + std::string("...").substr(0, 1 + (int)(g.time * 3) % 3), from, top + 22, 'B');
        if (!c.you.empty()) {                                              // your own last words, and the tune in them
            const int rows_ = std::min(2, wrap(c.you, 0, -99, 56, 'M', 0)), wide = rows_ > 1 ? 56 * 6 : (int)c.you.size() * 6;
            const int x = rightEdge - wide - 14, high = (keys ? 2 : 10) + rows_ * 12, y = keys ? std::min(top + 69, 112 - high) : top - 3 - high;  // the letters begin at 112
            panel(x, y, wide + 14, high), sung(*this, c.you, x + 7, y + (keys ? 3 : 6), c.sung, 'M', 'B', 56);
        }
        if (keys) return;
        box(from, top + 68, innerW, 1, 'E');
        if (typing) {
            text(">", 1, from, top + 75, 'B');
            wrap(c.typed + ((int)(g.time * 2) % 2 ? "_" : ""), from + 12, top + 75, safeZone ? 64 : 70, 'C', 1 << 30, 2);
            if (!c.next.empty() && c.typed.empty()) wrap("You will say: " + c.next, from + 24, top + 75, safeZone ? 62 : 68, 'M', 1 << 30, 2);
            text(c.waiting ? "" : "Enter says it, Esc for the choices", from + 12, top + 101, 'M');
            return;
        }
        const std::vector<Choice> all = g.choices();
        if (!all.empty()) list(all, std::min<int>(c.cursor, all.size() - 1), from, top + 73, innerW, 3);
        else if (!c.next.empty()) wrap("You will say: " + c.next, from, top + 73, safeZone ? 64 : 70, 'M', 1 << 30, 3);
        else text("O leave", 7, from, top + 73, 'M');
    }

    void keyboard(const Game &g)
    {
        const Conversation &c = g.c;
        panel(60, 112, 360, 154);
        box(72, 119, 336, 27, 'E');
        if (!c.next.empty() && c.typed.empty()) wrap("You will say: " + c.next + " (SQUARE changes it)", 84, 122, 53, 'M', 1 << 30, 2);
        wrap(c.typed + ((int)(g.time * 2) % 2 ? "_" : ""), 78, 122, 54, 'C', 1 << 30, 2);
        for (int row = 0; row < 4; row++)
            for (int i = 0; i < 10; i++) {
                const bool at = c.ky == row && c.kx == i;
                const int x = 78 + i * 33, y = 151 + row * 18;
                box(x, y, 28, 15, at ? 'B' : 'L');
                text(KEYBOARD[row] + i, 1, x + 11, y + 4, at ? 'N' : 'C');
            }
        static const char *const WIDE[3] = {"space", "delete", "send"};
        for (int i = 0; i < 3; i++) {
            const bool at = c.ky == 4 && c.kx == i;
            box(78 + i * 110, 223, 105, 15, at ? 'B' : 'L');
            text(WIDE[i], strlen(WIDE[i]), 78 + i * 110 + 52 - strlen(WIDE[i]) * 3, 227, at ? 'N' : 'C');
        }
        middle(g.keyboard ? "Just type. Enter sends, Esc goes back." : "X type, SQUARE delete, TRIANGLE space", 243, 'M');
        if (!g.keyboard) middle("R2 send, O back", 254, 'M');
    }

    // While you talk into the microphone: over the choices, or over the letters.
    static std::string listener(const Game &g)      // who turns to you while you speak on your way
    {
        return g.addressed < 0 ? "Nobody is near. Kiko listens when you say his name."
                               : capital(g.called(g.addressed < FOLK ? g.addressed : g.otherWho)) + " listens.";
    }

    void aloud(const Game &g)
    {
        const Aloud &a = g.aloud;
        const bool onWay = g.screen == PLAY;
        if (!a.stage || (g.screen != TALK && g.screen != KEYS && !onWay)) return;
        const bool letters = g.screen == KEYS && !g.keyboard;
        const int x = letters ? 60 : safeZone ? safeX() + 5 : 9, wide = LOW_W - 2 * x, y = letters ? 150 : (safeZone ? LOW_H - safeY() - 114 : 150) + 69;
        panel(x, y, wide, 44);
        if (a.stage == Aloud::LISTENS) {
            if ((int)(g.time * 3) % 2) box(x + 10, y + 9, 5, 5, 'R');
            text("Listening", x + 22, y + 8, 'Y');
            box(x + 86, y + 10, wide - 96, 3, 'E'), box(x + 86, y + 10, (int)((wide - 96) * std::min(1.0f, sqrtf(a.level))), 3, 'B');
            text(!onWay ? "Let go of L2 when you are done. O cancels." : g.addressed < 0 ? listener(g) : listener(g) + " Let go of L2 when you are done.", x + 22, y + 26, 'M');
        } else if (a.stage == Aloud::WORKS) text(std::string("Listening back...").substr(0, 15 + (int)(g.time * 4) % 3), x + 22, y + 17, 'M');
        else if (a.stage == Aloud::SORRY) wrap(a.words, x + 10, y + 11, 56, 'C', 1 << 30, 2);
        else {
            const int lines = wrap(a.words, x + 10, y + 7, 56, 'C', 0);
            wrap(a.words, x + 10, y + 7, 56, 'C', 1 << 30, 2, std::max(0, lines - 2));
            text(g.low.mode ? "X say it, O cancel" : "X say it, O cancel, SQUARE change it", x + 10, y + 31, 'M');
            box(x + 1, y + 42, (int)((wide - 2) * std::max(0.0f, 1 - a.time / Aloud::LET_SEE)), 1, 'B');
        }
    }

    void dim() { for (auto &row : light) for (uint8_t &l : row) l = (l & 0xCF) | 32; }  // the island, behind something to read

    void journal(const Game &g)
    {
        const Saved &s = g.s;
        dim();
        if (g.journalPage == 2) { morningChronicle(*this, g, air); return; }
        if (g.journalPage == 1 || g.book) { whatTheySay(*this, g); return; }
        panel(22, 10, 436, 250);
        text("Journal", 7, 36, 20, 'B', 2);
        text("Day " + std::to_string(s.days + 1), 132, 27, 'M');
        struct Entry { int part, person; const char *name, *extra; };
        const Entry parts[3] = {
            {LENS, MIRA, "The lens", s.facts & F_LETTER ? "Pip says she has a letter she cannot read." : ""},
            {GEAR, OTTO, "The gear", s.facts & F_SPANNER ? "Pip saw him at the lighthouse before the storm." : ""},
            {OIL, BEA, "The lamp oil", s.facts & F_SECRET ? "Sten's coins: she never takes them off his tab." : ""},
        };
        const auto partNote = [&](int i) -> std::string {
            static const int WHOSE[3] = {K_LENS, K_GEAR, K_OIL};
            if (!g.heardOf(WHOSE[i])) {
                return i == 0 ? "Lens: missing after the storm."
                     : i == 1 ? "Gear: missing after the storm."
                              : "Lamp oil: missing after the storm.";
            }
            if (i == 0) {
                if (!g.heardOf(K_TWINE)) return "Mira has it. You'll find her on the east quay.";
                return s.twine ? "Mira has it. Bring her the twine." : "Mira has it. She needs some twine for her net.";
            }
            if (i == 1) {
                if (!g.heardOf(K_COG)) return "Otto has it. His shed is in the south-west.";
                return s.cog ? "Otto has it. Bring him the brass cog." : "Otto has it. He needs the brass cog that lies on the little rock.";
            }
            if (s.fish) return "Bea has it. Bring her the fresh fish.";
            if (s.facts & F_TAB) return "Bea has it. Tell her that Sten has paid.";
            return "Bea has it in her shop. Ask her what she wants for it.";
        };
        int y = 46;
        for (int i = 0; i < 3; i++) {
            const Entry &e = parts[i];
            const bool got = s.parts & e.part;
            for (int j = 0; j < 10; j++) for (int k = 0; k < 10; k++) if (PARTS[i][j][k] != '.') dot(36 + k, y - 2 + j, ink(got ? PARTS[i][j][k] : 'E')), light[y - 2 + j][36 + k] = 15;
            text(e.name, strlen(e.name), 52, y, got ? 'M' : 'C');
            y += 12;
            const std::string step = storyHint(g, e.person);
            y += 11 * wrap(got ? "Found." : !step.empty() ? step : partNote(i), 52, y, 40, 'M');
            if (!got && e.extra[0]) y += 11 * wrap(e.extra, 52, y, 40, 'B');
            y += 6;
        }
        if (s.parts == ALL_PARTS && !s.won) text("Take them to the lighthouse door.", 33, 36, std::min(y, 174), 'B');
        if (g.low.open(g) || (s.won && s.seen == (1 << PAGES) - 1 && s.below.stage < L_OVER))
            wrap("The door under the lighthouse opens after midnight.", 36, 185, 42, 'B', 1 << 30, 2);
        if (s.seen) {
            int found = 0;
            for (int i = 0; i < PAGES; i++) found += s.seen >> i & 1;
            wrap("Torn pages: " + std::to_string(found) + " of 5. They only lie there between midnight and four.", 36, 209, 42, 'M', 1 << 30, 2);
        }
        box(36, 237, 408, 1, 'E');
        {
            struct KeyHint { const char *key, *label; };
            static const KeyHint KB_HINTS[] = {{"Shift", "run"}, {"Tab", "3D"}, {"C", "fetch"}, {"K", "Kiko"}, {"1-5/H", "whistle"}, {"Esc", "back"}};
            static const KeyHint PAD_HINTS[] = {{"R2", "run"}, {"R3", "3D"}, {"SQ", "fetch"}, {"L1", "Kiko"}, {"L2", "whistle"}, {"O", "back"}};
            const KeyHint *items = g.keyboard ? KB_HINTS : PAD_HINTS;
            int totalChars = 0;
            for (int i = 0; i < 6; i++) totalChars += (int)strlen(items[i].key) + 1 + (int)strlen(items[i].label) + (i < 5 ? 2 : 0);
            int cx = 36 + (408 - totalChars * 6) / 2;
            for (int i = 0; i < 6; i++) {
                const int kl = (int)strlen(items[i].key), ll = (int)strlen(items[i].label);
                text(items[i].key, kl, cx, 243, 'B');
                cx += (kl + 1) * 6;
                text(items[i].label, ll, cx, 243, 'M');
                cx += (ll + 2) * 6;
            }
        }
        text("1/3", 3, 266, 27, 'M');
        text("< >", 3, 290, 27, 'M');
        map(*this, g, 316, 24);
        {
            const int mx0 = 316, my0 = 24;
            const int lx = mx0 + (TOWER_AT.x * TILE + 16) / 8, ly = my0 + (TOWER_AT.y * TILE + 16) / 8;
            box(lx - 3, ly - 4, 7, 9, 'N');
            text("L", 1, lx - 2, ly - 3, s.won ? 'Y' : 'W');
            for (int i = 0; i < FOLK; i++) {
                if (!(s.facts & (F_MET << i)) || s.t.gone == i) continue;
                const int hx = mx0 + (HOUSES[i].x * TILE + 32) / 8, hy = my0 + (HOUSES[i].y * TILE + 24) / 8;
                box(hx - 3, hy - 4, 7, 9, 'N');
                text(g.heardOf(1 << i) ? NAME[i] : "?", 1, hx - 2, hy - 3, 'B');
            }
            if ((int)(g.time * 3) % 3) {
                const int px_ = mx0 + (int)s.x / 8, py = my0 + (int)s.y / 8;
                box(px_ - 2, py - 2, 5, 5, 'N');
                box(px_ - 1, py - 1, 3, 3, 'Y');
            }
        }
        staff(*this, g, 316, 126);
        if (g.dead() && s.nights) text("It sings while it walks.", 24, 306, 214, 'M'), text("It hates to be watched.", 23, 306, 225, 'M');
    }

    void dusk(const Game &g)                       // behind the title
    {
        for (int y = 0; y < LOW_H; y++)                                    // dusk, darker upwards and in the deep
            for (int x = 0; x < LOW_W; x++) {
                const float d = dither(x, y) - 0.5f;
                const int up = std::max(0, std::min(4, (int)(y / 48.0f + d))), down = std::max(0, std::min(3, (int)((y - 200) / 18.0f + d)));
                dot(x, y, ink(y < 200 ? "Nl3Qi"[up] : "aQ3l"[down]));
            }
        for (int i = 0; i < 90; i++)
            if ((int)(g.time * 1.5f + i) % 9 && (mix(i, 3) % LOW_W > 270 || mix(i, 9) % 130 < 40)) dot(mix(i, 3) % LOW_W, mix(i, 9) % 130, ink(i % 5 ? 'M' : 'C'));
        for (int j = -60; j < 60; j++)                                     // the moon and its ring
            for (int i = -60; i < 60; i++) {
                const int d = i * i + j * j;
                if (d < 30 * 30) dot(410 + i, 62 + j, ink((i - 8) * (i - 8) + (j - 6) * (j - 6) < 50 || (i + 11) * (i + 11) + (j + 8) * (j + 8) < 26 || (i + 6) * (i + 6) + (j - 14) * (j - 14) < 14 ? 'w' : i + j > 26 ? 'w' : 'c'));
                else if (d < 60 * 60 && dither(410 + i, 62 + j) > 0.35f + d / 5000.0f) dot(410 + i, 62 + j, ink('Q'));
            }
        for (int x = 150; x < 292; x++) {                                  // the island, far out, with its dark tower
            const float u = (x - 221) / 71.0f;
            const int high = (int)((1 - u * u) * 15 + noise(x, 9, 6, 8) * 5 * (1 - u * u));
            box(x, 201 - high, 1, high, 'l');
        }
        for (int j = 0; j < 36; j++) box(232 - (5 - j / 12), 188 - j, 2 * (5 - j / 12), 1, 'n');
        box(226, 150, 12, 2, 'n'), box(228, 145, 1, 5, 'n'), box(235, 147, 1, 3, 'n');
        for (int y = 202; y < LOW_H; y += 3) {                             // waves, and the moon's road on them
            const int deep = y - 198;
            for (int k = 0; k < 9; k++) {
                const int x = (int)(mix(k, y) % 520 + g.time * (3 + deep / 14.0f)) % 520 - 30;
                box(x, y, 4 + deep / 6, 1, deep < 26 ? 'A' : 'a');
            }
            const int wide = 5 + deep / 3 + (int)(sinf(g.time * 1.6f + y) * 4);
            box(410 - wide + mix(y, (int)(g.time * 2)) % 7 - 3, y, wide * 2, 1, deep < 22 ? 'c' : 's');
        }
        if (g.s.won) {                                                     // lit, and somebody has come to look
            for (int x = 236; x < LOW_W; x++)
                for (int w = -(x - 236) / 11; w <= (x - 236) / 11; w++)
                    if (dither(x, 147 + w) < 0.42f - (x - 236) / 640.0f) dot(x, 147 + w - (x - 236) / 9, ink('Y'));
            box(229, 145, 6, 5, 'Y');
            const int close = std::min(g.s.days, 6), at = 246 + close * 5, deep = 222 + close * 7;
            tall(at, deep + 8, g.time);
            for (int k = 0; k < 9; k++) box(at - 12, deep + k, 24, 1, deep + k < 218 ? 'a' : deep + k < 240 ? 'Q' : '3');
            box(at - 11 + (int)(sinf(g.time) * 2), deep, 22, 1, 'I');
        }
        box(300, 202, 150, 12, 'b'), box(300, 214, 150, 5, 'd'), box(312, 219, 8, 24, 'd'), box(428, 219, 8, 24, 'd');
        art(PARROT, 322, 202 - 21 * 4, 4);
    }
    void title(const Game &g)
    {
        camX = camY = 0;
        if (!empty) dusk(g);
        for (int i = 0; i < 6; i++) text(&"ISLAND"[i], 1, 46 + i * 36, 46 + (int)lroundf(sinf(g.time * 1.1f + i * 0.7f) * 2), 'C', 6);
        text(g.confirmNew ? "Replace your saved island?" : (g.s.won ? "The light was never for the ships." : "The lighthouse is dark."), 48, 102, g.confirmNew ? 'B' : 'M');
        const std::vector<Choice> all = g.choices();
        const int sel = std::min<int>(g.cursor, all.size() - 1);
        list(all, sel, 46, 122, g.confirmNew ? 166 : 174, 3);
        if (!g.confirmNew) {
            const int modeRow = g.hasSave ? 2 : 1;
            const int more = std::max(0, (int)all.size() - 3);             // Quit makes a fourth row: the list scrolls, and its marks take the edge
            const int my = 122 + (modeRow - std::max(0, std::min(sel - 1, more))) * 12;
            text("< >", 3, more ? 186 : 198, my, sel == modeRow ? 'B' : 'M');
            panel(46, 162, 174, 34);
            if (g.selectedMode == MODE_DAILY) {
                text(std::string("Seed ") + formatDailyKey(g.dailyOverride > 0 ? g.dailyOverride : currentDailyKey()), 52, 168, 'B');
                text(std::string("Shared weather, fish, moods"), 52, 179, 'C');
            } else {
                wrap(MODE_INFO[g.selectedMode].shortDesc, 52, 168, 27, 'C', 1 << 30, 2);
            }
            panel(46, 199, 174, 16);
            text(buttons(g, "X choose  < > mode"), 52, 204, 'M');
        } else {
            text(buttons(g, "X  choose  O  cancel"), 48, 166, 'M');
        }
    }

    static bool lastWords(const Game &g, std::string &one, std::string &two)      // of this page of the ending; false: a picture of its own
    {
        static const char *const WORDS[ENDINGS][2] = {
            {"The lens goes in, the gear bites, and the oil catches.", "For the first time since the storm, the light turns."},
            {"Mira opens her tin, and somebody reads to her until it's late.", "Sten still has his coffee at ten, and Bea still writes it down."},
            {"Kiko takes the top of the lighthouse,", "and, whenever anybody asks, all of the credit."},
            {"Kiko stops talking in the middle of a word.", "The light has just gone round, and something out there didn't move."},
            {"There are a lot of them, and they've been there for a while.", "The light was never for the ships."},
            {"", ""},
        };
        const int page = std::min(g.page, ENDINGS - 1);
        const auto mine = g.tale();
        const bool own = page == 1 && g.told < (int)mine.size();                 // what you did, one page for each story
        one = own ? mine[g.told].first : WORDS[page][0], two = own ? mine[g.told].second : WORDS[page][1];
        return page < ENDINGS - 1;
    }

    void ending(const Game &g)
    {
        std::string one, two;
        if (!lastWords(g, one, two)) {                                         // the next game
            box(0, 0, LOW_W, LOW_H, 'N');
            tall(240, 128, g.time);
            text("BELOW THE LIGHT", 15, 105, 160, 'C', 3);
            middle("There were six houses.", 200, 'M');
            middle("X", 248, 'E');
            return;
        }
        const int mx = safeX(), my = safeY();
        const int epTop = safeZone ? LOW_H - my - 60 : 206;
        panel(safeZone ? mx + 4 : 8, epTop, safeZone ? LOW_W - 2 * mx - 8 : 464, 58);
        middle(one, epTop + 10, 'C'), middle(two, epTop + 24, 'C');
        middle(g.page == 2 ? "X  the end" : "X  go on", epTop + 42, 'B');
    }

    void words(const Game &g)                      // over the platform's island: what people say and sing, around the player in the middle
    {
        camX = (int)g.s.x - LOW_W / 2, camY = (int)g.s.y - LOW_H / 2 - 14;
        if (g.screen != PLAY) return;
        drawDrama(*this, g), whistled(*this, g), singing(*this, g);
        if (g.fishing > 0 && g.fishing >= g.biteAt && (int)(g.time * 6) % 2) text("!", 1, LOW_W / 2 - 2, LOW_H / 2 - 46, 'B', 2);
    }

    // ---- One picture: colour numbers, then the palette of the hour ----
    static uint32_t tint(uint32_t c, float r, float g, float b)
    {
        const int R = std::min(255, (int)((c >> 16) * r)), G = std::min(255, (int)((c >> 8 & 255) * g)),
                  B = std::min(255, (int)((c & 255) * b));
        return R << 16 | G << 8 | B;
    }

    static void sky(double hour, float (&t)[3])
    {
        struct Key { double hour; float r, g, b; };
        static const Key HOURS[] = {{0, .36f, .45f, .72f}, {5, .36f, .45f, .72f}, {6.5, .95f, .74f, .74f}, {8.5, 1, 1, 1},
                                    {17, 1, 1, 1}, {19, 1.04f, .76f, .58f}, {20.5, .60f, .52f, .74f}, {22, .36f, .45f, .72f},
                                    {24, .36f, .45f, .72f}};
        int i = 0;
        while (i < 7 && hour >= HOURS[i + 1].hour) i++;
        const float f = (hour - HOURS[i].hour) / (HOURS[i + 1].hour - HOURS[i].hour);
        t[0] = HOURS[i].r + (HOURS[i + 1].r - HOURS[i].r) * f;
        t[1] = HOURS[i].g + (HOURS[i + 1].g - HOURS[i].g) * f;
        t[2] = HOURS[i].b + (HOURS[i + 1].b - HOURS[i].b) * f;
    }

    // Under the lighthouse, in below_view.h
    void below(const Game &g);
    void draw3d(const Game &g);                                             // view3d.h
    void drawBelow3d(const Game &g);
    void lowRoom(const Game &g);
    void lowFixture(const Game &g, const Fixture &f, int x, int y);
    void lowFigure(int x, int y, int face, bool moving, float walk, int hollow);
    void lowGirl(int x, int y, bool still, bool named);
    void lowFace(int cx, int cy, float like, float t, float size, bool speaking, float show, int feel);
    void lowTable(const Game &g);
    void lowDoor(const Game &g);
    void lowEnd(const Game &g);
    void lowTalk(const Game &g);
    void lowPaper(const Game &g);
    float smile = 1, gape = 0;                      // of the one below, on their way to what it feels
    void aboveIt(const Game &g);
    bool belowTint(const Game &g, float (&t)[3]) const;

    // The pictures that a platform with its own island draws: the walk in 3D, the title and the end. The rest is this drawing.
    static bool outdoors(const Game &g)
    {
        if (g.screen == TITLE || g.screen == ENDING || g.screen == INTRO) return true;
        return g.view3d && !g.low.on && g.screen != PAGE && g.screen != DOOR && !(g.screen == CAUGHT && g.caught > -0.7f);
    }
    // The screens that a platform with 'pages' writes itself. The journal, the stamps and what covers the island stay here.
    static bool written(const Game &g)
    {
        std::string one, two;
        if (!outdoors(g) || g.screen == JOURNAL || g.screen == CAUGHT) return false;
        if (g.screen == PLAY) return !g.secrets.radioOpen && !g.secrets.bottleOpen;
        return g.screen == PAUSE ? !g.stampsOpen : g.screen != ENDING || lastWords(g, one, two);
    }
    void draw(const Game &g, uint32_t *out, const InspectData *inspect = NULL)
    {
        empty = over && outdoors(g);
        memset(light, empty ? 0xC0 : 0, sizeof light);                     // fog that nothing else gives: what is drawn takes it away
        if (empty) memset(px, 0, sizeof px);
        air = weather(g);
        const bool theirs = empty && pages && written(g);
        if (theirs) { words(g); if (g.screen == PAUSE) dim(); }
        else if (g.screen == TITLE) title(g);
        else if (g.screen == INTRO) coming(*this, g);
        else if (g.low.on) {
            if (g.view3d && g.low.jolt >= 2 && (g.screen == BELOW || g.screen == PAUSE || ((g.screen == TALK || g.screen == KEYS) && g.low.mode == M_NONE))) {
                skip3dBadge = safeZone;
                drawBelow3d(g);
                skip3dBadge = false;
                if (g.screen == TALK || g.screen == KEYS) {
                    lowTalk(g);
                    if (g.screen == KEYS && !g.keyboard) keyboard(g);
                } else {
                    const int mx = safeX(), my = safeY();
                    const int lamp = g.s.below.lamp;
                    panel(mx + 4, my + 4, 13 + LAMP_FULL * 9, 17);
                    for (int i = 0; i < LAMP_FULL; i++) {
                        const int lx = mx + 11 + i * 9;
                        if (i < lamp) box(lx + 1, my + 8, 2, 2, 'B'), box(lx, my + 10, 4, 5, 'Y'), box(lx + 1, my + 12, 2, 2, 'C');
                        else box(lx, my + 13, 4, 2, 'E');
                    }
                    if (safeZone) {
                        const char *badge = g.keyboard ? "3D Tab:2D" : "3D R3:2D";
                        const int bn = (int)strlen(badge), bw = bn * 6 + 8;
                        const int bx = LOW_W - mx - 4 - bw;
                        panel(bx, my + 4, bw, 13), text(badge, bn, bx + 4, my + 7, 'B');
                    }
                    if (g.noticeTime > 0 && !g.notice.empty() && g.low.fade < 0.5f) {
                        const int wide = std::min(LOW_W - 2 * mx - 4, (int)g.notice.size() * 6 + 16);
                        panel((LOW_W - wide) / 2, LOW_H - my - 30, wide, 18), middle(g.notice, LOW_H - my - 25, 'C');
                    }
                    if (g.screen == PAUSE) {
                        if (g.stampsOpen) {
                            dim(), drawStampBook(*this, g);
                        } else {
                            panel(172, 84, 136, 84), text("Paused", 6, 222, 92, 'B');
                            list(g.choices(), std::min<int>(g.cursor, g.choices().size() - 1), 178, 109, 124, 4);
                        }
                    }
                }
            } else {
                below(g);
                if (g.screen == KEYS && !g.keyboard) keyboard(g);
            }
        } else {
            if (empty) words(g);
            else if (g.view3d) {
                skip3dBadge = safeZone;
                draw3d(g);
                skip3dBadge = false;
            } else world(g);
            if (g.screen == PLAY && g.secrets.radioOpen) drawRadioOverlay(*this, g, air);
            else if (g.screen == PLAY && g.secrets.bottleOpen) drawBottleOverlay(*this, g);
            else if (g.screen == PLAY) hud(g);
            else if (g.screen == TALK) talk(g);
            else if (g.screen == KEYS) { talk(g); if (!g.keyboard) keyboard(g); }
            else if (g.screen == JOURNAL) journal(g);
            else if (g.screen == ENDING) ending(g);
            else if (g.screen == PAGE) leaf(g);
            else if (g.screen == DOOR) behindTheDoor(*this, g);
            else if (g.screen == KEEPER_) {
                panel(90, 80, 300, 84), middle("The lamp is ready. Somebody has to mind it.", 92, 'C');
                list(g.choices(), std::min<int>(g.cursor, g.choices().size() - 1), 100, 114, 280, 3);
            }
            else if (g.screen == CAUGHT) caught(g);
            else if (g.screen == PAUSE) {
                if (g.stampsOpen) {
                    dim(), drawStampBook(*this, g);
                } else {
                    dim(), panel(172, 84, 136, 84), text("Paused", 6, 222, 92, 'B');
                    list(g.choices(), std::min<int>(g.cursor, g.choices().size() - 1), 178, 109, 124, 4);
                }
            }
        }
        if (!theirs) aloud(g);
        float t[3];
        sky(g.hour(), t);
        if (!g.s.won && (g.hour() > 23.5 || g.hour() < 4.5)) {               // darker than a night should be
            const double h = g.hour() > 12 ? g.hour() - 24 : g.hour();
            const float deep = (float)std::max(0.0, std::min(1.0, std::min((h + 0.5) / 0.9, (4.5 - h) / 0.5)));
            t[0] *= 1 - 0.62f * deep, t[1] *= 1 - 0.55f * deep, t[2] *= 1 - 0.55f * deep;
        }
        belowTint(g, t);
        const float grey[3] = {1 - 0.36f * air.rain, 1 - 0.27f * air.rain, 1 - 0.14f * air.rain};
        for (int k = 0; k < 3; k++) t[k] *= grey[k];
        if ((g.screen == CAUGHT && g.caught > -0.7f) || g.screen == PAGE || g.screen == DOOR) t[0] = .92f, t[1] = .95f, t[2] = 1;
        // For every thickness of fog, every shadow and every strength of lamplight one row of colours.
        static uint32_t rows[4][4][16][INK_COUNT];
        const float haze[3] = {205 * t[0], 215 * t[1], 218 * t[2]};
        const int fogs = !g.low.on && (air.fog > 0.01f || g.dead()) ? 4 : 1;
        static const float SHADE[4][3] = {{1, 1, 1}, {.87f, .90f, .96f}, {.62f, .69f, .84f}, {.62f, .69f, .84f}}, WARM[3] = {1.12f, .84f, .58f};
        for (int i = 0; i < INK_COUNT; i++) {
            const bool own = strchr("YNCMBLEW", INKS[i].letter) || g.screen == TITLE || g.screen == INTRO;
            for (int s = 0; s < 4; s++)
                for (int l = 0; l < 16; l++) {
                    float c[3];
                    for (int k = 0; k < 3; k++) {
                        const float dim = t[k] * (g.dark() ? 1 - (1 - SHADE[s][k]) * 0.5f : SHADE[s][k]);
                        c[k] = dim + std::max(0.0f, WARM[k] - dim) * l / 15;
                    }
                    const uint32_t clear = own ? INKS[i].rgb : tint(INKS[i].rgb, c[0], c[1], c[2]);
                    for (int f = 0; f < fogs; f++) {
                        const float veil = own ? 0 : f * 0.24f * (1 - l / 40.0f);
                        uint32_t mixed = 0;
                        for (int k = 0; k < 3; k++) mixed = mixed << 8 | (uint32_t)((clear >> (16 - 8 * k) & 255) * (1 - veil) + std::min(255.0f, haze[k] + WARM[k] * l * 4) * veil);
                        rows[f][s][l][i] = mixed;
                    }
                }
        }
        const uint8_t *p = &px[0][0], *l = &light[0][0];
        const uint32_t *row = &rows[0][0][0][0];
        for (int i = 0; i < LOW_W * LOW_H; i++) out[i] = row[l[i] * INK_COUNT + p[i]];
        if (g.screen == INTRO && !empty) develop(*this, out);
        if (g.screen == PAUSE && g.stampsOpen) {
            for (int y = 10; y < 260; y++)
                for (int x = 22; x < 458; x++)
                    out[y * LOW_W + x] = INKS[px[y][x]].rgb;
        }
        if (empty) for (int i = 0; i < LOW_W * LOW_H; i++) out[i] = l[i] < 0xC0 ? 0xff000000 | out[i] : l[i] & 0x30 ? 0x80000000 : 0;
        if (inspect && inspect->on) drawInspect(*this, g, out, *inspect);
        if (empty) for (int i = 0; i < LOW_W * LOW_H; i++) if (out[i] && !(out[i] >> 24)) out[i] |= 0xff000000;  // the inspector's
    }
};

// Rows of the small picture, each SCALE times wide and high, into a 1920 x 1080 one. Only rows that differ
// from what this screen buffer already shows are written.
static void present(const uint32_t *low, uint32_t *was, uint32_t *screen)
{
    static uint32_t wide[LOW_W * SCALE];
    for (int y = 0; y < LOW_H; y++) {
        const uint32_t *row = low + y * LOW_W;
        if (!memcmp(row, was + y * LOW_W, LOW_W * 4)) continue;
        memcpy(was + y * LOW_W, row, LOW_W * 4);
        for (int x = 0; x < LOW_W; x++)
            for (int k = 0; k < SCALE; k++) wide[x * SCALE + k] = 0x80000000u | row[x];
        for (int k = 0; k < SCALE; k++) memcpy(screen + (y * SCALE + k) * LOW_W * SCALE, wide, sizeof wide);
    }
}

}  // namespace isle
#include "faces.h"
#include "feel.h"
#include "intro.h"
#include "below_view.h"
#include "view3d.h"

namespace isle {
inline void View::draw3d(const Game &g) { draw3dImpl(*this, g); }
inline void View::drawBelow3d(const Game &g) { drawBelow3dImpl(*this, g); }
}
