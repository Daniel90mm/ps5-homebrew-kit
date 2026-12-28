// Tools for the pictures of the introduction (opening.h): light in real colours, figures modelled from simple solids and lit once,
// a sea in perspective, sky, rain and glow. Works at K = 1 (480 x 270) and K = 2 (960 x 540). No PS4 calls, no game.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <vector>

// The two loops over every dot: GCC uses four lanes only when asked. Clang (PS4, PS5, web) does it by itself.
#if defined(__GNUC__) && !defined(__clang__)
#define PAINT_FAST __attribute__((optimize("O3", "no-math-errno", "no-trapping-math")))
#else
#define PAINT_FAST
#endif

namespace isle {
namespace paint {

static const int UW = 480, UH = 270;              // the picture in units; a unit is K dots

struct V3 { float x, y, z; };
static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
static inline V3 unit(V3 a) { return a * (1 / std::max(1e-9f, len(a))); }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
// std::min and std::max do not melt into the PAINT_FAST loops.
#define ALWAYS __attribute__((always_inline)) static inline
ALWAYS float lo(float a, float b) { return a < b ? a : b; }
ALWAYS float hi(float a, float b) { return a > b ? a : b; }
ALWAYS int lo(int a, int b) { return a < b ? a : b; }
ALWAYS int hi(int a, int b) { return a > b ? a : b; }
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float ramp(float a, float b, float v) { const float t = clamp01((v - a) / (b - a)); return t * t * (3 - 2 * t); }
static inline float light(float v) { return powf(v, 2.2f); }
static inline V3 rgb(uint32_t c, float much = 1) { return V3{light((c >> 16 & 255) / 255.0f), light((c >> 8 & 255) / 255.0f), light((c & 255) / 255.0f)} * much; }

static inline uint32_t hash(int x, int y, int z = 0)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}
static inline float chance(int x, int y, int z = 0) { return (hash(x, y, z) & 0xFFFF) / 65536.0f; }
static float noise(V3 p)                          // smooth, 0 to 1
{
    const int x = (int)floorf(p.x), y = (int)floorf(p.y), z = (int)floorf(p.z);
    const auto ease = [](float f) { return f * f * (3 - 2 * f); };
    const float u = ease(p.x - x), v = ease(p.y - y), w = ease(p.z - z);
    float sum[2];
    for (int k = 0; k < 2; k++)
        sum[k] = (chance(x, y, z + k) * (1 - u) + chance(x + 1, y, z + k) * u) * (1 - v) + (chance(x, y + 1, z + k) * (1 - u) + chance(x + 1, y + 1, z + k) * u) * v;
    return sum[0] * (1 - w) + sum[1] * w;
}
static float clouds(V3 p, int octaves)            // noise in noise
{
    float sum = 0, much = 0.5f;
    for (int i = 0; i < octaves; i++, p = p * 2.03f + V3{7.1f, 3.7f, 1.9f}, much *= 0.5f) sum += much * noise(p);
    return sum;
}

// ---- The picture ----
struct Canvas {
    int k = 0, w = 0, h = 0;
    std::vector<float> r, g, b;
    void size(int k_)
    {
        if (k == k_) return;
        k = k_, w = UW * k, h = UH * k;
        r.assign(w * h, 0), g.assign(w * h, 0), b.assign(w * h, 0);
    }
    void add(int x, int y, V3 c)
    {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        const int i = y * w + x;
        r[i] += c.x, g[i] += c.y, b[i] += c.z;
    }
    void over(int x, int y, V3 c, float a)
    {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        const int i = y * w + x;
        r[i] += (c.x - r[i]) * a, g[i] += (c.y - g[i]) * a, b[i] += (c.z - b[i]) * a;
    }
    // A line from one place to another in units, with soft edges.
    void line(float x0, float y0, float x1, float y1, float wide, V3 c, float a = 1)
    {
        x0 *= k, y0 *= k, x1 *= k, y1 *= k, wide *= k;
        const float half = std::max(0.5f, wide / 2), thin = std::min(1.0f, wide);
        const float dx = x1 - x0, dy = y1 - y0, l2 = std::max(1e-6f, dx * dx + dy * dy);
        const int top = std::max(0, (int)(std::min(y0, y1) - half - 1)), bottom = std::min(h - 1, (int)(std::max(y0, y1) + half + 1));
        for (int y = top; y <= bottom; y++) {
            float from = std::min(x0, x1) - half - 1, to = std::max(x0, x1) + half + 1;
            if (fabsf(dy) > 1) {                                           // only the part of the row that the line can touch
                const float ya = clamp01((y - half - 1.5f - y0) / dy), yb = clamp01((y + half + 1.5f - y0) / dy);
                from = std::max(from, x0 + dx * (dx * (yb - ya) > 0 ? ya : yb) - half - 1.5f), to = std::min(to, x0 + dx * (dx * (yb - ya) > 0 ? yb : ya) + half + 1.5f);
            }
            for (int x = std::max(0, (int)from); x <= std::min(w - 1, (int)to); x++) {
                const float px = x + 0.5f - x0, py = y + 0.5f - y0, t = clamp01((px * dx + py * dy) / l2);
                const float d = hypotf(px - dx * t, py - dy * t), much = clamp01(half + 0.5f - d) * thin * a;
                if (much > 0) over(x, y, c, much);
            }
        }
    }
    // Light around a lamp: it only adds.
    void glow(float cx, float cy, float radius, V3 c, float sharp = 3)
    {
        cx *= k, cy *= k, radius *= k;
        for (int y = std::max(0, (int)(cy - radius)); y < std::min<float>(h, cy + radius); y++)
            for (int x = std::max(0, (int)(cx - radius)); x < std::min<float>(w, cx + radius); x++) {
                const float d = 1 - ((x - cx) * (x - cx) + (y - cy) * (y - cy)) / (radius * radius);
                if (d > 0) add(x, y, c * (sharp > 2.5f ? d * d * d : d));
            }
    }
};

// Where we stand: x to the right, y up, z away from us, metres. The horizon is a straight row, so the sea and the figures agree.
struct Eye {
    V3 at; float far_, horizon;                   // far_: how many units wide one metre is, one metre away
    float x(V3 p) const { return UW / 2 + (p.x - at.x) / (p.z - at.z) * far_; }
    float y(V3 p) const { return horizon - (p.y - at.y) / (p.z - at.z) * far_; }
};

// ---- Figures: solids melted together, seen once by rays, and kept with their light in three layers ----
struct Stuff { V3 color; float shine = 0.15f, glow = 0; int pattern = 0; V3 other = {0, 0, 0}; float soft = 0; };
enum Pattern { PLAIN, PLANKS, KNIT, PLATES, MOTTLE, ROCKY, STONEWORK, FEATHERS, CANVAS_, PAINTED, SHIPSIDE, HAIR };
enum Solid : uint8_t { BALL, PILL, BLOCK, EGG, DRUM, HOOP, HULL };

struct Part {
    Solid solid; bool cut; V3 a, b; float r, r2, melt; int stuff;
    V3 ax, ay, az, mid; float reach, rough, fine;
};

struct Frame { V3 o = {0, 0, 0}, x = {1, 0, 0}, y = {0, 1, 0}, z = {0, 0, 1}; };

struct Model {
    std::vector<Part> parts;
    std::vector<Stuff> stuff;
    Frame f;
    float melt = 0, rough = 0, fine = 0;          // rough: how high the lumps on it are; fine: how many to a metre
    bool cut = false;
    float size = 1;                               // everything put in is so much larger

    int mat(V3 color, float shine = 0.15f, int pattern = PLAIN, V3 other = {0, 0, 0}, float glow = 0, float soft = 0)
    {
        stuff.push_back({color, shine, glow, pattern, other, soft});
        return stuff.size() - 1;
    }
    V3 to(V3 p) const { p = p * size; return f.o + f.x * p.x + f.y * p.y + f.z * p.z; }
    Frame at(V3 o, float yaw = 0, float pitch = 0, float roll = 0) const   // a frame inside this one; yaw turns z towards x
    {
        const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
        const V3 x0 = {cy, 0, -sy}, z0 = {sy * cp, sp, cy * cp}, y0 = cross(z0, x0);
        const auto turn = [&](V3 v) { return f.x * v.x + f.y * v.y + f.z * v.z; };
        Frame n;
        n.o = to(o), n.x = turn(x0 * cr + y0 * sr), n.y = turn(y0 * cr - x0 * sr), n.z = turn(z0);
        return n;
    }
    void put(Solid s, V3 a, V3 b, float r, float r2, int m)
    {
        r *= size, r2 *= size;
        Part p = {s, cut, to(a), b * size, r, r2, melt * size, m, f.x, f.y, f.z, {}, 0, rough, fine > 0 ? fine : 0.9f / std::max(rough, 1e-6f)};
        if (s == PILL || s == DRUM) p.b = to(b), p.mid = (p.a + p.b) * 0.5f, p.reach = len(p.b - p.a) / 2 + std::max(r, r2) * (s == DRUM ? 1.1f : 1.0f);
        else p.mid = p.a, p.reach = s == BALL ? r : s == EGG ? std::max(b.x, std::max(b.y, b.z)) : s == HOOP ? r + r2 : s == HULL ? len(b) * 1.35f : len(b) + r;
        p.reach += p.melt + rough * 0.5f;
        parts.push_back(p);
    }
    void ball(V3 c, float r, int m) { put(BALL, c, {}, r, 0, m); }
    void pill(V3 a, V3 b, float r, float r2, int m) { put(PILL, a, b, r, r2, m); }
    void block(V3 c, V3 half, float round, int m) { put(BLOCK, c, half, round, 0, m); }
    void egg(V3 c, V3 half, int m) { put(EGG, c, half, 0, 0, m); }
    void drum(V3 a, V3 b, float r, float r2, int m) { put(DRUM, a, b, r, r2, m); }
    void hoop(V3 c, float r, float thick, int m) { put(HOOP, c, {}, r, thick, m); }   // around the z of the frame

    static float dist(const Part &q, V3 p)
    {
        switch (q.solid) {
        case BALL: return len(p - q.a) - q.r;
        case PILL: {
            const V3 pa = p - q.a, ba = q.b - q.a;
            const float h = clamp01(dot(pa, ba) / std::max(1e-9f, dot(ba, ba)));
            return len(pa - ba * h) - (q.r + (q.r2 - q.r) * h);
        }
        case DRUM: {
            const V3 pa = p - q.a, ba = q.b - q.a;
            const float l = std::max(1e-6f, len(ba)), h = dot(pa, ba) / l;
            const float round = sqrtf(std::max(0.0f, dot(pa, pa) - h * h)) - (q.r + (q.r2 - q.r) * clamp01(h / l)), ends = fabsf(h - l / 2) - l / 2;
            return round > 0 && ends > 0 ? hypotf(round, ends) : std::max(round, ends);
        }
        default: break;
        }
        const V3 d = p - q.a, l = {dot(d, q.ax), dot(d, q.ay), dot(d, q.az)};
        if (q.solid == BLOCK) {
            const float x = fabsf(l.x) - q.b.x, y = fabsf(l.y) - q.b.y, z = fabsf(l.z) - q.b.z;
            return len({std::max(x, 0.0f), std::max(y, 0.0f), std::max(z, 0.0f)}) + std::min(std::max(x, std::max(y, z)), 0.0f) - q.r;
        }
        if (q.solid == EGG) {
            const V3 n = {l.x / q.b.x, l.y / q.b.y, l.z / q.b.z}, m = {n.x / q.b.x, n.y / q.b.y, n.z / q.b.z};
            const float k0 = len(n), k1 = len(m);
            return k1 < 1e-9f ? -std::min(q.b.x, std::min(q.b.y, q.b.z)) : k0 * (k0 - 1) / k1;
        }
        if (q.solid == HOOP) return hypotf(hypotf(l.x, l.y) - q.r, l.z) - q.r2;
        // A hull along z, bow at +z. b: half its beam, its height from keel to deck, half its length. r: how thick its side is.
        const float v = clamp01(l.y / q.b.y), u = l.z > 0 ? l.z / (q.b.z * (0.90f + 0.12f * v)) : l.z / q.b.z, fore = std::max(0.0f, (u - 0.15f) / 0.85f), aft = std::max(0.0f, (-u - 0.55f) / 0.45f);
        const float up = q.b.y * (1 + 0.42f * fore * fore + 0.12f * aft * aft);
        const float full = (1 - powf(fore, 2.3f - 0.5f * v)) * (1 - 0.35f * aft * aft) * (0.62f + 0.38f * sqrtf(v));
        const float half = q.b.x * std::max(0.0f, full), rake = l.z - q.b.z * (0.90f + 0.12f * v);
        const float side = fabsf(l.x) - half;
        float body = std::max(std::max(side * 0.82f, rake * 0.8f), std::max(-l.y, l.y - up));
        body = std::max(body, -q.b.z - l.z);
        const float deck = up - q.r2;                                      // the deck lies r2 below the rail
        return std::max(body, -std::max(side + q.r, std::max(deck - l.y, rake + q.r)));
    }
    static float melted(float a, float b, float k, float &h)
    {
        if (k <= 0) { h = b < a ? 1 : 0; return std::min(a, b); }
        h = clamp01(0.5f + 0.5f * (a - b) / k);
        if (h <= 0 || h >= 1) return h > 0 ? b : a;                        // exactly: 'a' starts out far too large to subtract from
        return a + (b - a) * h - k * h * (1 - h);
    }
    float field(V3 p, const int *list, int n) const
    {
        float d = 1e6f, h;
        for (int i = 0; i < n; i++) {
            const Part &q = parts[list[i]];
            const V3 o = p - q.mid;
            const float far2 = dot(o, o), beyond = q.reach + std::max(0.0f, d) + q.melt;
            if (!q.cut && far2 > beyond * beyond) continue;               // cannot be the nearest
            float e = dist(q, p);
            if (q.rough > 0 && fabsf(e) < q.rough * 3) e += (clouds(p * q.fine, q.fine > 5 ? 1 : 3) * (q.fine > 5 ? 2 : 1) - 0.42f) * q.rough * std::min(1.0f, 1.5f - fabsf(e) / q.rough * 0.5f);
            d = q.cut ? std::max(d, -e) : melted(d, e, q.melt, h);
        }
        return d;
    }
    // The colour of the nearest solid, melted as the solids are.
    V3 paintAt(V3 p, V3 n, const int *list, int count, float &shine, float &glow, float &soft) const
    {
        float d = 1e6f, h;
        V3 c = {0.5f, 0.5f, 0.5f};
        shine = glow = soft = 0;
        for (int i = 0; i < count; i++) {
            const Part &q = parts[list[i]];
            const float e = dist(q, p);
            if (q.cut) {
                if (-e > d) { const Stuff &s = stuff[q.stuff]; c = s.color, shine = s.shine, glow = s.glow, d = -e; }
                continue;
            }
            const float next = melted(d, e, q.melt, h);
            if (h > 0) {
                const Stuff &s = stuff[q.stuff];
                const V3 o = p - q.a, l = {dot(o, q.ax), dot(o, q.ay), dot(o, q.az)};
                c = mix(c, look(s, l, V3{dot(n, q.ax), dot(n, q.ay), dot(n, q.az)}), h);
                shine += (s.shine - shine) * h, glow += (s.glow - glow) * h, soft += (s.soft - soft) * h;
            }
            d = next;
        }
        return c;
    }
    static V3 look(const Stuff &s, V3 l, V3 n)
    {
        const float grain = noise(l * 9) - 0.5f;
        switch (s.pattern) {
        case PLANKS: {                                                     // boards along z, or up a wall
            const bool wall = fabsf(n.y) < 0.6f;
            const float across = (wall ? l.y : l.x) * 7, board = floorf(across), seam = fabsf(across - board - 0.5f);
            const float vein = noise(V3{across * 5, l.z * 1.5f + board * 9, l.x * 2}) - 0.5f;
            return mix(s.color, s.other, seam > 0.45f ? 0.9f : clamp01(0.28f + 0.5f * (chance((int)board, 3) - 0.5f) + vein * 0.5f));
        }
        case HAIR: { const float strand = noise(V3{l.x * 95, l.y * 14, l.z * 60}) - 0.5f; return mix(s.color, s.other, clamp01(0.45f + strand * 1.5f + grain * 0.3f)); }
        case KNIT: return mix(s.color, s.other, 0.5f + 0.35f * sinf(l.y * 170) * sinf(atan2f(l.x, l.z) * 46) + grain * 0.5f);
        case PLATES: {                                                     // riveted steel, painted, rust below the seams
            const float a = l.z * 0.62f, b = l.y * 1.1f, sa = fabsf(a - floorf(a) - 0.5f), sb = fabsf(b - floorf(b) - 0.5f);
            const float rust = ramp(0.60f, 0.78f, noise(V3{l.z * 3.1f, l.y * 0.7f, 4}) * 0.7f + noise(l * 5) * 0.3f);
            const V3 c = mix(s.color * (0.92f + 0.3f * grain), s.color * 0.55f, sa > 0.487f || sb > 0.482f ? 1 : 0);
            return mix(c, s.other, rust * 0.8f);
        }
        case MOTTLE: return mix(s.color, s.other, clamp01(0.5f + grain * 1.6f));
        case ROCKY: {
            const float t = clouds(l * 0.9f, 4);
            return mix(mix(s.color, s.other, ramp(0.35f, 0.6f, t)), rgb(0x6E9A4E, 0.55f), ramp(0.72f, 0.92f, n.y + (t - 0.45f) * 0.5f) * s.soft);
        }
        case STONEWORK: {
            const float row = floorf(l.y * 3.2f), along = l.x * 1.7f + (fmodf(fabsf(row), 2) > 0.5f ? 0.5f : 0), up = l.y * 3.2f - row;
            const float block = floorf(along), in = along - block;
            const bool seam = in < 0.035f || up < 0.07f;
            return seam ? s.other : s.color * (0.72f + 0.5f * chance((int)block, (int)row) + grain * 0.35f);
        }
        case FEATHERS: {
            const float row = floorf(l.y * 60), up = l.y * 60 - row, across = l.x * 48 + fmodf(fabsf(row), 2) * 0.5f, in = across - floorf(across) - 0.5f;
            return mix(s.color, s.other, clamp01(ramp(0.3f, 0.0f, up - in * in * 1.4f) * 0.75f + grain * 0.4f));
        }
        case CANVAS_: return mix(s.color, s.other, clamp01(0.4f + grain * 1.2f + 0.12f * sinf(l.x * 420) * sinf(l.y * 420)));
        case SHIPSIDE: {                                                   // measured from the keel: red lead, dark paint, a pale strake; planks on deck
            if (n.y > 0.6f) { const float b = l.x * 6, f = fabsf(b - floorf(b) - 0.5f); return mix(rgb(0x9C7A55), rgb(0x3E2A1C), f > 0.42f ? 0.8f : 0.3f + 0.6f * grain); }
            const float a = l.z * 0.55f, sa = fabsf(a - floorf(a) - 0.5f), sag = fabsf(l.z) * 0.02f;
            const float rust = ramp(0.60f, 0.8f, noise(V3{l.z * 2.6f, l.y * 0.6f, 4}) * 0.7f + noise(l * 5) * 0.3f);
            V3 c = l.y < 1.72f ? rgb(0x8E2F2A) : l.y > 3.05f + sag * 2 && l.y < 3.28f + sag * 2 ? rgb(0xD9CDB2) : s.color * (0.9f + 0.4f * grain);
            if (sa > 0.488f) c = c * 0.55f;
            return mix(c, s.other, rust * 0.75f);
        }
        case PAINTED: return mix(s.color * (0.95f + grain * 0.2f), s.other, ramp(0.62f, 0.74f, noise(V3{l.x * 4, l.y * 1.6f, l.z * 4})) * 0.6f);
        }
        return s.color * (1 + grain * 0.12f);
    }
};

struct Lamp { V3 at, color; bool sun; int layer; float soft; bool shade; };  // sun: 'at' is the way to it; soft: how far its light falls, metres
struct Dot { uint8_t a, c[9]; };                                           // covered; and the light of each layer, its root over a range of 0 to 4
static inline uint8_t packed(float v) { return (uint8_t)std::min(255.0f, sqrtf(std::max(0.0f, v)) * 127.5f + 0.5f); }
struct Unpack { float v[256]; Unpack() { for (int i = 0; i < 256; i++) v[i] = i / 127.5f * (i / 127.5f); } };
static const Unpack UNPACK;
struct Plate {                                    // a finished figure
    int k = 0, w = 0, h = 0;
    float x = 0, y = 0;                           // its corner in units
    std::vector<Dot> dot;
    std::vector<int16_t> hem;                     // the lowest covered dot of each column, -1 none: where it meets the water
};

// One figure on its way: rows of tiles, so that a slow machine can spread the work over many pictures.
struct Study {
    Model m;
    Eye eye;
    float x, y, w, h;                             // the piece of the picture, units
    std::vector<Lamp> lamps;
    V3 above, below;                              // light from the sky and from the ground
    int row = 0, column = 0;
    long spent = 0;                               // solids measured so far: what the work costs
    bool done(const Plate &p) const { return p.k && row >= p.h; }
    void fit(float margin = 2)                    // the piece of the picture that the model can touch
    {
        float x0 = UW, y0 = UH, x1 = 0, y1 = 0;
        for (const Part &q : m.parts) {
            if (q.cut) continue;
            const V3 o = q.mid - eye.at;
            const float z = std::max(0.05f, o.z - q.reach), r = q.reach * eye.far_ / z, z2 = std::max(0.05f, o.z);
            const float cx = UW / 2 + o.x / z2 * eye.far_, cy = eye.horizon - o.y / z2 * eye.far_;
            x0 = std::min(x0, cx - r), x1 = std::max(x1, cx + r), y0 = std::min(y0, cy - r), y1 = std::max(y1, cy + r);
        }
        x = floorf(std::max(-edge, x0 - margin)), y = floorf(std::max(-edge, y0 - margin)), w = ceilf(std::min(UW + edge, x1 + margin)) - x, h = ceilf(std::min(UH + edge, y1 + margin)) - y;
        w = std::max(1.0f, w), h = std::max(1.0f, h);
    }
    float edge = 0;                               // how far outside the picture it is still made, for what rolls

    void start(Plate &p, int k)
    {
        p.k = k, p.w = (int)ceilf(w * k), p.h = (int)ceilf(h * k), p.x = x, p.y = y;
        p.dot.assign((size_t)p.w * p.h, Dot{0, {}}), p.hem.assign(p.w, -1);
        row = column = 0, spent = 0;
    }
    void work(Plate &p, long budget = 1L << 60)    // until so many solids are measured, or a row of tiles is done
    {
        const long before = spent;
        enum { TILE_ = 12 };
        const int count = m.parts.size();
        std::vector<int> &list = lists[0], &close = lists[1], &shade = lists[2];
        const float dotsPer = eye.far_ * p.k;
        for (int left = column; left < p.w; left += TILE_) {
            if (spent - before > budget) { column = left; return; }
            const auto way = [&](float px, float py) { return V3{(p.x + px / p.k - UW / 2) / eye.far_, (eye.horizon - p.y - py / p.k) / eye.far_, 1}; };
            const V3 c = unit(way(left + TILE_ / 2, row + TILE_ / 2));
            const float spread = (TILE_ * 0.75f + 1) / dotsPer;
            list.clear();
            float from = 1e9f, to = 0;
            for (int i = 0; i < count; i++) {
                const Part &q = m.parts[i];
                const V3 o = q.mid - eye.at;
                const float t = dot(o, c), off = sqrtf(std::max(0.0f, dot(o, o) - t * t));
                if (t < -q.reach || off > q.reach + spread * std::max(0.0f, t + q.reach)) continue;
                list.push_back(i);
                if (!q.cut) from = std::min(from, t - q.reach), to = std::max(to, t + q.reach);
            }
            if (list.empty() || to <= 0) continue;
            from = std::max(0.02f, from * 0.98f), to *= 1.03f;
            struct Hit { V3 p; float a; } hit[TILE_][TILE_];
            V3 mid = {0, 0, 0};
            int hits = 0;
            for (int j = 0; j < TILE_ && row + j < p.h; j++)
                for (int i = 0; i < TILE_ && left + i < p.w; i++) {
                    const V3 d = unit(way(left + i + 0.5f, row + j + 0.5f));
                    float t = from, best = 1e9f, bestT = 0;
                    Hit &at = hit[j][i];
                    at.a = 0;
                    for (int step = 0; step < 110 && t < to; step++) {
                        const float e = m.field(eye.at + d * t, list.data(), list.size()), dots = e * dotsPer / t;
                        spent += list.size();
                        if (dots < best) best = dots, bestT = t;
                        if (dots < 0.12f) break;
                        t += e * 0.9f;
                    }
                    if (best >= 0.75f) continue;
                    at.a = best < 0.12f ? 1 : 0.85f - best, at.p = eye.at + d * bestT, mid = mid + at.p, hits++;
                }
            if (!hits) continue;
            mid = mid * (1.0f / hits);
            float wide = 0;
            for (int j = 0; j < TILE_ && row + j < p.h; j++)
                for (int i = 0; i < TILE_ && left + i < p.w; i++) if (hit[j][i].a > 0) wide = std::max(wide, len(hit[j][i].p - mid));
            const float room = 0.10f * len(mid - eye.at);                  // how far corners darken each other
            close.clear();
            for (int i = 0; i < count; i++) if (len(m.parts[i].mid - mid) < m.parts[i].reach + wide + room) close.push_back(i);
            for (int j = 0; j < TILE_ && row + j < p.h; j++)
                for (int i = 0; i < TILE_ && left + i < p.w; i++) {
                    Hit &at = hit[j][i];
                    if (at.a <= 0) continue;
                    spent += close.size() * 9;
                    const float e = 0.6f * len(at.p - eye.at) / dotsPer;
                    const auto f = [&](float sx, float sy, float sz) { return m.field(at.p + V3{sx, sy, sz} * e, close.data(), close.size()); };
                    const float f0 = f(1, -1, -1), f1 = f(-1, -1, 1), f2 = f(-1, 1, -1), f3 = f(1, 1, 1);
                    const V3 n = unit({f0 - f1 - f2 + f3, -f0 - f1 + f2 + f3, -f0 + f1 - f2 + f3});
                    float open = 1;
                    for (int s = 1; s <= 3; s++) {
                        const float o = room * s / 3;
                        open -= std::max(0.0f, o - m.field(at.p + n * o, close.data(), close.size())) / room * 0.42f;
                    }
                    normal[j][i] = n, dark[j][i] = std::max(0.12f, open);
                    float shine, glow, soft;
                    const V3 c = m.paintAt(at.p, n, close.data(), close.size(), shine, glow, soft);
                    color[j][i] = c, wet[j][i] = shine, skin[j][i] = soft;
                    Lit &out = sum[j][i];
                    out.c[2] = {0, 0, 0}, out.c[0] = c * (mix(below, above, 0.5f + 0.5f * n.y) * dark[j][i]), out.c[1] = c * glow;   // lamps are layer 1
                }
            for (const Lamp &l : lamps) {
                shade.clear();
                const V3 way_ = l.sun ? unit(l.at) : l.at - mid;
                const float reach = l.sun ? 60 : len(way_);
                const V3 u = l.sun ? way_ : way_ * (1 / std::max(1e-6f, reach));
                if (l.shade)
                    for (int i = 0; i < count; i++) {
                        const Part &q = m.parts[i];
                        const V3 o = q.mid - mid;
                        const float t = dot(o, u), off = sqrtf(std::max(0.0f, dot(o, o) - t * t));
                        if (t > -q.reach - wide && t < reach + q.reach && off < q.reach + wide * 1.1f + 0.02f && q.stuff >= 0 && m.stuff[q.stuff].glow < 0.5f) shade.push_back(i);
                    }
                for (int j = 0; j < TILE_ && row + j < p.h; j++)
                    for (int i = 0; i < TILE_ && left + i < p.w; i++) {
                        const Hit &at = hit[j][i];
                        if (at.a <= 0) continue;
                        const V3 n = normal[j][i], o = l.sun ? u : l.at - at.p;
                        const float far_ = l.sun ? 60 : len(o);
                        const V3 way2 = l.sun ? u : o * (1 / std::max(1e-6f, far_));
                        const float round = 0.12f + skin[j][i] * 0.35f, facing = (dot(n, way2) + round) / (1 + round);
                        if (facing <= 0) continue;
                        float lit = facing;
                        if (!shade.empty()) {
                            const float eps = 2.5f * len(at.p - eye.at) / dotsPer;
                            float t = eps * (1.5f + 2 * chance(left + i, row + j, 5));
                            for (int s = 0; s < 40 && t < far_ - 0.02f && lit > 0.01f; s++) {
                                spent += shade.size();
                                const float e = m.field(at.p + n * eps + way2 * t, shade.data(), shade.size());
                                lit = std::min(lit, facing * clamp01(e * 14 / t + 0.04f));
                                t += std::max(e * 0.65f, eps);
                            }
                        }
                        const float fall = l.sun ? 1 : 1 / (1 + far_ * far_ / (l.soft * l.soft));
                        const V3 eyeWay = unit(eye.at - at.p), half = unit(eyeWay + way2);
                        const float power = 8 + wet[j][i] * 90, bright = powf(std::max(0.0f, dot(n, half)), power) * wet[j][i] * 2.2f * (lit / std::max(0.05f, facing));
                        Lit &out = sum[j][i];
                        out.c[l.layer] = out.c[l.layer] + (color[j][i] * lit + V3{bright, bright, bright}) * l.color * (fall * (0.35f + 0.65f * dark[j][i]));
                    }
            }
            for (int j = 0; j < TILE_ && row + j < p.h; j++)
                for (int i = 0; i < TILE_ && left + i < p.w; i++) {
                    if (hit[j][i].a <= 0) continue;
                    Dot &d = p.dot[(size_t)(row + j) * p.w + left + i];
                    d.a = (uint8_t)(hit[j][i].a * 255 + 0.5f);
                    for (int q = 0; q < 3; q++) d.c[q * 3] = packed(sum[j][i].c[q].x), d.c[q * 3 + 1] = packed(sum[j][i].c[q].y), d.c[q * 3 + 2] = packed(sum[j][i].c[q].z);
                    if (d.a > 127) p.hem[left + i] = std::max<int>(p.hem[left + i], row + j);
                }
        }
        row += TILE_, column = 0;
    }
private:
    struct Lit { V3 c[3]; } sum[12][12];
    std::vector<int> lists[3];
    V3 normal[12][12], color[12][12];
    float dark[12][12], wet[12][12], skin[12][12];
};

// Puts a finished figure into the picture: moved, turned around a place (units), its layers as bright as asked, and into the mist.
struct Show { float dx = 0, dy = 0, turn = 0, cx = 0, cy = 0; float much[3] = {1, 1, 1}; V3 mist = {0, 0, 0}; float misty = 0; float upto = 1e9f; };
static void show(Canvas &c, const Plate &p, const Show &s)
{
    if (!p.k) return;
    const int k = c.k;
    const auto mixed = [&](const Dot &d) {
        const float *u = UNPACK.v, a = s.much[0], b = s.much[1], e = s.much[2];
        return mix(V3{u[d.c[0]] * a + u[d.c[3]] * b + u[d.c[6]] * e, u[d.c[1]] * a + u[d.c[4]] * b + u[d.c[7]] * e, u[d.c[2]] * a + u[d.c[5]] * b + u[d.c[8]] * e}, s.mist, s.misty);
    };
    const int last = std::min(c.h, (int)(std::min(s.upto, 9999.0f) * k));
    if (s.turn == 0) {
        const int x0 = (int)lroundf((p.x + s.dx) * k), y0 = (int)lroundf((p.y + s.dy) * k);
        for (int j = std::max(0, -y0); j < p.h && y0 + j < last; j++) {
            const Dot *row = &p.dot[(size_t)j * p.w];
            for (int i = std::max(0, -x0); i < p.w && x0 + i < c.w; i++) if (row[i].a > 0) c.over(x0 + i, y0 + j, mixed(row[i]), row[i].a * (1 / 255.0f));
        }
        return;
    }
    const float co = cosf(s.turn), si = sinf(s.turn);
    float lx = 1e9f, hx = -1e9f, ly = 1e9f, hy = -1e9f;
    for (int i = 0; i < 4; i++) {
        const float x = p.x + (i & 1 ? p.w / (float)k : 0) - s.cx, y = p.y + (i & 2 ? p.h / (float)k : 0) - s.cy;
        const float u = x * co - y * si + s.cx + s.dx, v = x * si + y * co + s.cy + s.dy;
        lx = std::min(lx, u), hx = std::max(hx, u), ly = std::min(ly, v), hy = std::max(hy, v);
    }
    for (int y = std::max(0, (int)(ly * k)); y < std::min<float>(last, hy * k + 1); y++)
        for (int x = std::max(0, (int)(lx * k)); x < std::min<float>(c.w, hx * k + 1); x++) {
            const float u = (x + 0.5f) / k - s.cx - s.dx, v = (y + 0.5f) / k - s.cy - s.dy;
            const float px = (u * co + v * si + s.cx - p.x) * k - 0.5f, py = (v * co - u * si + s.cy - p.y) * k - 0.5f;
            if (px < 0 || py < 0 || px >= p.w - 1 || py >= p.h - 1) continue;
            const int i = (int)px, j = (int)py;
            const float fx = px - i, fy = py - j, part[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
            const Dot *d[4] = {&p.dot[(size_t)j * p.w + i], &p.dot[(size_t)j * p.w + i + 1], &p.dot[(size_t)(j + 1) * p.w + i], &p.dot[(size_t)(j + 1) * p.w + i + 1]};
            float a = 0;
            V3 sum = {0, 0, 0};
            for (int q = 0; q < 4; q++) if (const float w = part[q] * d[q]->a * (1 / 255.0f); w > 0) a += w, sum = sum + mixed(*d[q]) * w;
            if (a > 0.004f) c.over(x, y, sum * (1 / a), a);
        }
}

// ---- The sea ----
struct Wave { float along, away, high, speed; };  // turns a metre to the right and away from us; half its height; turns a second
struct Glint { V3 at, color; bool far_; float tight; };   // a light that the water shows; far_: 'at' is the way to it
struct Sea {
    Wave wave[7]; int waves = 0;
    V3 deep, crest;                               // the water itself, and where light comes through a crest
    V3 low, high;                                 // the sky that it mirrors, at the horizon and above
    V3 foam;                                      // how foam is lit
    V3 mist; float clear = 900;                   // it fades into this over so many metres
    Glint glint[4]; int glints = 0;
    float ripple = 0.35f, white = 0.5f;           // white: how much foam
    void add(float length, float degrees, float high_, float calm = 1)     // the length in metres; the way it runs
    {
        const float a = degrees * 3.14159265f / 180, k = 1 / length;
        wave[waves++] = {k * sinf(a), k * cosf(a), high_, calm * sqrtf(9.81f / (6.2832f * length))};
    }
    float top() const { float t = 0; for (int i = 0; i < waves; i++) t += wave[i].high; return t; }
    static float turnSine(float x) { x -= floorf(x + 0.5f); const float s = 8 * x * (1 - 2 * fabsf(x)); return s; }  // x in turns
    float height(float x, float z, float t) const
    {
        float h = 0;
        for (int i = 0; i < waves; i++) {
            const float u = 0.5f + 0.5f * turnSine(wave[i].along * x + wave[i].away * z - wave[i].speed * t);
            h += wave[i].high * (2 * u * u - 1);
        }
        return h;
    }
};
struct Skin {                                     // small ripples and torn foam, made once
    enum { N = 256 };
    int8_t nx[N][N], nz[N][N];
    uint8_t foam[N][N], soft[N][N];               // soft: clouds
    uint16_t shake[64][64];
    bool made = false;
    void make()
    {
        if (made) return;
        made = true;
        static float h[N][N];
        for (int i = 0; i < 4096; i++) shake[i / 64][i % 64] = (uint16_t)hash(i, 77);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                float sum = 0, much = 1, f = 0;
                for (int o = 0; o < 4; o++, much *= 0.55f) {
                    const int cells = 16 << o, size = N / cells;
                    const auto at = [&](int i, int j) { return chance(i % cells, j % cells, 40 + o); };
                    const int i = x / size, j = y / size;
                    float u = x % size / (float)size, v = y % size / (float)size;
                    u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
                    const float n = (at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v;
                    sum += much * n, f += much * (1 - fabsf(2 * n - 1));
                }
                float big = 0, by = 0.5f;
                for (int o = 0; o < 5; o++, by *= 0.52f) {
                    const int cells = 5 << o;
                    const float px = x * cells / (float)N, py = y * cells / (float)N;
                    const int i = (int)px, j = (int)py;
                    float u = px - i, v = py - j;
                    u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
                    const auto at = [&](int i, int j) { return chance(i % cells, j % cells, 60 + o); };
                    big += by * ((at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v);
                }
                soft[y][x] = (uint8_t)std::max(0.0f, std::min(255.0f, (big - 0.22f) / 0.56f * 255));
                h[y][x] = sum, foam[y][x] = (uint8_t)std::min(255.0f, f / 2.2f * 255);
            }
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                const auto slope = [](float d) { return (int8_t)std::max(-127.0f, std::min(127.0f, d * 700)); };
                nx[y][x] = slope(h[y][(x + 1) & 255] - h[y][(x + 255) & 255]), nz[y][x] = slope(h[(y + 1) & 255][x] - h[(y + 255) & 255][x]);
            }
    }
};

// Draws the water from 'from' metres to 'to' metres away, far to near, over what is there: what floats is drawn between two calls.
PAINT_FAST static void water(Canvas &c, const Eye &eye, const Sea &s, const Skin &skin, float t, float from, float to)
{
    enum { MOST = UW * 2 };
    static float edge[MOST], h[MOST], sx[MOST], sz[MOST], tn[MOST], tm[MOST], tf[MOST], rx[MOST], ry[MOST], rz[MOST], lr[MOST], lg[MOST], lb[MOST];
    const float f = eye.far_ * c.k, level = eye.horizon * c.k, tall = eye.at.y, most = s.top();
    const int w = c.w;
    bool first = true;
    int rows = 0;
    // Rows of a flat sea, one dot apart, and closer where high waves come near.
    float z = lo(from, tall * f);
    while (z > to) {
        const float rowStep = hi(z * z / (tall * f + z), z * 0.004f), wide = z / f;
        const float X = eye.at.x - w / 2 * wide;
        for (int x = 0; x < w; x++) h[x] = 0, sx[x] = 0, sz[x] = 0;
        for (int i = 0; i < s.waves; i++) {
            const Wave &v = s.wave[i];
            const float size = 1 / hi(1e-6f, hypotf(v.along, v.away)), much = clamp01(size / (rowStep * 2.5f) - 0.6f) * clamp01(size / (wide * 4) - 0.5f);
            if (much <= 0) continue;
            const float phase = v.along * X + v.away * (eye.at.z + z) - v.speed * t;
            const int32_t begin = (int32_t)(uint32_t)(int64_t)((double)(phase - floorf(phase)) * 4294967296.0), by = (int32_t)(v.along * wide * 4294967296.0f);
            const float high = v.high * much, kx = high * 6.2832f * v.along, kz = high * 6.2832f * v.away;
            for (int x = 0; x < w; x++) {
                const int32_t p = (int32_t)((uint32_t)begin + (uint32_t)by * (uint32_t)x), q = (int32_t)((uint32_t)p + 0x40000000u);
                const float a = p * (1 / 2147483648.0f), b = q * (1 / 2147483648.0f);
                const float si = 4 * a * (1 - fabsf(a)), co = 4 * b * (1 - fabsf(b)), u = 0.5f + 0.5f * si, d = 2 * u * co;
                h[x] += high * (2 * u * u - 1), sx[x] += kx * d, sz[x] += kz * d;
            }
        }
        // The ripples: finer near us.
        const float per = lo(48.0f, hi(1.5f, 0.8f * f / z)), level2 = floorf(log2f(per)), fine = exp2f(level2);
        const float calm = s.ripple / 127 * lo(1.0f, 30 / rowStep + 0.35f);
        // Far off a row covers many metres: there the texture is drawn out away from us, so that its spots keep their shape on the picture.
        const float deep = lo(fine, exp2f(floorf(log2f(1.6f / rowStep)))), zc = (eye.at.z + z) * lo(7.0f, deep);
        const int za = (int)floorf((eye.at.z + z) * deep + t * 5.0f * deep / fine) & 255, zb = (int)floorf((eye.at.z + z) * deep * 0.61f - t * 3.1f * deep / fine) & 255;
        const uint8_t *fc = skin.foam[(int)floorf(zc + t * 0.5f) & 255];
        const float xc = X * 7 - t * 0.7f;
        const int32_t c0 = (int32_t)((xc - floorf(xc / 256) * 256) * 65536), c1 = (int32_t)(wide * 7 * 65536);
        const float xa = X * fine + t * 3.0f, xb = X * fine * 0.61f - t * 4.3f, da = wide * fine, db = da * 0.61f;
        const int8_t *na = skin.nx[za], *nb = skin.nx[zb], *ma = skin.nz[za], *mb = skin.nz[zb];
        const uint8_t *fa = skin.foam[za], *fb = skin.foam[zb];
        const float veil = 1 - expf(-z / s.clear), whiteFrom = 0.245f - s.white * 0.75f, tops = 1 / hi(0.05f, most);
        const uint16_t *shake = skin.shake[++rows & 63];                   // not every dot asks the same spot: so the texture has no squares
        const int32_t a0 = (int32_t)((xa - floorf(xa / 256) * 256) * 65536), b0 = (int32_t)((xb - floorf(xb / 256) * 256) * 65536), a1 = (int32_t)(da * 65536), b1 = (int32_t)(db * 65536);
        for (int x = 0; x < w; x++) {
            const int j = shake[x & 63] * 3 / 2, ia = (a0 + a1 * x + j) >> 16 & 255, ib = (b0 + b1 * x + j) >> 16 & 255;
            tn[x] = na[ia] + nb[ib], tm[x] = ma[ia] + mb[ib], tf[x] = (fa[ia] + fb[ib] + 2 * fc[(c0 + c1 * x + j) >> 16 & 255]) * (1 / 1020.0f);
        }
        const V3 deep3 = s.deep, crest = s.crest, low = s.low, high = s.high - s.low, foam = s.foam, mist = s.mist;
        const float mid = w / 2, per1 = 1 / f, iz = 1 / z;
        for (int x = 0; x < w; x++) {
            const float nx = sx[x] - tn[x] * calm, nz = sz[x] - tm[x] * calm;
            const float l = 1 / sqrtf(1 + nx * nx + nz * nz), Nx = -nx * l, Ny = l, Nz = -nz * l;
            const float dx = (x - mid) * per1, dy = (h[x] - tall) * iz, dl = 1 / sqrtf(dx * dx + dy * dy + 1);
            const float Dx = dx * dl, Dy = dy * dl, Dz = dl, facing = lo(-0.02f, Dx * Nx + Dy * Ny + Dz * Nz);
            const float Ry = Dy - 2 * facing * Ny, up = sqrtf(hi(0.0f, Ry));
            rx[x] = Dx - 2 * facing * Nx, ry[x] = Ry, rz[x] = Dz - 2 * facing * Nz;
            const float g = 1 + facing, g2 = g * g, mirror = 0.03f + 0.97f * g2 * g2 * g, top = h[x] * tops;
            const float thin = hi(0.0f, top) * (0.4f + 0.6f * hi(0.0f, -Nz)) + 0.12f * hi(0.0f, top + 0.4f);
            const float r = deep3.x + crest.x * thin, gr = deep3.y + crest.y * thin, b = deep3.z + crest.z * thin;
            lr[x] = r + (low.x + high.x * up - r) * mirror, lg[x] = gr + (low.y + high.y * up - gr) * mirror, lb[x] = b + (low.z + high.z * up - b) * mirror;
            tf[x] = ((tf[x] - 0.5f) * 1.7f + (top + 0.18f * nz) * 0.45f - whiteFrom) * 4;
        }
        for (int k = 0; k < s.glints; k++) {
            const Glint q = s.glint[k];
            if (q.far_)
                for (int x = 0; x < w; x++) {
                    const float m = hi(0.0f, (rx[x] * q.at.x + ry[x] * q.at.y + rz[x] * q.at.z - 1) * q.tight + 1), m3 = m * m * m;
                    lr[x] += q.color.x * m3, lg[x] += q.color.y * m3, lb[x] += q.color.z * m3;
                }
            else {
                const float away = q.at.z - eye.at.z - z, begin = q.at.x - X;
                for (int x = 0; x < w; x++) {
                    const float lx = begin - wide * x, ly = q.at.y - h[x], il = 1 / sqrtf(lx * lx + ly * ly + away * away + 1e-3f);
                    const float m = hi(0.0f, ((rx[x] * lx + ry[x] * ly + rz[x] * away) * il - 1) * q.tight + 1), m3 = m * m * m * lo(1.0f, 12 * il);
                    lr[x] += q.color.x * m3, lg[x] += q.color.y * m3, lb[x] += q.color.z * m3;
                }
            }
        }
        // Foam where the crest stands high and on its lee, torn by the texture; then the mist of the distance.
        for (int x = 0; x < w; x++) {
            const float much = hi(0.0f, lo(0.92f, tf[x] * 0.7f)), r = lr[x] + (foam.x - lr[x]) * much, gr = lg[x] + (foam.y - lg[x]) * much, b = lb[x] + (foam.z - lb[x]) * much;
            lr[x] = r + (mist.x - r) * veil, lg[x] = gr + (mist.y - gr) * veil, lb[x] = b + (mist.z - b) * veil;
        }
        // Down from the row before. Where the nearer row stands higher, it hides: nothing to draw.
        const float lift = f / z;
        for (int x = 0; x < w; x++) {
            const float y = level + (tall - h[x]) * lift;
            if (!first && y > edge[x]) {
                const int y0 = hi(0, (int)ceilf(edge[x] - 0.5f)), y1 = lo(c.h, (int)ceilf(y - 0.5f));
                for (int j = y0, i = y0 * w + x; j < y1; j++, i += w) c.r[i] = lr[x], c.g[i] = lg[x], c.b[i] = lb[x];
            }
            edge[x] = y;
        }
        first = false;
        z -= rowStep;
    }
}

// ---- Air ----
static void rainfall(Canvas &c, float t, int drops, float slant, V3 color)
{
    for (int i = 0; i < drops; i++) {
        const float near_ = 0.35f + 0.65f * chance(i, 5), speed = 420 * near_ + 160, high = UH + 50.0f;
        const float run = t * speed + chance(i, 6) * 5000, y = fmodf(run, high) - 25;
        const int lap = (int)(run / high);
        const float x = chance(i, 7, lap) * (UW + 140) - (y + 25) * slant - 5 + (slant > 0 ? 60 : -60), l = 5 + 13 * near_;
        c.line(x, y, x - l * slant, y + l, 0.35f + 0.4f * near_, color, 0.10f + 0.26f * near_ * near_);
    }
}

struct Sky {
    V3 low, high;                                 // at the horizon and overhead
    V3 cloud, rim;                                // clouds, and their edge towards the light
    float cover = 0.5f, drift = 0.01f, stars = 0; // cover: 0 clear, 1 closed
    float lx = 0, ly = 0, reach = 160;            // where the light is, units, and how far it is seen
    V3 light = {0, 0, 0};
};
PAINT_FAST static void sky(Canvas &c, const Sky &s, const Skin &skin, float horizon, float t)
{
    const int last = lo(c.h, (int)(horizon * c.k) + 2);
    for (int y = 0; y < last; y++) {
        const float uy = (y + 0.5f) / c.k, up = hi(0.0f, horizon - uy), v = clamp01(up / 190), far_ = 1 / (up * 0.012f + 0.16f);
        const float shade = 1 - powf(1 - v, 2.4f), fine = far_ * 24;       // clouds lie flat overhead: they close up towards the horizon
        const V3 base = mix(s.low, s.high, shade);
        const float tv = far_ * 46 + 90, thin = clamp01(up / 26 + 0.25f);
        const int j = (int)floorf(tv) & 255, j2 = (j + 1) & 255;
        const float fv = tv - floorf(tv), by = fine / 60.0f / c.k, begin = 512 - UW / 2 * fine / 60.0f + t * s.drift * 40;
        const uint8_t *a = skin.soft[j], *b = skin.soft[j2];
        for (int x = 0; x < c.w; x++) {
            const float u = begin + x * by;
            const int i = (int)u;
            const float fu = u - i, n = (a[i & 255] * (1 - fu) + a[(i + 1) & 255] * fu) * (1 - fv) + (b[i & 255] * (1 - fu) + b[(i + 1) & 255] * fu) * fv;
            const float much = hi(0.0f, lo(1.0f, (n * (1 / 255.0f) - 1 + s.cover * 1.15f) * 3.2f)) * thin;
            const float dx = (x + 0.5f) / c.k - s.lx, dy = uy - s.ly, d = hi(0.0f, 1 - (dx * dx + dy * dy) / (s.reach * s.reach)), d2 = d * d, edge = much * (1 - much) * 4 * d2 + d2 * 0.12f * much;
            const int at = y * c.w + x;
            const float open = 1 - much * 0.86f, halo = d2 * d2 * 0.5f * open + d2 * 0.10f;
            c.r[at] = base.x + (s.cloud.x - base.x) * much + s.rim.x * edge + s.light.x * halo;
            c.g[at] = base.y + (s.cloud.y - base.y) * much + s.rim.y * edge + s.light.y * halo;
            c.b[at] = base.z + (s.cloud.z - base.z) * much + s.rim.z * edge + s.light.z * halo;
        }
    }
    for (int i = 0; i < 170 && s.stars > 0; i++) {
        const float x = chance(i, 21) * UW, y = chance(i, 22) * (horizon - 24), size = chance(i, 23);
        const int px = (int)(x * c.k), py = (int)(y * c.k), at = py * c.w + px;
        const float dark = clamp01(1.6f - (c.g[at] / std::max(1e-4f, mix(s.low, s.high, 0.5f).y)) * 0.6f), much = s.stars * (0.25f + 0.75f * size * size) * (0.75f + 0.25f * sinf(t * (1 + size * 3) + i)) * dark;
        c.add(px, py, V3{0.75f, 0.85f, 1.0f} * much);
        if (size > 0.9f) for (int d : {-1, 1}) c.add(px + d, py, V3{0.75f, 0.85f, 1.0f} * (much * 0.3f)), c.add(px, py + d, V3{0.75f, 0.85f, 1.0f} * (much * 0.3f));
    }
}
static void moon(Canvas &c, float cx, float cy, float r, V3 color)
{
    for (int y = (int)((cy - r - 1) * c.k); y < (cy + r + 1) * c.k; y++)
        for (int x = (int)((cx - r - 1) * c.k); x < (cx + r + 1) * c.k; x++) {
            const float dx = (x + 0.5f) / c.k - cx, dy = (y + 0.5f) / c.k - cy, d = hypotf(dx, dy), a = clamp01((r - d) * c.k + 0.5f);
            if (a > 0) c.over(x, y, color * (0.78f + 0.4f * (clouds(V3{dx * 0.42f + 5, dy * 0.42f + 3, 2}, 3) - 0.3f) - 0.25f * d * d / (r * r)), a * 0.95f);
        }
}
// The beam of a lighthouse. turn: 0 points at us, a whole turn is 1. Its lamp stands at x, y; 'reach' in units when it points sideways.
static float beam(Canvas &c, float x, float y, float turn, float reach, V3 color)
{
    const float a = turn * 6.2832f, side = sinf(a), near_ = cosf(a);
    const float l = reach * fabsf(side) * (1 + 0.8f * std::max(0.0f, near_)) + 2, way = side < 0 ? -1 : 1, open = 0.035f + 0.10f * std::max(0.0f, near_), tilt = 0.02f + 0.05f * std::max(0.0f, near_);
    const float bright = 0.55f + 0.45f * near_;
    for (int i = 0; i < l * c.k; i++) {
        const float d = (i + 0.5f) / c.k, half = 1.1f + d * open, mid = y + d * tilt, fall = powf(std::max(0.0f, 1 - d / l), 1.5f) * (0.30f + 1.1f / (1 + d * 0.045f)) * bright;
        const int px = (int)((x + way * d) * c.k);
        for (int py = (int)((mid - half) * c.k); py <= (mid + half) * c.k; py++) {
            const float e = ((py + 0.5f) / c.k - mid) / half, m = 1 - e * e;
            if (m > 0) c.add(px, py, color * (fall * m * m));
        }
    }
    const float flash = powf(std::max(0.0f, near_), 14);
    c.glow(x, y, 13 + 60 * flash, color * (1.6f + 5 * flash)), c.glow(x, y, 3.2f, color * 8);
    return flash;
}
// Where a figure stands in the water: foam that rises and falls along its foot, and its shape upside down in the water below.
static void place(const Plate &p, const Show &s, float x, float y, float &ox, float &oy)
{
    const float u = p.x + x / p.k - s.cx, v = p.y + y / p.k - s.cy, co = cosf(s.turn), si = sinf(s.turn);
    ox = u * co - v * si + s.cx + s.dx, oy = u * si + v * co + s.cy + s.dy;
}
static void wash(Canvas &c, const Plate &p, const Show &s, float t, float high, V3 foam, float much = 1)
{
    if (!p.k) return;
    for (int i = 0; i < p.w; i++) {
        if (p.hem[i] < 0 || p.hem[i] >= p.h - 1) continue;
        float x, y;
        place(p, s, i, p.hem[i], x, y);
        const float n = noise(V3{x * 0.055f, t * 1.1f, 3}) * 0.72f + noise(V3{x * 0.20f, t * 2.3f, 9}) * 0.28f, up = high * (n * 1.8f - 0.40f);
        for (int j = (int)((y - up) * c.k); j < (y + high * 0.55f) * c.k; j++) {
            const float v = (j + 0.5f) / c.k - y, a = v < 0 ? clamp01((v + up) / (0.45f * high)) : clamp01(1 - v / (high * 0.55f));
            c.over((int)(x * c.k), j, foam * (0.7f + 0.5f * noise(V3{x * 0.9f, v * 0.9f + t * 2, 1})), a * much * (0.45f + 0.5f * noise(V3{x * 0.7f, j * 0.35f / c.k + t, 5})));
        }
    }
}
static void mirrored(Canvas &c, const Plate &p, const Show &s, float t, float much, float squash, float wobble)
{
    if (!p.k) return;
    for (int i = 0; i < p.w; i++) {
        const int foot = p.hem[i];
        if (foot < 0) continue;
        for (int d = 1; d * squash < foot; d++) {
            const int y = (int)((p.y + s.dy) * c.k) + foot + d;
            if (y >= c.h) break;
            const float uy = d / (float)c.k, sway = wobble * (0.4f + uy * 0.05f) * (sinf(uy * 1.9f + t * 2.3f) + 0.6f * sinf(uy * 0.83f - t * 1.7f + 1));
            const int from = std::max(0, std::min(p.w - 1, i + (int)(sway * c.k)));
            const Dot &q = p.dot[(size_t)(foot - (int)(d * squash)) * p.w + from];
            if (!q.a) continue;
            const float *u = UNPACK.v;
            V3 l = {0, 0, 0};
            for (int k = 0; k < 3; k++) l = l + V3{u[q.c[k * 3]], u[q.c[k * 3 + 1]], u[q.c[k * 3 + 2]]} * s.much[k];
            c.over((int)((p.x + s.dx) * c.k) + i, y, l, much * q.a / 255.0f * std::max(0.0f, 1 - uy / 95));
        }
    }
}
// Water thrown up from a place: every drop flies its own arc, again and again each 'every' seconds.
static void spray(Canvas &c, float cx, float cy, float t, float every, float high, float wide, int drops, V3 color, int seed)
{
    const float lap = floorf(t / every), age = t - lap * every;
    for (int i = 0; i < drops; i++) {
        const int n = i + (int)lap * 977 + seed * 131;
        const float late = chance(n, 1) * 0.22f, a = age - late, up = high * (0.35f + 0.85f * chance(n, 2)), vy = sqrtf(2 * 260 * up), side = (chance(n, 3) - 0.5f) * wide * 2 * (0.4f + chance(n, 4));
        if (a < 0) continue;
        const float y = -vy * a + 130 * a * a, x = side * a;
        if (y > 8) continue;
        const float size = 0.5f + 1.5f * chance(n, 5) * std::max(0.15f, 1 - a * 0.9f), fade = clamp01(1.6f - a * 1.1f) * (0.35f + 0.6f * chance(n, 6));
        const float vy2 = -vy + 260 * a;
        c.line(cx + x, cy + y, cx + x + side * 0.016f, cy + y + vy2 * 0.016f, size, color, fade);
        if (i % 9 == 0 && a < 0.9f) {                                      // the mist between the drops
            const float r = (5 + 13 * chance(n, 7)) * (0.5f + a);
            for (int j = (int)((cy + y - r) * c.k); j < (cy + y + r) * c.k; j++)
                for (int k = (int)((cx + x - r) * c.k); k < (cx + x + r) * c.k; k++) {
                    const float dx = (k / (float)c.k - cx - x) / r, dy = (j / (float)c.k - cy - y) / r, d = 1 - dx * dx - dy * dy;
                    if (d > 0) c.over(k, j, color, d * d * 0.20f * (1 - a) * (0.5f + noise(V3{k * 0.12f / c.k, j * 0.12f / c.k, (float)seed})));
                }
        }
    }
}

// Light that spills over, the tone of the whole, darker corners, and out as 0xRRGGBB.
struct Finish {
    std::vector<float> small, tmp;
    uint8_t curve[4096], grain[64][64];
    bool made = false;
    PAINT_FAST void operator()(const Canvas &c, uint32_t *out, float bright, float glow, float fade)
    {
        if (!made) {
            made = true;
            for (int i = 0; i < 4096; i++) grain[i / 64][i % 64] = hash(i, 9) & 7;
            for (int i = 0; i < 4096; i++) {                                // a film's curve: soft at the top, a little open at the bottom
                const float v = i / 1024.0f, x = v * v;
                const float y = x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f);
                curve[i] = (uint8_t)(255 * powf(clamp01(y), 1 / 2.2f) + 0.5f);
            }
        }
        const int step = c.k * 3, sw = c.w / step, sh = c.h / step;        // 160 x 90
        small.assign(sw * sh * 3, 0), tmp.assign(sw * sh * 3, 0);
        const float *from[3] = {c.r.data(), c.g.data(), c.b.data()};
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
                for (int q = 0; q < 3; q++) {
                    float sum = 0;
                    for (int j = 0; j < step; j += c.k) for (int i = 0; i < step; i += c.k) sum += std::min(4.0f, std::max(0.0f, from[q][(y * step + j) * c.w + x * step + i] * bright - 0.30f));
                    small[(y * sw + x) * 3 + q] = sum / 9;
                }
        for (int pass = 0; pass < 4; pass++) {
            const int by = pass & 1 ? sw * 3 : 3, far_ = pass < 2 ? 1 : 3;
            for (int y = 0; y < sh; y++)
                for (int x = 0; x < sw; x++) {
                    const int at = (y * sw + x) * 3, place = pass & 1 ? y : x, most = pass & 1 ? sh : sw;
                    for (int q = 0; q < 3; q++) {
                        const auto g = [&](int d) { return small[at + q + (std::max(0, std::min(most - 1, place + d * far_)) - place) * by]; };
                        tmp[at + q] = g(0) * 0.30f + (g(1) + g(-1)) * 0.23f + (g(2) + g(-2)) * 0.12f;
                    }
                }
            small.swap(tmp);
        }
        static float row[3][UW * 2];
        for (int y = 0; y < c.h; y++) {
            const float v = std::max(0.0f, std::min(sh - 1.001f, (y + 0.5f) / step - 0.5f)), ny = (y - c.h * 0.46f) / (c.h * 0.62f);
            const int j = (int)v;
            const float fy = v - j;
            for (int q = 0; q < 3; q++) {
                const float *src = from[q] + y * c.w, *a = &small[j * sw * 3 + q], *b = a + sw * 3;
                static float halo[UW * 2 + 16];
                for (int i = 0; i + 1 < sw; i++) {
                    const float l = a[i * 3] * (1 - fy) + b[i * 3] * fy, r = a[i * 3 + 3] * (1 - fy) + b[i * 3 + 3] * fy, by = (r - l) / step;
                    float *h = halo + step / 2 + i * step;
                    for (int x = 0; x < step; x++) h[x] = l + by * (x + 0.5f);
                }
                for (int x = 0; x < step / 2; x++) halo[x] = halo[step / 2];
                for (int x = c.w - step + step / 2; x < c.w; x++) halo[x] = halo[c.w - step + step / 2 - 1];
                const float mid = c.w / 2, by = 1 / (c.w * 0.62f), row0 = 1 - 0.42f * ny * ny;
                for (int x = 0; x < c.w; x++) {
                    const float nx = (x - mid) * by, l = (src[x] * bright + halo[x] * glow) * fade * (row0 - 0.42f * nx * nx);
                    row[q][x] = std::min(4087.0f, sqrtf(l > 0 ? l : 0) * 1024);
                }
            }
            for (int x = 0; x < c.w; x++) {
                const int noisy = grain[y & 63][x & 63];                   // so that a dark sky has no steps
                const auto tone = [&](float v) { return (uint32_t)curve[(int)v + noisy]; };
                out[y * c.w + x] = tone(row[0][x]) << 16 | tone(row[1][x]) << 8 | tone(row[2][x]);
            }
        }
    }
};

}  // namespace paint
}  // namespace isle
