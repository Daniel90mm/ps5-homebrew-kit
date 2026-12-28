// First-person zero-asset software 3D renderer for Island and Below the Light.
// Renders directly into View::px[LOW_H][LOW_W] and View::light[LOW_H][LOW_W] with zero heap
// allocations per frame, reusing the island's baked ground, sprites, palette, lighting, and fog.
#pragma once
#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace isle {

struct View;

static constexpr float FOV3D = 0.80f;        // horizontal half-tan (~77 deg FOV)
static constexpr float PROJ3D = 264.0f;      // vertical projection scale (keeps walls/floors locked)
static constexpr float PI3D = 3.14159265f;
static constexpr float TAU3D = 6.28318530f;

static inline float wrapPi3d(float a)
{
    while (a > PI3D) a -= TAU3D;
    while (a < -PI3D) a += TAU3D;
    return a;
}

static inline uint32_t hash3d(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    return (h ^ (h >> 13)) * 1274126177u >> 16;
}

static inline int ditherInt3d(int x, int y)
{
    static const uint8_t ORDER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    return ORDER[y & 3][x & 3];
}

static inline float dither3d(int x, int y)
{
    return (ditherInt3d(x, y) + 0.5f) * (1.0f / 16.0f);
}

static inline uint8_t lightByte(int lamp, int shade, int fog)
{
    return (uint8_t)((lamp & 15) | ((shade & 3) << 4) | ((fog & 3) << 6));
}

static inline void setLamp3d(uint8_t &cell, int lamp)
{
    if (lamp > (cell & 15)) cell = (uint8_t)((cell & 0xF0) | std::min(15, lamp));
}

// One depth-sorted billboard entry (fixed stack pool, zero allocations).
struct Bill3d {
    float x, y;      // world XY
    float zBase;     // bottom world Z above floor
    float wWorld;    // world width
    float hWorld;    // world height
    float depth;     // camera-space forward distance
    float sx;        // projected screen center X
    int kind;        // 0=tree, 1=bigtree, 2=rock, 3=lamp, 4=boat, 5=find, 6=page, 7=folk, 8=tall, 9=kiko, 10=girl, 11=copy, 12=stall, 13=anvil, 14=watcher
    int extra;       // index or flags
    int extra2;      // face / eye flag / mode
};

enum {
    B3_TREE, B3_BIGTREE, B3_ROCK, B3_LAMP, B3_BOAT, B3_FIND, B3_PAGE,
    B3_FOLK, B3_TALL, B3_KIKO, B3_GIRL, B3_COPY, B3_STALL, B3_ANVIL, B3_WATCHER, B3_ECHO,
    B3_RADIO, B3_BOTTLE, B3_CHIMNEY
};

// Cached ink palette lookup so inner loops avoid ink() calls.
struct InkLut {
    uint8_t n, l, m, c, s, o, b, d, g, R, r, y, u, w, q, F, G, H, D, a, A, f, S, T, t, v, k, j, i, p;
    uint8_t c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, I, J, K, O, P, Q, U, V, X, Z, e;
    uint8_t Y, N, C, M, B, L, E, W;
    InkLut()
    {
        n = ink('n'); l = ink('l'); m = ink('m'); c = ink('c'); s = ink('s'); o = ink('o'); b = ink('b');
        d = ink('d'); g = ink('g'); R = ink('R'); r = ink('r'); y = ink('y'); u = ink('u'); w = ink('w');
        q = ink('q'); F = ink('F'); G = ink('G'); H = ink('H'); D = ink('D'); a = ink('a'); A = ink('A');
        f = ink('f'); S = ink('S'); T = ink('T'); t = ink('t'); v = ink('v'); k = ink('k'); j = ink('j');
        i = ink('i'); p = ink('p');
        c1 = ink('1'); c2 = ink('2'); c3 = ink('3'); c4 = ink('4'); c5 = ink('5'); c6 = ink('6'); c7 = ink('7');
        c8 = ink('8'); c9 = ink('9'); c0 = ink('0'); I = ink('I'); J = ink('J'); K = ink('K'); O = ink('O');
        P = ink('P'); Q = ink('Q'); U = ink('U'); V = ink('V'); X = ink('X'); Z = ink('Z'); e = ink('e');
        Y = ink('Y'); N = ink('N'); C = ink('C'); M = ink('M'); B = ink('B'); L = ink('L'); E = ink('E');
        W = ink('W');
    }
};

static inline const InkLut &lut3d()
{
    static const InkLut k;
    return k;
}

static inline uint8_t inkFast3d(char ch)
{
    static uint8_t tbl[128];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < INK_COUNT; i++) tbl[(unsigned char)INKS[i].letter] = (uint8_t)i;
        init = true;
    }
    return tbl[ch & 127];
}

static inline char darker3d(char c)
{
    static const char *const PAIRS = "iQbdpUFlyqgDuQkjjbqZwVdn";
    for (const char *p = PAIRS; *p; p += 2) if (*p == c) return p[1];
    return c;
}

// Fast ray-AABB intersection on XY plane, returning hit distance t > 0 and which face (0=N, 1=S, 2=W, 3=E) + local u.
static inline bool hitBox2d(float ox, float oy, float dx, float dy, float invDx, float invDy,
                            float x0, float y0, float x1, float y1,
                            float maxT, float &tHit, int &side, float &uHit)
{
    float tx0 = (x0 - ox) * invDx, tx1 = (x1 - ox) * invDx;
    float tmin = tx0, tmax = tx1;
    int smin = 2; // west face (x0)
    if (tx0 > tx1) { tmin = tx1; tmax = tx0; smin = 3; } // east face (x1)

    float ty0 = (y0 - oy) * invDy, ty1 = (y1 - oy) * invDy;
    float tymin = ty0, tymax = ty1;
    int symin = 0; // north face (y0)
    if (ty0 > ty1) { tymin = ty1; tymax = ty0; symin = 1; } // south face (y1)

    if (tmin > tymax || tymin > tmax) return false;
    if (tymin > tmin) { tmin = tymin; smin = symin; }
    if (tymax < tmax) tmax = tymax;
    if (tmin <= 0.5f || tmin >= maxT) return false;

    tHit = tmin;
    side = smin;
    if (side == 0 || side == 1) uHit = ox + dx * tmin - x0;
    else uHit = oy + dy * tmin - y0;
    return true;
}

// Exact ray-cylinder intersection in XY plane, returning entry t and angle around center.
static inline bool hitCyl2d(float ox, float oy, float dx, float dy,
                            float cx, float cy, float rad, float maxT, float &tHit, float &ang)
{
    const float fx = ox - cx, fy = oy - cy;
    const float a = dx * dx + dy * dy;
    const float b = fx * dx + fy * dy;
    const float c = fx * fx + fy * fy - rad * rad;
    const float disc = b * b - a * c;
    if (disc <= 0) return false;
    const float t = (-b - sqrtf(disc)) / a;
    if (t <= 0.5f || t >= maxT) return false;
    tHit = t;
    ang = atan2f(fy + dy * t, fx + dx * t);
    return true;
}

// Analytic height of the upturned clinker wooden rowboat hull on the south beach.
// Local origin is (hullCx, hullCy): x in [-16.5, +16.5] (west flat transom to east pointed bow).
// Returns world height z >= 0, or -1.0f outside the curved hull footprint.
static constexpr float BOAT_HALF_LEN = 16.5f;
static constexpr float BOAT_MAX_HW = 8.6f;

static inline float boatHullHeight3d(float dx, float dy, float &outU, float &outV, float &outHalfW)
{
    if (dx < -BOAT_HALF_LEN || dx > BOAT_HALF_LEN) return -1.0f;
    const float u = (dx + BOAT_HALF_LEN) / (2.0f * BOAT_HALF_LEN); // 0 = west transom, 1 = east bow
    float halfW;
    if (u < 0.42f) {
        const float s = (0.42f - u) / 0.42f;
        halfW = BOAT_MAX_HW * (1.0f - 0.42f * s * s);
    } else {
        const float s = (u - 0.42f) / 0.58f;
        halfW = BOAT_MAX_HW * (1.0f - s * (0.20f + 0.80f * s));
    }
    if (halfW < 0.16f || fabsf(dy) > halfW) return -1.0f;
    const float v = dy / halfW; // -1 (north) .. +1 (south)
    const float av = fabsf(v);
    float hSpine;
    if (u < 0.42f) {
        const float s = (0.42f - u) / 0.42f;
        hSpine = 10.6f - 2.3f * s * s;
    } else if (u < 0.80f) {
        const float s = (u - 0.42f) / 0.38f;
        hSpine = 10.6f - 1.4f * s * s;
    } else {
        const float s = (u - 0.80f) / 0.20f;
        hSpine = 9.2f - 5.2f * s * s;
    }
    const float keelQ = av / 0.20f;
    const float keel = (av < 0.20f) ? (1.0f - keelQ * keelQ) * 0.62f : 0.0f;
    const float curve = sqrtf(std::max(0.0f, 1.0f - av * av * 0.985f));
    outU = u;
    outV = v;
    outHalfW = halfW;
    return hSpine * (0.86f * curve + 0.14f * (1.0f - av * av)) + keel;
}

// Fast ray-AABB intersection returning both entry t0 and exit t1 on XY plane.
static inline bool hitBoxSlab2d(float ox, float oy, float dx, float dy, float invDx, float invDy,
                                float x0, float y0, float x1, float y1, float &t0, float &t1)
{
    float tx0 = (x0 - ox) * invDx, tx1 = (x1 - ox) * invDx;
    if (tx0 > tx1) std::swap(tx0, tx1);
    float ty0 = (y0 - oy) * invDy, ty1 = (y1 - oy) * invDy;
    if (ty0 > ty1) std::swap(ty0, ty1);
    t0 = std::max(tx0, ty0);
    t1 = std::min(tx1, ty1);
    return t1 > 0.5f && t0 < t1;
}

// Sample house wall / roof texture at world height z and horizontal face coordinate u.
static inline void houseWallCol(const InkLut &K, const Game &g, int idx, bool isSixth, int side,
                                float u, float wFace, float z, float wallH, float peakH,
                                bool lampOn, float t, uint8_t &outInk, int &outLamp, int &outShade)
{
    static const char ROOF[FOLK] = {'i', 'q', 'r', 'F', 'g'};
    static const char EDGE[FOLK] = {'Q', 'Z', 'd', 'l', 'D'};
    static const char SUN[FOLK] = {'I', 'J', 'K', 'O', 'P'};

    outLamp = 0;
    outShade = (side == 3) ? 2 : (side == 0 ? 1 : 0);

    // Roof slope on front/back faces (above wallH - 1).
    const bool south = side == 1, north = side == 0;
    const bool gable = side == 2 || side == 3;
    const bool roofBand = (z >= wallH - 1.5f);

    if (isSixth) {
        if (gable && z >= wallH - 1.5f) {
            const float mid = wFace * 0.5f;
            const float peakAtU = wallH + (1.0f - fabsf(u - mid) / std::max(1.0f, mid)) * (peakH - wallH);
            if (z > peakAtU - 1.8f) { outInk = K.N; return; }
            outInk = (hash3d((int)u / 4 + 7, (int)z / 3) % 7 == 0) ? K.l : K.v;
            return;
        }
        if (roofBand) {
            outInk = K.N;
            return;
        }
        // Dark weathered plaster.
        outInk = (hash3d((int)u / 4 + 7, (int)z / 3) % 7 == 0) ? K.l : K.v;
        if (z < 3.0f) outInk = K.l;
        if (south) {
            // Open crack in door at u in [16, 30], z in [0, 19].
            if (u >= 16 && u < 30 && z < 19) {
                if (u >= 25.5f && u < 29.0f) { outInk = K.Y; outLamp = 15; }
                else if (u < 17.0f || z > 18.0f) outInk = K.N;
                else outInk = K.d;
                return;
            }
            // Glowing window with tiny silhouette at u in [39, 52], z in [7, 18].
            if (u >= 39 && u < 52 && z >= 7 && z < 18) {
                if (u < 40 || u >= 51 || z < 8 || z >= 17 || ((int)u == 45) || ((int)z == 12)) {
                    outInk = K.d;
                } else if (fmodf(t, 9.0f) < 6.5f && u >= 46.5f && u < 49.5f && z >= 8.0f && z < 14.5f) {
                    outInk = K.N;
                } else {
                    outInk = K.Y; outLamp = 15;
                }
                return;
            }
        }
        return;
    }

    if (roofBand) {
        if (gable) {
            const float mid = wFace * 0.5f;
            const float peakAtU = wallH + (1.0f - fabsf(u - mid) / std::max(1.0f, mid)) * (peakH - wallH);
            if (z > peakAtU - 1.8f) { outInk = (z > peakAtU - 0.8f) ? K.d : K.b; return; }
            const float pLit = 1.0f - (side == 3 ? 0.30f : 0.0f) - (z > peakAtU - 4.5f ? 0.16f : 0.0f)
                               + (dither3d((int)u, (int)z) - 0.5f) * 0.22f;
            outInk = pLit > 0.78f ? K.X : pLit > 0.38f ? K.w : K.V;
            return;
        }
        outInk = ink(EDGE[idx]);
        return;
    }

    // Main plaster wall.
    const float plasterLit = 1.0f - (side == 3 ? 0.35f : 0.0f) - (z > wallH - 6.0f ? (z - (wallH - 6.0f)) * 0.08f : 0.0f)
                             + (dither3d((int)u, (int)z) - 0.5f) * 0.25f;
    outInk = plasterLit > 0.78f ? K.X : plasterLit > 0.38f ? K.w : K.V;

    // Fieldstone plinth at the bottom.
    if (z < 5.0f) {
        const int row = (int)z / 3;
        const int stone = (int)(u + row * 3) / 6;
        if ((int)z == 0 || (int)z == 3 || ((int)(u + row * 3) % 6 == 0)) outInk = K.v;
        else outInk = (hash3d(stone + idx, row) % 3) ? K.t : K.O;
    }

    // Timber corner posts.
    if (u < 3.0f || u >= wFace - 3.0f || (south && north == false && u >= 31.0f && u < 33.5f)) {
        outInk = (u < 2.0f || u >= wFace - 1.0f) ? K.b : K.d;
        return;
    }

    // Bea's striped awning along right side of south face.
    if (south && idx == BEA && u >= 33.0f && z >= wallH - 5.0f && z < wallH - 1.0f) {
        outInk = (((int)u / 4) % 2) ? K.c : K.R;
        return;
    }

    if (south) {
        // Front door: u in [16, 30], z in [0, 19].
        if (u >= 16.0f && u < 30.0f && z < 19.0f) {
            if (u < 17.0f || u >= 29.0f || z >= 18.0f) outInk = K.d;
            else if (u >= 26.0f && u < 28.0f && z >= 8.0f && z < 10.0f) outInk = K.y;
            else if ((int)u == 20 || (int)u == 24) outInk = K.d;
            else outInk = K.b;
            // Three sharp jagged vertical claw scratches matching drama.h doorScratches when blamed.
            if (g.s.t.blamed == idx && u >= 18.0f && u < 28.5f && z >= 2.0f && z < 17.5f) {
                static const float CLAW_U[3] = {19.4f, 23.0f, 26.0f};
                static const float CLAW_Z0[3] = {3.2f, 2.2f, 4.0f};
                static const float CLAW_Z1[3] = {16.2f, 17.2f, 15.6f};
                for (int k = 0; k < 3; k++) {
                    if (z < CLAW_Z0[k] || z > CLAW_Z1[k]) continue;
                    const float jag = (((int)z + k * 3) / 4) % 2 ? 0.35f : 0.0f;
                    const float du = u - (CLAW_U[k] + jag);
                    if (fabsf(du) < 0.36f) {
                        outInk = g.dead() ? K.r : K.N;
                        return;
                    }
                    if (du >= 0.36f && du < 0.68f && (((int)z + k) % 3 == 0)) {
                        outInk = g.dead() ? K.s : K.V;
                        return;
                    }
                }
            }
            return;
        }
        // Windows at u in {5, 39, 50}, width 9, z in [8, 18].
        const float wxList[3] = {5.0f, 39.0f, 50.0f};
        for (int wi = 0; wi < 3; wi++) {
            const float wx = wxList[wi];
            if (u >= wx && u < wx + 9.0f && z >= 8.0f && z < 18.0f) {
                if (u < wx + 1.0f || u >= wx + 8.0f || z < 9.0f || z >= 17.0f ||
                    ((int)(u - wx) == 4) || ((int)z == 13)) {
                    outInk = K.d;
                } else if (lampOn) {
                    outInk = K.Y;
                    outLamp = 15;
                } else {
                    const float diag = (u - wx) + (z - 8.0f);
                    outInk = (fabsf(diag - 9.0f) < 1.2f) ? K.I : K.Q;
                }
                return;
            }
            // Flower box below window.
            if (u >= wx - 1.0f && u < wx + 10.0f && z >= 6.0f && z < 8.0f) {
                outInk = z < 7.0f ? K.b : (((int)u % 3) ? K.g : K.e);
                return;
            }
        }
    } else if (gable && u >= wFace * 0.5f - 5.0f && u < wFace * 0.5f + 5.0f && z >= 9.0f && z < 18.0f) {
        const float cx = u - (wFace * 0.5f - 5.0f);
        if (cx < 1.0f || cx >= 9.0f || z < 10.0f || z >= 17.0f || ((int)cx == 5) || ((int)z == 13)) outInk = K.d;
        else if (lampOn) { outInk = K.Y; outLamp = 15; }
        else outInk = K.Q;
    } else if (north && (u >= 18.0f && u < 26.0f && z >= 10.0f && z < 18.0f)) {
        if (u < 19.0f || u >= 25.0f || z < 11.0f || z >= 17.0f || ((int)u == 22)) outInk = K.d;
        else if (lampOn) { outInk = K.Y; outLamp = 15; }
        else outInk = K.Q;
    }
    (void)peakH;
}

// Compact per-frame quantized depth buffer for selective 1-px entity/prop silhouette outlines.
// Bit 15 flags an Entity/silver-priority sprite; bits 0..14 hold depth * 64 (1..32700).
// Tracks individual sprite rects so the rim pass and zero-clear stay L1-cache hot (~0.02 ms).
struct SilBuf3d {
    static constexpr float DEPTH_Q = 64.0f;
    static constexpr uint16_t DEPTH_MASK = 0x7FFFu;
    static constexpr uint16_t FLAG_ENTITY = 0x8000u;
    static constexpr uint16_t MAX_Q = 32700u;
    static constexpr int MAX_RECTS = 48;

    struct Rect { int16_t x0, y0, x1, y1; };

    uint16_t z[LOW_H][LOW_W];
    Rect rects[MAX_RECTS];
    int nRects = 0;

    void begin() { nRects = 0; }

    static inline uint16_t pack(float depth, bool isEntity = false)
    {
        int q = (int)(depth * DEPTH_Q);
        if (q < 1) q = 1;
        else if (q > (int)MAX_Q) q = (int)MAX_Q;
        return (uint16_t)(q | (isEntity ? FLAG_ENTITY : 0));
    }

    inline void markBox(int bx0, int by0, int bx1, int by1)
    {
        if (nRects < MAX_RECTS) {
            rects[nRects++] = {(int16_t)bx0, (int16_t)by0, (int16_t)bx1, (int16_t)by1};
        } else {
            Rect &r = rects[MAX_RECTS - 1];
            if (bx0 < r.x0) r.x0 = (int16_t)bx0;
            if (by0 < r.y0) r.y0 = (int16_t)by0;
            if (bx1 > r.x1) r.x1 = (int16_t)bx1;
            if (by1 > r.y1) r.y1 = (int16_t)by1;
        }
    }

    // Post-sprite selective 1-px rim pass over exact sprite rects, then clean zero-reset.
    template <class V>
    void applyAndClear(V &v, const float *wallZ, const InkLut &K,
                       bool isNight, bool hasFog, bool indoors, float fogFadeMaxDepth = 200.0f)
    {
        if (nRects == 0) return;

        // Quantize 1D wall zbuf once so sprites behind closer walls never bleed outlines onto wall edges.
        uint16_t wallQ[LOW_W];
        for (int x = 0; x < LOW_W; x++) {
            const float wz = wallZ[x];
            wallQ[x] = (wz >= 500.0f) ? 0x7FFFu : (uint16_t)std::min((int)MAX_Q, std::max(1, (int)(wz * DEPTH_Q)));
        }

        const uint16_t jumpQ = (uint16_t)(10.0f * DEPTH_Q);
        const uint16_t nearQ = (uint16_t)(95.0f * DEPTH_Q);
        const uint16_t midQ = (uint16_t)(170.0f * DEPTH_Q);
        const uint16_t farQ = (uint16_t)(fogFadeMaxDepth * DEPTH_Q);
        const uint8_t fogOut = (!indoors && hasFog) ? 1 : 0;

        // Pass 1: draw 1-px selective silhouette rims without mutating z[] yet.
        for (int ri = 0; ri < nRects; ri++) {
            const Rect &r = rects[ri];
            const int rx0 = std::max(0, (int)r.x0 - 1);
            const int rx1 = std::min(LOW_W - 1, (int)r.x1 + 1);
            const int ry0 = std::max(0, (int)r.y0 - 1);
            const int ry1 = std::min(LOW_H - 1, (int)r.y1 + 1);

            for (int y = ry0; y <= ry1; y++) {
                const uint16_t *row = z[y];
                const uint16_t *rowUp = (y > 0) ? z[y - 1] : NULL;
                const uint16_t *rowDn = (y + 1 < LOW_H) ? z[y + 1] : NULL;
                uint8_t *prow = v.px[y];
                uint8_t *lrow = v.light[y];

                for (int x = rx0; x <= rx1; x++) {
                    const uint16_t myD = row[x] & DEPTH_MASK;
                    uint16_t bestD = 0x7FFFu;
                    bool bestEnt = false;
                    int nbCount = 0;
                    bool fromAbove = false; // pixel sits directly below the sprite (underside / foot edge)
                    if (x > 0) {
                        const uint16_t nRaw = row[x - 1];
                        const uint16_t nD = nRaw & DEPTH_MASK;
                        if (nD != 0) { nbCount++; if (nD < bestD) { bestD = nD; bestEnt = (nRaw & FLAG_ENTITY) != 0; } }
                    }
                    if (x + 1 < LOW_W) {
                        const uint16_t nRaw = row[x + 1];
                        const uint16_t nD = nRaw & DEPTH_MASK;
                        if (nD != 0) { nbCount++; if (nD < bestD) { bestD = nD; bestEnt = (nRaw & FLAG_ENTITY) != 0; } }
                    }
                    if (rowUp) {
                        const uint16_t nRaw = rowUp[x];
                        const uint16_t nD = nRaw & DEPTH_MASK;
                        if (nD != 0) { nbCount++; fromAbove = true; if (nD < bestD) { bestD = nD; bestEnt = (nRaw & FLAG_ENTITY) != 0; } }
                    }
                    if (rowDn) {
                        const uint16_t nRaw = rowDn[x];
                        const uint16_t nD = nRaw & DEPTH_MASK;
                        if (nD != 0) { nbCount++; if (nD < bestD) { bestD = nD; bestEnt = (nRaw & FLAG_ENTITY) != 0; fromAbove = false; } }
                    }
                    if (bestD > farQ) continue;
                    const bool outerRim = (myD == 0 && bestD < wallQ[x]);
                    const bool innerJump = (myD > bestD + jumpQ);
                    if (!outerRim && !innerJump) continue;
                    // Soften far midrange or misty edges so silhouettes emerge cleanly, not harshly.
                    const bool farMid = (bestD > midQ) || (hasFog && bestD > nearQ);
                    if (farMid && (((x + y) & 1) != 0)) continue;

                    uint8_t rimCol;
                    int rimLamp = 0;
                    if (indoors) {
                        const int bgLamp = lrow[x] & 15;
                        if (bestEnt) {
                            const bool tight = (nbCount >= 3 || fromAbove);
                            rimCol = tight ? K.Q : ((bestD <= nearQ) ? K.M : K.I);
                            rimLamp = tight ? 1 : 3;
                        } else if (bgLamp >= 8) {
                            rimCol = K.N;
                        } else {
                            rimCol = (bestD <= nearQ) ? K.I : K.Q;
                            rimLamp = 2;
                        }
                    } else if (isNight) {
                        // Directional cool moonlit silver rim at night: bright on top/outer silhouettes,
                        // muted cool slate inside tight crevices or under feet so figures stay grounded & painterly.
                        const bool muted = (nbCount >= 3) || (fromAbove && !innerJump);
                        if (bestEnt) {
                            if (muted) {
                                rimCol = K.Q;
                                rimLamp = 1;
                            } else {
                                rimCol = (bestD <= midQ) ? K.M : K.I;
                                rimLamp = (bestD <= nearQ) ? 3 : 2;
                            }
                        } else if (muted) {
                            rimCol = K.Q;
                            rimLamp = 1;
                        } else {
                            rimCol = (bestD <= nearQ) ? K.M : K.I;
                            rimLamp = (bestD <= nearQ) ? 3 : 2;
                        }
                    } else {
                        // Crisp deep slate ink by day (softer slate at midrange).
                        rimCol = (bestD <= nearQ) ? K.N : K.l;
                    }
                    prow[x] = rimCol;
                    lrow[x] = lightByte(rimLamp, 0, bestD > midQ ? fogOut : 0);
                }
            }
        }

        // Pass 2: clear only the exact drawn sprite rects back to zero.
        for (int ri = 0; ri < nRects; ri++) {
            const Rect &r = rects[ri];
            const int x0 = std::max(0, (int)r.x0);
            const int x1 = std::min(LOW_W - 1, (int)r.x1);
            const int y0 = std::max(0, (int)r.y0);
            const int y1 = std::min(LOW_H - 1, (int)r.y1);
            const size_t bytes = (size_t)(x1 - x0 + 1) * sizeof(uint16_t);
            for (int y = y0; y <= y1; y++) memset(&z[y][x0], 0, bytes);
        }
        nRects = 0;
    }
};

static inline SilBuf3d &silBuf3d()
{
    static SilBuf3d s;
    return s;
}

// Draw a 3D projected pixel sprite column-clipped by zbuf[LOW_W], optionally recording silhouette depth.
template <class DrawFn>
static inline void drawSprite3d(View &v, const float *zbuf, const Bill3d &sp, float horizon,
                                float eyeZ, int fogBits, int ambientLamp, int baseShade, DrawFn fn,
                                float fov = FOV3D, float proj = PROJ3D,
                                SilBuf3d *sil = NULL, bool isEntityRim = false,
                                const int16_t *colTopY = NULL, const float *zbufBack = NULL, const int16_t *colTopBackY = NULL)
{
    const float invD = 1.0f / sp.depth;
    const int sw = std::max(1, (int)(sp.wWorld * (LOW_W * 0.5f / fov) * invD));
    const int sh = std::max(1, (int)(sp.hWorld * proj * invD));
    const int x0 = (int)sp.sx - sw / 2;
    const int y1 = (int)(horizon + (eyeZ - sp.zBase) * proj * invD);
    const int y0 = y1 - sh;
    if (x0 + sw <= 0 || x0 >= LOW_W || y1 <= 0 || y0 >= LOW_H) return;
    if (sw > 420 || sh > 420) return;

    const int cx0 = std::max(0, x0), cx1 = std::min(LOW_W, x0 + sw);
    const int cy0 = std::max(0, y0), cy1 = std::min(LOW_H, y1);
    const float invW = 1.0f / sw, invH = 1.0f / sh;
    const uint16_t sPack = sil ? SilBuf3d::pack(sp.depth, isEntityRim) : 0;
    const uint16_t sDepth = sPack & SilBuf3d::DEPTH_MASK;
    bool wroteSil = false;

    for (int sx = cx0; sx < cx1; sx++) {
        int yStop = cy1;
        if (colTopY) {
            if (sp.depth >= zbuf[sx]) yStop = std::min(yStop, (int)colTopY[sx]);
            if (zbufBack && colTopBackY && sp.depth >= zbufBack[sx]) yStop = std::min(yStop, (int)colTopBackY[sx]);
            if (yStop <= cy0) continue;
        } else if (sp.depth >= zbuf[sx]) {
            continue;
        }
        const float u = (sx - x0) * invW;
        for (int sy = cy0; sy < yStop; sy++) {
            const float tv = (sy - y0) * invH;
            uint8_t col = 0;
            int lamp = ambientLamp;
            if (fn(u, tv, col, lamp)) {
                v.px[sy][sx] = col;
                v.light[sy][sx] = lightByte(lamp, baseShade, fogBits);
                if (sil) {
                    const uint16_t prev = sil->z[sy][sx];
                    if (prev == 0 || sDepth < (prev & SilBuf3d::DEPTH_MASK)) {
                        sil->z[sy][sx] = sPack;
                        wroteSil = true;
                    }
                }
            }
        }
    }
    if (wroteSil && sil) sil->markBox(cx0, cy0, cx1 - 1, cy1 - 1);
}

// Subtle ankle-high drifting Bayer-dithered low-lying 3D height fog.
// Strictly below head/lantern height so faces, lanterns, and horizons stay crystal clear.
// Evaluates horizontal mist swells once per 4-px chunk for silky horizontal wisps and high speed.
template <class V>
static void applyHeightFog3d(V &v, const float *wallZ, const InkLut &K,
                             float horizon, int hy, float eyeZ, float proj, float time,
                             float fogH, bool isNight, bool hasFog, bool indoors,
                             float baseDensity)
{
    if (baseDensity <= 0.01f || hy >= LOW_H - 6) return;

    // Cached 128-entry smooth horizontal wave LUT (initialized once, zero sinf per frame).
    // Two gentle overlapping waves create wide rolling sea-mist bands with natural clear pockets.
    static uint8_t waveLUT[128];
    static bool waveInit = false;
    static const uint8_t BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    if (!waveInit) {
        for (int i = 0; i < 128; i++) {
            const float a = i * (TAU3D / 128.0f);
            const float w = 0.55f + 0.30f * sinf(a) + 0.15f * sinf(a * 2.0f + 1.1f);
            waveLUT[i] = (uint8_t)std::max(0, std::min(16, (int)(w * 16.0f)));
        }
        waveInit = true;
    }
    const int driftA = (int)(time * 5.0f) & 127;
    const int driftB = (int)(time * 3.0f) & 127;

    // Exact perspective top row of the fog band per column (using wall depth zbuf[x]).
    const float zDiff = std::max(1.5f, eyeZ - fogH);
    const float zScale = zDiff * proj;
    int16_t colFogY[LOW_W];
    int minFogY = LOW_H;
    for (int x = 0; x < LOW_W; x++) {
        const float wz = wallZ[x];
        const int fy = (wz > 1e5f) ? (hy + 6) : std::max(hy + 6, (int)(horizon + zScale / std::max(4.0f, wz)));
        colFogY[x] = (int16_t)fy;
        if (fy < minFogY) minFogY = fy;
    }
    const int yStart = std::max(hy + 6, minFogY);
    if (yStart >= LOW_H) return;

    const uint8_t mistCol = indoors ? K.I : (isNight ? K.I : K.f);
    const uint8_t mistAlt = indoors ? K.Q : (isNight ? K.Q : K.s);
    const uint8_t mistLamp = indoors ? 2 : (isNight ? 2 : 0);
    const uint8_t fogBitsMask = (!indoors && hasFog) ? (2u << 6) : 0u;
    const int maxLampCut = indoors ? 8 : 9;

    for (int y = yStart; y < LOW_H; y++) {
        const float p = (y - horizon) + 0.5f;
        const float rowDist = (eyeZ * proj) / p;
        // Mist hugs midground ankles (32..240) and gently parts near the camera's feet.
        const float footFade = std::min(1.0f, std::max(0.0f, (rowDist - 14.0f) / 34.0f));
        const float horFade = std::min(1.0f, std::max(0.0f, (295.0f - rowDist) / 85.0f));
        const int rowStrength = (int)(baseDensity * footFade * horFade * 16.0f);
        if (rowStrength <= 0) continue;

        // Very gentle vertical offset (no diagonal chevrons!).
        const int rowOffA = (driftA + ((y * 3) >> 4)) & 127;
        const int rowOffB = (driftB + (y >> 4)) & 127;
        const uint8_t *bRow = BAYER4[y & 3];
        uint8_t *prow = v.px[y];
        uint8_t *lrow = v.light[y];
        const bool bandOdd = (y & 1) != 0;

        for (int x = 0; x < LOW_W; x += 4) {
            const int idxA = ((x >> 2) + rowOffA) & 127;
            const int idxB = ((x >> 3) - rowOffB) & 127;
            const int wv = (waveLUT[idxA] + waveLUT[idxB]) >> 1;
            // Carve subtle natural breathing pockets between rolling wisps.
            int chunkAlpha = (rowStrength * std::max(0, wv - 4)) >> 3;
            if (chunkAlpha <= 0) continue;
            if (chunkAlpha > 9) chunkAlpha = 9;

            // Unrolled 4-px block: zero redundant wave math!
            const int fy0 = colFogY[x];
            const int fy1 = colFogY[x + 1];
            const int fy2 = colFogY[x + 2];
            const int fy3 = colFogY[x + 3];
            if (y < fy0 && y < fy1 && y < fy2 && y < fy3) continue;

            const auto plotPx = [&](int px, int fy, uint8_t bThresh) {
                const int depth = y - fy;
                if (depth < 0) return;
                const uint8_t cellL = lrow[px];
                const int curLamp = cellL & 15;
                if (curLamp >= maxLampCut) return;
                // Soft vertical fade over top 16 px of the mist ribbon so there is no hard edge.
                int a = (depth < 16) ? ((chunkAlpha * depth) >> 4) : chunkAlpha;
                a -= (curLamp >> 1);
                if (a <= bThresh) return;
                prow[px] = (a >= 5 && (((px & 1) != 0) ^ bandOdd)) ? mistCol : mistAlt;
                if (indoors) {
                    lrow[px] = lightByte(std::max(curLamp, (int)mistLamp), 0, 0);
                } else {
                    const uint8_t nl = (uint8_t)std::max(curLamp, (int)mistLamp);
                    const uint8_t nf = (cellL & 0xC0u) > fogBitsMask ? (cellL & 0xC0u) : fogBitsMask;
                    lrow[px] = (uint8_t)(nl | nf);
                }
            };
            plotPx(x, fy0, bRow[0]);
            plotPx(x + 1, fy1, bRow[1]);
            plotPx(x + 2, fy2, bRow[2]);
            plotPx(x + 3, fy3, bRow[3]);
        }
    }
}

// Outdoor first-person 3D world.
template <class V>
static void draw3dImpl(V &v, const Game &g)
{
    const InkLut &K = lut3d();
    const bool hasFog = !g.low.on && (v.air.fog > 0.01f || g.dead());
    const double hour = g.hour();
    const bool isNight = g.dark();
    const bool lampsOn = hour >= 18.5 || hour < 6.5;

    const float blend = std::max(0.0f, std::min(1.0f, g.view3dBlend));
    const float bInv = 1.0f - blend;
    const float dive = bInv * bInv * bInv; // 1 at start of toggle, 0 when settled
    const float fov = FOV3D * (1.0f + dive * 0.22f);
    const float proj = PROJ3D * (1.0f - dive * 0.14f);

    const float camX = g.s.x, camY = g.s.y;
    const float bobAmt = g.walking ? sinf(g.bob) * (g.running ? 1.15f : 0.72f) : 0.0f;
    const float eyeZ = 14.0f + bobAmt + dive * 22.0f;
    const float dirX = cosf(g.yaw), dirY = sinf(g.yaw);
    const float planeX = -dirY * fov, planeY = dirX * fov;
    const float r0x = dirX - planeX, r0y = dirY - planeY;
    const float r1x = dirX + planeX, r1y = dirY + planeY;
    const float horizon = LOW_H * 0.5f + (g.walking ? cosf(g.bob * 0.5f) * 0.5f : 0.0f) - dive * 24.0f + tanf(g.pitch) * proj;
    const int hy = std::max(1, std::min(LOW_H - 2, (int)horizon));

    const int braveWho = (g.dead() && g.s.t.brave >= 0 && g.s.t.brave < FOLK && !g.inside(g.s.t.brave)) ? g.s.t.brave : -1;
    const float braveX = braveWho >= 0 ? g.folk[braveWho].x : 0.0f;
    const float braveY = braveWho >= 0 ? g.folk[braveWho].y : 0.0f;
    const float bravePulse = 0.85f + 0.15f * sinf(g.time * 2.8f);

    // ---- 1. Sky dome (gradient + clouds + stars + sun/moon) ----
    const bool duskDawn = (hour >= 5.2 && hour < 8.2) || (hour >= 17.5 && hour < 21.0);
    const uint8_t skyTop = isNight ? K.N : (duskDawn ? K.Q : K.i);
    const uint8_t skyMid = isNight ? K.l : (duskDawn ? K.i : K.I);
    const uint8_t skyLow = isNight ? K.Q : (duskDawn ? K.J : K.f);
    const uint8_t skyHor = isNight ? K.l : (duskDawn ? K.o : K.c);
    const bool drawClouds = v.air.fog < 0.7f && !g.dead();
    const uint8_t cloudThresh = v.air.rain > 0.2f ? 115 : 158;
    const uint8_t cloudCol = (v.air.rain > 0.2f) ? K.v : (isNight ? K.m : (duskDawn ? K.w : K.c));
    const float drift = g.time * 0.2f, CLOUDS_UP = 24.0f;    // the clouds lie flat, high over the island, and move only with the wind
    const float SKY = LOW_H * 0.5f;                          // rows from the horizon to the top of the picture when you look straight ahead

    for (int y = 0; y < hy; y++) {
        const float yf = std::max(0.0f, 1.0f - (hy - y) / SKY), up = (hy - y) / proj;
        const bool clouds = drawClouds && up > 0.11f;
        const float away = clouds ? CLOUDS_UP / up : 0.0f;
        int cxQ = (int)((r0x * away + drift + 512.0f) * 4096.0f), cyQ = (int)((r0y * away + 512.0f) * 4096.0f);
        const int cxStepQ = (int)((r1x - r0x) * away * (4096.0f / LOW_W)), cyStepQ = (int)((r1y - r0y) * away * (4096.0f / LOW_W));
        const int bandRowQ = (int)(yf * 48.0f); // yf * 3.0 * 16
        uint8_t *prow = v.px[y];
        uint8_t *lrow = v.light[y];
        const uint8_t skyFogByte = lightByte(0, 0, hasFog ? (yf > 0.72f ? 2 : yf > 0.45f ? 1 : 0) : 0);
        for (int x = 0; x < LOW_W; x++) {
            const int d = ditherInt3d(x, y) - 8;
            const int tBandQ = bandRowQ + ((d * 10) >> 4); // wide smooth Bayer transition
            uint8_t col = tBandQ < 14 ? skyTop : tBandQ < 30 ? skyMid : tBandQ < 42 ? skyLow : skyHor;
            if (clouds) {
                const uint8_t cl = v.cloud[(cyQ >> 12) & 127][(cxQ >> 12) & 127];
                cxQ += cxStepQ, cyQ += cyStepQ;
                if (cl > cloudThresh) col = cloudCol;
            }
            prow[x] = col;
            lrow[x] = skyFogByte;
        }
    }

    // Rotating twinkling night stars.
    if (isNight || hour < 6.5 || hour > 19.6) {
        for (int i = 0; i < 220; i++) {
            const uint32_t h = hash3d(i, 913);
            const float az = (h % 6283) * 0.001f - PI3D;
            const float diff = wrapPi3d(az - g.yaw);
            if (fabsf(diff) > 0.85f) continue;
            const int sx = (int)(LOW_W * 0.5f + tanf(diff) * (LOW_W * 0.5f / fov));
            const int sy = (int)(hy - 14 - (hash3d(i, 419) % 240));
            if (sx < 0 || sx >= LOW_W || sy < 0 || sy >= hy) continue;
            if ((int)(g.time * 1.8f + i * 1.3f) % 9 == 0) continue;
            v.px[sy][sx] = (i % 5 == 0) ? K.W : (i % 3 == 0 ? K.C : K.M);
            v.light[sy][sx] = 0;
        }
    }

    // Sun or Moon disk rotating accurately with yaw (hoisted for water reflection ribbon).
    const float sunAz = (float)(PI3D * 0.5f + (hour - 12.0) * 0.22);
    const float moonAz = sunAz + PI3D * 0.9f;
    const bool showMoon = isNight || hour < 6.8 || hour > 19.2;
    const float bodyAz = showMoon ? moonAz : sunAz;
    const float bodyDiff = wrapPi3d(bodyAz - g.yaw);
    const bool bodyInFront = fabsf(bodyDiff) < 1.25f && v.air.fog < 0.72f && v.air.rain < 0.55f;
    const int bodyScreenX = bodyInFront ? (int)(LOW_W * 0.5f + tanf(bodyDiff) * (LOW_W * 0.5f / fov)) : -9999;
    {
        if (fabsf(bodyDiff) < 0.95f) {
            const int bx = bodyScreenX;
            const float elev = showMoon ? 0.42f : std::max(0.18f, 0.72f - (float)fabs(hour - 12.5) * 0.09f);
            const int by = (int)(hy - SKY * elev);
            const int rad = showMoon ? 15 : 13;
            for (int dy = -rad * 2; dy <= rad * 2; dy++) {
                const int py = by + dy;
                if (py < 0 || py >= hy) continue;
                for (int dx = -rad * 2; dx <= rad * 2; dx++) {
                    const int px_ = bx + dx;
                    if (px_ < 0 || px_ >= LOW_W) continue;
                    const int d2 = dx * dx + dy * dy;
                    if (d2 <= rad * rad) {
                        if (showMoon) {
                            const bool crater = ((dx - 4) * (dx - 4) + (dy - 3) * (dy - 3) < 16) ||
                                                ((dx + 5) * (dx + 5) + (dy + 4) * (dy + 4) < 10);
                            v.px[py][px_] = (crater || dx + dy > 12) ? K.w : K.C;
                        } else {
                            v.px[py][px_] = (d2 < rad * rad / 2) ? K.W : K.Y;
                        }
                        v.light[py][px_] = 0;
                    } else if (d2 <= rad * rad * 4 && dither3d(px_, py) > 0.35f + d2 / (float)(rad * rad * 4.5f)) {
                        v.px[py][px_] = showMoon ? K.Q : K.Y;
                        v.light[py][px_] = 0;
                    }
                }
            }
        }
    }

    // Animated daytime sky gulls wheeling high above the island.
    if (!isNight && v.air.fog < 0.72f && !g.dead()) {
        const float gullCx = 31.0f * TILE, gullCy = 20.0f * TILE;
        for (int gi = 0; gi < 9; gi++) {
            const float spd = (gi & 1) ? -0.22f : 0.19f;
            const float rad = 95.0f + (gi % 4) * 34.0f;
            const float ang = g.time * spd + gi * 0.72f;
            const float gx = gullCx + cosf(ang) * rad;
            const float gy = gullCy + sinf(ang) * (rad * 0.72f);
            const float gz = 74.0f + (gi % 3) * 16.0f + sinf(g.time * 0.8f + gi * 1.7f) * 5.0f;
            const float dx = gx - camX, dy = gy - camY;
            const float fwd = dx * dirX + dy * dirY;
            if (fwd < 28.0f || fwd > 520.0f) continue;
            const float side = -dx * dirY + dy * dirX;
            const int sx = (int)(LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f));
            const int sy = (int)(horizon - (gz - eyeZ) * proj / fwd);
            if (sx < 8 || sx >= LOW_W - 8 || sy < 4 || sy >= hy - 4) continue;
            const float flap = sinf(g.time * (5.2f + (gi & 1) * 0.9f) + gi * 2.1f);
            const int span = std::max(3, std::min(8, (int)(1150.0f / fwd)));
            const int wingDy = (flap > 0.25f) ? -1 : (flap < -0.25f ? 1 : 0);
            const uint8_t bodyC = duskDawn ? K.c : K.W;
            const uint8_t shadeC = duskDawn ? K.s : K.t;
            v.px[sy][sx] = bodyC;
            v.light[sy][sx] = 0;
            if (sy + 1 < hy) { v.px[sy + 1][sx] = shadeC; v.light[sy + 1][sx] = 0; }
            for (int ws = 1; ws <= span; ws++) {
                const int arch = (ws <= (span >> 1)) ? -1 : 1;
                const int wy = sy + wingDy * arch;
                if (wy < 1 || wy >= hy - 1) continue;
                const uint8_t wc = (ws == span) ? K.v : (ws == span - 1 ? shadeC : bodyC);
                if (sx - ws >= 0) { v.px[wy][sx - ws] = wc; v.light[wy][sx - ws] = 0; }
                if (sx + ws < LOW_W) { v.px[wy][sx + ws] = wc; v.light[wy][sx + ws] = 0; }
            }
        }
    }

    // ---- 2. Perspective Mode-7 floor & water caster (fixed-point 16.16) ----
    const int seaWave = (int)(g.time * 2.2f);
    const int seaPhase = (int)(g.time * 8.0f);
    const float stepScale = 65536.0f / LOW_W;
    const float dRayX = r1x - r0x, dRayY = r1y - r0y;
    const int braveIx = (int)braveX, braveIy = (int)braveY;

    // Precompute lighthouse ground light cone stepping vectors (matches g.time * 0.9f sky beam).
    const float towerCx = TOWER_AT.x * TILE + 16.0f;
    const float towerCy = (TOWER_AT.y + 1.5f) * TILE - 2.0f;
    const bool drawGroundCone = g.s.won != 0;
    const float beamAng = g.time * 0.9f;
    const float bUx = cosf(beamAng), bUy = sinf(beamAng);
    const int bUxQ = (int)(bUx * 256.0f), bUyQ = (int)(bUy * 256.0f);
    const int coneGain = isNight ? 14 : (duskDawn ? 8 : 4);
    const uint8_t ribCore = showMoon ? K.C : (duskDawn ? K.Y : K.W);
    const uint8_t ribMid = showMoon ? K.M : (duskDawn ? K.o : K.Y);
    const uint8_t ribEdge = showMoon ? K.I : (duskDawn ? K.J : K.B);
    const uint8_t seaCrest = isNight ? K.I : K.f;
    const uint8_t seaDeepCrest = isNight ? K.Q : K.A;

    for (int y = hy; y < LOW_H; y++) {
        const float p = (y - horizon) + 0.5f;
        if (p <= 0.1f) continue;
        const float rowDist = (eyeZ * proj) / p;
        const int fogLvl = hasFog ? (rowDist > 290 ? 3 : rowDist > 180 ? 2 : rowDist > 95 ? 1 : 0) : 0;
        const int shadeLvl = (!hasFog && rowDist > 280) ? 1 : 0;
        const bool farBlend = !hasFog && rowDist > 370;
        const int farThresh = farBlend ? (int)(((rowDist - 370.0f) * (16.0f / 160.0f))) : -1;

        int32_t fx = (int32_t)((camX + rowDist * r0x) * 65536.0f);
        int32_t fy = (int32_t)((camY + rowDist * r0y) * 65536.0f);
        const int32_t sx = (int32_t)(rowDist * dRayX * stepScale);
        const int32_t sy = (int32_t)(rowDist * dRayY * stepScale);

        // Linear-stepped lighthouse beam coordinates in Q8 fixed-point (2 adds/pixel).
        int32_t alongQ = 0, perpQ = 0, dAlongQ = 0, dPerpQ = 0;
        if (drawGroundCone) {
            const float x0w = camX + rowDist * r0x - towerCx;
            const float y0w = camY + rowDist * r0y - towerCy;
            const float dxStep = rowDist * dRayX * (1.0f / LOW_W);
            const float dyStep = rowDist * dRayY * (1.0f / LOW_W);
            alongQ = (int32_t)((x0w * bUx + y0w * bUy) * 256.0f);
            perpQ = (int32_t)((-x0w * bUy + y0w * bUx) * 256.0f);
            dAlongQ = (int32_t)((dxStep * bUx + dyStep * bUy) * 256.0f);
            dPerpQ = (int32_t)((-dxStep * bUy + dyStep * bUx) * 256.0f);
        }

        // Per-row horizontal wave wobble and half-width for sun/moon reflection ribbon.
        const int rowFrac = y - hy;
        const int ribWob = bodyInFront ? (int)(sinf(rowDist * 0.11f + g.time * 3.0f) * (3.0f + rowFrac * 0.08f)) : 0;
        const int ribHalf = bodyInFront ? (10 + (int)(rowFrac * 0.24f)) : 0;
        const int ribCenter = bodyScreenX + ribWob;
        const int waveBand = ((int)(rowDist * 0.45f) - seaPhase) & 15;    // the reflection comes along with you; the crests don't
        const bool bandSpark = (waveBand == 0 || waveBand == 1 || waveBand == 7);
        const auto crest = [&](int wx, int wy) { const int b = ((wy + wx / 4) - seaPhase) & 15; return b == 0 || b == 7; };

        uint8_t *prow = v.px[y];
        uint8_t *lrow = v.light[y];
        const int playerLamp = (g.dead() && rowDist < 68.0f) ? std::max(0, (int)((1.0f - rowDist / 68.0f) * 10.0f)) : 0;
        const uint8_t baseLight = lightByte(playerLamp, shadeLvl, fogLvl);
        const uint8_t horLight = lightByte(0, 0, fogLvl);
        (void)bUxQ; (void)bUyQ;

        for (int x = 0; x < LOW_W; x++) {
            const int ix = fx >> 16;
            const int iy = fy >> 16;
            fx += sx;
            fy += sy;
            const int aq = alongQ, pq = perpQ;
            if (drawGroundCone) { alongQ += dAlongQ; perpQ += dPerpQ; }

            if (farBlend && ditherInt3d(x, y) < farThresh) {
                prow[x] = skyHor;
                lrow[x] = horLight;
                continue;
            }

            uint8_t col;
            uint8_t cellLight = baseLight;
            bool isWater = false;

            if ((unsigned)ix >= (unsigned)View::LAND_W || (unsigned)iy >= (unsigned)View::LAND_H) {
                isWater = true;
                const int wpat = ((ix + seaWave * 2) >> 3) + (iy >> 2);
                const bool ripple = (rowDist < 340.0f) && ((wpat & 7) == 0);
                const bool glint = (rowDist < 240.0f) && crest(ix, iy) && (((ix * 3 + seaPhase) & 31) == 0);
                col = glint ? seaCrest : (ripple ? seaDeepCrest : ((rowDist < 190.0f) ? K.a : K.c5));
            } else {
                col = v.land[iy][ix];
                const uint8_t sv = v.sea[iy][ix];
                if (sv > 0) {
                    const int tx = ix >> 4, ty = iy >> 4;
                    if (g.world.ground[ty][tx] == DOCK) {
                        col = ((iy & 3) == 3 || (ix & 15) == 0) ? K.d : (((iy & 7) == 1 && (ix & 7) == 3) ? K.n : K.b);
                    } else {
                        isWater = true;
                        if (sv <= 12) {
                            const int sw = 3 + (((ix + iy + seaWave) >> 2) & 3);
                            if (sv == sw || sv == 1) col = K.f;
                            else if (sv == sw + 4) col = K.c7;
                        } else if (sv > 20 && rowDist < 290.0f) {
                            if ((((ix + seaWave * 2) / 12 + (iy / 6)) & 7) == 0) col = K.c7;
                            else if (crest(ix, iy) && (((ix + seaPhase) & 31) == 0)) col = seaCrest;
                        }
                    }
                }
            }

            // Sun or Moon specular reflection ribbon shimmering across the water surface.
            if (isWater && bodyInFront) {
                const int adx = abs(x - ribCenter);
                if (adx < ribHalf) {
                    const int distNorm = (adx * 16) / std::max(1, ribHalf); // 0..15
                    const int shimmer = ((ix + seaPhase * 2) ^ (y * 5 + seaPhase)) & 7;
                    if (bandSpark && distNorm < 12 && shimmer < (13 - distNorm)) {
                        col = distNorm < 4 ? ribCore : (distNorm < 8 ? ribMid : ribEdge);
                        if (showMoon) setLamp3d(cellLight, 8 - (distNorm >> 1));
                    } else if (distNorm < 7 && ditherInt3d(x, y) < (10 - distNorm)) {
                        col = distNorm < 3 ? ribMid : ribEdge;
                        if (showMoon) setLamp3d(cellLight, 4);
                    }
                }
            }

            // Sweeping 3D ground light cone from the lit lighthouse (matches sky beam rotation).
            if (drawGroundCone) {
                const int aa = abs(aq) >> 8;
                const int pa = abs(pq) >> 8;
                if (aa > 12 && aa < 360 && pa * 4 < aa) {
                    const int edge = aa - pa * 4; // > 0 inside cone
                    const int reachFade = (360 - aa) >> 5; // 0..10
                    const int lvl = std::min(coneGain, (edge * coneGain) / std::max(1, aa) + reachFade);
                    if (lvl > 0) {
                        setLamp3d(cellLight, lvl);
                        if (isWater && lvl >= 7 && (((ix + seaPhase) & 15) == 0)) {
                            col = lvl >= 11 ? K.Y : K.B;
                        } else if (isNight && !isWater && lvl >= 10 && ditherInt3d(x, y) < (lvl - 8)) {
                            col = K.B;
                        }
                    }
                }
            }

            if (braveWho >= 0 && rowDist < 340.0f) {
                const int bdx = ix - braveIx, bdy = iy - braveIy;
                const int bd2 = bdx * bdx + bdy * bdy;
                if (bd2 < 78 * 78) {
                    const float bd = sqrtf((float)bd2);
                    int cellLamp = (int)((1.0f - bd / 78.0f) * 14.0f * bravePulse);
                    if (bd >= 64.5f && bd <= 71.5f) {
                        const float band = 1.0f - fabsf(bd - 68.0f) * (1.0f / 3.5f);
                        const float ang = atan2f((float)bdy, (float)bdx) + g.time * 0.22f;
                        const int dash = ((int)((ang + PI3D) * (24.0f / TAU3D))) & 1;
                        cellLamp = std::max(cellLamp, (int)(15.0f * bravePulse));
                        if (fabsf(bd - 68.0f) < 1.8f && (dash || dither3d(x, y) < 0.45f)) {
                            col = (fabsf(bd - 68.0f) < 0.9f) ? K.B : K.Y;
                        } else if (band > 0.2f && dither3d(x, y) < band * 0.55f * bravePulse) {
                            col = dash ? K.y : K.Y;
                        }
                    }
                    setLamp3d(cellLight, cellLamp);
                }
            }
            prow[x] = col;
            lrow[x] = cellLight;
        }
    }

    // ---- 3. Analytic 3D structures with 2-layer back-to-front depth buffer ----
    float zbuf[LOW_W], zbufBack[LOW_W];
    int8_t colOwner[LOW_W], colBackOwner[LOW_W];
    int16_t colTopY[LOW_W], colTopBackY[LOW_W];
    for (int x = 0; x < LOW_W; x++) {
        zbuf[x] = 1e9f; zbufBack[x] = 1e9f;
        colOwner[x] = -1; colBackOwner[x] = -1;
        colTopY[x] = LOW_H; colTopBackY[x] = LOW_H;
    }

    const float towerRad = 22.0f;
    const float wellCx = (WELL_AT.x + 1.0f) * TILE;
    const float wellCy = (WELL_AT.y + 1.0f) * TILE;
    const float hullCx = HULL.x * TILE + 8.0f;
    const float hullCy = HULL.y * TILE + 6.0f;

    const bool showSixth = g.s.t.sixth && g.dead();
    const float sx0 = SIXTH.x * TILE, sy0 = SIXTH.y * TILE;
    const float sx1 = sx0 + 64.0f, sy1 = sy0 + 48.0f;

    for (int x = 0; x < LOW_W; x++) {
        const float camU = 2.0f * x / (float)LOW_W - 1.0f;
        const float rdx = dirX + planeX * camU;
        const float rdy = dirY + planeY * camU;
        const float invDx = (fabsf(rdx) > 1e-6f) ? 1.0f / rdx : 1e9f;
        const float invDy = (fabsf(rdy) > 1e-6f) ? 1.0f / rdy : 1e9f;

        struct SolidHit { float t, u, w, ang; int kind, side; };
        SolidHit hits[10];
        int nh = 0;

        // Houses 0..4.
        for (int i = 0; i < FOLK; i++) {
            if (g.s.t.gone == i) continue;
            const float x0 = HOUSES[i].x * TILE, y0 = HOUSES[i].y * TILE;
            float tH = 0, uH = 0;
            int sH = 0;
            if (hitBox2d(camX, camY, rdx, rdy, invDx, invDy, x0, y0, x0 + 64.0f, y0 + 48.0f, 1e9f, tH, sH, uH) && tH > 0.5f) {
                hits[nh++] = {tH, uH, (sH == 0 || sH == 1) ? 64.0f : 48.0f, 0.0f, i, sH};
            }
        }
        // Ghostly sixth house after midnight.
        if (showSixth) {
            float tH = 0, uH = 0;
            int sH = 0;
            if (hitBox2d(camX, camY, rdx, rdy, invDx, invDy, sx0, sy0, sx1, sy1, 1e9f, tH, sH, uH) && tH > 0.5f) {
                hits[nh++] = {tH, uH, (sH == 0 || sH == 1) ? 64.0f : 48.0f, 0.0f, 5, sH};
            }
        }
        // Cylindrical striped lighthouse.
        {
            float tH = 0, ang = 0;
            if (hitCyl2d(camX, camY, rdx, rdy, towerCx, towerCy, towerRad, 1e9f, tH, ang) && tH > 0.5f) {
                hits[nh++] = {tH, 0.0f, 0.0f, ang, 6, 0};
            }
        }
        // Cylindrical stone well.
        {
            float tH = 0, ang = 0;
            if (hitCyl2d(camX, camY, rdx, rdy, wellCx, wellCy, 11.0f, 1e9f, tH, ang) && tH > 0.5f) {
                hits[nh++] = {tH, 0.0f, 0.0f, ang, 7, 0};
            }
        }
        // Upturned curved clinker wooden boat hull on the south beach.
        {
            float t0 = 0, t1 = 0;
            if (hitBoxSlab2d(camX, camY, rdx, rdy, invDx, invDy,
                             hullCx - BOAT_HALF_LEN, hullCy - BOAT_MAX_HW,
                             hullCx + BOAT_HALF_LEN, hullCy + BOAT_MAX_HW, t0, t1)) {
                const float ta = std::max(0.5f, t0);
                const int nChk = std::max(10, std::min(20, (int)((t1 - ta) * 0.7f) + 2));
                const float dt = (t1 - ta) / (float)nChk;
                float tEntry = -1.0f;
                for (int si = 0; si <= nChk; si++) {
                    const float ts = ta + dt * si;
                    float bu, bv, bhw;
                    if (boatHullHeight3d(camX + rdx * ts - hullCx, camY + rdy * ts - hullCy, bu, bv, bhw) >= 0.0f) {
                        tEntry = ts;
                        break;
                    }
                }
                if (tEntry > 0.5f) {
                    hits[nh++] = {tEntry, ta, t1, 0.0f, 8, 0};
                }
            }
        }

        if (nh == 0) continue;
        // Sort hits back-to-front (descending distance t) so shorter foreground solids never erase taller ones behind.
        for (int i = 1; i < nh; i++) {
            const SolidHit key = hits[i];
            int j = i - 1;
            while (j >= 0 && hits[j].t < key.t) { hits[j + 1] = hits[j]; j--; }
            hits[j + 1] = key;
        }

        int16_t bestBackTop = LOW_H;
        float bestBackT = 1e9f;
        int8_t bestBackKind = -1;
        for (int hi = 0; hi < nh; hi++) {
            const float bestT = hits[hi].t;
            const int hitKind = hits[hi].kind;
            const int hitSide = hits[hi].side;
            const float hitU = hits[hi].u;
            const float hitW = hits[hi].w;
            const float hitAng = hits[hi].ang;
            const bool isNearest = (hi == nh - 1);
            int16_t drawnTop = LOW_H;
            if (isNearest) {
                zbuf[x] = bestT;
                colOwner[x] = (int8_t)hitKind;
            }

        const float invT = 1.0f / bestT;
        const int fogLvl = hasFog ? (bestT > 290 ? 3 : bestT > 180 ? 2 : bestT > 95 ? 1 : 0) : 0;
        const int yBot = (int)(horizon + eyeZ * proj * invT);

        if (hitKind <= 5) {
            const bool isSixth = hitKind == 5;
            const int hIdx = isSixth ? 0 : hitKind;
            const bool lampOn = isSixth || ((hour >= 18.5 || hour < 6.5) && !g.dead() && (g.s.won || hour < 23.2 + hIdx * 0.16));
            const float wallH = 30.0f;
            // Front/back walls stop cleanly at eaves; east/west gable walls rise to the triangular ridge peak.
            float topH = wallH;
            if (hitSide == 2 || hitSide == 3) {
                const float mid = hitW * 0.5f;
                const float distMid = fabsf(hitU - mid) / mid;
                topH = wallH + (1.0f - distMid) * 14.0f;
            }
            const int yTop = (int)(horizon - (topH - eyeZ) * proj * invT);
            drawnTop = (int16_t)std::max(0, yTop);
            if (isNearest) colTopY[x] = drawnTop;
            const int cy0 = std::max(0, yTop), cy1 = std::min(LOW_H, yBot);
            const float zStep = (float)(bestT / proj);
            float z = eyeZ + (horizon - cy0) * zStep;
            for (int y = cy0; y < cy1; y++, z -= zStep) {
                uint8_t col = K.w;
                int lamp = 0, shade = 0;
                houseWallCol(K, g, hIdx, isSixth, hitSide, hitU, hitW, z, wallH, 44.0f, lampOn, g.time, col, lamp, shade);
                if (g.dead() && !isSixth && lamp == 0 && bestT < 60.0f) lamp = (int)((1.0f - bestT / 60.0f) * 8.0f);
                v.px[y][x] = col;
                v.light[y][x] = lightByte(lamp, shade, fogLvl);
            }
            // Cast warm glow spill onto ground right below lit windows.
            if (lampOn && yBot < LOW_H - 1 && hitSide == 1 && (hitU >= 5 && hitU < 14 || hitU >= 39 && hitU < 59 || isSixth && hitU >= 24 && hitU < 52)) {
                const int reach = std::min(16, (int)(260.0f * invT));
                for (int y = std::max(0, yBot); y < std::min(LOW_H, yBot + reach); y++) {
                    setLamp3d(v.light[y][x], (int)(12.0f * (1.0f - (y - yBot) / (float)std::max(1, reach))));
                }
            }
        } else if (hitKind == 6) {
            // Cylindrical tapered red-and-white lighthouse with gallery deck, lantern room, cornice, red dome & finial.
            const float normAng = (hitAng + PI3D) / TAU3D; // 0..1 around cylinder
            const float southDiff = wrapPi3d(hitAng - PI3D * 0.5f); // 0 = dead south (door)
            const float camDiff = wrapPi3d(hitAng - (g.yaw + PI3D)); // 0 = facing camera
            const float horiz = fabsf(sinf(camDiff));
            const float shadeDot = cosf(hitAng + 2.2f);
            const int shadeLvl = shadeDot < -0.25f ? 2 : shadeDot < 0.25f ? 1 : 0;
            const float towerH = 106.0f;
            const int yTop = (int)(horizon - (towerH - eyeZ) * proj * invT);
            const int cy0 = std::max(0, yTop), cy1 = std::min(LOW_H, yBot);
            const float zStep = (float)(bestT / proj);
            float z = eyeZ + (horizon - cy0) * zStep;
            int topDrawn = LOW_H;
            for (int y = cy0; y < cy1; y++, z -= zStep) {
                uint8_t col = K.X;
                int lamp = 0;
                if (z >= 102.5f) {
                    // Iron finial spire at apex.
                    if (horiz > 0.08f) continue;
                    col = shadeDot > 0.1f ? K.O : K.F;
                } else if (z >= 91.5f) {
                    // Smooth domed red cap roof seated cleanly on the lantern cornice.
                    const float capFrac = (z - 91.5f) / 11.0f;
                    const float rFrac = 0.90f * (1.0f - capFrac * capFrac * 0.90f);
                    if (horiz > rFrac) continue;
                    col = (capFrac > 0.88f) ? K.F : (shadeDot > 0.30f ? K.K : (shadeDot > -0.22f ? K.R : K.r));
                    if (capFrac > 0.0f && capFrac < 0.14f) col = K.r;
                } else if (z >= 89.5f) {
                    // Upper lantern cornice ring seating the red dome.
                    if (horiz > 0.88f) continue;
                    col = (z > 90.7f) ? K.F : (shadeDot > 0.15f ? K.O : K.l);
                } else if (z >= 77.0f) {
                    // Inset lantern room glass (glowing warm when lit; dark storm-damaged panes when unlit).
                    if (horiz > 0.80f) continue;
                    const bool mullion = ((int)(normAng * 8.0f) != (int)((normAng + 0.025f) * 8.0f))
                                         || (z >= 82.5f && z <= 83.5f);
                    if (g.s.won) {
                        col = mullion ? K.d : (z > 80.5f && z < 86.5f ? K.W : K.Y);
                        lamp = mullion ? 0 : 15;
                    } else if (mullion) {
                        col = K.d;
                    } else {
                        const bool brokenGap = (southDiff > -0.70f && southDiff < -0.25f && z > 78.2f && z < 82.4f);
                        const bool sheen = !brokenGap && (fabsf(fmodf(normAng * 8.0f, 1.0f) * 8.0f - (z - 77.0f) * 0.72f) < 0.85f);
                        col = brokenGap ? K.N : (sheen ? K.Q : (shadeDot > 0.1f ? K.l : K.N));
                    }
                } else if (z >= 72.0f) {
                    // Overhanging gallery deck and iron railing band.
                    col = z > 75.0f ? K.O : (z < 73.5f ? K.l : K.F);
                    if (z > 73.5f && z <= 75.0f && ((int)(normAng * 18.0f) & 1)) continue;
                } else {
                    // Classic gentle coastal taper from plinth up to balcony.
                    const float bodyR = 1.0f - 0.14f * (z / 72.0f);
                    if (horiz > bodyR) continue;
                    const int stripe = ((int)(z / 12.0f)) & 1;
                    if (z < 5.0f) col = shadeDot > 0.0f ? K.t : K.v;
                    else if (stripe) col = shadeDot > 0.3f ? K.K : shadeDot > -0.2f ? K.R : K.r;
                    else col = shadeDot > 0.3f ? K.c : shadeDot > -0.2f ? K.X : K.V;
                    if (((int)z % 12) == 0 && z >= 12.0f) col = K.V;
                    // South arched doorway.
                    if (fabsf(southDiff) < 0.34f && z < 19.0f) {
                        if (fabsf(southDiff) > 0.27f || z > 17.0f) col = K.v;
                        else if (fabsf(southDiff) < 0.03f) col = K.d;
                        else col = K.b;
                        if (fabsf(southDiff - 0.12f) < 0.04f && z > 8.0f && z < 10.0f) col = K.y;
                    }
                    // Stacked recessed windows facing south.
                    if (fabsf(southDiff) < 0.18f && ((z > 34 && z < 44) || (z > 54 && z < 64))) {
                        if (fabsf(southDiff) > 0.13f || z < 35.5f || (z > 42.5f && z < 55.5f) || z > 62.5f) col = K.v;
                        else if (isNight) { col = K.Y; lamp = 15; }
                        else col = K.Q;
                    }
                }
                if (y < topDrawn) topDrawn = y;
                v.px[y][x] = col;
                v.light[y][x] = lightByte(lamp, lamp ? 0 : shadeLvl, fogLvl);
            }
            drawnTop = (int16_t)topDrawn;
            if (isNearest) colTopY[x] = drawnTop;
        } else if (hitKind == 7) {
            // Stone well cylinder + two solid 3D timber posts + windlass beam + red cap roof.
            const float shadeDot = cosf(hitAng + 2.2f);
            const int shadeLvl = shadeDot < -0.2f ? 2 : 0;
            const int yTop = (int)(horizon - (26.5f - eyeZ) * proj * invT);
            drawnTop = (int16_t)std::max(0, yTop);
            if (isNearest) colTopY[x] = drawnTop;
            const int cy0 = std::max(0, yTop), cy1 = std::min(LOW_H, yBot);
            const float zStep = (float)(bestT / proj);
            float z = eyeZ + (horizon - cy0) * zStep;

            // Solid east/west timber posts inside the well rim so they support the cap from every angle.
            float postT = 1e9f, postU = 0.0f;
            int postSide = 0;
            {
                float tP = 0, uP = 0; int sP = 0;
                if (hitBox2d(camX, camY, rdx, rdy, invDx, invDy,
                             wellCx - 10.0f, wellCy - 1.6f, wellCx - 6.8f, wellCy + 1.6f,
                             postT, tP, sP, uP)) {
                    postT = tP; postSide = sP; postU = uP;
                }
                if (hitBox2d(camX, camY, rdx, rdy, invDx, invDy,
                             wellCx + 6.8f, wellCy - 1.6f, wellCx + 10.0f, wellCy + 1.6f,
                             postT, tP, sP, uP)) {
                    postT = tP; postSide = sP; postU = uP;
                }
            }
            // Horizontal wooden windlass axle and coiled rope spanning between the posts.
            float beamT = 1e9f, beamU = 0.0f;
            int beamSide = 0;
            {
                float tB = 0, uB = 0; int sB = 0;
                if (hitBox2d(camX, camY, rdx, rdy, invDx, invDy,
                             wellCx - 7.0f, wellCy - 1.0f, wellCx + 7.0f, wellCy + 1.0f,
                             beamT, tB, sB, uB)) {
                    beamT = tB; beamSide = sB; beamU = uB;
                }
            }
            const bool hasPost = postT < 1e8f;
            const bool hasBeam = beamT < 1e8f;
            const float postZStep = hasPost ? (postT / proj) : 0.0f;
            const float beamZStep = hasBeam ? (beamT / proj) : 0.0f;
            float zPost = hasPost ? (eyeZ + (horizon - cy0) * postZStep) : 0.0f;
            float zBeam = hasBeam ? (eyeZ + (horizon - cy0) * beamZStep) : 0.0f;
            const int postShade = (postSide == 3 || postSide == 0) ? 2 : 0;

            for (int y = cy0; y < cy1; y++, z -= zStep, zPost -= postZStep, zBeam -= beamZStep) {
                if (z >= 21.0f) {
                    const bool seam = (((int)((hitAng + PI3D) * 6.0f)) & 1) == 0 && z >= 22.0f && z < 25.2f;
                    const uint8_t col = (z < 22.0f) ? K.r
                                      : (z >= 25.2f) ? (shadeDot > 0.05f ? K.K : K.R)
                                      : (seam ? K.r : (shadeDot > 0.1f ? K.R : K.r));
                    v.px[y][x] = col;
                    v.light[y][x] = lightByte(0, shadeLvl, fogLvl);
                } else if (z < 10.0f) {
                    const uint8_t col = (z >= 9.0f) ? K.t
                                      : (((int)z % 3 == 0 || ((int)((hitAng + PI3D) * 4) % 2)) ? K.v : K.t);
                    v.px[y][x] = col;
                    v.light[y][x] = lightByte(0, shadeLvl, fogLvl);
                } else if (hasPost && zPost >= 7.5f && zPost <= 23.0f) {
                    const bool edge = (postU < 0.45f || postU > 2.75f);
                    const uint8_t col = edge ? K.d : (postSide == 3 ? K.d : ((((int)zPost) % 5 == 0) ? K.d : K.b));
                    v.px[y][x] = col;
                    v.light[y][x] = lightByte(0, postShade, fogLvl);
                } else if (hasBeam && zBeam >= 15.0f && zBeam <= 16.9f && (beamSide == 0 || beamSide == 1)) {
                    const bool rope = (beamU >= 5.2f && beamU <= 8.8f);
                    const uint8_t col = rope ? ((((int)beamU) & 1) ? K.w : K.V) : (zBeam > 16.1f ? K.b : K.d);
                    v.px[y][x] = col;
                    v.light[y][x] = lightByte(0, 0, fogLvl);
                }
            }
        } else if (hitKind == 8) {
            // True 3D curved clinker wooden upturned rowboat hull via dense near-to-far heightfield sweep.
            const float t0 = hitU;
            const float t1 = hitW;
            constexpr int MAX_SAMP = 64;
            const int nSteps = std::max(24, std::min(MAX_SAMP - 1, (int)((t1 - t0) * 2.2f) + 4));
            const float dt = (t1 - t0) / (float)nSteps;
            const float invProj = 1.0f / proj;

            auto shadeBoat = [&](float tHit, float hz, float hh, float hu, float hv, bool isTransom, bool isSkirt, uint8_t &outCol, int &outShade) {
                if (isTransom) {
                    const int pRow = (int)(hz * 0.48f);
                    const bool seam = (fmodf(hz, 2.1f) < 0.35f) || (fabsf(hv) > 0.88f) || (hz > hh - 0.8f);
                    if (hz < 1.15f || fabsf(hv) > 0.90f || seam) outCol = K.d;
                    else outCol = ((pRow + (int)(hv * 3.0f)) & 1) ? K.b : K.c0;
                    outShade = 1;
                    return;
                }
                if (isSkirt) {
                    // Solid grounded dark oak gunwale skirt (no vertical UV stretching or rim ticks).
                    outCol = K.d;
                    outShade = (hv < 0.0f) ? 2 : 1;
                    return;
                }
                const float hdx = camX + rdx * tHit - hullCx;
                const float hdy = camY + rdy * tHit - hullCy;
                const float av = fabsf(hv);
                float tu, tv, thw;
                const float eps = 0.4f;
                const float hx = boatHullHeight3d(hdx + eps, hdy, tu, tv, thw);
                const float hx0 = boatHullHeight3d(hdx - eps, hdy, tu, tv, thw);
                const float hy = boatHullHeight3d(hdx, hdy + eps, tu, tv, thw);
                const float hy0 = boatHullHeight3d(hdx, hdy - eps, tu, tv, thw);
                const float gx = (hx >= 0.0f && hx0 >= 0.0f) ? (hx - hx0) / (2.0f * eps)
                               : (hx >= 0.0f ? (hx - hh) / eps : (hx0 >= 0.0f ? (hh - hx0) / eps : 0.0f));
                const float gy = (hy >= 0.0f && hy0 >= 0.0f) ? (hy - hy0) / (2.0f * eps)
                               : (hy >= 0.0f ? (hy - hh) / eps : (hy0 >= 0.0f ? (hh - hy0) / eps : 0.0f));
                const float invN = 1.0f / sqrtf(gx * gx + gy * gy + 1.0f);
                const float nx = -gx * invN, ny = -gy * invN, nz = invN;
                const float ndotl = nx * -0.35f + ny * 0.65f + nz * 0.67f;
                outShade = ndotl < 0.18f ? 2 : ndotl < 0.48f ? 1 : 0;

                // Stove-in hole on the south plank side revealing hollow interior and two curved ribs.
                const bool inHole = (hv > 0.0f && hu >= 0.32f && hu <= 0.56f && av >= 0.46f && av <= 0.86f);
                const float holeEdgeDist = std::min(std::min(hu - 0.32f, 0.56f - hu) * 4.4f,
                                                    std::min(av - 0.46f, 0.86f - av) * 2.5f);
                const float jag = ((int)(hash3d((int)(hu * 40.0f), (int)(av * 28.0f)) % 5) - 2) * 0.025f;
                if (inHole && holeEdgeDist + jag > 0.0f) {
                    if (holeEdgeDist + jag < 0.06f) {
                        outCol = (ndotl > 0.42f) ? K.c8 : K.c0;
                        outShade = 0;
                    } else {
                        const bool rib = (fabsf(hu - 0.39f) < 0.017f) || (fabsf(hu - 0.49f) < 0.017f);
                        outCol = rib ? ((av < 0.68f) ? K.b : K.d) : K.N;
                        outShade = rib ? 1 : 0;
                    }
                    return;
                }
                if (av < 0.105f || hu > 0.94f) {
                    // Solid oak keel spine and bow stempost prow.
                    outCol = (av < 0.045f && hu <= 0.94f) ? (ndotl > 0.58f ? K.b : K.d)
                           : (ndotl > 0.52f ? K.b : K.d);
                } else if (hz < 1.15f || av > 0.945f) {
                    outCol = K.d;
                } else if (av >= 0.74f && av <= 0.88f) {
                    // Weathered sea-slate blue sheer stripe with small chipped wood flecks.
                    const uint32_t chip = hash3d((int)(hu * 48.0f), (int)(av * 32.0f));
                    if ((chip % 17) == 0) outCol = K.c0;
                    else if (av < 0.76f || av > 0.86f) outCol = K.Q;
                    else outCol = (ndotl > 0.48f) ? K.i : K.Q;
                } else {
                    const float strakePos = (av - 0.105f) / 0.135f;
                    const int strakeIdx = (int)strakePos;
                    const float sFrac = strakePos - (float)strakeIdx;
                    const float buttOff = (strakeIdx & 1) * 0.22f;
                    const bool buttJoint = (fmodf(hu + buttOff + 1.0f, 0.36f) < 0.012f);
                    const bool overlapSeam = (sFrac < 0.14f);
                    if (overlapSeam || buttJoint) {
                        outCol = (ndotl < 0.28f) ? K.l : K.d;
                    } else if (sFrac > 0.80f && ndotl > 0.50f) {
                        outCol = (ndotl > 0.76f) ? K.c8 : K.j;
                    } else {
                        const int grain = (int)(hash3d((int)(hu * 26.0f), strakeIdx + (hv > 0.0f ? 10 : 0)) % 7);
                        if (ndotl > 0.68f) outCol = (grain < 2) ? K.j : K.c0;
                        else if (ndotl > 0.40f) outCol = (grain < 2) ? K.c0 : K.b;
                        else outCol = (grain == 0) ? K.b : K.d;
                    }
                }
            };

            int minY = LOW_H;
            int topDrawn = LOW_H;
            int botDrawn = -1;
            float nearT = 1e9f;
            bool started = false;
            float prevT = t0, prevH = 0.0f, prevU = 0.0f, prevV = 0.0f, prevY = (float)LOW_H;

            for (int si = 0; si <= nSteps; si++) {
                const float ts = t0 + dt * si;
                float bu, bv, bhw;
                const float bh = boatHullHeight3d(camX + rdx * ts - hullCx, camY + rdy * ts - hullCy, bu, bv, bhw);
                if (bh < 0.0f) continue;

                const float yCur = horizon - (bh - eyeZ) * proj / std::max(0.5f, ts);
                const float yBase = horizon + eyeZ * proj / std::max(0.5f, ts);

                if (!started) {
                    // Draw vertical front entry edge (flat west transom or grounded gunwale skirt).
                    const bool isTransom = (bu < 0.03f && rdx > 0.0f);
                    const int ya = std::max(0, (int)floorf(yCur));
                    const int yb = std::min(LOW_H - 1, (int)ceilf(yBase));
                    const int bFog = hasFog ? (ts > 290 ? 3 : ts > 180 ? 2 : ts > 95 ? 1 : 0) : 0;
                    for (int y = ya; y <= yb; y++) {
                        const float hz = std::max(0.0f, std::min(bh, eyeZ + (horizon - y) * ts * invProj));
                        uint8_t col; int sh;
                        shadeBoat(ts, hz, bh, bu, bv, isTransom, !isTransom, col, sh);
                        v.px[y][x] = col;
                        v.light[y][x] = lightByte(0, sh, bFog);
                        if (y < topDrawn) topDrawn = y;
                        if (y > botDrawn) botDrawn = y;
                    }
                    nearT = ts;
                    minY = ya;
                    started = true;
                } else if (yCur < (float)minY) {
                    const int ya = std::max(0, (int)floorf(yCur));
                    const int yb = std::min(LOW_H - 1, minY - 1);
                    const float span = std::max(1e-4f, prevY - yCur);
                    for (int y = ya; y <= yb; y++) {
                        const float alpha = std::max(0.0f, std::min(1.0f, (prevY - (float)y) / span));
                        const float tS = prevT + alpha * (ts - prevT);
                        const float hS = prevH + alpha * (bh - prevH);
                        const float uS = prevU + alpha * (bu - prevU);
                        const float vS = prevV + alpha * (bv - prevV);
                        const float hz = std::max(0.0f, std::min(hS, eyeZ + (horizon - y) * tS * invProj));
                        const int bFog = hasFog ? (tS > 290 ? 3 : tS > 180 ? 2 : tS > 95 ? 1 : 0) : 0;
                        uint8_t col; int sh;
                        shadeBoat(tS, hz, hS, uS, vS, false, false, col, sh);
                        v.px[y][x] = col;
                        v.light[y][x] = lightByte(0, sh, bFog);
                        if (y < topDrawn) topDrawn = y;
                        if (y > botDrawn) botDrawn = y;
                    }
                    minY = ya;
                }
                prevT = ts; prevH = bh; prevU = bu; prevV = bv; prevY = yCur;
            }

            if (topDrawn < LOW_H) {
                drawnTop = (int16_t)topDrawn;
                if (isNearest) {
                    zbuf[x] = nearT;
                    colTopY[x] = drawnTop;
                }
                for (int sy = botDrawn + 1; sy <= std::min(LOW_H - 1, botDrawn + 2); sy++) {
                    const uint8_t cur = v.light[sy][x];
                    const int curShade = (cur >> 4) & 3;
                    if (curShade < 2) v.light[sy][x] = (uint8_t)((cur & 0xCF) | (2 << 4));
                }
            } else {
                if (isNearest) {
                    zbuf[x] = 1e9f;
                    colOwner[x] = -1;
                }
            }
        }
        if (!isNearest && drawnTop < bestBackTop) {
            bestBackTop = drawnTop;
            bestBackT = bestT;
            bestBackKind = (int8_t)hitKind;
        }
        }
        if (bestBackKind >= 0 && bestBackTop < colTopY[x]) {
            zbufBack[x] = bestBackT;
            colTopBackY[x] = bestBackTop;
            colBackOwner[x] = bestBackKind;
        }
    }

    // ---- 3a. True 3D pitched gable house roofs (sorted back-to-front) ----
    {
        static const char ROOF[FOLK] = {'i', 'q', 'r', 'F', 'g'};
        static const char EDGE[FOLK] = {'Q', 'Z', 'd', 'l', 'D'};
        static const char SUN[FOLK] = {'I', 'J', 'K', 'O', 'P'};
        int16_t origTopY[LOW_W], origTopBackY[LOW_W];
        memcpy(origTopY, colTopY, sizeof origTopY);
        memcpy(origTopBackY, colTopBackY, sizeof origTopBackY);

        struct RoofItem { int kind; float x0, y0, dist2; };
        RoofItem roofs[FOLK + 1];
        int nRoofs = 0;
        for (int i = 0; i < FOLK; i++) {
            if (g.s.t.gone == i) continue;
            const float x0 = HOUSES[i].x * TILE, y0 = HOUSES[i].y * TILE;
            const float dx = (x0 + 32.0f) - camX, dy = (y0 + 24.0f) - camY;
            roofs[nRoofs++] = {i, x0, y0, dx * dx + dy * dy};
        }
        if (showSixth) {
            const float dx = (sx0 + 32.0f) - camX, dy = (sy0 + 24.0f) - camY;
            roofs[nRoofs++] = {5, sx0, sy0, dx * dx + dy * dy};
        }
        for (int i = 1; i < nRoofs; i++) {
            const RoofItem key = roofs[i];
            int j = i - 1;
            while (j >= 0 && roofs[j].dist2 < key.dist2) { roofs[j + 1] = roofs[j]; j--; }
            roofs[j + 1] = key;
        }

        const float eave = 2.0f, wallH = 30.0f, ridgeH = 44.0f;
        const float slope = (ridgeH - wallH) / 24.0f;
        const float invProj = 1.0f / proj;

        for (int ri = 0; ri < nRoofs; ri++) {
            const int hKind = roofs[ri].kind;
            const bool isSixth = hKind == 5;
            const int hIdx = isSixth ? 0 : hKind;
            const float x0 = roofs[ri].x0, y0 = roofs[ri].y0;
            const float yMid = y0 + 24.0f;
            const float rx0 = x0 - eave, rx1 = x0 + 64.0f + eave;
            const float ry0 = y0 - eave, ry1 = y0 + 48.0f + eave;
            const uint8_t cRoof = isSixth ? K.l : ink(ROOF[hIdx]);
            const uint8_t cEdge = isSixth ? K.N : ink(EDGE[hIdx]);
            const uint8_t cSun = isSixth ? K.l : ink(SUN[hIdx]);

            for (int x = 0; x < LOW_W; x++) {
                const float camU = 2.0f * x / (float)LOW_W - 1.0f;
                const float rdx = dirX + planeX * camU;
                const float rdy = dirY + planeY * camU;
                const float invDx = (fabsf(rdx) > 1e-6f) ? 1.0f / rdx : 1e9f;
                const float invDy = (fabsf(rdy) > 1e-6f) ? 1.0f / rdy : 1e9f;

                float tx1 = (rx0 - camX) * invDx, tx2 = (rx1 - camX) * invDx;
                if (tx1 > tx2) std::swap(tx1, tx2);
                float ty1 = (ry0 - camY) * invDy, ty2 = (ry1 - camY) * invDy;
                if (ty1 > ty2) std::swap(ty1, ty2);
                float t0 = std::max(tx1, ty1), t1 = std::min(tx2, ty2);
                if (t1 < 0.5f || t0 >= t1) continue;
                if (t0 < 0.5f) t0 = 0.5f;

                struct Seg { float ta, tb, sSign; };
                Seg segs[2];
                int nSeg = 0;
                const float tSplit = (fabsf(rdy) > 1e-6f) ? (yMid - camY) / rdy : -1.0f;
                if (tSplit > t0 + 1e-4f && tSplit < t1 - 1e-4f) {
                    const float yA = camY + 0.5f * (t0 + tSplit) * rdy;
                    const float yB = camY + 0.5f * (tSplit + t1) * rdy;
                    // Draw farther sub-segment first, nearer second.
                    segs[nSeg++] = {tSplit, t1, (yB >= yMid) ? 1.0f : -1.0f};
                    segs[nSeg++] = {t0, tSplit, (yA >= yMid) ? 1.0f : -1.0f};
                } else {
                    const float yM = camY + 0.5f * (t0 + t1) * rdy;
                    segs[nSeg++] = {t0, t1, (yM >= yMid) ? 1.0f : -1.0f};
                }

                const int wallTop = origTopY[x];
                for (int si = 0; si < nSeg; si++) {
                    const float ta = segs[si].ta, tb = segs[si].tb, sSign = segs[si].sSign;
                    const float za = ridgeH - slope * fabsf(camY + ta * rdy - yMid);
                    const float zb = ridgeH - slope * fabsf(camY + tb * rdy - yMid);
                    const float ya = horizon - (za - eyeZ) * proj / ta;
                    const float yb = horizon - (zb - eyeZ) * proj / tb;
                    const int yLo = std::max(0, (int)floorf(std::min(ya, yb)));
                    const int yHi = std::min(LOW_H - 1, (int)ceilf(std::max(ya, yb)));
                    const float num = ridgeH - eyeZ - sSign * slope * (camY - yMid);
                    const float baseDen = sSign * slope * rdy;
                    const int shadeLvl = sSign < 0.0f ? 1 : 0;

                    for (int y = yLo; y <= yHi; y++) {
                        const float denom = (horizon - y) * invProj + baseDen;
                        if (fabsf(denom) < 1e-6f) continue;
                        const float t = num / denom;
                        if (t < ta - 0.1f || t > tb + 0.1f) continue;
                        if (t > zbuf[x] && y >= wallTop) continue;
                        if (colBackOwner[x] != hKind && t > zbufBack[x] && y >= origTopBackY[x]) continue;

                        const float px = camX + t * rdx;
                        const float py = camY + t * rdy;
                        const float u = px - x0;
                        const float vDist = fabsf(py - yMid);
                        uint8_t col = cRoof;
                        if (vDist < 1.5f) {
                            col = isSixth ? K.N : cEdge;
                        } else if (vDist > 24.5f || u < -0.6f || u > 64.6f) {
                            col = isSixth ? K.N : K.d;
                        } else {
                            const int row = (int)(vDist * 0.25f);
                            const int along = (int)(u + ((row & 1) ? 3.0f : 0.0f));
                            const bool seam = (fmodf(vDist, 4.0f) < 0.65f) || ((along >= 0 ? along : -along) % 6 == 0);
                            if (seam) col = cEdge;
                            else if (!isSixth) {
                                const float lit = 0.66f - u / 180.0f + (sSign > 0.0f ? 0.06f : -0.10f)
                                                  + ((int)(hash3d((along >= 0 ? along / 6 : -along / 6) + hIdx * 20, row) % 10) - 5) / 26.0f;
                                col = lit > 0.68f ? cSun : cRoof;
                            }
                            if (!isSixth && hIdx == OTTO && sSign > 0.0f && u >= 6.0f && u < 18.0f && vDist >= 4.0f && vDist < 16.0f) {
                                const float gx = u - 12.0f, gz = vDist - 10.0f;
                                if (gx * gx + gz * gz < 18.0f) col = (gx * gx + gz * gz < 4.0f) ? K.d : K.y;
                            }
                        }
                        const int fogLvl = hasFog ? (t > 290 ? 3 : t > 180 ? 2 : t > 95 ? 1 : 0) : 0;
                        v.px[y][x] = col;
                        v.light[y][x] = lightByte(0, shadeLvl, fogLvl);
                        if (colOwner[x] == hKind || colOwner[x] < 0 || t < zbuf[x]) {
                            if (y < colTopY[x]) colTopY[x] = (int16_t)y;
                        }
                    }
                }
            }
        }
    }

    // ---- 3b. Vanished-house 3D stone foundation perimeter (low rim, never occludes taller billboards behind) ----
    if (g.s.t.gone >= 0 && g.s.t.gone < FOLK) {
        const int gi = g.s.t.gone;
        const float gx0 = HOUSES[gi].x * TILE, gy0 = HOUSES[gi].y * TILE;
        const float gx1 = gx0 + 64.0f, gy1 = gy0 + 48.0f;
        // 4 outer stone plinth walls + south doorstep gap at u in [16, 30] with real 3D flat threshold step.
        const struct { float x0, y0, x1, y1; } WALLS_F[6] = {
            {gx0, gy0, gx1, gy0 + 4.5f},
            {gx0, gy1 - 4.5f, gx0 + 16.0f, gy1},
            {gx0 + 30.0f, gy1 - 4.5f, gx1, gy1},
            {gx0, gy0 + 4.5f, gx0 + 4.5f, gy1 - 4.5f},
            {gx1 - 4.5f, gy0 + 4.5f, gx1, gy1 - 4.5f},
            {gx0 + 16.0f, gy1 - 3.6f, gx0 + 30.0f, gy1},
        };
        for (int x = 0; x < LOW_W; x++) {
            const float camU = 2.0f * x / (float)LOW_W - 1.0f;
            const float rdx = dirX + planeX * camU;
            const float rdy = dirY + planeY * camU;
            const float invDx = (fabsf(rdx) > 1e-6f) ? 1.0f / rdx : 1e9f;
            const float invDy = (fabsf(rdy) > 1e-6f) ? 1.0f / rdy : 1e9f;
            float bestF = zbuf[x];
            int fSide = -1;
            float fU = 0.0f;
            int fWall = -1;
            for (int wi = 0; wi < 6; wi++) {
                float tH = 0, uH = 0;
                int sH = 0;
                if (hitBox2d(camX, camY, rdx, rdy, invDx, invDy,
                             WALLS_F[wi].x0, WALLS_F[wi].y0, WALLS_F[wi].x1, WALLS_F[wi].y1,
                             bestF, tH, sH, uH)) {
                    bestF = tH; fSide = sH; fU = uH; fWall = wi;
                }
            }
            if (fWall < 0) continue;
            // Crumbled stone height profile (flat low threshold step for wi == 5).
            const int bucket = ((int)fU + fWall * 11) / 5;
            const float rimH = (fWall == 5) ? 0.85f : (2.6f + (float)(hash3d(bucket, gi + 31) % 3) * 0.95f);
            const float invF = 1.0f / bestF;
            const int yBotF = std::min(LOW_H, (int)(horizon + eyeZ * proj * invF));
            const int yTopF = std::max(0, (int)(horizon - (rimH - eyeZ) * proj * invF));
            const int fogLvl = hasFog ? (bestF > 290 ? 3 : bestF > 180 ? 2 : bestF > 95 ? 1 : 0) : 0;
            const int shadeLvl = (fSide == 3) ? 2 : (fSide == 0 ? 1 : 0);
            const float zStep = bestF / proj;
            float z = eyeZ + (horizon - yTopF) * zStep;
            for (int y = yTopF; y < yBotF; y++, z -= zStep) {
                uint8_t col;
                if (fWall == 5) {
                    col = (z > 0.45f) ? K.t : K.v;
                } else {
                    const bool cap = (z > rimH - 0.9f);
                    const bool mortar = ((int)z == 2) || (((int)fU + ((int)z / 2) * 3) % 6 == 0);
                    if (cap) col = (hash3d((int)fU / 3, fWall) % 4 == 0) ? K.D : K.t;
                    else if (mortar) col = K.v;
                    else col = (hash3d((int)fU / 6 + fWall, (int)z) % 3) ? K.t : K.O;
                }
                v.px[y][x] = col;
                v.light[y][x] = lightByte(0, shadeLvl, fogLvl);
            }
        }
    }

    // ---- 4. Collect & depth-sort billboard sprites (fixed stack array) ----
    static const int MAX_BILLS = 290;
    Bill3d bills[MAX_BILLS];
    int nb = 0;

    const auto pushBill = [&](float wx, float wy, float zBase, float wW, float hW, int kind, int extra = 0, int extra2 = 0) {
        if (nb >= MAX_BILLS) return;
        const float dx = wx - camX, dy = wy - camY;
        const float fwd = dx * dirX + dy * dirY;
        if (fwd < 5.0f || fwd > 430.0f) return;
        const float side = -dx * dirY + dy * dirX;
        const float sx = LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f);
        if (sx < -120.0f || sx > LOW_W + 120.0f) return;
        bills[nb++] = {wx, wy, zBase, wW, hW, fwd, sx, kind, extra, extra2};
    };

    // Visible world tiles (trees, rocks, lamps).
    const int ty0 = std::max(0, (int)(camY / TILE) - 24);
    const int ty1 = std::min(MAP_H - 1, (int)(camY / TILE) + 24);
    const int tx0 = std::max(0, (int)(camX / TILE) - 24);
    const int tx1 = std::min(MAP_W - 1, (int)(camX / TILE) + 24);
    for (int ty = ty0; ty <= ty1; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            const uint8_t gt = g.world.ground[ty][tx];
            if (gt == TREETILE) {
            const bool big = (tx == BIG_TREE.x && ty == BIG_TREE.y);
            if (big) {
                pushBill(tx * TILE + 8.0f, ty * TILE + 8.0f, 0.0f, (float)v.bigTree.w, (float)v.bigTree.h,
                         B3_BIGTREE, 0, tx * 3 + ty);
            } else {
                const int ti = (int)(hash3d(tx * TILE, ty) % 8);
                pushBill(tx * TILE + 8.0f, ty * TILE + 8.0f, 0.0f, (float)v.trees[ti].w, (float)v.trees[ti].h,
                         B3_TREE, ti, tx * 3 + ty);
            }
            } else if (gt == ROCKTILE) {
                pushBill(tx * TILE + 8.0f, ty * TILE + 8.0f, 0.0f, 14.0f, 11.0f, B3_ROCK);
            } else if (gt == LAMPTILE) {
                const bool on = lampsOn && !(g.dead() && hour > 0.1 + (hash3d(tx * TILE, ty) % 70) / 100.0);
                pushBill(tx * TILE + 8.0f, ty * TILE + 8.0f, 0.0f, 10.0f, 22.0f, B3_LAMP, on ? 1 : 0);
            }
        }
    }

    // Stall, anvil, boat, Otto's shortwave crystal radio, and daily tide-washed bottle.
    pushBill((WORK[BEA].x + 1) * TILE + 8.0f, (WORK[BEA].y - 1) * TILE + 8.0f, 0.0f, 16.0f, 14.0f, B3_STALL);
    pushBill((WORK[OTTO].x + 1) * TILE + 8.0f, (WORK[OTTO].y - 1) * TILE + 8.0f, 0.0f, 12.0f, 8.0f, B3_ANVIL);
    pushBill(55 * TILE + 18.0f, 25 * TILE + 18.0f, sinf(g.time * 1.3f) * 1.2f, 28.0f, 12.0f, B3_BOAT);
    pushBill(RADIO_SPOT.x * TILE + 8.0f, RADIO_SPOT.y * TILE + 8.0f, 0.0f, 10.5f, 18.5f, B3_RADIO);
    if (secretsBottleVisible(g.secrets, g.s.days)) {
        const float bBob = (sinf(g.time * 2.1f + g.s.days * 0.7f) > 0.55f) ? 0.5f : 0.0f;
        pushBill(g.secrets.bottleSpot.x * TILE + 8.0f, g.secrets.bottleSpot.y * TILE + 8.0f, bBob, 9.0f, 6.0f, B3_BOTTLE);
    }
    // Depth-sorted cottage chimneys and rising smoke plumes (occluded cleanly by closer lamps/trees/walls).
    for (int hi = 0; hi < FOLK; hi++) {
        if (g.s.t.gone == hi) continue;
        pushBill(HOUSES[hi].x * TILE + 51.0f, HOUSES[hi].y * TILE + 24.0f, 41.0f, 6.0f, 8.5f, B3_CHIMNEY, hi);
    }

    // Collectible finds (shells, cog, cracker).
    for (int i = 0; i < FINDS; i++) {
        if ((g.s.found & (1 << i)) || (g.kiko.mode == 2 && g.kiko.target == i)) continue;
        pushBill(g.finds[i].x * TILE + 8.0f, g.finds[i].y * TILE + 8.0f, i == CRACKER ? 26.0f : 0.0f, 8.0f, 8.0f, B3_FIND, i);
    }

    // Glowing torn pages after midnight.
    if (g.late()) {
        for (int i = 0; i < PAGES; i++) {
            if (g.s.seen & (1 << i)) continue;
            pushBill(LOG[i].at.x * TILE + 8.0f, LOG[i].at.y * TILE + 8.0f, 0.5f, 8.0f, 9.0f, B3_PAGE, i);
        }
    }

    // Villagers.
    for (int i = 0; i < FOLK; i++) {
        if (g.inside(i)) continue;
        const Actor &a = g.folk[i];
        // Pick sprite facing relative to camera view direction.
        const float relAng = wrapPi3d(Game::faceYaw(a.face) - g.yaw);
        int sf = 0; // 0=front, 1=back, 2=left, 3=right
        if (fabsf(relAng) > 2.2f) sf = 0;
        else if (fabsf(relAng) < 0.9f) sf = 1;
        else sf = relAng > 0 ? 3 : 2;
        pushBill(a.x, a.y, 0.0f, 12.0f, 19.0f, B3_FOLK, i, sf | ((a.moving ? 1 : 0) << 4));
    }

    // Midnight impostor.
    if (g.dead() && g.otherWho >= 0) {
        pushBill(g.other.x, g.other.y, 0.0f, 12.0f, 19.0f, B3_FOLK, g.otherWho, 1);
    }

    // Persistent previous-run Echo Ghost gazing north at the lighthouse.
    if (g.echoOn) {
        pushBill(Game::centre(ECHO_SPOT.x), Game::centre(ECHO_SPOT.y), 0.0f, 13.0f, 19.5f, B3_ECHO, 0, 0);
    }

    // Far-off evening silhouette sign.
    if (!g.dead() && g.sign.on) {
        pushBill(g.sign.x, g.sign.y, 0.0f, 18.0f, 46.0f, B3_TALL, 0, 0);
    }

    // The 9-foot-tall Entity in the fog!
    if (g.dead() && g.thing.on) {
        const bool flicker = g.stare < g.nerve() - 0.5f || ((int)(g.time * 16) % 3) != 0;
        if (flicker) pushBill(g.thing.x, g.thing.y, 0.0f, 20.0f, 48.0f, B3_TALL, 1, fmodf(g.time, 5.3f) > 0.15f ? 1 : 0);
    }

    // Kiko fluttering near you, fetching, or perched singing a decoy.
    // Wire g.director.kikoRuffle: wing-alert jitter/bob when the Entity flanks unseen.
    const bool kikoSinging = g.decoyActive || g.whistling.beat >= 0;
    const float kRuf = g.director.kikoRuffle;
    {
        float kx = g.kiko.x, ky = g.kiko.y;
        if (kRuf > 0.01f) {
            const float jit = cosf(g.time * 47.0f) * 1.9f * kRuf;
            kx += -dirY * jit;
            ky += dirX * jit;
        }
        const float kdx = kx - camX, kdy = ky - camY;
        const float minFwd = kikoSinging ? 8.0f : 20.0f;
        if (kdx * dirX + kdy * dirY > minFwd) {
            float kz = g.decoyActive
                ? (14.5f + sinf(g.time * 6.0f) * 1.1f)
                : (17.0f + sinf(g.time * 4.0f) * 1.5f);
            int kFlap = (int)g.kiko.flap % 2;
            float kw = kikoSinging ? 9.5f : 8.0f;
            float kh = kikoSinging ? 8.5f : 7.2f;
            if (kRuf > 0.01f) {
                kz += sinf(g.time * 34.0f) * 2.4f * kRuf + 1.6f * kRuf;
                kFlap = ((int)(g.time * 22.0f)) & 1;
                kw *= (1.0f + 0.14f * kRuf);
                kh *= (1.0f + 0.12f * kRuf);
            }
            pushBill(kx, ky, kz, kw, kh, B3_KIKO, kFlap, g.kiko.left ? 1 : 0);
        }
    }

    // Watchers standing in the sea when the lighthouse beam passes (g.s.won).
    if (g.s.won && isNight) {
        for (int i = 0; i < 20; i++) {
            const float a = i * 0.31416f + (hash3d(i, 5) % 10) / 60.0f;
            float r = 6.0f;
            while (r < 38.0f) {
                const int px_ = (int)((31 + cosf(a) * r * 1.4f) * TILE);
                const int py_ = (int)((24 + sinf(a) * r) * TILE);
                if (px_ < 8 || py_ < 8 || px_ >= View::LAND_W - 8 || py_ >= View::LAND_H - 8 || v.sea[py_][px_] > 22) break;
                r += 0.5f;
            }
            const float wx = (31 + cosf(a) * r * 1.4f) * TILE;
            const float wy = (24 + sinf(a) * r) * TILE;
            // Visible when the beam sweeps past (or during ending reveal).
            const float beamAng = g.time * 0.9f;
            const float diff1 = fabsf(wrapPi3d(a - beamAng));
            const float diff2 = fabsf(wrapPi3d(a - beamAng - PI3D));
            if ((g.screen == ENDING && g.page >= 4) || diff1 < 0.32f || diff2 < 0.32f) {
                pushBill(wx, wy, -6.0f, 18.0f, 44.0f, B3_WATCHER);
            }
        }
    }

    // Sort back-to-front by depth.
    std::sort(bills, bills + nb, [](const Bill3d &a, const Bill3d &b) { return a.depth > b.depth; });

    // Identify the nearest lit streetlamp for Director lampFlicker stutter.
    int nearLitLampBi = -1;
    const float lampFlic = g.director.lampFlicker;
    if (lampFlic > 0.01f) {
        for (int bi = nb - 1; bi >= 0; bi--) {
            if (bills[bi].kind == B3_LAMP && bills[bi].extra != 0) {
                nearLitLampBi = bi;
                break;
            }
        }
    }

    SilBuf3d &sil = silBuf3d();
    sil.begin();

    for (int bi = 0; bi < nb; bi++) {
        const Bill3d &sp = bills[bi];
        const int fogLvl = hasFog ? (sp.depth > 290 ? 3 : sp.depth > 180 ? 2 : sp.depth > 95 ? 1 : 0) : 0;
        const int shadeLvl = (!hasFog && sp.depth > 280) ? 1 : 0;

        switch (sp.kind) {
        case B3_TREE: {
            const typename V::Leaves &tr = v.trees[sp.extra & 7];
            const float sway = sinf(g.time * (1.2f + v.air.wind * 2.0f) + sp.extra2 * 0.4f) * 0.04f;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, 0, shadeLvl, [&](float u, float tv, uint8_t &col, int &) {
                const float su = u + sway * (1.0f - tv);
                const int iu = (int)(su * tr.w), iv = (int)(tv * tr.h);
                if (iu < 0 || iu >= tr.w || iv < 0 || iv >= tr.h) return false;
                col = tr.px[iv * tr.w + iu];
                return col != 0;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        }
        case B3_BIGTREE: {
            const typename V::Leaves &tr = v.bigTree;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, 0, shadeLvl, [&](float u, float tv, uint8_t &col, int &) {
                const int iu = (int)(u * tr.w), iv = (int)(tv * tr.h);
                if (iu < 0 || iu >= tr.w || iv < 0 || iv >= tr.h) return false;
                col = tr.px[iv * tr.w + iu];
                return col != 0;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        }
        case B3_ROCK:
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, 0, shadeLvl, [&](float u, float tv, uint8_t &col, int &) {
                const int iv = std::min(13, (int)(tv * 14)), iu = std::min(15, (int)(u * 16));
                const char ch = ROCK[iv][iu];
                if (ch == '.') return false;
                col = ink(ch); return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        case B3_LAMP: {
            const bool on = sp.extra != 0;
            const bool flickering = on && (bi == nearLitLampBi) && (lampFlic > 0.01f);
            float fGain = 1.0f;
            bool fDrop = false;
            if (flickering) {
                const float fWave = sinf(g.time * 43.0f) * sinf(g.time * 19.7f + 1.3f);
                fDrop = (fWave < -0.18f + lampFlic * 0.25f) && (lampFlic > 0.08f);
                fGain = fDrop ? std::max(0.10f, 1.0f - lampFlic * 0.88f)
                              : std::max(0.28f, 1.0f - lampFlic * 0.32f + 0.12f * sinf(g.time * 61.0f));
            }
            const int bulbLamp = on ? (flickering ? std::max(1, (int)(15.0f * fGain)) : 15) : 0;
            const int ambLamp = on ? (flickering ? std::max(1, (int)(14.0f * fGain)) : 14) : 0;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, ambLamp, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                const int iv = std::min(13, (int)(tv * 14)), iu = std::min(7, (int)(u * 8));
                const char ch = LAMPPOST[iv][iu];
                if (ch == '.') return false;
                if (ch == 'Y') {
                    col = !on ? K.s : (fDrop ? (fGain < 0.28f ? K.s : K.y) : K.Y);
                    lmp = bulbLamp;
                } else {
                    col = ink(ch);
                    lmp = 0;
                }
                return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            if (on) {
                const int gx = (int)sp.sx;
                const int gy = (int)(horizon + (eyeZ - 18.0f) * proj / sp.depth);
                const float rScale = flickering ? (0.50f + 0.50f * fGain) : 1.0f;
                const float lScale = flickering ? fGain : 1.0f;
                const int rad = std::min(46, std::max(4, (int)(1100.0f / sp.depth * rScale)));
                for (int y = std::max(0, gy - rad); y < std::min(LOW_H, gy + rad); y++)
                    for (int x = std::max(0, gx - rad); x < std::min(LOW_W, gx + rad); x++) {
                        if (sp.depth >= zbuf[x] + 10.0f) continue;
                        const float d = (float)((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (float)(rad * rad);
                        if (d < 1.0f) setLamp3d(v.light[y][x], (int)((1.0f - d) * 14.0f * lScale));
                    }
            }
            break;
        }
        case B3_STALL:
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, 0, shadeLvl, [&](float u, float tv, uint8_t &col, int &) {
                const int iv = std::min(7, (int)(tv * 8)), iu = std::min(13, (int)(u * 14));
                const char ch = STALL[iv][iu];
                if (ch == '.') return false;
                col = ink(ch); return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        case B3_ANVIL:
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, 0, shadeLvl, [&](float u, float tv, uint8_t &col, int &) {
                const int iv = std::min(6, (int)(tv * 7)), iu = std::min(11, (int)(u * 12));
                const char ch = ANVIL[iv][iu];
                if (ch == '.') return false;
                col = ink(ch); return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        case B3_BOAT:
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, 0, shadeLvl, [&](float u, float tv, uint8_t &col, int &) {
                const int iv = std::min(8, (int)(tv * 9)), iu = std::min(23, (int)(u * 24));
                const char ch = BOAT[iv][iu];
                if (ch == '.') return false;
                col = ink(ch); return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        case B3_RADIO: {
            // Otto's 5-band shortwave crystal radio: crate stand, wood case, dark bezel, glowing green/amber dial, thin whip antenna.
            static const char *const RADIO_SPR[20] = {
                ".........a..",
                ".........O..",
                ".........O..",
                ".........O..",
                ".........O..",
                ".........O..",
                ".........O..",
                "..bbbbbbbbb.",
                ".bdddddddddb",
                ".bdnndndnndb",
                ".bddnGGGnndb",
                ".bdnnYYYnndb",
                ".bdddddydddb",
                ".bbbbbbbbbb.",
                "..dddddddd..",
                "..dbddddbd..",
                "..dbddddbd..",
                "..dbddddbd..",
                "..dbddddbd..",
                "..dddddddd..",
            };
            const bool pulse = ((int)(g.time * 3.0f) & 1) == 0;
            const bool glowNow = isNight || hour >= 18.0 || g.secrets.tuneGlow > 0.1f;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, glowNow ? 10 : 0, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                const int iv = std::min(19, (int)(tv * 20));
                const int iu = std::min(11, (int)(u * 12));
                const char ch = RADIO_SPR[iv][iu];
                if (ch == '.') return false;
                if (ch == 'a') { col = pulse ? K.B : K.c; lmp = 15; return true; }
                if (ch == 'G') { col = pulse ? K.g : K.Y; lmp = 15; return true; }
                if (ch == 'Y') { col = pulse ? K.Y : K.g; lmp = 15; return true; }
                if (ch == 'y') { col = K.y; lmp = glowNow ? 8 : 0; return true; }
                col = inkFast3d(ch);
                if (glowNow) lmp = std::max(lmp, 8);
                return true;
            }, fov, proj, &sil, false, colTopY, zbufBack, colTopBackY);
            if (glowNow) {
                const int gx = (int)sp.sx;
                const int gy = (int)(horizon + (eyeZ - 9.0f) * proj / sp.depth);
                const int rad = std::min(34, std::max(10, (int)(780.0f / sp.depth)));
                for (int y = std::max(0, gy - rad); y < std::min(LOW_H, gy + rad); y++)
                    for (int x = std::max(0, gx - rad); x < std::min(LOW_W, gx + rad); x++) {
                        if (sp.depth >= zbuf[x] + 10.0f) continue;
                        const float d = (float)((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (float)(rad * rad);
                        if (d < 1.0f) setLamp3d(v.light[y][x], (int)((1.0f - d) * 11.0f));
                    }
            }
            break;
        }
        case B3_BOTTLE: {
            // Daily tide-washed green-glass message bottle with parchment roll & animated sea-glass glint.
            static const char *const BOTTLE_SPR[7] = {
                "..DDDD.....",
                ".DggggD....",
                ".DgcccgDssb",
                ".DggcggDssb",
                ".DgggggD...",
                "..DDDDD....",
                "...........",
            };
            const float gPhase = fmodf(g.time * 1.4f + g.s.days * 0.7f, 2.4f);
            const bool glintNow = gPhase < 0.55f;
            const bool glintPeak = gPhase < 0.25f;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, glintNow ? 12 : 4, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                const int iv = std::min(6, (int)(tv * 7));
                const int iu = std::min(10, (int)(u * 11));
                const char ch = BOTTLE_SPR[iv][iu];
                if (glintNow && iv == 1 && iu == 2) { col = K.W; lmp = 15; return true; }
                if (glintPeak && ((iv == 1 && (iu == 1 || iu == 3)) || ((iv == 0 || iv == 2) && iu == 2))) {
                    col = K.M; lmp = 15; return true;
                }
                if (ch == '.') return false;
                if (ch == 'c') { col = K.c; lmp = glintNow ? 12 : 6; return true; }
                col = inkFast3d(ch);
                if (ch == 'g' && glintNow) lmp = 13;
                return true;
            }, fov, proj, &sil, false, colTopY, zbufBack, colTopBackY);
            if (glintNow) {
                const int gx = (int)sp.sx;
                const int gy = (int)(horizon + (eyeZ - 3.5f) * proj / sp.depth);
                const int rad = std::min(28, std::max(8, (int)(540.0f / sp.depth)));
                for (int y = std::max(0, gy - rad); y < std::min(LOW_H, gy + rad); y++)
                    for (int x = std::max(0, gx - rad); x < std::min(LOW_W, gx + rad); x++) {
                        if (sp.depth >= zbuf[x] + 8.0f) continue;
                        const float d = (float)((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (float)(rad * rad);
                        if (d < 1.0f) setLamp3d(v.light[y][x], (int)((1.0f - d) * 10.0f));
                    }
            }
            break;
        }
        case B3_FIND:
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, sp.extra == CRACKER ? 10 : 0, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                if (sp.extra == COG) {
                    const float dx = u - 0.5f, dy = tv - 0.5f;
                    const float r = dx * dx + dy * dy;
                    if (r > 0.22f || r < 0.04f) return false;
                    col = K.y; lmp = 8; return true;
                }
                const char *const *spr = sp.extra == CRACKER ? BISCUIT : SHELL;
                const int h = sp.extra == CRACKER ? 10 : 5, w = sp.extra == CRACKER ? 10 : 6;
                const char ch = spr[std::min(h - 1, (int)(tv * h))][std::min(w - 1, (int)(u * w))];
                if (ch == '.') return false;
                col = ink(ch); lmp = sp.extra == CRACKER ? 12 : 4; return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        case B3_PAGE:
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, 0, 14, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                lmp = 15;
                if (tv > 0.22f && tv < 0.3f && u > 0.15f && u < 0.85f) col = K.s;
                else if (tv > 0.45f && tv < 0.53f && u > 0.15f && u < 0.72f) col = K.s;
                else col = K.c;
                return true;
            }, fov, proj, NULL, false, colTopY, zbufBack, colTopBackY);
            break;
        case B3_FOLK: {
            const int who = sp.extra;
            const Look &lk = LOOKS[who];
            const int sf = sp.extra2 & 3;
            const bool moving = (sp.extra2 >> 4) != 0;
            const int step = moving ? ((int)g.folk[who].walk % 4) : 0;
            const char *const *body = sf == 1 ? BACK : sf >= 2 ? SIDE_VIEW : FRONT;
            const char *const *legs = moving ? (sf >= 2 ? SIDE_LEGS[step] : FRONT_LEGS[step]) : body + 14;
            const bool mirror = (sf == 3);
            const bool hasLantern = g.dead() && g.s.t.brave == who;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, fogLvl, hasLantern ? 12 : 0, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                const int iy = std::min(18, (int)(tv * 19));
                int ix = std::min(11, (int)(u * 12));
                if (mirror) ix = 11 - ix;
                char ch = '.';
                if (iy < lk.rows) ch = lk.hat[iy][ix];
                if (ch == '.' && iy >= 2 && iy < 16) ch = body[iy - 2][ix];
                if (ch == '.' && iy >= 16) ch = legs[iy - 16][ix];
                if (ch == '.') return false;
                if (ch == 'h') ch = lk.hair;
                else if (ch == 'x') ch = lk.shirt;
                else if (ch == 'z') ch = lk.legs;
                else if (ch == 'k') ch = lk.skin;
                if (ix > 9) ch = darker3d(ch);
                col = ink(ch);
                if (hasLantern) lmp = 12;
                return true;
            }, fov, proj, &sil, false, colTopY, zbufBack, colTopBackY);
            if (hasLantern) {
                const int gx = (int)sp.sx;
                const int gy = (int)(horizon + (eyeZ - 10.0f) * proj / sp.depth);
                const int rad = std::min(56, (int)(1600.0f / sp.depth));
                for (int y = std::max(0, gy - rad); y < std::min(LOW_H, gy + rad); y++)
                    for (int x = std::max(0, gx - rad); x < std::min(LOW_W, gx + rad); x++) {
                        if (sp.depth >= zbuf[x] + 10.0f) continue;
                        const float d = (float)((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (float)(rad * rad);
                        if (d < 1.0f) setLamp3d(v.light[y][x], (int)((1.0f - d) * 14.0f * bravePulse));
                    }
            }
            // Floating name tag above villager when within talk range!
            if (g.screen == PLAY && g.nearest() == who && sp.depth < 72.0f
                && !(g.drama.active && g.drama.frozen && (who == g.drama.a || who == g.drama.b))) {
                const std::string name = g.called(who);
                const int nw = (int)name.size() * 6 + 6;
                const int nx = (int)sp.sx - nw / 2;
                const int ny = std::max(24, (int)(horizon + (eyeZ - 23.0f) * proj / sp.depth) - 14);
                v.panel(nx, ny, nw, 13);
                v.text(name, nx + 3, ny + 3, 'C');
            }
            break;
        }
        case B3_TALL:
        case B3_WATCHER: {
            const bool isEntity = (sp.kind == B3_TALL);
            const bool eyes = (sp.extra2 != 0);
            const float lean = sinf(g.time * 0.7f + sp.x * 0.05f) * 0.06f;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, isEntity ? 0 : fogLvl, 0, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                // Elongated 9-foot-tall silhouette: cocked head, thin torso, arms reaching the ground, fingers!
                const float x = (u - 0.5f) * 2.0f; // -1..1
                const float y = tv;                // 0=top..1=bottom
                if (y < 0.22f) {
                    const float hx = x - lean - 0.08f + y * 0.35f;
                    const float hy_ = (y - 0.11f) / 0.11f;
                    if (hx * hx * 4.2f + hy_ * hy_ > 1.0f) return false;
                    // Piercing white eyes!
                    if (eyes && ((fabsf(hx + 0.14f) < 0.09f && fabsf(hy_ + 0.05f) < 0.14f) ||
                                 (fabsf(hx - 0.16f) < 0.09f && fabsf(hy_ + 0.12f) < 0.14f))) {
                        col = K.W; lmp = 15; return true;
                    }
                    col = K.N; return true;
                }
                if (y < 0.29f) {
                    if (fabsf(x - lean * 0.5f) < 0.13f) { col = K.N; return true; }
                    return false;
                }
                // Torso.
                if (y < 0.65f && fabsf(x) < (y < 0.38f ? 0.52f : 0.30f)) { col = K.N; return true; }
                // Legs.
                if (y >= 0.62f && (fabsf(x + 0.18f) < 0.11f || fabsf(x - 0.18f) < 0.11f)) { col = K.N; return true; }
                // Long swaying arms reaching nearly to the ground + dangling fingers.
                const float armX = 0.55f + sinf(y * 3.0f) * 0.07f;
                if (y >= 0.30f && y < 0.90f && fabsf(fabsf(x) - armX) < 0.10f) { col = K.N; return true; }
                if (y >= 0.89f && y < 0.99f && (fabsf(fabsf(x) - 0.45f) < 0.04f || fabsf(fabsf(x) - 0.58f) < 0.04f || fabsf(fabsf(x) - 0.70f) < 0.04f)) {
                    col = K.N; return true;
                }
                return false;
            }, fov, proj, &sil, isEntity, colTopY, zbufBack, colTopBackY);
            break;
        }
        case B3_KIKO: {
            const int flap = sp.extra & 1;
            const bool mirror = sp.extra2 != 0;
            const int kBaseLamp = kikoSinging ? 12 : (kRuf > 0.01f ? (int)(8.0f * kRuf) : 0);
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, kikoSinging ? 0 : fogLvl, kBaseLamp, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                const int iy = std::min(8, (int)(tv * 9));
                int ix = std::min(9, (int)(u * 10));
                if (mirror) ix = 9 - ix;
                const char ch = KIWI[flap][iy][ix];
                if (ch == '.') return false;
                col = ink(ch);
                if (kikoSinging) lmp = 12;
                else if (kRuf > 0.01f) lmp = std::max(lmp, (int)(8.0f * kRuf));
                return true;
            }, fov, proj, &sil, kRuf > 0.25f, colTopY, zbufBack, colTopBackY);
            if (kikoSinging) {
                const int gx = (int)sp.sx;
                const int gy = (int)(horizon + (eyeZ - (sp.zBase + 4.0f)) * proj / sp.depth);
                const int rad = std::min(42, std::max(10, (int)(920.0f / sp.depth)));
                for (int y = std::max(0, gy - rad); y < std::min(LOW_H, gy + rad); y++)
                    for (int x = std::max(0, gx - rad); x < std::min(LOW_W, gx + rad); x++) {
                        if (sp.depth >= zbuf[x] + 10.0f) continue;
                        const float d = (float)((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (float)(rad * rad);
                        if (d < 1.0f) setLamp3d(v.light[y][x], (int)((1.0f - d) * 13.0f));
                    }
            }
            break;
        }
        case B3_ECHO: {
            const Look &lk = LOOKS[FOLK];
            const int phase = (int)(g.time * 3.0f) & 1;
            const float sway = sinf(g.time * 2.1f) * 0.035f;
            const float invD = 1.0f / sp.depth;
            const int sw = std::max(1, (int)(sp.wWorld * (LOW_W * 0.5f / fov) * invD));
            const int sh = std::max(1, (int)(sp.hWorld * proj * invD));
            const int x0 = (int)sp.sx - sw / 2;
            const int y1 = (int)(horizon + (eyeZ - sp.zBase) * proj * invD);
            const int y0 = y1 - sh;
            if (sw <= 420 && sh <= 420 && x0 + sw > 0 && x0 < LOW_W && y1 > 0 && y0 < LOW_H) {
                // Cool translucent shimmer halo and subtle foot ring on the sand.
                const int gx = (int)sp.sx;
                const int gy = (int)(horizon + (eyeZ - 9.0f) * proj * invD);
                const int rad = std::min(48, std::max(12, (int)(1150.0f * invD)));
                for (int y = std::max(0, gy - rad); y < std::min(LOW_H, gy + rad); y++)
                    for (int x = std::max(0, gx - rad); x < std::min(LOW_W, gx + rad); x++) {
                        if (sp.depth >= zbuf[x] + 8.0f) continue;
                        const float d = (float)((x - gx) * (x - gx) + (y - gy) * (y - gy)) / (float)(rad * rad);
                        if (d < 1.0f) setLamp3d(v.light[y][x], (int)((1.0f - d) * 8.0f));
                    }
                if (y1 >= 0 && y1 < LOW_H) {
                    const int rw = std::max(4, sw / 2);
                    for (int dx = -rw; dx <= rw; dx++) {
                        const int px_ = gx + dx;
                        if (px_ < 0 || px_ >= LOW_W || sp.depth >= zbuf[px_] || ((px_ + phase) & 1)) continue;
                        v.px[y1][px_] = (abs(dx) < rw * 2 / 3) ? K.M : K.I;
                        setLamp3d(v.light[y1][px_], 9);
                    }
                }
                const auto sampleEcho = [&](int sx, int sy, char &outCh) -> bool {
                    const float u = (sx - x0) / (float)sw;
                    const float tv = (sy - y0) / (float)sh;
                    if (u < 0.0f || u >= 1.0f || tv < 0.0f || tv >= 1.0f) return false;
                    const float su = u + sway * (1.0f - tv);
                    const int iy = std::min(18, (int)(tv * 19));
                    const int ix = (int)(su * 12.0f);
                    if (ix < 0 || ix >= 12) return false;
                    char ch = '.';
                    if (iy < lk.rows) ch = lk.hat[iy][ix];
                    if (ch == '.' && iy >= 2 && iy < 16) ch = BACK[iy - 2][ix];
                    if (ch == '.' && iy >= 16) ch = BACK[14 + (iy - 16)][ix];
                    outCh = ch;
                    return ch != '.';
                };
                const int cx0 = std::max(0, x0), cx1 = std::min(LOW_W, x0 + sw);
                const int cy0 = std::max(0, y0), cy1 = std::min(LOW_H, y1);
                const int eFog = fogLvl > 1 ? 1 : fogLvl;
                for (int sx = cx0; sx < cx1; sx++) {
                    int yStop = cy1;
                    if (sp.depth >= zbuf[sx]) yStop = std::min(yStop, (int)colTopY[sx]);
                    if (sp.depth >= zbufBack[sx]) yStop = std::min(yStop, (int)colTopBackY[sx]);
                    if (yStop <= cy0) continue;
                    for (int sy = cy0; sy < yStop; sy++) {
                        char ch = '.';
                        if (sampleEcho(sx, sy, ch)) {
                            // Screen-space fine translucency dithering + smooth foot fade.
                            const float tv = (sy - y0) / (float)sh;
                            const int keep = tv > 0.72f ? (int)((1.0f - (tv - 0.72f) / 0.28f) * 14.0f) : 11;
                            if (ditherInt3d(sx, sy) >= keep) continue;
                            const bool alt = ((sx + sy + phase) & 1) != 0;
                            v.px[sy][sx] = alt ? K.I : (ch == 'h' ? K.a : (ch == 'x' ? K.M : (ch == 'z' ? K.Q : K.f)));
                            v.light[sy][sx] = lightByte(alt ? 13 : 10, 0, eFog);
                        } else if (((sx + sy + phase) & 1) == 0) {
                            char nb = '.';
                            if ((sx > cx0 && sampleEcho(sx - 1, sy, nb)) || (sx + 1 < cx1 && sampleEcho(sx + 1, sy, nb)) ||
                                (sy > cy0 && sampleEcho(sx, sy - 1, nb)) || (sy + 1 < cy1 && sampleEcho(sx, sy + 1, nb))) {
                                v.px[sy][sx] = K.I;
                                v.light[sy][sx] = lightByte(9, 0, eFog);
                            }
                        }
                    }
                }
            }
            // Tiny rising sea-mist wisps above the Echo Ghost.
            for (int wi = 0; wi < 4; wi++) {
                const float wph = fmodf(g.time * 0.45f + wi * 0.25f, 1.0f);
                const int wx = (int)sp.sx + (int)(sinf(g.time * 2.2f + wi * 1.8f) * (8.0f + wph * 6.0f));
                const int wy = (int)(horizon + (eyeZ - (20.5f + wph * 14.0f)) * proj / sp.depth);
                if (wx >= 1 && wx < LOW_W - 1 && wy >= 1 && wy < LOW_H - 1 && sp.depth < zbuf[wx]) {
                    v.px[wy][wx] = (wph < 0.5f) ? K.M : K.I;
                    setLamp3d(v.light[wy][wx], 10);
                }
            }
            break;
        }
        case B3_CHIMNEY: {
            const int hi = sp.extra;
            const float chx = sp.x, chy = sp.y;
            const float cfwd = sp.depth;
            if (cfwd < 8.0f || cfwd > 410.0f) break;
            const float invD = 1.0f / cfwd;
            const int stackW = std::max(2, (int)(6.0f * (LOW_W * 0.5f / fov) * invD));
            const int stY1 = (int)(horizon + (eyeZ - 41.0f) * proj * invD);
            const int stY0 = (int)(horizon + (eyeZ - 49.5f) * proj * invD);
            const int stX0 = (int)sp.sx - stackW / 2;
            for (int sx = std::max(0, stX0); sx < std::min(LOW_W, stX0 + stackW); sx++) {
                const bool blocked = (colOwner[sx] != hi && cfwd >= zbuf[sx]);
                const bool blockedBack = (colBackOwner[sx] != hi && cfwd >= zbufBack[sx]);
                for (int sy = std::max(0, stY0); sy < std::min(LOW_H, stY1); sy++) {
                    if (blocked && sy >= colTopY[sx]) continue;
                    if (blockedBack && sy >= colTopBackY[sx]) continue;
                    if (colOwner[sx] == hi && sy >= colTopY[sx]) continue;
                    const bool cap = (sy <= stY0 + 1);
                    const bool rim = (sx == stX0 || sx == stX0 + stackW - 1);
                    v.px[sy][sx] = cap ? K.v : (rim ? K.d : (((sy + sx) & 1) ? K.r : K.R));
                    v.light[sy][sx] = lightByte(0, rim ? 1 : 0, fogLvl);
                }
            }
            const float windDrift = 9.0f + v.air.wind * 26.0f;
            const uint8_t sLit = isNight ? K.m : K.c;
            const uint8_t sShd = isNight ? K.l : K.s;
            for (int k = 0; k < 6; k++) {
                const float ph = fmodf(g.time * 0.24f + k * (1.0f / 6.0f) + hi * 0.17f, 1.0f);
                const float pxw = chx + ph * windDrift + sinf(ph * 5.0f + hi + g.time * 0.9f) * (2.2f + ph * 3.0f);
                const float pyw = chy + sinf(ph * 3.7f + hi * 2.1f) * 2.0f;
                const float pzw = 50.0f + ph * 34.0f;
                const float pdx = pxw - camX, pdy = pyw - camY;
                const float pfwd = pdx * dirX + pdy * dirY;
                if (pfwd < 8.0f || pfwd > 410.0f) continue;
                const float pside = -pdx * dirY + pdy * dirX;
                const float psx = LOW_W * 0.5f + (pside / (pfwd * fov)) * (LOW_W * 0.5f);
                const float psy = horizon - (pzw - eyeZ) * proj / pfwd;
                const int rad = std::max(1, std::min(16, (int)((2.8f + ph * 5.2f) * proj / pfwd)));
                const int cx_ = (int)psx, cy_ = (int)psy;
                const int alpha = (int)((1.0f - ph * 0.88f) * 14.0f);
                if (alpha <= 0) continue;
                const int r2 = rad * rad;
                for (int sy = std::max(0, cy_ - rad); sy <= std::min(LOW_H - 1, cy_ + rad); sy++) {
                    const int dy_ = sy - cy_;
                    for (int sx = std::max(0, cx_ - rad); sx <= std::min(LOW_W - 1, cx_ + rad); sx++) {
                        if (colOwner[sx] != hi && pfwd >= zbuf[sx] && sy >= colTopY[sx]) continue;
                        if (colBackOwner[sx] != hi && pfwd >= zbufBack[sx] && sy >= colTopBackY[sx]) continue;
                        const int dx_ = sx - cx_;
                        if (dx_ * dx_ + dy_ * dy_ > r2) continue;
                        if (ditherInt3d(sx, sy) < alpha) {
                            v.px[sy][sx] = (dx_ + dy_ < 0) ? sLit : sShd;
                            v.light[sy][sx] = lightByte(0, 0, fogLvl);
                        }
                    }
                }
            }
            break;
        }
        }
    }

    // ---- 4a. Selective 1-px silhouette rim pass + ankle-high outdoor height fog ----
    sil.applyAndClear(v, zbuf, K, isNight, hasFog, false, 200.0f);
    if (hasFog || isNight) {
        const float fogH = g.dead() ? 5.6f : (hasFog ? 4.8f : 3.8f);
        const float fogDens = g.dead() ? 0.52f : (hasFog ? std::max(0.28f, std::min(0.50f, v.air.fog * 0.55f)) : 0.28f);
        applyHeightFog3d(v, zbuf, K, horizon, hy, eyeZ, proj, g.time, fogH, isNight, hasFog, false, fogDens);
    }

    // ---- 4b. Rising golden pixel musical notes when Kiko sings or decoys ----
    if (kikoSinging) {
        static const char *const NOTE_1[7] = {
            "..YY.", "..YYY", "..Y.Y", "..Y..", ".YY..", "YYY..", ".Y..."
        };
        static const char *const NOTE_2[7] = {
            "..YYYYY", "..Y...Y", "..Y...Y", "..Y...Y", ".YY..YY", "YYY.YYY", ".Y...Y."
        };
        for (int ni = 0; ni < 5; ni++) {
            const float phase = fmodf(g.time * 0.58f + ni * 0.20f, 1.0f);
            const float nwx = g.kiko.x + sinf(g.time * 2.1f + ni * 1.9f) * (3.5f + phase * 6.5f);
            const float nwy = g.kiko.y + cosf(g.time * 1.7f + ni * 2.3f) * (3.5f + phase * 5.0f);
            const float ndx = nwx - camX, ndy = nwy - camY;
            const float nfwd = ndx * dirX + ndy * dirY;
            if (nfwd < 8.0f || nfwd > 340.0f) continue;
            const float nside = -ndx * dirY + ndy * dirX;
            const float nsx = LOW_W * 0.5f + (nside / (nfwd * fov)) * (LOW_W * 0.5f);
            if (nsx < -16.0f || nsx > LOW_W + 16.0f) continue;
            const float nz = 20.5f + phase * 24.0f;
            const bool doubleNote = (ni & 1) != 0;
            const int nwW = doubleNote ? 7 : 5;
            const float wScale = 5.2f;
            const Bill3d nsp = {nwx, nwy, nz, doubleNote ? wScale * 1.3f : wScale, wScale, nfwd, nsx, B3_KIKO, 0, 0};
            const float alpha = (phase > 0.80f) ? (1.0f - phase) / 0.20f : 1.0f;
            drawSprite3d(v, zbuf, nsp, horizon, eyeZ, 0, 15, 0, [&](float u, float tv, uint8_t &col, int &lmp) {
                const int iv = std::min(6, (int)(tv * 7));
                const int iu = std::min(nwW - 1, (int)(u * nwW));
                const char ch = doubleNote ? NOTE_2[iv][iu] : NOTE_1[iv][iu];
                if (ch == '.') return false;
                if (alpha < 0.99f && dither3d((int)(nsx + iu), iv + ni) > alpha) return false;
                col = (ni % 3 == 0) ? K.B : K.Y;
                lmp = 15;
                return true;
            }, fov, proj);
        }
    }

    // ---- 5. Sweeping golden lighthouse beam in the sky (when g.s.won) ----
    if (g.s.won) {
        const float dx = towerCx - camX, dy = towerCy - camY;
        const float tFwd = dx * dirX + dy * dirY;
        if (tFwd > 15.0f) {
            const float tSide = -dx * dirY + dy * dirX;
            const float lx = LOW_W * 0.5f + (tSide / (tFwd * fov)) * (LOW_W * 0.5f);
            const float ly = horizon - (84.0f - eyeZ) * proj / tFwd;
            // Warm lantern room halo.
            const int hrad = std::min(54, std::max(18, (int)(3200.0f / tFwd)));
            for (int y = std::max(0, (int)ly - hrad); y < std::min(LOW_H, (int)ly + hrad); y++) {
                for (int x = std::max(0, (int)lx - hrad); x < std::min(LOW_W, (int)lx + hrad); x++) {
                    const float d2 = (float)((x - lx) * (x - lx) + (y - ly) * (y - ly));
                    const float hr2 = (float)(hrad * hrad);
                    if (d2 < hr2) {
                        const float fall = 1.0f - sqrtf(d2 / hr2);
                        setLamp3d(v.light[y][x], (int)(fall * (isNight ? 15.0f : 7.0f)));
                    }
                }
            }
            const float beamAng = g.time * 0.9f;
            for (int side = 0; side < 2; side++) {
                const float ba = beamAng + side * PI3D;
                const float ux = cosf(ba), uy = sinf(ba);
                const float bx = -ux * dirY + uy * dirX;
                const float bf = ux * dirX + uy * dirY;
                const float ex = bx * 320.0f;
                const float ey = -bf * 26.0f;
                const float len = hypotf(ex, ey);
                if (len < 12.0f) continue;
                const float nx = ex / len, ny = ey / len;
                const int steps = std::min(280, (int)len);
                const float vis = std::min(1.0f, fabsf(bx) * 1.4f + 0.2f);
                for (int r = 10; r < steps; r++) {
                    const float px_ = lx + nx * r, py_ = ly + ny * r;
                    const int halfW = 3 + r / 6;
                    const float fade = (1.0f - r / (float)steps) * vis;
                    const int strong = (int)(fade * (isNight ? 14.0f : 6.0f));
                    if (strong <= 0) continue;
                    for (int w = -halfW; w <= halfW; w++) {
                        const int sx = (int)(px_ - ny * w), sy = (int)(py_ + nx * w);
                        if (sx < 0 || sy < 0 || sx >= LOW_W || sy >= LOW_H) continue;
                        const float edge = 1.0f - fabsf((float)w) / (float)(halfW + 1);
                        const int fall = (int)(strong * edge);
                        if (fall > 0) setLamp3d(v.light[sy][sx], fall);
                        if (isNight && fade * edge > 0.28f && dither3d(sx, sy) < fade * edge * 0.52f) {
                            v.px[sy][sx] = K.Y;
                        }
                    }
                }
            }
        }
    }

    // ---- 5c. Pale floating whisper specks rising from the vanished house plot ----
    if (g.s.t.gone >= 0 && g.s.t.gone < FOLK) {
        const int gi = g.s.t.gone;
        const float gx0 = HOUSES[gi].x * TILE, gy0 = HOUSES[gi].y * TILE;
        for (int i = 0; i < 16; i++) {
            const float cyc = fmodf(g.time * 0.24f + i * 0.31f, 1.0f);
            const float pxw = gx0 + 10.0f + (float)(hash3d(i, gi + 17) % 44) + sinf(g.time * 1.5f + i * 2.1f) * 4.0f;
            const float pyw = gy0 + 8.0f + (float)(hash3d(i, gi + 43) % 32) + cosf(g.time * 1.1f + i * 1.7f) * 3.0f;
            const float pzw = 2.0f + cyc * 34.0f;
            const float dx = pxw - camX, dy = pyw - camY;
            const float fwd = dx * dirX + dy * dirY;
            if (fwd < 6.0f || fwd > 340.0f) continue;
            const float side = -dx * dirY + dy * dirX;
            const int sx = (int)(LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f));
            const int sy = (int)(horizon - (pzw - eyeZ) * proj / fwd);
            if (sx < 1 || sx >= LOW_W - 1 || sy < 1 || sy >= LOW_H - 1) continue;
            if (fwd >= zbuf[sx] && sy >= colTopY[sx]) continue;
            if (cyc < 0.88f && ditherInt3d(sx, sy) < (int)((1.0f - cyc) * 16.0f)) {
                v.px[sy][sx] = cyc < 0.45f ? K.c : (cyc < 0.72f ? K.M : K.s);
                setLamp3d(v.light[sy][sx], cyc < 0.45f ? 10 : 6);
                if (fwd < 110.0f && cyc < 0.55f) v.px[sy][sx + 1] = K.s;
            }
        }
    }

    // ---- 6. Rain streaks, splash ripples, blowing wind leaves & dusk fireflies ----
    if (v.air.rain > 0.02f) {
        const int slant = std::max(1, (int)(1.0f + v.air.wind * 3.0f));
        const int countNear = (int)(v.air.rain * 55);
        const int countFar = (int)(v.air.rain * 85);
        for (int i = 0; i < countFar; i++) {
            const int rx = (int)(hash3d(i, 7) % LOW_W + g.time * (28 + slant * 16)) % LOW_W;
            const int ry = (int)(hash3d(i, 19) % LOW_H + g.time * 185) % LOW_H;
            for (int k = 0; k < 3; k++) {
                const int sx = (rx - k + LOW_W) % LOW_W, sy = ry + k * 2;
                if (sy < LOW_H) v.px[sy][sx] = isNight ? K.Q : K.I;
            }
        }
        for (int i = 0; i < countNear; i++) {
            const int rx = (int)(hash3d(i, 29) % LOW_W + g.time * (55 + slant * 26)) % LOW_W;
            const int ry = (int)(hash3d(i, 43) % LOW_H + g.time * 290) % LOW_H;
            for (int k = 0; k < 6; k++) {
                const int sx = (rx - (k * slant + 1) / 2 + LOW_W) % LOW_W, sy = ry + k * 2;
                if (sy < LOW_H) v.px[sy][sx] = isNight ? K.M : K.f;
            }
        }
        // Wet ground splash ticks in lower foreground.
        const int splashes = (int)(v.air.rain * 18);
        for (int i = 0; i < splashes; i++) {
            const int phase = ((int)(g.time * 12.0f) + i * 5) % 8;
            if (phase > 2) continue;
            const int sx = (int)(hash3d(i + phase * 31, 83) % (LOW_W - 8)) + 4;
            const int sy = hy + 18 + (int)(hash3d(i + phase * 17, 97) % std::max(1, LOW_H - hy - 22));
            if (phase == 0) v.px[sy][sx] = K.c;
            else {
                if (sx - phase >= 0) v.px[sy][sx - phase] = K.f;
                if (sx + phase < LOW_W) v.px[sy][sx + phase] = K.f;
            }
        }
    }
    if (v.air.wind > 0.25f) {
        const int leafCount = std::min(28, (int)(v.air.wind * 26));
        const uint8_t leafCols[4] = {K.g, K.o, K.y, K.D};
        for (int i = 0; i < leafCount; i++) {
            const float spd = 85.0f + (hash3d(i, 71) % 95);
            const int lx = ((int)(hash3d(i, 61) % LOW_W + g.time * spd)) % LOW_W;
            const int ly = 16 + ((int)(hash3d(i, 62) % (LOW_H - 36)) + (int)(sinf(g.time * 3.8f + i * 1.7f) * 10.0f));
            if (ly < 2 || ly >= LOW_H - 2) continue;
            const uint8_t lc = leafCols[i & 3];
            const bool flat = (((int)(g.time * 6.0f) + i) & 1) == 0;
            v.px[ly][lx] = lc;
            if (flat && lx + 1 < LOW_W) v.px[ly][lx + 1] = lc;
            else if (!flat && ly + 1 < LOW_H) v.px[ly + 1][lx] = lc;
        }
        if (v.air.wind > 0.45f) {
            for (int i = 0; i < 6; i++) {
                const int wx = (int)(hash3d(i, 63) % LOW_W + g.time * 185) % LOW_W;
                const int wy = (int)(hash3d(i, 64) % (LOW_H - 40)) + 16;
                for (int k = 0; k < 12; k++) {
                    if (wx + k < LOW_W && (k & 1) == 0) v.px[wy][wx + k] = K.c;
                }
            }
        }
    }
    // Dusk and evening fireflies bobbing softly around the village.
    const bool fireflyHour = ((hour >= 17.2 && hour <= 23.9) || (hour >= 4.2 && hour < 6.8)) && v.air.rain < 0.45f;
    if (fireflyHour) {
        for (int i = 0; i < 18; i++) {
            const float baseAng = (hash3d(i, 503) % 628) * 0.01f;
            const float baseR = 46.0f + (hash3d(i, 509) % 145);
            const float wx = 31.0f * TILE + cosf(baseAng) * baseR + sinf(g.time * 0.7f + i * 2.3f) * 14.0f;
            const float wy = 24.0f * TILE + sinf(baseAng) * baseR + cosf(g.time * 0.55f + i * 1.9f) * 14.0f;
            const float wz = 7.0f + (hash3d(i, 521) % 16) + sinf(g.time * 2.1f + i * 3.1f) * 4.0f;
            const float dx = wx - camX, dy = wy - camY;
            const float fwd = dx * dirX + dy * dirY;
            if (fwd < 10.0f || fwd > 270.0f) continue;
            const float side = -dx * dirY + dy * dirX;
            const int sx = (int)(LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f));
            const int sy = (int)(horizon - (wz - eyeZ) * proj / fwd);
            if (sx < 2 || sx >= LOW_W - 2 || sy < 2 || sy >= LOW_H - 2) continue;
            if (fwd >= zbuf[sx] && sy >= colTopY[sx]) continue;
            const float pulse = sinf(g.time * (1.8f + (i & 3) * 0.45f) + i * 2.7f);
            if (pulse < 0.0f) continue;
            v.px[sy][sx] = pulse > 0.55f ? K.W : K.Y;
            setLamp3d(v.light[sy][sx], 15);
            if (pulse > 0.45f) {
                setLamp3d(v.light[sy][sx - 1], 11);
                setLamp3d(v.light[sy][sx + 1], 11);
                setLamp3d(v.light[sy - 1][sx], 11);
                setLamp3d(v.light[sy + 1][sx], 11);
                if (fwd < 95.0f) v.px[sy][sx + 1] = K.B;
            }
        }
    }

    // ---- 6b. 3D-projected live village gossip bubbles & guilty-freeze alert puffs ----
    if (g.screen == PLAY && g.drama.active && !g.inside(g.drama.a) && !g.inside(g.drama.b)) {
        const Drama &d = g.drama;
        const auto projectHead = [&](int who, int &outX, int &outY) -> bool {
            const float dx = g.folk[who].x - camX, dy = g.folk[who].y - camY;
            const float fwd = dx * dirX + dy * dirY;
            if (fwd <= 6.0f || fwd > 260.0f) return false;
            const float side = -dx * dirY + dy * dirX;
            if (fabsf(side) > fwd * fov * 1.45f) return false;
            const float sx = LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f);
            const float hyHead = horizon + (eyeZ - 19.5f) * proj / fwd;
            outX = std::max(10, std::min(LOW_W - 10, (int)sx));
            outY = std::max(38, std::min(LOW_H - 12, (int)hyHead + 18));
            return true;
        };
        if (d.frozen) {
            const float age = GOSSIP_FREEZE_SEC - d.freezeTimer;
            int ax = 0, ay = 0, bx = 0, by = 0;
            const bool hasA = projectHead(d.a, ax, ay);
            const bool hasB = projectHead(d.b, bx, by);
            if (hasA) drawAlertPuff(v, ax, ay + 1, age);
            if (hasB) drawAlertPuff(v, bx, by + 1, age);
            if (d.freezeTimer > GOSSIP_FREEZE_SEC * 0.5f && hasA)
                drawSpeechBubble(v, ax, ay - 14, d.freezeA, g.time, true, 0, 1, true);
            else if (d.freezeTimer <= GOSSIP_FREEZE_SEC * 0.5f && hasB)
                drawSpeechBubble(v, bx, by - 14, d.freezeB, g.time, true, 0, 1, true);
        } else {
            const bool aSpeaks = (d.beat % 2) == 0;
            const int spk = aSpeaks ? d.a : d.b;
            int sx = 0, sy = 0;
            if (projectHead(spk, sx, sy)) {
                const int idx = std::max(0, std::min(2, d.beat));
                drawSpeechBubble(v, sx, sy, d.lines[idx], g.time, d.secret || d.hasBelief, d.beat, d.count, false);
            }
        }
    }

    // ---- 6c. Subtle 3D Entity gaze dread edge vignette / dither pulse ----
    if (g.screen == PLAY && g.dead() && g.thing.on && g.watched()) {
        const float dist = hypotf(g.thing.x - camX, g.thing.y - camY);
        const float prox = std::max(0.0f, std::min(1.0f, 1.0f - dist / 185.0f));
        const float stareFrac = std::max(0.0f, std::min(1.0f, g.stare / std::max(0.5f, g.nerve())));
        const float pulse = 0.78f + 0.22f * sinf(g.time * (5.2f + stareFrac * 8.5f));
        const float dread = std::min(1.0f, (0.30f + 0.45f * prox + 0.40f * stareFrac) * pulse);
        const int bxMax = std::min(88, 30 + (int)(dread * 58.0f));
        const int byMax = std::min(58, 18 + (int)(dread * 40.0f));
        const float invBx = 1.0f / std::max(1, bxMax);
        const float invBy = 1.0f / std::max(1, byMax);
        for (int y = 0; y < LOW_H; y++) {
            const int dyEdge = std::min(y, LOW_H - 1 - y);
            const float vy = (dyEdge < byMax) ? (1.0f - dyEdge * invBy) : 0.0f;
            uint8_t *prow = v.px[y];
            uint8_t *lrow = v.light[y];
            if (vy > 0.0f) {
                for (int x = 0; x < LOW_W; x++) {
                    const int dxEdge = std::min(x, LOW_W - 1 - x);
                    const float vx = (dxEdge < bxMax) ? (1.0f - dxEdge * invBx) : 0.0f;
                    const float edge = std::max(vx, vy) + vx * vy * 0.35f;
                    const int thresh = (int)(edge * dread * 18.0f);
                    if (thresh > 0 && ditherInt3d(x, y) < thresh) {
                        prow[x] = (stareFrac > 0.55f && edge > 0.78f && ((x + y) & 7) == 0) ? K.r : K.N;
                        lrow[x] = 0;
                    }
                }
            } else {
                // Fast perimeter-only left/right strips (skips center screen).
                for (int x = 0; x < bxMax; x++) {
                    const float edge = 1.0f - x * invBx;
                    const int thresh = (int)(edge * dread * 18.0f);
                    if (thresh > 0 && ditherInt3d(x, y) < thresh) {
                        prow[x] = (stareFrac > 0.55f && edge > 0.78f && ((x + y) & 7) == 0) ? K.r : K.N;
                        lrow[x] = 0;
                    }
                    const int rx = LOW_W - 1 - x;
                    if (thresh > 0 && ditherInt3d(rx, y) < thresh) {
                        prow[rx] = (stareFrac > 0.55f && edge > 0.78f && ((rx + y) & 7) == 0) ? K.r : K.N;
                        lrow[rx] = 0;
                    }
                }
            }
        }
    }

    // ---- 7. Minimal diegetic 3D overlays: compass strip, crosshair, badge ----
    if (g.screen == PLAY) {
        // Top-center compass strip.
        const int cw = 128, cx0 = (LOW_W - cw) / 2, cy0 = 4;
        v.panel(cx0, cy0, cw, 13);
        const int midX = LOW_W / 2;
        static const struct { const char *lbl; float az; } DIRS[4] = {
            {"E", 0.0f}, {"S", PI3D * 0.5f}, {"W", PI3D}, {"N", -PI3D * 0.5f}
        };
        for (int d = 0; d < 4; d++) {
            const float diff = wrapPi3d(DIRS[d].az - g.yaw);
            if (fabsf(diff) > 1.25f) continue;
            const int px_ = midX + (int)(diff * 46.0f);
            if (px_ > cx0 + 4 && px_ < cx0 + cw - 9) {
                v.text(DIRS[d].lbl, 1, px_ - 2, cy0 + 3, DIRS[d].lbl[0] == 'N' ? 'B' : 'M');
            }
        }
        // Golden pip showing bearing to the lighthouse.
        const float lAz = atan2f(towerCy - camY, towerCx - camX);
        const float lDiff = wrapPi3d(lAz - g.yaw);
        const int lx = std::max(cx0 + 4, std::min(cx0 + cw - 5, midX + (int)(lDiff * 46.0f)));
        v.box(lx - 1, cy0 + 1, 3, 2, 'Y');
        // Center tick.
        v.dot(midX, cy0 + 11, K.C);

        // Diegetic 3D amber center reticle with [X] <verb/name> label.
        const int rcx = LOW_W / 2, rcy = LOW_H / 2;
        std::string promptLabel;
        if (g.fishing <= 0) {
            const int leaf = g.pageNear();
            const int who = g.nearest();
            int which = 0;
            const int touch = g.touching(which);
            if (leaf >= 0) {
                promptLabel = "read page";
            } else if (g.otherWho >= 0 && Game::far(g.s.x, g.s.y, g.other.x, g.other.y) < 24.0f) {
                promptLabel = "talk to " + g.called(g.otherWho);
            } else if (touch == T_SIXTH) {
                promptLabel = "go in";
            } else if (who >= 0) {
                promptLabel = "talk to " + g.called(who);
            } else if (g.nearBottle()) {
                promptLabel = "bottle";
            } else if (g.nearRadio()) {
                promptLabel = "radio";
            } else if (touch == T_DOOR && which >= 0 && which < FOLK) {
                promptLabel = std::string("knock");
            } else if (touch == T_TOWER) {
                promptLabel = g.s.won ? "enter tower" : (g.s.parts == ALL_PARTS ? "light tower" : "lighthouse");
            } else if (touch == T_WELL) {
                promptLabel = (g.s.shells > 0 && g.wellDay != g.s.days) ? "drop shell" : "well";
            } else if (touch == T_PLOT) {
                promptLabel = "look plot";
            } else if (touch != T_NONE) {
                promptLabel = THINGS[touch].verb;
            }
        }
        const bool canUse = !promptLabel.empty();
        if (canUse) {
            // Crisp amber center dot + bracket corners with dark shadow outline.
            v.dot(rcx + 1, rcy + 1, K.N);
            v.dot(rcx, rcy, K.Y);
            static const int BRK[8][2] = {{-6, -6}, {-5, -6}, {-6, -5}, {6, -6}, {5, -6}, {6, -5}, {-6, 6}, {6, 6}};
            for (int bi = 0; bi < 8; bi++) {
                v.dot(rcx + BRK[bi][0] + 1, rcy + BRK[bi][1] + 1, K.N);
                v.dot(rcx + BRK[bi][0], rcy + BRK[bi][1], K.B);
            }
            v.dot(rcx - 5, rcy + 6, K.B); v.dot(rcx - 6, rcy + 5, K.B);
            v.dot(rcx + 5, rcy + 6, K.B); v.dot(rcx + 6, rcy + 5, K.B);

            const std::string keyTag = "[X] ";
            const int totalChars = (int)(keyTag.size() + promptLabel.size());
            const int vw = totalChars * 6 + 8;
            const int px_ = std::max(4, std::min(LOW_W - vw - 4, rcx - vw / 2));
            const int py_ = rcy + 12;
            v.panel(px_, py_, vw, 13);
            v.text(keyTag, px_ + 4, py_ + 3, 'Y');
            v.text(promptLabel, px_ + 4 + (int)keyTag.size() * 6, py_ + 3, 'C');
        } else {
            v.dot(rcx, rcy, K.C);
        }

        // Corner mode badge.
        v.panel(LOW_W - 68, 22, 64, 13);
        v.text("3D Tab:2D", 9, LOW_W - 64, 25, 'B');
    }
}

// Stack-allocated fixture collector matching Below::fixtures() with zero heap allocations per frame.
static inline int collectBelowFixtures(const Below &b, const Kept &k, Fixture *out)
{
    int n = 0;
    const auto add = [&](int kind, int fx, int fy, int w = 0, int h = 0, int to = 0, int tx = 0, int ty = 0) {
        if (n < 16) out[n++] = {kind, fx, fy, w, h, to, tx, ty};
    };
    if (b.room == R_STAIR) {
        add(K_TOP, 38, 0); add(K_TALLY, 6, 372);
        add(K_EXIT, 38, FLOOR[R_STAIR].h, 0, 0, R_HALL, 20, 34);
    } else if (b.room == R_HALL) {
        static const int SLOT[3] = {74, 150, 352};
        int turn = 0;
        for (int i = 0; i < 3; i++) turn += k.stage == L_VOICES && (k.voices >> i & 1);
        add(K_EXIT, 0, 34, 0, 0, R_STAIR, 38, FLOOR[R_STAIR].h - 14);
        add(K_DOOR, SLOT[turn % 3], 0, 0, 0, R_KITCHEN, 112, 110);
        add(K_DOOR, SLOT[(turn + 1) % 3], 0, 0, 0, R_PARLOUR, 112, 92);
        add(K_DOOR, SLOT[(turn + 2) % 3], 0, 0, 0, R_PANTRY, 75, 80);
        add(K_COATS, 210, 0); add(K_GIRLDOOR, 280, 0);
        if (k.stage == L_ROOM) add(K_COPY, 112, 0);
    } else if (b.room == R_KITCHEN) {
        add(K_TABLE, 112, 34, 84, 34); add(K_STOVE, 30, 0, 36, 10); add(K_MARKS, 190, 0);
        add(K_EXIT, 112, FLOOR[b.room].h, 0, 0, k.stage == L_LONG ? R_LONG : R_HALL, k.stage == L_LONG ? 24 : 150, k.stage == L_LONG ? 30 : 14);
    } else if (b.room == R_PARLOUR) {
        add(K_PAINTINGS, 84, 0); add(K_CUPBOARD, 186, 0); add(K_CLOCK, 18, 0, 16, 8);
        add(K_ARMCHAIR, k.voices ? 176 : 60, k.voices ? 22 : 48, 24, 14);
        add(K_EXIT, 112, FLOOR[b.room].h, 0, 0, R_HALL, 200, 14);
    } else if (b.room == R_PANTRY) {
        add(K_JARS, 40, 0, 56, 8); add(K_HATCH, 116, 40);
        add(K_EXIT, 75, FLOOR[b.room].h, 0, 0, R_HALL, 340, 14);
    } else if (b.room == R_LONG) {
        for (int i = 0; i < 9; i++) add(K_FALSEDOOR, 80 + i * 92, 0);
        add(K_GIRLDOOR, 940, 0);
    } else {
        add(K_BED, 34, 0, 40, 30); add(K_DRAWINGS, 100, 0); add(K_GIRL, 110, 34, 10, 5);
        add(K_EXIT, 83, FLOOR[b.room].h, 0, 0, R_HALL, 280, 14);
    }
    return n;
}

// ---- Below the Light first-person 3D interior ----
template <class V>
static void drawBelow3dImpl(V &v, const Game &g)
{
    const InkLut &K = lut3d();
    const Below &b = g.low;
    const Kept &k = g.s.below;
    const int rw = FLOOR[b.room].w, rh = FLOOR[b.room].h;
    const float ceilH = (b.room == R_STAIR) ? 54.0f : 44.0f;
    const float blend = std::max(0.0f, std::min(1.0f, g.view3dBlend));
    const float bInv = 1.0f - blend;
    const float dive = bInv * bInv * bInv;
    const float fov = FOV3D * (1.0f + dive * 0.16f);
    const float proj = PROJ3D * (1.0f - dive * 0.10f);

    const float bobAmt = b.moving ? sinf(g.bob) * (b.running ? 0.95f : 0.60f) : 0.0f;
    const float eyeZ = std::min(ceilH - 6.0f, 15.0f + bobAmt + dive * 10.0f);
    const float camX = b.x, camY = b.y;
    const float dirX = cosf(g.yaw), dirY = sinf(g.yaw);
    const float planeX = -dirY * fov, planeY = dirX * fov;
    const float r0x = dirX - planeX, r0y = dirY - planeY;
    const float r1x = dirX + planeX, r1y = dirY + planeY;
    const float dRayX = r1x - r0x, dRayY = r1y - r0y;
    const float horizon = LOW_H * 0.5f - dive * 18.0f + tanf(g.pitch) * proj;
    const int hy = std::max(1, std::min(LOW_H - 2, (int)horizon));

    const float hush = b.ear == 0 ? 1.0f : b.ear == 1 ? 0.72f : 0.50f;
    const float flame = 1.0f + 0.045f * sinf(g.time * 7.3f) + 0.025f * sinf(g.time * 11.9f);
    const float lampRange = (60.0f + k.lamp * 22.0f) * hush * flame;
    const float invLampRange = 1.0f / std::max(1.0f, lampRange);

    // Precompute room-specific static light + 65-entry squared-distance LUT (zero sqrtf in pixel loops).
    bool hasStatic = false;
    float sLx = 0, sLy = 0, sLr = 1, sLr2 = 1, sLStr = 0;
    int sLxI = 0, sLyI = 0, sLr2I = 1, sLMaxInt = 0;
    uint8_t sLut[65];
    for (int i = 0; i < 65; i++) sLut[i] = 0;
    const bool doorLit = (b.room == R_HALL || b.room == R_LONG) && (k.stage != L_ROOM || !k.lost);
    const float doorCrackX = (b.room == R_HALL) ? 280.0f : 940.0f;
    if (b.room == R_HALL && doorLit) {
        hasStatic = true; sLx = 280.0f; sLy = 2.0f; sLr = 64.0f; sLStr = 0.96f * (0.95f + 0.05f * sinf(g.time * 6.1f));
    } else if (b.room == R_LONG && doorLit) {
        hasStatic = true; sLx = 940.0f; sLy = 2.0f; sLr = 68.0f; sLStr = 0.96f * (0.95f + 0.05f * sinf(g.time * 6.1f));
    } else if (b.room == R_KITCHEN && k.stage <= L_TABLE) {
        hasStatic = true; sLx = 112.0f; sLy = 44.0f; sLr = 94.0f; sLStr = 0.98f * flame;
    } else if (b.room == R_NURSERY) {
        hasStatic = true; sLx = 74.0f; sLy = 12.0f; sLr = 112.0f; sLStr = 0.90f;
    } else if (b.room == R_STAIR && k.stage < L_VOICES) {
        const float turn = std::max(0.0f, sinf(g.time * 0.5f));
        hasStatic = true; sLx = 38.0f; sLy = 0.0f; sLr = 112.0f; sLStr = 0.40f + 0.52f * turn * turn;
    }
    int sLutShift = 0;
    if (hasStatic) {
        sLr2 = sLr * sLr;
        sLxI = (int)sLx;
        sLyI = (int)sLy;
        sLr2I = (int)sLr2;
        sLMaxInt = std::min(15, (int)(sLStr * 15.0f));
        // Scale factor maps d2I in [0, sLr2I] into [0, 64] via multiply+shift.
        sLutShift = (int)((64.0f * 65536.0f) / std::max(1.0f, sLr2));
        for (int i = 0; i < 65; i++) {
            const float frac = sqrtf(i * (1.0f / 64.0f));
            sLut[i] = (uint8_t)std::min(15, std::max(0, (int)((1.0f - frac) * sLStr * 15.0f)));
        }
    }

    const auto lampAt = [&](float wx, float wy, float distCam) -> int {
        int lvl = std::max(0, std::min(15, (int)((1.0f - distCam * invLampRange) * 15.0f)));
        if (hasStatic) {
            const float dx = wx - sLx, dy = wy - sLy;
            const int d2 = (int)(dx * dx + dy * dy);
            if (d2 < sLr2I) {
                const int idx = std::min(64, (d2 * sLutShift) >> 16);
                if (sLut[idx] > lvl) lvl = sLut[idx];
            }
        }
        return lvl;
    };

    // Precompute room floor & wall palettes once per frame (zero ink() calls in loops).
    static const char *const FLOORS[ROOMS] = {"lFvv", "ndbb", "nZdb", "ndbb", "lvFv", "nndb", "db00"};
    static const char *const WALLS[ROOMS] = {"lFvF", "nUUp", "lQFi", "nrrZ", "lFvv", "lUUF", "d08X"};
    static uint8_t floorPal[ROOMS][4], wallPal[ROOMS][4];
    static bool palInit = false;
    if (!palInit) {
        for (int r = 0; r < ROOMS; r++)
            for (int i = 0; i < 4; i++) {
                floorPal[r][i] = inkFast3d(FLOORS[r][i]);
                wallPal[r][i] = inkFast3d(WALLS[r][i]);
            }
        palInit = true;
    }
    const uint8_t *const fp = floorPal[b.room];
    const uint8_t *const wp = wallPal[b.room];

    // Precompute wall fixture array on stack (zero heap allocation).
    Fixture all[16];
    const int nFix = collectBelowFixtures(b, k, all);
    const bool lateOn = k.stage >= L_VOICES;

    // Static coat colors & portrait palettes cached once.
    static const char COAT_CH[7] = {'i', 'F', 'r', 'v', 'd', 'y', 'g'};
    uint8_t coatCol[7], coatDark[7];
    for (int ci = 0; ci < 7; ci++) {
        coatCol[ci] = inkFast3d(COAT_CH[ci]);
        coatDark[ci] = inkFast3d(darker3d(COAT_CH[ci]));
    }
    uint8_t pSkin[5], pShirt[5];
    for (int pi = 0; pi < 5; pi++) {
        pSkin[pi] = inkFast3d(LOOKS[pi].skin);
        pShirt[pi] = inkFast3d(LOOKS[pi].shirt);
    }

    // ---- 1. Room walls + wall fixtures FIRST (builds tight yTop/yBot mask for floor/ceiling) ----
    float zbuf[LOW_W];
    int16_t colYTop[LOW_W], colYBot[LOW_W];
    int maxYCeil = 0, minYFloor = LOW_H;

    for (int x = 0; x < LOW_W; x++) {
        const float camU = 2.0f * x / (float)LOW_W - 1.0f;
        const float rdx = dirX + planeX * camU;
        const float rdy = dirY + planeY * camU;
        float bestT = 1e9f;
        int wall = 0; // 0=north(y=0), 1=south(y=rh), 2=west(x=0), 3=east(x=rw)
        float hitU = 0;

        if (rdy < -1e-6f) { const float t = -camY / rdy; if (t > 0.5f && t < bestT) { bestT = t; wall = 0; hitU = camX + rdx * t; } }
        if (rdy > 1e-6f)  { const float t = (rh - camY) / rdy; if (t > 0.5f && t < bestT) { bestT = t; wall = 1; hitU = camX + rdx * t; } }
        if (rdx < -1e-6f) { const float t = -camX / rdx; if (t > 0.5f && t < bestT) { bestT = t; wall = 2; hitU = camY + rdy * t; } }
        if (rdx > 1e-6f)  { const float t = (rw - camX) / rdx; if (t > 0.5f && t < bestT) { bestT = t; wall = 3; hitU = camY + rdy * t; } }

        zbuf[x] = bestT;
        const float wx = camX + rdx * bestT, wy = camY + rdy * bestT;
        const int baseLamp = lampAt(wx, wy, bestT);
        const float wallLen = (wall == 2 || wall == 3) ? (float)rh : (float)rw;
        const bool cornerShade = (hitU < 4.5f || hitU > wallLen - 4.5f);
        const int wallShade = (cornerShade || wall == 2 || wall == 3) ? 1 : 0;

        const float invT = 1.0f / bestT;
        const int yTop = std::max(0, (int)(horizon - (ceilH - eyeZ) * proj * invT));
        const int yBot = std::min(LOW_H, (int)(horizon + eyeZ * proj * invT));
        colYTop[x] = (int16_t)yTop;
        colYBot[x] = (int16_t)yBot;
        if (yTop > maxYCeil) maxYCeil = yTop;
        if (yBot < minYFloor) minYFloor = yBot;

        // Pre-filter fixtures touching this column (usually 0 or 1 instead of looping all per pixel).
        int colFix[4];
        float colDu[4];
        int nColFix = 0;
        for (int fi = 0; fi < nFix && nColFix < 4; fi++) {
            const Fixture &f = all[fi];
            const bool onWall = (wall == 0 && f.y == 0) || (wall == 1 && f.y == rh) || (wall == 2 && f.x == 0);
            if (!onWall) continue;
            const float du = hitU - (wall == 2 ? (float)f.y : (float)f.x);
            float halfW = 0.0f;
            switch (f.kind) {
            case K_DOOR: case K_FALSEDOOR: case K_GIRLDOOR: case K_TOP: halfW = 13.0f; break;
            case K_EXIT: halfW = 14.0f; break;
            case K_COATS: halfW = 36.0f; break;
            case K_PAINTINGS: halfW = 68.0f; break;
            case K_CLOCK: halfW = 8.0f; break;
            case K_CUPBOARD: halfW = 11.0f; break;
            case K_STOVE: halfW = 18.0f; break;
            case K_JARS: halfW = 30.0f; break;
            case K_MARKS: halfW = 5.0f; break;
            case K_DRAWINGS: halfW = 26.0f; break;
            case K_TALLY: halfW = 6.0f; break;
            default: continue;
            }
            if (fabsf(du) < halfW) {
                colFix[nColFix] = fi;
                colDu[nColFix] = du;
                nColFix++;
            }
        }

        const float zStep = bestT / proj;
        float z = eyeZ + (horizon - yTop) * zStep;
        const int iu = (int)hitU;
        const bool isStoneWall = (b.room == R_PANTRY || b.room == R_STAIR);
        const bool isStripe = ((iu / 7) & 1) != 0;
        const int dotPhase = (iu % 28 < 14) ? 4 : 9;
        const bool dotX = (iu % 14 == 3 || iu % 14 == 10);
        const bool warmFlick = (baseLamp >= 11);
        const int warmBias = warmFlick ? ((baseLamp - 10) * 2) : 0;

        for (int y = yTop; y < yBot; y++, z -= zStep) {
            const int iz = (int)z;
            int lamp = baseLamp;
            uint8_t col = wp[1];
            if (isStoneWall) {
                const int course = iz / 11;
                const int stoneX = iu + course * 9;
                const int modZ = iz - course * 11;
                const int modX = stoneX % 21;
                if (modZ == 0 || modX == 0) col = K.l;
                else if (modZ == 10 || modX == 20) col = K.n;
                else if (modZ == 1) col = ((((stoneX / 21) + course) & 3) == 0) ? K.O : K.t;
                else col = wp[1 + (((stoneX / 21) * 7 + course * 13) & 1)];
            } else {
                col = isStripe ? wp[1] : wp[2];
                if (dotX && (iz % 12 == dotPhase)) col = wp[3];
                if (b.room == R_LONG && iz < 34 && (((iu >> 2) * 19 + (iz >> 2) * 7) & 7) == 0) col = K.l;
                if (warmFlick && col != K.n && (ditherInt3d(x, y) < warmBias)) {
                    col = (baseLamp >= 14 && (ditherInt3d(x + 1, y) < 6)) ? K.B : (col == wp[1] ? wp[2] : col);
                }
            }
            // Crisp wainscoting baseboard & ceiling cornice molding.
            if (z < 6.5f) col = (z > 5.4f) ? K.c0 : (z < 1.2f ? K.n : K.d);
            else if (z > ceilH - 3.6f) col = (z > ceilH - 1.6f) ? K.n : K.d;
            else if (!isStoneWall && z >= 12.2f && z < 13.0f) col = K.d;

            // Only test fixtures pre-filtered to this column!
            for (int cfi = 0; cfi < nColFix; cfi++) {
                const Fixture &f = all[colFix[cfi]];
                const float du = colDu[cfi];
                if (f.kind == K_DOOR || f.kind == K_FALSEDOOR || f.kind == K_GIRLDOOR || f.kind == K_TOP) {
                    if (z < 38.0f) {
                        if (fabsf(du) > 11.0f || z > 36.0f) col = (fabsf(du) > 12.0f || z > 37.0f) ? K.n : K.d;
                        else if (f.kind == K_GIRLDOOR) {
                            if (z < 2.6f && doorLit) { col = (z < 1.5f) ? K.W : K.Y; lamp = 15; }
                            else if (fabsf(du) < 7.0f && ((z > 5 && z < 16) || (z > 20 && z < 31)) &&
                                     (fabsf(du) > 6.0f || z < 6 || (z > 15 && z < 21) || z > 30)) col = K.c9;
                            else if (du > 6.5f && du < 7.9f && z > 15.6f && z < 17.0f) col = K.n;
                            else col = (du > 9.5f) ? K.c0 : K.c8;
                        } else if (f.kind == K_TOP) {
                            col = lateOn ? K.v : (z < 12.0f ? K.c6 : K.f);
                            if (!lateOn) lamp = std::max(lamp, 13);
                        } else {
                            col = (f.kind == K_FALSEDOOR) ? K.Z : ((du > 9.5f) ? K.d : K.b);
                            if (fabsf(du) < 7.0f && ((z > 5 && z < 16) || (z > 20 && z < 31))) {
                                if (fabsf(du) > 6.0f || z < 6 || (z > 15 && z < 21) || z > 30) col = K.d;
                            }
                            if (f.kind == K_DOOR && du > 6.0f && du < 9.0f && z > 16.0f && z < 18.0f) {
                                col = (du > 6.8f && du < 8.2f && z > 16.5f && z < 17.5f) ? K.Y : K.y;
                                lamp = std::max(lamp, 9);
                            }
                        }
                    }
                } else if (f.kind == K_EXIT) {
                    if (z < 36.0f) {
                        col = (fabsf(du) > 12.0f || z > 34.0f) ? K.d : (wall == 2 ? K.n : K.q);
                    }
                } else if (f.kind == K_COATS && z > 9.0f && z < 35.0f) {
                    if (z > 32.0f && z < 34.0f) col = K.d;
                    else {
                        const float shifted = du + 36.0f;
                        const int slot = (int)(shifted * (1.0f / 11.0f));
                        const float local = (shifted - slot * 11.0f) - 5.5f;
                        const int count = k.stage < L_LONG ? 6 : 7;
                        const float bottom = (slot == 5) ? 18.0f : 10.0f;
                        if (slot >= 0 && slot < count && z >= bottom) {
                            if (z > 29.5f && z <= 32.0f && fabsf(local) < 0.7f) col = K.y;
                            else if (z >= 27.0f && z <= 29.5f && fabsf(local) < 2.8f) col = (z > 28.6f && fabsf(local) < 1.2f) ? K.w : coatCol[slot];
                            else if (z < 27.0f && fabsf(local) < 3.5f) {
                                if (fabsf(local) < 0.45f) col = K.n;
                                else if (local > 2.2f) col = coatDark[slot];
                                else col = coatCol[slot];
                            }
                        }
                    }
                } else if (f.kind == K_PAINTINGS && z >= 18.0f && z < 39.0f) {
                    const int slot = (int)((du + 66.0f) * (1.0f / 22.0f));
                    const float pu = (du + 66.0f) - slot * 22.0f;
                    if (slot >= 0 && slot < 5 && pu >= 2.0f && pu < 19.0f) {
                        if (pu < 4.0f || pu >= 17.0f || z < 20.0f || z >= 37.0f) col = (pu < 3.0f || z >= 38.0f) ? K.Y : K.y;
                        else if (pu > 7 && pu < 14 && z > 27 && z < 34) col = pSkin[slot];
                        else if (pu > 6 && pu < 15 && z <= 27) col = pShirt[slot];
                        else col = K.n;
                    }
                } else if (f.kind == K_CLOCK && z < 42.0f) {
                    if (z > 30 && z < 40 && fabsf(du) < 6.0f) {
                        col = (fabsf(du) < 0.8f && z > 34.0f && z < 38.5f) ? K.n : K.c;
                    } else if (fabsf(du) < 5.0f && z > 8 && z < 28) {
                        const float pend = sinf(g.time * 3.14f) * 2.2f;
                        col = (z > 10 && z < 16 && fabsf(du - pend) < 1.1f) ? K.y : K.n;
                    } else col = K.d;
                } else if (f.kind == K_CUPBOARD && z < 40.0f) {
                    col = (fabsf(du) > 9.0f || z > 38.0f) ? K.d : ((fabsf(du) < 0.7f) ? K.n : K.r);
                    if ((k.voices & 1) && du < -2.0f && du > -8.0f && z < 37.0f) col = K.N;
                } else if (f.kind == K_STOVE && z < 42.0f) {
                    if (z < 26.0f) {
                        if (z > 24.0f) col = K.v;
                        else if (fabsf(du) < 10.0f && z > 5.0f && z < 12.0f && k.stage <= L_TABLE) {
                            col = (z < 8.5f && sinf(g.time * 9.0f + du) > -0.2f) ? K.B : K.o;
                            lamp = 15;
                        } else col = (fabsf(du) < 12.0f && z < 14.0f) ? K.n : K.l;
                    } else if (du > 6.0f && du < 13.0f) col = K.l;
                } else if (f.kind == K_JARS && z < 42.0f) {
                    const int zm = iz % 13;
                    if (fabsf(du) > 28.0f) col = K.d;
                    else if (zm < 2) col = K.b;
                    else if (zm < 9 && ((int)(du + 30) % 7 < 5)) col = ((int)(du + 30) / 7 & 1) ? K.F : K.c3;
                } else if (f.kind == K_MARKS && z < 42.0f) {
                    col = fabsf(du) < 2.0f ? K.b : ((iz & 3) == 0 ? K.c : col);
                } else if (f.kind == K_DRAWINGS && z >= 18.0f && z < 37.0f) {
                    if (fmodf(du + 26.0f, 18.0f) < 14.0f) col = K.X;
                } else if (f.kind == K_TALLY && z >= 8.0f && z < 38.0f) {
                    if (((int)(du + 6) & 1) == 0 && (iz % 6 < 4)) col = K.s;
                }
            }

            v.px[y][x] = col;
            v.light[y][x] = lightByte(lamp, wallShade, 0);
        }
    }

    // ---- 2. Ceiling & Floor casting (strictly clipped to visible pixels outside wall mask) ----
    const float stepScale = 65536.0f / LOW_W;
    const bool isStair = (b.room == R_STAIR);
    const bool isStoneCeil = (b.room == R_STAIR || b.room == R_PANTRY);
    const bool hasRunner = (b.room == R_HALL || b.room == R_LONG);
    const bool isParlour = (b.room == R_PARLOUR);
    const int halfRw = rw >> 1;

    // Tiny row-offset LUT for wood plank stagger (avoids hash3d and /9 %9 per pixel).
    uint8_t rowDiv9[128], rowMod9[128], rowOff[128];
    if (!isStair) {
        for (int i = 0; i < 128; i++) {
            const int r = i / 9;
            rowDiv9[i] = (uint8_t)r;
            rowMod9[i] = (uint8_t)(i - r * 9);
            rowOff[i] = (uint8_t)(hash3d(r, b.room) % 58);
        }
    }

    // Ceiling pass: y in [0, min(hy, maxYCeil))
    const int ceilEnd = std::min(hy, maxYCeil);
    const float zCeil = ceilH - eyeZ;
    for (int y = 0; y < ceilEnd; y++) {
        const float p = (horizon - y) + 0.5f;
        const float rowDist = (zCeil * proj) / p;
        const int camLamp = std::max(0, std::min(15, (int)((1.0f - rowDist * invLampRange) * 15.0f)));
        const uint8_t baseLight = lightByte(camLamp, 1, 0);

        const float wx0 = camX + rowDist * r0x;
        const float wy0 = camY + rowDist * r0y;
        const float dwx = rowDist * dRayX * (1.0f / LOW_W);
        const float dwy = rowDist * dRayY * (1.0f / LOW_W);
        // Fast per-row static light bounding test.
        bool rowCanStatic = false;
        if (hasStatic && camLamp < sLMaxInt) {
            const float wx1 = wx0 + dwx * (LOW_W - 1);
            const float wy1 = wy0 + dwy * (LOW_W - 1);
            const float minRx = std::min(wx0, wx1) - sLr, maxRx = std::max(wx0, wx1) + sLr;
            const float minRy = std::min(wy0, wy1) - sLr, maxRy = std::max(wy0, wy1) + sLr;
            rowCanStatic = (sLx >= minRx && sLx <= maxRx && sLy >= minRy && sLy <= maxRy);
        }

        int32_t fx = (int32_t)(wx0 * 65536.0f);
        int32_t fy = (int32_t)(wy0 * 65536.0f);
        const int32_t sx = (int32_t)(rowDist * dRayX * stepScale);
        const int32_t sy = (int32_t)(rowDist * dRayY * stepScale);
        uint8_t *prow = v.px[y];
        uint8_t *lrow = v.light[y];

        for (int x = 0; x < LOW_W; x++) {
            if (y >= colYTop[x]) { fx += sx; fy += sy; continue; }
            const int ix = fx >> 16, iy = fy >> 16;
            fx += sx; fy += sy;

            uint8_t col;
            if (isStoneCeil) {
                col = ((iy & 15) == 0 || (ix & 15) == 0) ? K.n : (((((ix >> 4) + (iy >> 4)) & 3) == 0) ? K.F : K.l);
            } else {
                const int xm = ix & 31;
                col = (xm < 3) ? (xm == 0 ? K.b : K.n) : (((iy & 7) == 0) ? K.l : K.d);
            }
            uint8_t cellLight = baseLight;
            if (rowCanStatic) {
                const int dx = ix - sLxI, dy = iy - sLyI;
                const int d2 = dx * dx + dy * dy;
                if (d2 < sLr2I) {
                    const uint8_t sl = sLut[std::min(64, (d2 * sLutShift) >> 16)];
                    if (sl > camLamp) cellLight = lightByte(sl, 1, 0);
                }
            }
            prow[x] = col;
            lrow[x] = cellLight;
        }
    }

    // Floor pass: y in [max(hy, minYFloor), LOW_H)
    const int floorStart = std::max(hy, minYFloor);
    const int doorIx = (int)doorCrackX;
    for (int y = floorStart; y < LOW_H; y++) {
        const float p = (y - horizon) + 0.5f;
        const float rowDist = (eyeZ * proj) / p;
        const int camLamp = std::max(0, std::min(15, (int)((1.0f - rowDist * invLampRange) * 15.0f)));
        const uint8_t baseLight = lightByte(camLamp, 0, 0);

        const float wx0 = camX + rowDist * r0x;
        const float wy0 = camY + rowDist * r0y;
        const float dwx = rowDist * dRayX * (1.0f / LOW_W);
        const float dwy = rowDist * dRayY * (1.0f / LOW_W);
        bool rowCanStatic = false;
        if (hasStatic && camLamp < sLMaxInt) {
            const float wx1 = wx0 + dwx * (LOW_W - 1);
            const float wy1 = wy0 + dwy * (LOW_W - 1);
            const float minRx = std::min(wx0, wx1) - sLr, maxRx = std::max(wx0, wx1) + sLr;
            const float minRy = std::min(wy0, wy1) - sLr, maxRy = std::max(wy0, wy1) + sLr;
            rowCanStatic = (sLx >= minRx && sLx <= maxRx && sLy >= minRy && sLy <= maxRy);
        }

        int32_t fx = (int32_t)(wx0 * 65536.0f);
        int32_t fy = (int32_t)(wy0 * 65536.0f);
        const int32_t sx = (int32_t)(rowDist * dRayX * stepScale);
        const int32_t sy = (int32_t)(rowDist * dRayY * stepScale);
        uint8_t *prow = v.px[y];
        uint8_t *lrow = v.light[y];

        for (int x = 0; x < LOW_W; x++) {
            if (y < colYBot[x]) { fx += sx; fy += sy; continue; }
            const int ix = fx >> 16, iy = fy >> 16;
            fx += sx; fy += sy;

            uint8_t col;
            int effLamp = camLamp;
            if (isStair) {
                const int st = iy & 7;
                if (ix < 5 || ix >= rw - 5) col = K.l;
                else col = (st == 7) ? K.n : (st == 0 ? K.t : ((((ix >> 2) + (iy >> 2)) & 1) ? K.v : K.F));
            } else {
                const int iyc = iy & 127;
                const int along = ix + rowOff[iyc];
                const bool plankGap = (rowMod9[iyc] == 8 || (along % 58) == 0);
                if (plankGap) col = fp[0];
                else col = fp[1 + ((((ix >> 3) * 37 + (iy >> 2) * 17) & 3) > 0)];

                if (hasRunner && iy > 14 && iy < rh - 14 && ix > 8 && ix < rw - 8) {
                    if (iy == 15 || iy == rh - 15) col = K.q;
                    else if (iy == 17 || iy == rh - 17) col = (((ix >> 2) & 1) ? K.y : K.r);
                    else {
                        const int dPat = abs((ix & 15) - 8) + abs(((iy - 31) & 15) - 8);
                        col = (dPat == 5) ? K.q : ((dPat < 2) ? K.R : K.r);
                    }
                } else if (isParlour && iy > 26 && iy < 80) {
                    const int rx_ = abs(ix - halfRw);
                    if (rx_ < 66) {
                        col = (rx_ > 62 || iy < 30 || iy > 76) ? K.y : (((rx_ / 5 + iy / 5) & 3) ? K.p : K.U);
                    }
                }
            }

            if (rowCanStatic) {
                const int dx = ix - sLxI, dy = iy - sLyI;
                const int d2 = dx * dx + dy * dy;
                if (d2 < sLr2I) {
                    const uint8_t sl = sLut[std::min(64, (d2 * sLutShift) >> 16)];
                    if (sl > effLamp) effLamp = sl;
                }
            }

            // Warm golden light spill puddle streaming under Ida's door crack.
            if (doorLit && iy < 22) {
                const int ddx = abs(ix - doorIx);
                const int maxSpread = 12 + iy;
                if (ddx < maxSpread) {
                    const int spill = 15 - (iy * 9) / 22 - (ddx * 5) / std::max(1, maxSpread);
                    if (spill > effLamp) effLamp = spill;
                    if (iy < 12 && ddx < 10 + (iy >> 1) && ditherInt3d(x, y) < (14 - iy)) {
                        col = (iy < 4 && ddx < 7) ? K.Y : K.B;
                    }
                }
            } else if (effLamp >= 13 && ditherInt3d(x, y) < (effLamp - 11)) {
                // Subtle warm flickering lantern kiss on close wood planks.
                if (col == fp[2]) col = K.b;
            }

            prow[x] = col;
            lrow[x] = (effLamp == camLamp) ? baseLight : lightByte(effLamp, 0, 0);
        }
    }

    // ---- 3. Solid 3D floor boxes (table, bed, armchair) ----
    for (int fi = 0; fi < nFix; fi++) {
        const Fixture &f = all[fi];
        if (f.kind != K_TABLE && f.kind != K_BED && f.kind != K_ARMCHAIR) continue;
        const float bx0 = f.x - f.w * 0.5f, bx1 = f.x + f.w * 0.5f;
        const float by0 = (float)f.y, by1 = (float)(f.y + f.h);
        const float boxH = (f.kind == K_TABLE) ? 11.0f : (f.kind == K_BED ? 8.0f : 12.0f);
        for (int x = 0; x < LOW_W; x++) {
            const float camU = 2.0f * x / (float)LOW_W - 1.0f;
            const float rdx = dirX + planeX * camU, rdy = dirY + planeY * camU;
            const float invDx = (fabsf(rdx) > 1e-6f) ? 1.0f / rdx : 1e9f;
            const float invDy = (fabsf(rdy) > 1e-6f) ? 1.0f / rdy : 1e9f;
            float tH = 0, uH = 0;
            int side = 0;
            if (!hitBox2d(camX, camY, rdx, rdy, invDx, invDy, bx0, by0, bx1, by1, zbuf[x], tH, side, uH)) continue;
            zbuf[x] = tH;
            const int lmp = lampAt(camX + rdx * tH, camY + rdy * tH, tH);
            const int yTop = std::max(0, (int)(horizon - (boxH - eyeZ) * proj / tH));
            const int yBot = std::min(LOW_H, (int)(horizon + eyeZ * proj / tH));
            const float zStep = tH / proj;
            float z = eyeZ + (horizon - yTop) * zStep;
            const bool isLeg = (uH < 4.0f || uH > ((side == 0 || side == 1) ? f.w : f.h) - 4.0f);
            for (int y = yTop; y < yBot; y++, z -= zStep) {
                uint8_t col = K.d;
                if (f.kind == K_TABLE) {
                    if (z > boxH - 1.8f) col = (((int)uH & 7) == 0) ? K.V : K.w; // linen cloth edge
                    else if (z > boxH - 3.6f) col = K.d;                        // heavy apron rail
                    else if (isLeg) col = (uH < 1.5f) ? K.b : K.n;              // chamfered table leg
                    else continue;                                              // see under the table!
                } else if (f.kind == K_BED) {
                    if (z > boxH - 2.0f) col = (uH < 10.0f) ? K.c : ((((int)uH >> 2) & 1) ? K.I : K.Q);
                    else col = (z < 2.0f) ? K.n : K.b;
                } else {
                    col = (z > boxH - 2.2f) ? K.P : (isLeg ? K.d : ((((int)z & 3) == 0) ? K.D : K.g));
                }
                v.px[y][x] = col;
                v.light[y][x] = lightByte(lmp, side == 3 ? 2 : 0, 0);
            }
        }
    }

    // ---- 4. Z-buffered indoor billboards (Ida, the Copy, shadow self, table entity) ----
    Bill3d bills[16];
    int nb = 0;
    const auto pushIn = [&](float wx, float wy, float zBase, float wW, float hW, int kind, int extra = 0) {
        if (nb >= 16) return;
        const float dx = wx - camX, dy = wy - camY;
        const float fwd = dx * dirX + dy * dirY;
        if (fwd < 4.0f) return;
        const float side = -dx * dirY + dy * dirX;
        const float sx = LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f);
        bills[nb++] = {wx, wy, zBase, wW, hW, fwd, sx, kind, extra, 1};
    };

    for (int fi = 0; fi < nFix; fi++) {
        const Fixture &f = all[fi];
        if (f.kind == K_GIRL) pushIn((float)f.x, (float)f.y, 0.0f, 10.0f, 15.0f, B3_GIRL, k.named ? 1 : 0);
        else if (f.kind == K_COPY) pushIn((float)f.x, (float)f.y + 6.0f, 0.0f, 12.0f, 19.0f, B3_COPY, 0);
        else if (f.kind == K_TABLE && k.stage == L_TABLE) pushIn((float)f.x - 10.0f, (float)f.y + 2.0f, 0.0f, 18.0f, 40.0f, B3_TALL, 1);
    }
    if (b.room == R_LONG) {
        pushIn(b.shade, 30.0f, 0.0f, 12.0f, 19.0f, B3_COPY, 1);
    }

    std::sort(bills, bills + nb, [](const Bill3d &a, const Bill3d &b) { return a.depth > b.depth; });
    SilBuf3d &silIn = silBuf3d();
    silIn.begin();
    for (int bi = 0; bi < nb; bi++) {
        const Bill3d &sp = bills[bi];
        const int lmp = lampAt(sp.x, sp.y, sp.depth);
        // Subtle contact shadow strip on the floor beneath the figure.
        const int cyFoot = (int)(horizon + eyeZ * proj / sp.depth);
        const int halfFoot = std::max(2, std::min(16, (int)(sp.wWorld * 0.42f * proj / sp.depth)));
        if (cyFoot >= 0 && cyFoot < LOW_H) {
            for (int dx = -halfFoot; dx <= halfFoot; dx++) {
                const int px_ = (int)sp.sx + dx;
                if (px_ < 0 || px_ >= LOW_W || sp.depth >= zbuf[px_]) continue;
                v.light[cyFoot][px_] = (uint8_t)((v.light[cyFoot][px_] & 15) | (2 << 4));
            }
        }

        if (sp.kind == B3_GIRL) {
            static const char *const GIRL[15] = {
                "...hhhh..", "..hhhhhh.", ".hhhhhhhh", ".hhkkkkhh", ".hknkknkh", ".hkkkkkkh", ".hhkkkkh.", "..hxxxxh.",
                "..xxdxxx.", ".xxxxdxxx", ".kxxdxxxk", ".xxxxdxxx", "..zz.zz..", "..zz.zz..", "..nn.nn.."};
            static const Look IDA = {'q', 'y', 'c', 'k', BUN, 0}, LOST = {'F', 'V', 'v', 'w', BUN, 0};
            const Look &lk = sp.extra ? IDA : LOST;
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, 0, lmp, 0, [&](float u, float tv, uint8_t &col, int &) {
                char ch = GIRL[std::min(14, (int)(tv * 15))][std::min(8, (int)(u * 9))];
                if (ch == '.') return false;
                if (ch == 'h') ch = lk.hair;
                else if (ch == 'x') ch = lk.shirt;
                else if (ch == 'z') ch = lk.legs;
                else if (ch == 'k') ch = lk.skin;
                col = inkFast3d(ch); return true;
            }, fov, proj, &silIn, false);
        } else if (sp.kind == B3_COPY) {
            const Look &lk = LOOKS[FOLK];
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, 0, std::max(lmp, 4), 0, [&](float u, float tv, uint8_t &col, int &) {
                const int iy = std::min(18, (int)(tv * 19)), ix = std::min(11, (int)(u * 12));
                char ch = '.';
                if (iy < lk.rows) ch = lk.hat[iy][ix];
                if (ch == '.' && iy >= 2) ch = FRONT[std::min(16, iy - 2)][ix];
                if (ch == '.') return false;
                if (ch == 'h') ch = lk.hair;
                else if (ch == 'x') ch = lk.shirt;
                else if (ch == 'z') ch = lk.legs;
                else if (ch == 'k') ch = lk.skin;
                if (iy == 6 && (ix == 3 || ix == 4 || ix == 7 || ix == 8)) ch = 'N';
                if (iy == 9 && ix >= 5 && ix <= 7) ch = 'N';
                col = inkFast3d(ch); return true;
            }, fov, proj, &silIn, true);
        } else if (sp.kind == B3_TALL) {
            drawSprite3d(v, zbuf, sp, horizon, eyeZ, 0, 0, 0, [&](float u, float tv, uint8_t &col, int &lmp2) {
                const float x = (u - 0.5f) * 2.0f;
                if (tv < 0.22f) {
                    if (x * x * 4.5f + ((tv - 0.11f) / 0.11f) * ((tv - 0.11f) / 0.11f) > 1.0f) return false;
                    if (fabsf(tv - 0.09f) < 0.02f && (fabsf(x + 0.15f) < 0.08f || fabsf(x - 0.15f) < 0.08f)) {
                        col = K.W; lmp2 = 15; return true;
                    }
                    col = K.N; return true;
                }
                if (fabsf(x) < (tv < 0.42f ? 0.5f : 0.28f)) { col = K.N; return true; }
                return false;
            }, fov, proj, &silIn, true);
        }
    }

    // Selective 1-px silhouette rims & cold floor-hugging cellar mist for Below the Light.
    silIn.applyAndClear(v, zbuf, K, true, false, true, 185.0f);
    {
        const bool dampRoom = (b.room == R_HALL || b.room == R_LONG || b.room == R_PANTRY || b.room == R_STAIR);
        const float fogDens = (b.room == R_LONG) ? 0.42f : (dampRoom ? 0.30f : 0.14f);
        const float fogH = (b.room == R_LONG) ? 4.8f : (dampRoom ? 4.2f : 3.2f);
        applyHeightFog3d(v, zbuf, K, horizon, hy, eyeZ, proj, g.time, fogH, true, false, true, fogDens);
    }

    // ---- 5. Ceiling water drips & golden light dust motes ----
    if (b.room == R_HALL || b.room == R_LONG || b.room == R_PANTRY || b.room == R_STAIR) {
        const int drips = (b.room == R_LONG) ? 10 : 6;
        for (int di = 0; di < drips; di++) {
            const float dxw = 18.0f + (float)(hash3d(di, b.room * 31 + 7) % std::max(1, rw - 36));
            const float dyw = 10.0f + (float)(hash3d(di, b.room * 31 + 19) % std::max(1, rh - 20));
            const float dx = dxw - camX, dy = dyw - camY;
            const float fwd = dx * dirX + dy * dirY;
            if (fwd < 6.0f || fwd > 240.0f) continue;
            const float side = -dx * dirY + dy * dirX;
            const int sx = (int)(LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f));
            if (sx < 2 || sx >= LOW_W - 2 || fwd >= zbuf[sx]) continue;
            const float cycle = fmodf(g.time * 0.65f + di * 0.37f, 1.0f);
            if (cycle < 0.72f) {
                const float frac = cycle / 0.72f;
                const float dz = ceilH - frac * frac * ceilH;
                const int sy = (int)(horizon - (dz - eyeZ) * proj / fwd);
                if (sy >= 1 && sy < LOW_H - 1) {
                    const int lmp = lampAt(dxw, dyw, fwd);
                    v.px[sy][sx] = (lmp >= 10) ? K.c : K.I;
                    if (sy > 1) v.px[sy - 1][sx] = K.Q;
                    setLamp3d(v.light[sy][sx], std::max(lmp, 6));
                }
            } else {
                // Brief expanding floor splash ring.
                const int sy = (int)(horizon + eyeZ * proj / fwd);
                const int spread = 1 + (int)((cycle - 0.72f) * 14.0f);
                if (sy >= 1 && sy < LOW_H - 1) {
                    if (sx - spread >= 0) v.px[sy][sx - spread] = K.I;
                    if (sx + spread < LOW_W) v.px[sy][sx + spread] = K.I;
                }
            }
        }
    }

    // Floating illuminated dust motes drifting through the lantern / door-crack light pool.
    {
        const float anchorX = hasStatic ? sLx : camX + dirX * 36.0f;
        const float anchorY = hasStatic ? sLy : camY + dirY * 36.0f;
        for (int mi = 0; mi < 18; mi++) {
            const bool nearStatic = hasStatic && (mi < 10);
            const float baseX = nearStatic ? anchorX : (camX + dirX * 32.0f);
            const float baseY = nearStatic ? anchorY : (camY + dirY * 32.0f);
            const float spread = nearStatic ? 36.0f : 44.0f;
            const float wx = baseX + ((int)(hash3d(mi, 601) % 100) - 50) * (spread * 0.02f) + sinf(g.time * 0.55f + mi * 1.7f) * 5.0f;
            const float wy = baseY + ((int)(hash3d(mi, 607) % 100) - 50) * (spread * 0.02f) + cosf(g.time * 0.45f + mi * 2.1f) * 4.0f;
            const float wz = 5.0f + (hash3d(mi, 613) % (int)std::max(10.0f, ceilH - 10.0f)) + sinf(g.time * 0.9f + mi * 1.3f) * 3.0f;
            const float dx = wx - camX, dy = wy - camY;
            const float fwd = dx * dirX + dy * dirY;
            if (fwd < 6.0f || fwd > 220.0f) continue;
            const float side = -dx * dirY + dy * dirX;
            const int sx = (int)(LOW_W * 0.5f + (side / (fwd * fov)) * (LOW_W * 0.5f));
            const int sy = (int)(horizon - (wz - eyeZ) * proj / fwd);
            if (sx < 1 || sx >= LOW_W - 1 || sy < 1 || sy >= LOW_H - 1 || fwd >= zbuf[sx]) continue;
            const int lmp = lampAt(wx, wy, fwd);
            if (lmp < 5) continue;
            const float shimmer = sinf(g.time * 2.1f + mi * 2.9f);
            if (shimmer < -0.25f) continue;
            v.px[sy][sx] = (shimmer > 0.55f && lmp >= 10) ? K.Y : (lmp >= 9 ? K.c : K.B);
            setLamp3d(v.light[sy][sx], std::min(15, lmp + 3));
        }
    }

    // Minimal crosshair & mode badge indoors.
    v.dot(LOW_W / 2, LOW_H / 2, K.C);
    v.panel(LOW_W - 68, 4, 64, 13);
    v.text("3D Tab:2D", 9, LOW_W - 64, 7, 'B');
}

}  // namespace isle
