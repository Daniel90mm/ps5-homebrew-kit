// The island as a world in light: finds what a pixel sees, and lights it. guides/renderer.md has the plan and the cost.
// The processor's side (scene_world.h) fills Scene and the tables of Land. The chip makes six passes (scene.cl), each a function
// here: scene_near, scene_find, scene_light, scene_mirror, scene_air, scene_finish. In one piece they need too many registers.
// Sky, ground, people and beam can come from their own header with -DLOOK_SKY and so on; without it a simple stand-in is used.
#pragma once
#include "gpuc.h"

enum { TILES_X = 64, TILES_Z = 44, GROUND_X = 512, GROUND_Z = 352, VOXELS_X = 256, VOXELS_Y = 48, VOXELS_Z = 176,
       MOST_THINGS = 400, MOST_LAMPS = 24, MOST_MOVERS = 24, NEAR_SIZE = 8, UI_X = 480, UI_Y = 270, TV_X = 1920, TV_Y = 1080 };
#define TILE_M 2.0f
#define GROUND_M 0.25f
#define PAVED_M 70.0f     // north of this the roads are laid with stone (View::PAVED)
#define VOXEL_M 0.5f
#define FAR 400.0f

typedef enum ThingKind { A_HOUSE, A_TOWER, A_WELL, A_STALL, A_ANVIL, A_LAMP, A_TREE, A_PINE, A_GIANT, A_ROCK, A_DOCK, A_HULL, A_BOAT, A_RADIO } ThingKind;
typedef enum MoverKind { M_PERSON, M_PARROT, M_TALL, M_FIND, M_PAGE } MoverKind;

// What stands still. at: x, y, z of its middle on the ground, and the way its front looks (radians, 0 is +z, positive to +x).
typedef struct Solid { float4 at; float radius, height; uint kind, style; } Solid;
// What moves. pose: walk phase (radians), speed 0 to 1, mouth 0 to 1, blink 0 to 1. mind: feeling (Feel in relay.h), arm, head yaw, pitch.
typedef struct Mover { float4 at, pose, mind; float radius, height; uint kind, who; } Mover;
typedef struct Lamp { float4 at, color; } Lamp;      // at.w: how far it reaches in metres. The colour is linear light at one metre.

typedef struct Scene {
    Frame frame;
    uint movers, lamps, lit, classic;                // lit: the lighthouse works; classic: only the game's old picture
    uint glow, burning, spare[2];                    // lamps, a bit each: whose light in the air the eye may see, and all that burn
    float4 beam_from, beam_dir;                      // the lamp room; beam_dir.w: strength
    float4 house[8];                                 // light in the windows 0 to 1, door 0 to 1
    float4 focus;                                    // talk: distance of the speaker, strength 0 to 1, letterbox 0 to 1, vignette
    Lamp lamp[MOST_LAMPS];
    Mover mover[MOST_MOVERS];
} Scene;

typedef struct Land {
    GLOBAL const Scene *scene;
    GLOBAL const uint *ground;                       // GROUND_X x GROUND_Z: height (16 bits), trodden 6, stones 5, sand 5
    GLOBAL const uint2 *volume;                      // the 8 distances at the corners of each voxel, a byte each
    GLOBAL const uint2 *solid;                       // the same without the ground
    GLOBAL const uint4 *cells;                       // for each tile up to 8 things, 16 bits each, 0: no more
    GLOBAL const Solid *things;
    GLOBAL const uint2 *shade;                       // for each tile: 4 lamps, 8 bits each (255: none), and the movers near it
} Land;

#ifdef COUNT_STEPS                                   // laptop only: how often each part runs (scene_preview.c knows what each costs)
enum { C_VOLUME, C_EXACT, C_THING, C_MOVER = C_THING + 14, C_THING_LOOK = C_MOVER + 5, C_MOVER_LOOK = C_THING_LOOK + 14, C_GROUND_LOOK = C_MOVER_LOOK + 5, C_BUMP,
       C_LAMP, C_SKY, C_SEA, C_SEA_NORMAL, C_AIR, C_MARCH, C_GLOW, C_HEAD, C_LEGS, COUNTERS };
static _Thread_local uint count[COUNTERS];
#define COUNT(what) count[what]++
#else
#define COUNT(what)
#endif

// ---- Small distances ----
FN float box3(float3 p, float x, float y, float z)
{
    const float3 q = f3(g_abs(p.x) - x, g_abs(p.y) - y, g_abs(p.z) - z);
    return length3(max3(q, 0.0f)) + g_min(g_max(q.x, g_max(q.y, q.z)), 0.0f);
}
FN float stick(float3 p, float3 a, float3 b, float ra, float rb)  // a rod with round ends
{
    const float3 ab = b - a, ap = p - a;
    const float h = g_sat(dot3(ap, ab) / g_max(dot3(ab, ab), 1e-5f));
    return length3(ap - ab * h) - g_mix(ra, rb, h);
}
FN float egg(float3 p, float x, float y, float z)
{
    const float3 q = f3(p.x / x, p.y / y, p.z / z);
    return (length3(q) - 1.0f) * g_min(x, g_min(y, z));
}
FN float tube(float3 p, float r, float half_)        // upright
{
    const float a = length2(p.xz) - r, b = g_abs(p.y) - half_;
    return g_min(g_max(a, b), 0.0f) + length2(f2(g_max(a, 0.0f), g_max(b, 0.0f)));
}
FN float blend(float a, float b, float k)            // the smaller one, with a soft seam
{
    const float h = g_max(k - g_abs(a - b), 0.0f) / k;
    return g_min(a, b) - h * h * k * 0.25f;
}
FN float2 turn2(float2 p, float a) { const float c = g_cos(a), s = g_sin(a); return f2(p.x * c - p.y * s, p.x * s + p.y * c); }
FN float3 one_of(uint i, float3 a, float3 b, float3 c, float3 d, float3 e, float3 f) { return i == 0u ? a : i == 1u ? b : i == 2u ? c : i == 3u ? d : i == 4u ? e : f; }  // a table would need memory outside the code
FN Surface matter(float r, float g, float b, float rough) { Surface s; s.color = f3(r, g, b); s.rough = rough; s.glow = 0.0f; s.wet = 0.0f; return s; }
FN float grain2(float2 p) { return 0.6f * noise2(p) + 0.4f * noise2(p * 2.7f + 11.0f); }

// ---- Sky (sky.h) ----
FN float by_day(Frame f) { return g_smooth(-0.12f, 0.30f, f.sun.y); }
FN float by_dusk(Frame f) { return g_smooth(-0.32f, -0.02f, f.sun.y) * (1.0f - g_smooth(0.06f, 0.42f, f.sun.y)); }
#ifdef LOOK_SKY
#include "sky.h"
#else
FN float3 sky_ambient(Frame f, float3 n)
{
    const float day = by_day(f), dusk = by_dusk(f), up = n.y * 0.5f + 0.5f, toward = g_sat(dot3(n, f3(f.sun.x, 0.0f, f.sun.z)) * 0.6f + 0.4f);
    float3 top = mix3(f3(0.013f, 0.036f, 0.050f), f3(0.30f, 0.46f, 0.66f), day), low = mix3(f3(0.006f, 0.015f, 0.018f), f3(0.20f, 0.19f, 0.15f), day);
    top += f3(0.030f, 0.055f, 0.085f) * dusk; low += f3(0.10f, 0.045f, 0.030f) * (dusk * toward);
    return mix3(low, top, up) * (1.0f - 0.35f * f.storm);
}
FN float3 sky_light(Frame f, float3 d)
{
    const float day = by_day(f), dusk = by_dusk(f), h = g_sat(d.y), low = g_exp(-h * 5.0f);
    const float toward = g_sat((d.x * f.sun.x + d.z * f.sun.z) * g_rsqrt(g_max((d.x * d.x + d.z * d.z) * (f.sun.x * f.sun.x + f.sun.z * f.sun.z), 1e-6f)) * 0.5f + 0.5f);
    float3 c = mix3(f3(0.0045f, 0.0145f, 0.024f), f3(0.13f, 0.31f, 0.58f), day);
    c = mix3(c, mix3(f3(0.013f, 0.040f, 0.050f), f3(0.56f, 0.71f, 0.76f), day), low);
    c += (f3(0.012f, 0.045f, 0.075f) + f3(0.030f, 0.075f, 0.080f) * low) * dusk;
    c += (f3(0.95f, 0.30f, 0.085f) * g_exp(-h * 11.0f) + f3(0.34f, 0.10f, 0.10f) * g_exp(-h * 4.0f)) * (dusk * toward * toward * toward * 0.75f);
    const float sun = dot3(d, f.sun), moon = dot3(d, f.moon), night = 1.0f - g_smooth(-0.22f, 0.02f, f.sun.y);
    c += f3(1.0f, 0.62f, 0.30f) * ((g_pow(g_sat(sun), 700.0f) * 14.0f + g_pow(g_sat(sun), 12.0f) * 0.16f) * g_smooth(-0.10f, 0.0f, f.sun.y));
    float clouds = 0.0f, thin = 0.0f;
    if (d.y > 0.015f) {
        const float2 p = d.xz * (1.0f / (d.y + 0.14f)) + f2(f.time * 0.006f * (1.0f + f.wind * 0.2f), 0.0f);
        const float n = 0.5f * noise2(p * 1.3f) + 0.27f * noise2(p * 3.1f + 7.0f) + 0.15f * noise2(p * 7.3f) + 0.08f * noise2(p * 16.0f);
        const float edge = 0.60f - 0.34f * f.storm - 0.10f * f.fog;
        clouds = g_smooth(edge, edge + 0.22f, n) * g_smooth(0.015f, 0.12f, d.y); thin = g_smooth(edge + 0.30f, edge, n);
    }
    if (night > 0.0f && d.y > 0.0f) {
        const float2 q = f2(d.x, d.z) * (170.0f / (1.0f + d.y));
        const uint2 at = (uint2){(uint)(int)g_floor(q.x), (uint)(int)g_floor(q.y)};
        const uint r = hash2(at.x, at.y);
        const float2 in = f2(g_fract(q.x) - 0.25f - 0.5f * unit(r), g_fract(q.y) - 0.25f - 0.5f * unit(hash1(r)));
        const float star = (r & 63u) == 0u ? g_smooth(0.20f, 0.0f, length2(in)) * (0.12f + 1.2f * unit(r * 7u) * unit(r * 13u)) * (0.8f + 0.2f * g_sin(f.time * 3.0f + (float)(r & 63u))) : 0.0f;
        c += f3(0.30f, 0.36f, 0.36f) * (star * night * (1.0f - clouds) * g_smooth(0.02f, 0.25f, d.y));
        const float disk = g_smooth(0.99955f, 0.99965f, moon);
        const float face = 0.75f + 0.25f * noise2(f2(dot3(d, f3(1, 0, 0)), d.y) * 160.0f);
        c += (f3(0.86f, 0.92f, 0.82f) * (disk * face * 0.55f) + f3(0.045f, 0.10f, 0.11f) * (g_pow(g_sat(moon), 90.0f) + 0.35f * g_pow(g_sat(moon), 9.0f))) * (night * (1.0f - clouds * 0.8f));
    }
    const float3 lit = mix3(mix3(f3(0.012f, 0.030f, 0.037f), f3(0.74f, 0.74f, 0.72f), day), f3(0.75f, 0.23f, 0.12f), dusk * toward * toward * 0.7f)
                       + f3(0.09f, 0.16f, 0.16f) * (night * thin * g_pow(g_sat(moon), 10.0f));
    return mix3(c, lit * (0.62f + 0.38f * thin) * (1.0f - 0.55f * f.storm), clouds * 0.85f);
}
#endif
FN float3 key_way(Frame f) { return f.sun.y > -0.03f ? f.sun : f.moon; }  // the sun, or else the moon
FN float3 key_light(Frame f)
{
    const float s = f.sun.y, clear = 1.0f - 0.75f * f.storm - 0.35f * f.fog * (1.0f - f.storm);
    if (s > -0.03f) return mix3(f3(1.55f, 0.55f, 0.20f), f3(2.9f, 2.6f, 2.2f), g_smooth(0.02f, 0.45f, s)) * (g_smooth(-0.03f, 0.10f, s) * clear);
    return f3(0.070f, 0.155f, 0.180f) * (g_smooth(-0.03f, -0.22f, s) * clear);
}

// ---- Ground (ground.h) ----
typedef struct Soil { float height, trodden, stones, sand; } Soil;
FN Soil soil_at(Land l, float2 xz)
{
    const float x = g_clamp(xz.x * (1.0f / GROUND_M), 0.0f, GROUND_X - 1.01f), z = g_clamp(xz.y * (1.0f / GROUND_M), 0.0f, GROUND_Z - 1.01f);
    const float ix = g_floor(x), iz = g_floor(z), u = x - ix, v = z - iz;
    const uint at = (uint)iz * GROUND_X + (uint)ix;
    const uint a = l.ground[at], b = l.ground[at + 1], c = l.ground[at + GROUND_X], d = l.ground[at + GROUND_X + 1];
    const float wa = (1.0f - u) * (1.0f - v), wb = u * (1.0f - v), wc = (1.0f - u) * v, wd = u * v;
    Soil s;
    s.height = (wa * (float)(a & 0xffffu) + wb * (float)(b & 0xffffu) + wc * (float)(c & 0xffffu) + wd * (float)(d & 0xffffu)) * (16.0f / 65535.0f) - 4.0f;
    s.trodden = (wa * (float)(a >> 16 & 63u) + wb * (float)(b >> 16 & 63u) + wc * (float)(c >> 16 & 63u) + wd * (float)(d >> 16 & 63u)) * (1.0f / 63.0f);
    s.stones = (wa * (float)(a >> 22 & 31u) + wb * (float)(b >> 22 & 31u) + wc * (float)(c >> 22 & 31u) + wd * (float)(d >> 22 & 31u)) * (1.0f / 31.0f);
    s.sand = (wa * (float)(a >> 27) + wb * (float)(b >> 27) + wc * (float)(c >> 27) + wd * (float)(d >> 27)) * (1.0f / 31.0f);
    return s;
}
FN float height_at(Land l, float2 xz)
{
    const float x = g_clamp(xz.x * (1.0f / GROUND_M), 0.0f, GROUND_X - 1.01f), z = g_clamp(xz.y * (1.0f / GROUND_M), 0.0f, GROUND_Z - 1.01f);
    const float ix = g_floor(x), iz = g_floor(z), u = x - ix, v = z - iz;
    const uint at = (uint)iz * GROUND_X + (uint)ix;
    const float a = (float)(l.ground[at] & 0xffffu), b = (float)(l.ground[at + 1] & 0xffffu), c = (float)(l.ground[at + GROUND_X] & 0xffffu), d = (float)(l.ground[at + GROUND_X + 1] & 0xffffu);
    return g_mix(g_mix(a, b, u), g_mix(c, d, u), v) * (16.0f / 65535.0f) - 4.0f;
}
#ifdef LOOK_GROUND
#include "ground.h"
#else
FN float3 cobble(float2 p)                           // the nearest stone: distance to its edge, and its own number
{
    p = p * 2.6f; p.x += 0.5f * (float)((int)g_floor(p.y) & 1);
    const float cx = g_floor(p.x), cy = g_floor(p.y);
    const uint r = hash2((uint)(int)cx, (uint)(int)cy);
    const float2 q = f2(p.x - cx - 0.5f + 0.12f * (unit(r) - 0.5f), p.y - cy - 0.5f + 0.12f * (unit(r * 3u) - 0.5f));
    const float2 a = f2(g_abs(q.x) - 0.24f, g_abs(q.y) - 0.24f);
    return f3(0.20f - length2(f2(g_max(a.x, 0.0f), g_max(a.y, 0.0f))) - g_min(g_max(a.x, a.y), 0.0f) * 0.4f, unit(r * 5u), unit(r * 11u));
}
FN float slabs_at(float2 p, Soil s) { return p.y < PAVED_M && s.stones < 0.3f ? s.trodden : 0.0f; }   // where the road is laid with flat stones
FN float3 slab(float2 p) { return cobble(p * 0.40f + f2(noise2(p * 0.9f), noise2(p * 0.9f + 31.0f)) * 0.28f); }  // of all shapes
FN float ground_detail(Frame f, float2 p, Soil s)    // metres on top of the height field
{
    const float grass = (1.0f - s.trodden) * (1.0f - s.sand);
    float h = 0.0f;
    if (grass > 0.05f) h += grass * (0.10f * noise2(p * 2.3f) + 0.055f * noise2(f2(p.x * 9.0f + g_sin(p.y * 3.0f + f.time) * 0.15f, p.y * 9.0f)));
    if (s.stones > 0.3f) h += g_smooth(0.0f, 0.10f, cobble(p).x) * 0.035f * s.stones;
    else if (slabs_at(p, s) > 0.4f) h += g_smooth(0.0f, 0.05f, slab(p).x) * 0.04f;
    else if (s.sand > 0.2f) h += 0.018f * s.sand * g_sin(p.x * 9.0f + 5.0f * noise2(p * 1.1f) + p.y * 5.0f);
    return h;
}
FN Surface ground_surface(Frame f, float3 p, float3 n, Soil s)
{
    const float a = noise2(p.xz * 0.23f), b = grain2(p.xz * 1.7f), c = noise2(p.xz * 13.0f), t = b * 0.7f + c * 0.3f;
    float3 grass = mix3(f3(0.030f, 0.095f, 0.050f), f3(0.17f, 0.28f, 0.085f), g_smooth(0.25f, 0.85f, a * 0.55f + t * 0.45f));
    grass = mix3(grass, f3(0.26f, 0.24f, 0.09f), 0.45f * g_smooth(0.55f, 0.9f, noise2(p.xz * 0.11f + 40.0f)));
    const float3 sand = mix3(f3(0.47f, 0.34f, 0.19f), f3(0.66f, 0.52f, 0.32f), t);
    const float3 track = mix3(f3(0.23f, 0.155f, 0.092f), f3(0.38f, 0.28f, 0.17f), t);
    Surface o = matter(0, 0, 0, 0.95f);
    o.color = mix3(grass, sand, g_smooth(0.35f, 0.65f, s.sand + (b - 0.5f) * 0.5f));
    o.color = mix3(o.color, track, g_smooth(0.35f, 0.70f, s.trodden + (b - 0.5f) * 0.5f));
    if (s.stones > 0.3f) {
        const float3 k = cobble(p.xz);
        const float3 stone = mix3(f3(0.20f, 0.21f, 0.20f), f3(0.36f, 0.33f, 0.28f), k.y) * (0.8f + 0.4f * c);
        o.color = mix3(o.color, mix3(f3(0.085f, 0.095f, 0.070f), stone, g_smooth(0.0f, 0.07f, k.x)), g_smooth(0.35f, 0.6f, s.stones + (b - 0.5f) * 0.4f));
        o.rough = 0.7f;
    } else if (slabs_at(p.xz, s) > 0.3f) {           // flat stones with grass between them
        const float3 k = slab(p.xz);
        const float3 stone = mix3(f3(0.25f, 0.24f, 0.21f), f3(0.40f, 0.36f, 0.29f), k.y) * (0.8f + 0.4f * t);
        o.color = mix3(o.color, mix3(grass * 0.8f, stone, g_smooth(0.0f, 0.03f, k.x)), g_smooth(0.35f, 0.6f, s.trodden + (b - 0.5f) * 0.4f));
        o.rough = 0.75f;
    }
    const float steep = g_smooth(0.80f, 0.62f, n.y);
    o.color = mix3(o.color, mix3(f3(0.13f, 0.15f, 0.145f), f3(0.30f, 0.30f, 0.27f), t), steep);
    const float shore = g_smooth(0.42f, 0.10f, p.y + 0.10f * b);
    o.color = o.color * (1.0f - 0.45f * shore);
    const float pool = f.storm * g_smooth(0.45f, 0.62f, noise2(p.xz * 0.9f + 5.0f)) * g_max(s.trodden, s.stones) * g_smooth(0.9f, 0.98f, n.y);
    o.color = o.color * (1.0f - 0.35f * f.storm);
    o.rough = g_mix(o.rough, 0.35f, 0.7f * g_max(shore, f.storm));
    o.wet = g_max(pool, 0.55f * shore);
    return o;
}
#endif

// ---- Sea (the waves of sea.h show as rows from this height; its surf is here) ----
FN float sea_height(Frame f, float2 p)
{
    const float w = 0.03f + 0.012f * f.wind + 0.30f * f.storm;
    return w * (g_sin(p.x * 0.55f + p.y * 0.21f - f.time * 1.3f) + 0.6f * g_sin(p.y * 0.80f - p.x * 0.34f - f.time * 1.7f)) * 0.6f;
}
FN float3 sea_normal(Frame f, float2 p, float far)
{
    const float2 a = p * 0.9f + f2(-f.time * 0.55f, f.time * 0.2f), b = p * 2.3f + f2(-f.time * 0.9f, -f.time * 0.4f), c = p * 7.0f + f2(-f.time * 1.6f, f.time);
    const float fine = 1.0f / (1.0f + far * 0.05f), e = 0.25f;
    const float h0 = noise2(a) + 0.40f * noise2(b) + 0.11f * fine * noise2(c);
    const float hx = noise2(a + f2(e * 0.9f, 0)) + 0.40f * noise2(b + f2(e * 2.3f, 0)) + 0.11f * fine * noise2(c + f2(e * 7.0f, 0));
    const float hz = noise2(a + f2(0, e * 0.9f)) + 0.40f * noise2(b + f2(0, e * 2.3f)) + 0.11f * fine * noise2(c + f2(0, e * 7.0f));
    const float w = (0.10f + 0.010f * f.wind + 0.30f * f.storm) * (0.35f + 0.65f / (1.0f + far * 0.012f)) / e;
    return normal3(f3((h0 - hx) * w, 1.0f, (h0 - hz) * w));
}
FN float3 sea_shade(Frame f, float3 p, float3 d, float depth, float3 reflected)
{
    const float3 n = sea_normal(f, p.xz, length3(p - f.eye));
    const float face = g_sat(-dot3(d, n)), m = 1.0f - face, fresnel = 0.02f + 0.98f * m * m * m * m * m;
    const float3 light = sky_ambient(f, f3(0, 1, 0)) + key_light(f) * (0.35f * g_sat(key_way(f).y));
    const float3 deep = mix3(f3(0.10f, 0.42f, 0.38f), f3(0.012f, 0.085f, 0.11f), g_sat(depth * 0.45f));
    const float3 bed = f3(0.40f, 0.33f, 0.21f) * g_exp(-depth * 2.2f);
    float3 c = mix3((deep * 0.55f + bed) * light, reflected, fresnel);
    const float3 half_ = normal3(key_way(f) - d);
    c += key_light(f) * (g_pow(g_sat(dot3(n, half_)), 260.0f) * 5.0f);
    const float swell = 0.5f + 0.5f * g_sin(f.time * 0.8f - depth * 5.0f + 4.0f * noise2(p.xz * 0.35f));
    const float lace = g_smooth(0.42f, 0.75f, noise2(p.xz * 3.2f + f2(f.time * 0.12f, 0)) * 0.6f + swell * 0.5f);
    const float torn = 0.6f * noise2(p.xz * 1.9f - f2(f.time * 0.11f, 0)) + 0.4f * noise2(p.xz * 5.3f + f2(0, f.time * 0.17f));
    float foam = g_max(g_smooth(0.75f, 0.05f, depth) * lace, g_smooth(0.16f + 0.10f * swell, 0.02f, depth) * g_smooth(0.30f, 0.58f, torn));
    foam = g_max(foam, f.storm * g_smooth(0.72f, 0.88f, noise2(p.xz * f2(0.5f, 0.9f) + f2(-f.time * 0.5f, 0)) * 0.7f + 0.3f * noise2(p.xz * 5.0f)));
    return mix3(c, light * 0.75f, g_sat(foam) * 0.8f);
}

// ---- Houses, tower, lamps, dock, boats (houses.h) ----
#include "scene_houses.h"
FN float small_distance(uint kind, uint style, float3 p)
{
    if (kind == A_LAMP) {
        float d = stick(p, f3(0, 0, 0), f3(0, 2.35f, 0), 0.075f, 0.045f);
        d = g_min(d, tube(p - f3(0, 0.12f, 0), 0.14f, 0.12f) - 0.02f);
        d = g_min(d, box3(p - f3(0, 2.62f, 0), 0.125f, 0.19f, 0.125f) - 0.015f);
        return g_min(d, g_max((length2(p.xz) + (p.y - 3.05f) * 0.9f) * 0.74f, 2.80f - p.y));
    }
    if (kind == A_WELL) {
        float d = g_max(tube(p - f3(0, -0.20f, 0), 1.35f, 1.05f) - 0.05f, -(length2(p.xz) - 1.02f));   // the wall goes down into the shaft
        d = g_min(d, tube(p - f3(0, -1.20f, 0), 1.10f, 0.25f));                                      // the water
        d = g_min(d, box3(f3(g_abs(p.x) - 1.2f, p.y - 1.35f, p.z), 0.075f, 1.25f, 0.075f));
        d = g_min(d, stick(f3(p.x, p.y - 1.95f, p.z), f3(-1.2f, 0, 0), f3(1.2f, 0, 0), 0.09f, 0.09f));
        const float roof = (g_abs(p.z) * 0.62f + (p.y - 3.25f)) * 0.85f;
        d = g_min(d, g_max(g_max(g_abs(roof) - 0.06f, g_abs(p.x) - 1.65f), g_abs(p.z) - 1.15f));
        d = g_min(d, stick(p, f3(0.2f, 1.95f, 0), f3(0.2f, 1.25f, 0), 0.015f, 0.015f));
        return g_min(d, tube(p - f3(0.2f, 1.10f, 0), 0.17f, 0.16f));
    }
    if (kind == A_STALL) {
        float d = box3(p - f3(0, 0.85f, 0), 0.95f, 0.06f, 0.50f);
        d = g_min(d, box3(p - f3(0, 0.45f, 0.42f), 0.92f, 0.40f, 0.03f));
        d = g_min(d, box3(f3(g_abs(p.x) - 0.90f, p.y - 1.1f, g_abs(p.z) - 0.45f), 0.04f, 1.1f, 0.04f));
        const float cloth = (p.y - 2.25f + 0.30f * p.z + 0.05f * g_cos(p.x * 9.8f)) * 0.9f;
        d = g_min(d, g_max(g_abs(cloth) - 0.03f, g_max(g_abs(p.x) - 1.1f, g_abs(p.z) - 0.80f)));
        const float3 q = f3(p.x - 0.32f * g_clamp(g_floor(p.x / 0.32f + 0.5f), -2.0f, 2.0f), p.y - 0.98f, p.z);
        return g_min(d, egg(q, 0.13f, 0.10f, 0.20f));
    }
    if (kind == A_ANVIL) {
        float d = tube(p - f3(0, 0.28f, 0), 0.30f, 0.28f) - 0.02f;
        d = g_min(d, box3(p - f3(0, 0.68f, 0), 0.10f, 0.12f, 0.09f)); d = g_min(d, box3(p - f3(0, 0.88f, 0), 0.30f, 0.08f, 0.13f) - 0.01f);
        return g_min(d, stick(p, f3(-0.28f, 0.90f, 0), f3(-0.58f, 0.92f, 0), 0.08f, 0.02f));
    }
    if (kind == A_ROCK) {
        const float k = (float)(style & 7u) * 0.4f;
        const float d = blend(egg(p - f3(0, 0.25f, 0), 0.95f, 0.70f + 0.05f * k, 0.75f), egg(p - f3(0.45f, 0.1f, 0.35f), 0.55f, 0.45f, 0.50f), 0.2f);
        return (d + 0.05f * g_sin(p.x * 5.0f + k) * g_sin(p.y * 6.0f) * g_sin(p.z * 5.0f + k)) * 0.8f;
    }
    if (kind == A_DOCK) {                            // one tile of it; style: which sides end over the sea
        const float gap = g_abs(g_fract(p.x * 3.5f) - 0.5f) * 0.02f;
        float d = box3(p, 1.01f, 0.06f, 1.01f) + gap;
        d = g_min(d, box3(f3(p.x, p.y + 0.16f, g_abs(p.z) - 0.75f), 1.01f, 0.09f, 0.07f));
        if (style & 1u) d = g_min(d, stick(f3(p.x - 0.8f, p.y, p.z), f3(0, -2.4f, -0.97f), f3(0.02f, 0.62f, -0.97f), 0.12f, 0.10f));
        if (style & 2u) d = g_min(d, stick(f3(p.x + 0.8f, p.y, p.z), f3(0, -2.4f, 0.97f), f3(0.02f, 0.62f, 0.97f), 0.12f, 0.10f));
        return d;
    }
    if (kind == A_HULL || kind == A_BOAT) {          // a rowing boat along x; HULL lies upside down
        const float3 q = kind == A_HULL ? f3(p.x, 0.75f - p.y, p.z) : f3(p.x, p.y, p.z);
        const float u = q.x / 2.1f, half_ = 0.82f * g_sqrt(g_max(1.0f - u * u, 0.0f)) * (0.72f + 0.28f * g_sat(q.y / 0.7f)), sheer = 0.62f + 0.22f * u * u;
        const float body = g_max(length2(f2(q.z / g_max(half_, 0.08f), g_min(q.y - 0.62f, 0.0f) / 0.66f)) - 1.0f, 0.0f - 1.0f) * g_max(half_, 0.08f) * 0.65f;
        float d = g_max(g_max(g_abs(body) - 0.035f, q.y - sheer), g_abs(q.x) - 2.1f);
        if (kind == A_BOAT) d = g_min(d, box3(f3(g_abs(q.x - 0.1f) - 0.65f, q.y - 0.42f, q.z), 0.13f, 0.025f, 0.62f));
        return d * 0.85f;
    }
    float d = box3(p - f3(0, 0.40f, 0), 0.42f, 0.03f, 0.30f);                   // the radio on its crate
    d = g_min(d, box3(p - f3(0, 0.19f, 0), 0.34f, 0.18f, 0.25f)); d = g_min(d, box3(p - f3(0, 0.62f, 0), 0.26f, 0.17f, 0.14f) - 0.02f);
    return g_min(d, stick(p, f3(0.2f, 0.75f, 0), f3(0.42f, 1.65f, 0), 0.012f, 0.008f));
}
FN Surface small_surface(uint kind, uint style, float3 p, float3 n, float light)
{
    const float t = grain2(f2(p.x * 3.0f + p.z * 2.0f, p.y * 5.0f));
    const Surface wood = matter(0.24f + 0.13f * t, 0.155f + 0.085f * t, 0.085f + 0.045f * t, 0.9f);
    if (kind == A_LAMP) {
        if (g_abs(p.y - 2.62f) < 0.17f && g_max(g_abs(p.x), g_abs(p.z)) > 0.05f && g_abs(g_abs(p.x) - g_abs(p.z)) > 0.018f) {
            Surface s = matter(1.0f, 0.43f, 0.11f, 0.2f); s.glow = 0.50f * light; if (light < 0.05f) s.color = f3(0.15f, 0.18f, 0.17f); return s;
        }
        return matter(0.045f, 0.055f, 0.055f, 0.55f);
    }
    if (kind == A_WELL) {
        if (p.y > 2.4f && (g_abs(n.y) > 0.4f || g_abs(g_abs(p.x) - 1.2f) > 0.09f)) return roof_tiles(f3(0.42f, 0.075f, 0.055f), p.x, p.y * 1.6f, 0.0f);
        if (p.y > 0.93f) return wood;
        if (length2(p.xz) < 1.01f && p.y < -0.93f) return matter(0.01f, 0.02f, 0.025f, 0.1f);
        if (n.y > 0.7f && p.y > 0.8f) { Surface s = matter(0.34f, 0.34f, 0.31f, 0.9f); s.color = s.color * (0.75f + 0.4f * t); return s; }
        const bool wide = g_abs(p.x) > g_abs(p.z);
        const float3 k = cobble(f2((wide ? p.z / p.x : 4.0f - p.x / p.z) * 1.15f, p.y * 1.4f));   // courses of stones around it
        Surface s = matter(0.31f, 0.31f, 0.28f, 0.95f); s.color = s.color * (0.35f + (0.5f + 0.5f * k.y) * g_smooth(0.0f, 0.07f, k.x)); return s;
    }
    if (kind == A_STALL) {
        if (p.y > 1.85f && g_abs(p.x) > 0.0f && n.y != 0.0f && p.y > 1.95f) return g_sin(p.x * 9.8f) > 0.0f ? matter(0.80f, 0.70f, 0.52f, 0.9f) : matter(0.72f, 0.20f, 0.06f, 0.9f);
        if (p.y > 0.915f && g_max(g_abs(p.x) - 0.85f, g_abs(p.z) - 0.40f) < 0.0f) return matter(0.58f, 0.33f + 0.12f * t, 0.11f, 0.8f);
        return wood;
    }
    if (kind == A_ANVIL) return p.y > 0.55f ? matter(0.15f, 0.17f, 0.18f, 0.35f) : wood;
    if (kind == A_ROCK) return matter(0.21f + 0.14f * t, 0.23f + 0.13f * t, 0.22f + 0.10f * t, 0.95f);
    if (kind == A_DOCK) {
        const float plank = unit(hash1((uint)(int)g_floor(p.x * 3.5f + 0.0f) + style * 13u + 99u)), gap = g_smooth(0.0f, 0.08f, 0.5f - g_abs(g_fract(p.x * 3.5f) - 0.5f));
        Surface s = wood; s.color = s.color * ((0.75f + 0.5f * plank) * (0.35f + 0.65f * gap)) + f3(0.02f, 0.025f, 0.02f); return s;
    }
    if (kind == A_HULL) { Surface s = wood; s.color = mix3(s.color * 0.8f, f3(0.09f, 0.21f, 0.23f), g_smooth(0.3f, 0.6f, t)) * (0.6f + 0.4f * g_smooth(0.0f, 0.15f, g_fract(p.y * 6.0f))); return s; }
    if (kind == A_BOAT) { Surface s = wood; if (p.y > 0.55f) s.color = f3(0.62f, 0.56f, 0.42f); else if (p.y > 0.25f && g_abs(n.z) > 0.4f) s.color = f3(0.06f, 0.24f, 0.29f); return s; }
    if (p.y > 0.47f) { Surface s = matter(0.20f, 0.09f, 0.045f, 0.45f); if (p.z > 0.12f && length2(f2(p.x + 0.09f, p.y - 0.62f)) < 0.085f) { s.color = f3(1.0f, 0.62f, 0.22f); s.glow = 1.2f; } return s; }
    return wood;
}

// ---- Trees (plants.h) ----
#include "scene_plants.h"

// ---- People, the parrot and what is not a person (people.h) ----
#ifdef LOOK_PEOPLE
#include "people.h"
#else
#include "scene_people.h"
#endif

// ---- Air (beam.h) and rain (weather.h) ----
FN float g_atan(float x)                             // within 0.005 radians
{
    const float a = g_abs(x), y = a > 1.0f ? 1.0f / a : a, r = y * (0.7853982f + 0.273f * (1.0f - y)), q = a > 1.0f ? 1.5707963f - r : r;
    return x < 0.0f ? -q : q;
}
FN float thickness(Frame f) { return 0.0022f + 0.030f * f.fog * f.fog + 0.010f * f.fog + 0.006f * f.storm; }  // of the air, a metre
#ifdef LOOK_BEAM
#include "beam.h"
#else
// Fog that lies low: light in xyz, what is left of the light behind it in w.
FN float4 air_light(Frame f, float3 from, float3 dir, float distance, float dither)
{
    const float fall = 0.11f, y0 = g_max(from.y, 0.0f) * fall, k = dir.y * fall, x = k * distance;
    const float along = g_abs(x) < 1e-3f ? distance : (1.0f - g_exp(-g_clamp(x, -30.0f, 30.0f))) / k;
    const float t = g_exp(-g_min(thickness(f) * g_exp(-y0) * along + 0.0006f * distance, 30.0f));
    const float s = g_sat(dot3(dir, f.sun)), day = by_day(f), dusk = by_dusk(f);
    float3 c = sky_ambient(f, f3(dir.x * 0.4f, 0.55f, dir.z * 0.4f)) * 0.85f;
    c += f3(0.85f, 0.32f, 0.12f) * (dusk * g_pow(s, 6.0f) * 0.55f) + f3(0.9f, 0.7f, 0.45f) * (day * g_pow(s, 8.0f) * 0.4f);
    c += key_light(f) * (0.22f * g_pow(g_sat(dot3(dir, key_way(f))), 5.0f));
    c = c * (1.0f - t);
    return f4(c.x, c.y, c.z, t);
}
#endif
// Light of a lamp on the air between the eye and what is seen: exact for air that is even.
FN float3 lamp_air(Land l, Frame f, uint lamps, float3 from, float3 dir, float distance)
{
    float3 sum = f3s(0.0f);
    while (lamps) {
        COUNT(C_GLOW);
        const uint i = 31u - (uint)__builtin_clz(lamps);
        lamps ^= 1u << i;
        const float4 at = l.scene->lamp[i].at;
        const float4 color = l.scene->lamp[i].color;
        const float3 v = f3(at.x, at.y, at.z) - from;
        const float along = dot3(v, dir), h = g_sqrt(g_max(dot3(v, v) - along * along, 0.0f) + 0.04f);
        if (h > 9.0f) continue;
        const float lit = (g_atan((distance - along) / h) + g_atan(along / h)) / h;
        sum += f3(color.x, color.y, color.z) * (lit * g_smooth(9.0f, 1.0f, h));
    }
    return sum * (0.0022f + 0.16f * thickness(f));
}
FN float3 beam_air(Land l, Frame f, float3 from, float3 dir, float distance)
{
    if (!l.scene->lit) return f3s(0.0f);
    const float4 o = l.scene->beam_from, way = l.scene->beam_dir;
    float sum = 0.0f;
    for (int side = 0; side < 2; side++) {           // two beams, one each way
        const float3 axis = f3(way.x, way.y, way.z) * (side ? f3(-1, 1, -1) : f3(1, 1, 1)), w = from - f3(o.x, o.y, o.z);
        const float b = dot3(dir, axis), d = dot3(dir, w), e = dot3(axis, w), sin2 = g_max(1.0f - b * b, 1e-4f);
        const float t = g_clamp((b * e - d) / sin2, 0.0f, distance), s = e + b * t;
        if (s <= 0.0f) continue;
        const float3 gap = w + dir * t - axis * s;
        const float r = 0.40f + 0.032f * s, off = dot3(gap, gap) / (r * r);
        if (off > 9.0f) continue;
        const float dust = 0.65f + 0.7f * noise2(f2(s * 0.35f - f.time * 0.5f, (gap.y + gap.x) * 0.8f + (float)side * 9.0f));
        sum += g_exp(-off * 1.3f - s * 0.010f) * dust * g_sat((distance - t) / r + 0.25f) / (r * g_sqrt(sin2 + 0.02f));
    }
    sum = sum / (1.0f + 1.6f * sum);                 // it never burns the picture white
    return f3(1.0f, 0.74f, 0.42f) * (sum * way.w * (0.22f + 1.8f * thickness(f)));
}
// Of weather.h only the splashes: its beam, puddles and wet ground the scene has as real light, and its rain is coarser than this.
#define weather_over weather_all
#include "weather.h"
#undef weather_over
FN float3 weather_over(Frame f, float x, float y, float3 color, float depth, float3 dir)
{
    if (f.storm < 0.05f) return color;
    float sum = 0.0f;
    for (int i = 0; i < 3; i++) {
        const float far = 3.0f + 5.0f * (float)i, size = (float)f.height / (14.0f + 13.0f * (float)i);
        const float2 p = f2((x + y * (0.05f + 0.010f * f.wind)) / size * 9.0f, y / size * 0.55f - f.time * (7.0f - 1.2f * (float)i));
        const float column = g_floor(p.x), r = unit(hash2((uint)(int)column, (uint)i + 5u));
        const float v = p.y + r * 17.0f, drop = unit(hash3((uint)(int)column, (uint)(int)g_floor(v), (uint)i));
        if (drop > 0.55f * f.storm || depth < far) continue;
        const float u = g_abs(g_fract(p.x) - 0.5f), along = g_fract(v);
        sum += g_smooth(0.16f, 0.0f, u) * g_smooth(0.0f, 0.3f, along) * g_smooth(0.75f, 0.4f, along) * (0.9f - 0.2f * (float)i);
    }
    if (depth < 25.0f && dir.y < -0.04f) sum += 0.8f * weather_splash((f.eye + dir * depth).xz, f.time, 53u) * g_smooth(25.0f, 8.0f, depth);
    return color + (sky_ambient(f, f3(0, 1, 0)) * 0.9f + color * 0.35f) * (sum * f.storm);
}

// ---- Finding what a ray meets ----
#define NOTHING 0u
#define THE_SEA 4095u
#define THE_GROUND 1u
#define FIRST_THING 2u
#define FIRST_MOVER 1024u

FN float from_volume(GLOBAL const uint2 *volume, float3 p)                 // metres to the nearest thing that stands still, 9.4 at most, within 0.4
{
    COUNT(C_VOLUME);
    const float x = g_clamp(p.x * (1.0f / VOXEL_M), 0.0f, VOXELS_X - 1.001f), y = g_clamp(p.y * (1.0f / VOXEL_M), 0.0f, VOXELS_Y - 1.001f), z = g_clamp(p.z * (1.0f / VOXEL_M), 0.0f, VOXELS_Z - 1.001f);
    const float ix = g_floor(x), iy = g_floor(y), iz = g_floor(z), u = x - ix, v = y - iy, w = z - iz;
    const uint2 c = volume[(uint)ix + VOXELS_X * ((uint)iy + VOXELS_Y * (uint)iz)];
    const float a = g_mix(g_mix((float)(c.x & 255u), (float)(c.x >> 8 & 255u), u), g_mix((float)(c.x >> 16 & 255u), (float)(c.x >> 24), u), v);
    const float b = g_mix(g_mix((float)(c.y & 255u), (float)(c.y >> 8 & 255u), u), g_mix((float)(c.y >> 16 & 255u), (float)(c.y >> 24), u), v);
    return g_mix(a, b, w) * 0.04f - 0.8f;
}
FN float volume_at(Land l, float3 p) { return from_volume(l.volume, p); }  // metres to anything, also the ground
FN float solid_at(Land l, float3 p) { return from_volume(l.solid, p); }    // the same without the ground
FN float3 into(float4 at, float3 p) { const float3 q = p - f3(at.x, at.y, at.z); const float2 r = turn2(q.xz, at.w); return f3(r.x, q.y, r.y); }
FN float3 back(float4 at, float3 n) { const float2 r = turn2(n.xz, -at.w); return f3(r.x, n.y, r.y); }

FN float thing_distance(Land l, Frame f, Solid t, float3 p)
{
    COUNT(C_THING + t.kind);
    const float3 q = into(t.at, p);
    if (t.kind == A_HOUSE) return house_distance(q, t.style, l.scene->house[t.style].y);
    if (t.kind == A_TOWER) return tower_distance(q);
    if (t.kind == A_TREE || t.kind == A_PINE || t.kind == A_GIANT) return tree_distance(f, t.kind, t.style, q);
    return small_distance(t.kind, t.style, q);
}
FN float mover_distance(Land l, Frame f, Mover m, float3 p)
{
    COUNT(C_MOVER + m.kind);
    const float3 q = into(m.at, p);
    if (m.kind == M_PERSON) return person_distance(q, m.who, pose_of(m));
    if (m.kind == M_PARROT) return parrot_distance(q, pose_of(m));
    if (m.kind == M_TALL) return tall_distance(q, f.time);
    if (m.kind == M_PAGE) return box3(q - f3(0, 0.04f + 0.02f * g_sin(q.x * 14.0f), 0), 0.16f, 0.006f, 0.22f);
    return m.who == 6u ? tube(q - f3(0, 0.1f, 0), 0.13f, 0.02f) - 0.01f : egg(q - f3(0, 0.05f, 0), 0.13f, 0.07f, 0.11f) + 0.006f * g_sin(g_abs(q.x) * 90.0f);
}
FN uint4 cell_at(Land l, float3 p)
{
    const uint x = (uint)(int)g_clamp(p.x * (1.0f / TILE_M), 0.0f, TILES_X - 1.0f), z = (uint)(int)g_clamp(p.z * (1.0f / TILE_M), 0.0f, TILES_Z - 1.0f);
    return l.cells[z * TILES_X + x];
}
FN uint id_of(uint4 c, uint i) { const uint w = i < 2u ? c.x : i < 4u ? c.y : i < 6u ? c.z : c.w; return i & 1u ? w >> 16 : w & 0xffffu; }

typedef struct Hit { float t; uint what; } Hit;
// from t on, at most to 'end'. steps: how hard it tries. pixel: width of a pixel at one metre.
FN Hit march(Land l, Frame f, float3 from, float3 dir, float t, float end, int steps, float pixel)
{
    Hit h; h.t = end; h.what = NOTHING;
    COUNT(C_MARCH);
    const float top = VOXELS_Y * VOXEL_M - 0.6f;
    // Only the box in which something stands.
    const float3 inv = f3(1.0f / (g_abs(dir.x) < 1e-12f ? (dir.x < 0.0f ? -1e-12f : 1e-12f) : dir.x),
                          1.0f / (g_abs(dir.y) < 1e-12f ? (dir.y < 0.0f ? -1e-12f : 1e-12f) : dir.y),
                          1.0f / (g_abs(dir.z) < 1e-12f ? (dir.z < 0.0f ? -1e-12f : 1e-12f) : dir.z));
    const float3 a = (f3(0.6f, -1.0f, 0.6f) - from) * inv, b = (f3(TILES_X * TILE_M - 0.6f, top, TILES_Z * TILE_M - 0.6f) - from) * inv;
    t = g_max(t, g_max(g_min(a.x, b.x), g_max(g_min(a.y, b.y), g_min(a.z, b.z))));
    end = g_min(end, g_min(g_max(a.x, b.x), g_min(g_max(a.y, b.y), g_max(a.z, b.z))));
    // Two things to meet: the ground, a height field, and what stands on it. The ray goes as far as both allow.
    uint seen = ~0u; uint4 cell = (uint4){0, 0, 0, 0};
    const float fall = 1.0f / (g_max(-dir.y, 0.0f) + 0.10f);
    float t0 = t, over0 = 0.0f;                      // the step before: where, and how high over the ground
    for (int i = 0; i < steps && t < end; i++) {
        COUNT(C_EXACT);
        const float3 p = from + dir * t;
        float over = p.y - height_at(l, p.xz);
        if (over < pixel * t * 0.5f + 0.0005f) {     // in it: back to where the line between two steps crosses it
            for (int k = 0; k < 9 && i && over0 > pixel * t * 0.5f; k++) {
                const float at = t0 + (t - t0) * (k & 1 ? 0.5f : g_sat(over0 / g_max(over0 - over, 1e-5f))); const float3 q = from + dir * at;
                const float o = q.y - height_at(l, q.xz);
                if (o < 0.0f) { t = at; over = o; } else { t0 = at; over0 = o; }
            }
            h.t = i ? t0 : t; h.what = THE_GROUND; return h;
        }
        t0 = t; over0 = over;
        const float far = solid_at(l, p);
        if (far > 0.75f) { t += g_min(far - 0.38f, g_max(over * fall, pixel * t)); continue; }
        float d = 0.8f; uint what = NOTHING;
        const uint at = (uint)(int)(p.x * (1.0f / TILE_M)) + 256u * (uint)(int)(p.z * (1.0f / TILE_M));
        if (at != seen) { cell = cell_at(l, p); seen = at; }
        for (uint k = 0; k < 8u; k++) {
            const uint id = id_of(cell, k);
            if (!id) break;
            const Solid one = l.things[id - 1u];
            const float2 off = p.xz - f2(one.at.x, one.at.z);
            const float limit = one.radius + d, far2 = dot2(off, off);
            if (far2 > limit * limit) continue;             // its bounds are further away than what is nearest now
            if (far2 > (one.radius + 0.2f) * (one.radius + 0.2f)) { d = g_sqrt(far2) - one.radius; what = NOTHING; continue; }  // not in them yet: go up to them
            const float e = thing_distance(l, f, one, p);
            if (e < d) d = e, what = FIRST_THING + id - 1u;
        }
        if (d < pixel * t + 0.0005f) { h.t = t; h.what = what; return h; }
        t += g_min(g_max(d * 0.9f, pixel * t * 0.7f), g_max(over * fall, pixel * t));
    }
    if (t < end) { h.t = t; h.what = THE_GROUND; }   // out of steps: it slides along the ground
    return h;
}
FN Hit march_movers(Land l, Frame f, float3 from, float3 dir, Hit h, float pixel)
{
    const uint n = l.scene->movers;
    for (uint i = 0; i < n && i < MOST_MOVERS; i++) {
        const float4 at = l.scene->mover[i].at;
        const float high = l.scene->mover[i].height * 0.5f, wide = l.scene->mover[i].radius, radius = g_sqrt(high * high + wide * wide);
        const float3 v = f3(at.x, at.y + high, at.z) - from;
        const float along = dot3(v, dir), off = dot3(v, v) - along * along;
        if (off > radius * radius || along < 0.0f) continue;
        // In to the upright tube around it.
        const float flat = g_max(dir.x * dir.x + dir.z * dir.z, 1e-5f), b = (v.x * dir.x + v.z * dir.z) / flat, c2 = v.x * v.x + v.z * v.z - b * b * flat;
        if (c2 > wide * wide) continue;
        const float w = g_sqrt((wide * wide - c2) / flat);
        float t = g_max(b - w, 0.05f); const float end = g_min(b + w, h.t);
        const Mover m = l.scene->mover[i];
        for (int k = 0; k < 40 && t < end; k++) {
            const float3 p = from + dir * t;
            if (m.kind == M_PERSON) {                // a person costs ten times more than this simple shape around one
                const float3 q = into(m.at, p);
                const float around = g_min(length3(q - f3(0, 1.55f, 0)) - 0.27f, stick(q, f3(0, 0.30f, 0), f3(0, 1.15f, 0), 0.36f + 0.16f * m.pose.y, 0.34f + 0.12f * g_max(m.pose.y, m.mind.y)));
                if (around > 0.045f) { t += around; continue; }
            }
            const float d = mover_distance(l, f, m, p);
            if (d < pixel * t * 0.6f + 0.0004f) { h.t = t; h.what = FIRST_MOVER + i; break; }
            t += g_max(d, 0.0025f);
        }
    }
    return h;
}

// ---- Light ----
FN float dim_way(Land l, float3 p, float3 way, float far, float width, int steps)  // how much light comes along here, 0 to 1
{
    float open = 1.0f, t = 0.30f;
    for (int i = 0; i < steps && t < far; i++) {
        const float d = volume_at(l, p + way * t) + 0.05f;
        open = g_min(open, 0.5f + 0.5f * d / (width * t));
        if (open < 0.02f) break;
        t += g_clamp(d, 0.18f, 3.0f);
    }
    open = g_max(open, 0.0f);
    return open * open * (3.0f - 2.0f * open);
}
FN float mover_shade(Land l, uint near_, uint self, float3 p, float3 way, float far, float width)  // the soft shadows of people
{
    float open = 1.0f;
    while (near_) {
        const uint i = 31u - (uint)__builtin_clz(near_);
        near_ ^= 1u << i;
        if (i == self) continue;
        const float4 at = l.scene->mover[i].at;
        const float high = l.scene->mover[i].height, wide = g_min(l.scene->mover[i].radius, high * 0.13f), rod = g_max(high - wide * 2.0f, 0.01f);
        const float3 o = p - f3(at.x, at.y + wide, at.z);
        const float oad = dot3(o, way), bad = rod * way.y, long2 = rod * rod, oab = o.y * rod;
        float h = g_sat((oab - oad * bad) / g_max(long2 - bad * bad, 1e-4f));
        const float t = g_clamp(h * bad - oad, 0.0f, far); h = g_sat((oab + t * bad) / long2);
        if (t > 0.02f) open = g_min(open, g_smooth(-0.4f, 1.0f, (length3(o + way * t - f3(0, rod * h, 0)) - wide) / (0.05f + width * t)));
    }
    return open;
}
FN float shine(float3 n, float3 v, float3 way, float rough)
{
    const float a = g_max(rough * rough, 0.02f), k = 2.0f / (a * a) - 1.0f;
    return g_pow(g_sat(dot3(n, normal3(way + v))), g_min(k, 900.0f)) * g_min((k + 6.0f) * 0.02f, 9.0f);
}
FN float round_light(float c, float soft) { return g_sat((c + soft) / (1.0f + soft)); }

// Light that leaves a point towards the eye. good: what the eye sees itself; else it is only in a reflection.
FN float3 light_at(Land l, Frame f, float3 p, float3 n, float3 dir, Surface s, float close, float self_key, uint self, bool good)
{
    const uint tx = (uint)(int)g_clamp(p.x * (1.0f / TILE_M), 0.0f, TILES_X - 1.0f), tz = (uint)(int)g_clamp(p.z * (1.0f / TILE_M), 0.0f, TILES_Z - 1.0f);
    const uint2 shade = l.shade[tz * TILES_X + tx];
    const float3 v = -dir, from = p + n * 0.05f;
    const bool alive = self != ~0u;
    float open = close;
    if (good) for (int i = 0; i < 3; i++) {
        const float r = 0.45f + 0.75f * (float)(i * i);
        open *= g_sat(0.35f + 0.72f * (volume_at(l, p + n * r) + 0.12f) / r);
    }
    if (!alive && good) {                            // where people stand
        uint near_ = shade.y;
        while (near_) {
            const uint i = 31u - (uint)__builtin_clz(near_);
            near_ ^= 1u << i;
            const float4 at = l.scene->mover[i].at;
            const float3 w = f3(at.x, at.y + 0.30f, at.z) - p; const float r = g_min(l.scene->mover[i].radius, 0.30f), d2 = dot3(w, w) + 0.02f;
            open *= 1.0f - 0.75f * g_sat(r * r / d2 * (0.4f + 0.6f * g_max(dot3(n, w) * g_rsqrt(d2), 0.0f)));
        }
    }
    float3 sum = sky_ambient(f, n) * open;
    const float edge = 1.0f - g_sat(dot3(n, v));
    sum += sky_ambient(f, f3(n.x, 0.5f, n.z)) * (0.55f * edge * edge * edge * open);
    const float3 key = key_way(f), key_color = key_light(f);
    const float leaf = s.rough > 1.0f ? 1.0f : 0.0f, soft = alive ? 0.30f : 0.10f + 0.30f * leaf, face = round_light(dot3(n, key), soft);
    float3 gloss = f3s(0.0f);
    const float glossy = g_max(1.0f - s.rough, 0.0f) * 0.9f;
    if (face > 0.0f) {
        float k = self_key * face;
        if (k > 0.01f) k *= dim_way(l, from, key, good ? 45.0f : 14.0f, 0.045f, good ? 18 : 10);
        if (k > 0.01f && good) k *= mover_shade(l, shade.y, self, from, key, 14.0f, 0.08f);
        sum += key_color * k; gloss += key_color * (k * glossy * shine(n, v, key, s.rough));
    }
    if (leaf > 0.0f) {                               // light that comes through the leaves, most when you look towards it
        const float through = g_sat(0.15f - dot3(n, key)), ahead = g_sat(dot3(dir, key));
        sum += key_color * f3(1.16f, 1.28f, 0.52f) * (through * (0.16f + 0.75f * ahead * ahead) * close);
    }
    for (uint i = 0; i < 4u; i++) {
        const uint id = shade.x >> (8u * i) & 255u;
        if (id == 255u) break;
        COUNT(C_LAMP);
        const float4 at = l.scene->lamp[id].at, color = l.scene->lamp[id].color;
        const float3 w = f3(at.x, at.y, at.z) - p; const float d2 = dot3(w, w), d = g_sqrt(d2);
        const float3 way = w * (1.0f / g_max(d, 0.01f));
        const float edge_ = g_sat(1.0f - d2 / (at.w * at.w));
        float k = edge_ * edge_ / (d2 + 0.35f) * round_light(dot3(n, way), soft + 0.10f);
        if (k * color.x < 0.0008f) continue;
        if (good) { k *= dim_way(l, from, way, d - 0.75f, 0.10f, 10); if (k > 0.0008f) k *= mover_shade(l, shade.y & ~(uint)color.w, self, from, way, d, 0.10f); }
        k *= 0.35f + 0.65f * close;
        const float3 c = f3(color.x, color.y, color.z) * k;
        sum += c; gloss += c * (glossy * shine(n, v, way, s.rough));
    }
    if (l.scene->lit && good) {                      // the lighthouse sweeps over it
        const float4 o = l.scene->beam_from, way = l.scene->beam_dir;
        const float3 w = p - f3(o.x, o.y, o.z); const float d = length3(w); const float3 u = w * (1.0f / d);
        const float c = g_max(dot3(u, f3(way.x, way.y, way.z)), dot3(u, f3(-way.x, way.y, -way.z)));
        const float k = g_smooth(0.985f, 0.9985f, c) * round_light(-dot3(n, u), 0.2f) * way.w * 14.0f / (12.0f + d);
        if (k > 0.004f) sum += f3(1.0f, 0.80f, 0.50f) * (k * dim_way(l, from, -u, d - 3.0f, 0.03f, 20));
    }
    return s.color * (sum + f3s(s.glow)) + gloss;
}

// The way a surface faces. close: how open it is right there; self_key: how little it shades itself from sun or moon.
// at: the same point, moved from where the ray stopped onto the surface itself: thin paint depends on it.
FN float3 bent(Land l, Frame f, uint what, float3 p, float far, Soil *soil, float *close, float *self_key, float3 *at)
{
    if (what == THE_GROUND) {
        const float e = 0.05f + 0.0015f * far;       // finer than a pixel is only noise
        *soil = soil_at(l, p.xz); *close = 1.0f; *self_key = 1.0f; *at = p;
        const float bump = far < 60.0f ? 1.0f - far / 60.0f : 0.0f, wide = 0.30f;
        const float hx = height_at(l, p.xz + f2(wide, 0)) - height_at(l, p.xz - f2(wide, 0)), hz = height_at(l, p.xz + f2(0, wide)) - height_at(l, p.xz - f2(0, wide));
        float bx = 0.0f, bz = 0.0f;
        if (bump > 0.0f) { COUNT(C_BUMP); const float o = ground_detail(f, p.xz, *soil); bx = ground_detail(f, p.xz + f2(e, 0), *soil) - o; bz = ground_detail(f, p.xz + f2(0, e), *soil) - o; }
        return normal3(f3(-hx / (2.0f * wide) - bx * bump / e, 1.0f, -hz / (2.0f * wide) - bz * bump / e));
    }
    const bool mover = what >= FIRST_MOVER;
    Mover m; Solid t;
    if (mover) m = l.scene->mover[what - FIRST_MOVER]; else t = l.things[what - FIRST_THING];
    float3 n = f3s(0.0f); float off = 0.0f; const float e = mover ? 0.0025f + 0.0006f * far : 0.006f + 0.0006f * far, reach = mover ? 0.055f : 0.22f;
    const float3 key = key_way(f);
    for (int i = 0; i < 6; i++) {                    // four corners for the way, one outwards for the dark in corners, one to the light
        const float3 way = i == 0 ? f3(1, -1, -1) : i == 1 ? f3(-1, -1, 1) : i == 2 ? f3(-1, 1, -1) : f3(1, 1, 1);
        if (i == 4) { n = normal3(n); *at = p - n * (off * 0.25f); }
        const float3 q = p + (i < 4 ? way * e : i == 4 ? n * reach : (n * 0.4f + key) * reach);
        const float d = mover ? mover_distance(l, f, m, q) : thing_distance(l, f, t, q);
        if (i < 4) { n += way * d; off += d; }
        else if (i == 4) *close = g_sat(0.25f + 0.80f * d / reach);
        else *self_key = g_smooth(-0.05f, 0.5f, d / reach);
    }
    return n;
}
FN Surface matter_of(Land l, Frame f, uint what, float3 p, float3 n, float3 dir, Soil soil)
{
    if (what == THE_GROUND) { COUNT(C_GROUND_LOOK); return ground_surface(f, p, n, soil); }
    if (what >= FIRST_MOVER) {
        const Mover m = l.scene->mover[what - FIRST_MOVER];
        COUNT(C_MOVER_LOOK + m.kind);
        const float3 q = into(m.at, p), k = into(f4(0, 0, 0, m.at.w), n);
        if (m.kind == M_PERSON) return person_surface(q, k, m.who, pose_of(m));
        if (m.kind == M_PARROT) return parrot_surface(q, k, pose_of(m));
        if (m.kind == M_TALL) { Surface s = matter(0.004f, 0.006f, 0.006f, 0.5f); if (q.z > 0.1f && length2(f2(g_abs(q.x - 0.07f) - 0.065f, q.y - 3.47f)) < 0.020f) { s.color = f3(0.9f, 1.0f, 0.95f); s.glow = 0.7f * (1.0f - m.pose.w); } return s; }
        if (m.kind == M_PAGE) { Surface s = matter(0.80f, 0.74f, 0.60f, 0.9f); s.glow = 0.06f; return s; }
        Surface s = m.who == 5u ? matter(0.75f, 0.50f, 0.13f, 0.3f) : m.who == 6u ? matter(0.72f, 0.45f, 0.13f, 0.8f) : matter(0.80f, 0.62f, 0.50f, 0.35f);
        s.glow = 0.05f + 0.10f * g_pow(0.5f + 0.5f * g_sin(f.time * 2.0f + m.at.x), 8.0f); return s;
    }
    const Solid t = l.things[what - FIRST_THING];
    COUNT(C_THING_LOOK + t.kind);
    const float3 q = into(t.at, p), k = into(f4(0, 0, 0, t.at.w), n);
    const float3 see = into(f4(0, 0, 0, t.at.w), dir);
    Surface s;
    if (t.kind == A_HOUSE) s = house_surface(q, k, see, t.style, l.scene->house[t.style].x, l.scene->house[t.style].y, f.storm, f.time);
    else if (t.kind == A_TOWER) s = tower_surface(q, k, see, l.scene->lit, f.storm, f.time, f.beam + t.at.w);
    else if (t.kind == A_TREE || t.kind == A_PINE || t.kind == A_GIANT) s = tree_surface(f, t.kind, t.style, q, k);
    else s = small_surface(t.kind, t.style, q, k, t.kind == A_LAMP ? l.scene->lamp[t.style].color.x * 0.4f : 0.0f);
    const float damp = f.storm * g_smooth(-0.2f, 0.6f, n.y + 0.4f);
    s.color = s.color * (1.0f - 0.30f * damp); s.rough = g_mix(s.rough, s.rough * 0.55f, damp); return s;
}

FN float2 jitter(Frame f, float x, float y) { const uint h = hash3((uint)x, (uint)y, f.number); return f2(unit(h), unit(hash1(h))); }

#include "scene_opening.h"

// Pass 1. x, y: number of the 8 x 8 block. How far no ray of this block meets anything that stands still.
FN float scene_near(Land l, uint x, uint y)
{
    if (l.scene->spare[0]) return 0.0f;
    const Frame f = l.scene->frame;
    const float3 dir = view_ray(f, ((float)x + 0.5f) * NEAR_SIZE, ((float)y + 0.5f) * NEAR_SIZE);
    const float wide = NEAR_SIZE * 0.7072f * 2.0f / ((float)f.height * length3(f.forward)) * 1.15f;
    const float top = VOXELS_Y * VOXEL_M;
    float t = 0.0f;
    for (int i = 0; i < 40 && t < FAR; i++) {
        const float3 p = f.eye + dir * t;
        // Above everything or beside the island: how far to the box around it.
        const float ox = g_max(g_max(-p.x, p.x - TILES_X * TILE_M), 0.0f), oz = g_max(g_max(-p.z, p.z - TILES_Z * TILE_M), 0.0f), oy = g_max(p.y - top, 0.0f);
        const float out = g_sqrt(ox * ox + oy * oy + oz * oz);
        const float free_ = (out > 0.5f ? out : volume_at(l, p) - 0.40f) - wide * t;
        if (free_ < 0.05f) break;
        t += free_ / (1.0f + wide);
    }
    return g_max(t - 0.05f, 0.0f);
}

// Pass 2: what the eye sees at a pixel: metres (as bits), and what. start: what pass 1 found for its block.
FN uint2 scene_find(Land l, float x, float y, float start)
{
    const Frame f = l.scene->frame;
    const float3 dir = view_ray(f, x, y);
    const float pixel = 2.0f / ((float)f.height * length3(f.forward)), sea = dir.y < -1e-4f ? -f.eye.y / dir.y : FAR;
    if (l.scene->spare[0]) return opening_find(l, f, dir, pixel);
    Hit h = march(l, f, f.eye, dir, start, g_min(sea, FAR), 110, pixel);
    h = march_movers(l, f, f.eye, dir, h, pixel);
    if (h.what == NOTHING && sea < FAR) h.what = THE_SEA;
    uint2 v; v.x = g_bits(h.t); v.y = h.what; return v;
}
FN float3 shaded(Land l, Frame f, Hit h, float3 p, float3 dir, bool good, float *wet)
{
    Soil soil; soil.height = soil.trodden = soil.stones = soil.sand = 0.0f; float close = 1.0f, self_key = 1.0f;
    float3 at; float3 n = bent(l, f, h.what, p, h.t, &soil, &close, &self_key, &at);
    Surface s = matter_of(l, f, h.what, at, n, dir, soil);
    if (s.rough > 1.0f && h.t < 50.0f && good) { const float4 k = leaf_paint(at, n, h.t < 14.0f ? 7.5f : 4.8f, s.rough > LEAF ? 60.0f : 20.0f, g_smooth(50.0f, 12.0f, h.t)); n = f3(k.x, k.y, k.z); s.color = s.color * k.w; }
    const float m = 1.0f - g_sat(-dot3(dir, n)); *wet = h.t < 60.0f ? s.wet * (0.04f + 0.96f * m * m * m * m * m) : 0.0f;
    return light_at(l, f, p, n, dir, s, close, self_key, h.what >= FIRST_MOVER ? h.what - FIRST_MOVER : ~0u, good);
}
// Pass 3: its light, without the sea. wet: which share of it is a reflection, 0 to 1.
FN float3 scene_light(Land l, float x, float y, Hit h, float *wet)
{
    const Frame f = l.scene->frame;
    if (l.scene->spare[0]) return opening_light(l, f, x, y, h, wet);
    const float3 dir = view_ray(f, x, y);
    *wet = 0.0f;
    if (h.what == THE_SEA) return f3s(0.0f);
    if (h.what == NOTHING) { COUNT(C_SKY); return sky_light(f, dir); }
    return shaded(l, f, h, f.eye + dir * h.t, dir, true, wet);
}
// Pass 4, only for the sea and what is wet: one ray to what it mirrors. kept: the light of pass 3.
FN float3 scene_mirror(Land l, float x, float y, Hit seen, float wet, float3 kept)
{
    const Frame f = l.scene->frame;
    if (l.scene->spare[0]) return opening_mirror(l, f, x, y, seen, wet, kept);
    const float3 eye_dir = view_ray(f, x, y), p = f.eye + eye_dir * seen.t;
    const bool sea = seen.what == THE_SEA;
    if (sea) COUNT(C_SEA);
    const float2 dice = jitter(f, x, y);
    float3 dir = reflect3(eye_dir, sea ? sea_normal(f, p.xz, seen.t) : normal3(f3((dice.x - 0.5f) * 0.05f, 1.0f, (dice.y - 0.5f) * 0.05f)));
    dir.y = g_abs(dir.y) + 0.005f; dir = normal3(dir);
    const float3 from = p + f3(0, 0.03f, 0);
    const Hit h = march(l, f, from, dir, 0.05f, FAR, 44, 0.006f);
    float3 c;
    if (h.what == NOTHING) { COUNT(C_SKY); c = sky_light(f, dir) + beam_air(l, f, from, dir, FAR); }
    else {
        COUNT(C_AIR);
        float unused; c = shaded(l, f, h, from + dir * h.t, dir, false, &unused);
        const float4 a = air_light(f, from, dir, h.t, dice.y); c = c * a.w + f3(a.x, a.y, a.z);
    }
    if (!sea) return mix3(kept, c, wet);
    const bool outside = p.x < 0.0f || p.z < 0.0f || p.x > TILES_X * TILE_M || p.z > TILES_Z * TILE_M;
    return sea_shade(f, p, eye_dir, outside ? 6.0f : g_max(-height_at(l, p.xz), 0.0f), c + lamp_air(l, f, l.scene->burning, from, dir, g_min(h.t, 80.0f)));
}
// Pass 5: the air in between, and the rain.
FN float3 scene_air(Land l, float x, float y, Hit h, float3 c)
{
    const Frame f = l.scene->frame;
    if (l.scene->spare[0]) return opening_air(l, f, x, y, h, c);
    const float3 dir = view_ray(f, x, y);
    const float depth = h.what == NOTHING ? FAR : h.t;
    const float4 veil = air_light(f, f.eye, dir, depth, jitter(f, x, y).x);
    c = c * veil.w + f3(veil.x, veil.y, veil.z);
    c += lamp_air(l, f, l.scene->glow, f.eye, dir, g_min(depth, 120.0f)) + beam_air(l, f, f.eye, dir, depth);
    return weather_over(f, x, y, c, depth, dir);
}

// ---- Pass 6 (post.h) ----
// Light in 32 bits between the passes: 11, 11 and 10 bits of the square root of c / (c + 1).
FN uint pack_light(float3 c)
{
    const float r = g_sqrt(c.x / (c.x + 1.0f)), g = g_sqrt(c.y / (c.y + 1.0f)), b = g_sqrt(c.z / (c.z + 1.0f));
    return (uint)(r * 2046.0f + 0.5f) | (uint)(g * 2046.0f + 0.5f) << 11 | (uint)(b * 1022.0f + 0.5f) << 22;
}
FN float3 unpack_light(uint v)
{
    float3 c = f3((float)(v & 2047u) * (1.0f / 2046.0f), (float)(v >> 11 & 2047u) * (1.0f / 2046.0f), (float)(v >> 22) * (1.0f / 1022.0f));
    c = c * c; return f3(c.x / g_max(1.0f - c.x, 5e-4f), c.y / g_max(1.0f - c.y, 5e-4f), c.z / g_max(1.0f - c.z, 5e-4f));
}
FN float3 film(Frame f, float3 c)                    // to the screen's 0 to 1
{
    c = c * f.exposure;
    const float l = luma(c); c = max3(mix3(f3s(l), c, 1.10f), 0.0f);
    c += f3(0.0004f, 0.0016f, 0.0018f);              // the dark is never black, but a deep green
    c = c * (c * 2.51f + 0.03f) / (c * (c * 2.43f + 0.59f) + 0.14f);
    return f3(g_pow(g_min(c.x, 1.0f), 0.4545f), g_pow(g_min(c.y, 1.0f), 0.4545f), g_pow(g_min(c.z, 1.0f), 0.4545f));
}
FN float3 tap(Frame f, GLOBAL const uint *light, int x, int y)
{
    x = x < 0 ? 0 : x >= (int)f.width ? (int)f.width - 1 : x; y = y < 0 ? 0 : y >= (int)f.height ? (int)f.height - 1 : y;
    return film(f, unpack_light(light[(uint)y * f.width + (uint)x]));
}
FN float3 between(Frame f, GLOBAL const uint *light, float x, float y)  // x, y: pixels of a smaller picture
{
    const float fx = g_floor(x), fy = g_floor(y), u = x - fx, v = y - fy; const int ix = (int)fx, iy = (int)fy;
    return mix3(mix3(tap(f, light, ix, iy), tap(f, light, ix + 1, iy), u), mix3(tap(f, light, ix, iy + 1), tap(f, light, ix + 1, iy + 1), u), v);
}
// 0xAABBGGRR for pixel x, y of TV_X x TV_Y; a smaller picture is stretched. light: what pass 5 gave; ui: UI_X x UI_Y of the game's own drawing, 0xAARRGGBB, then the page, TV_X x TV_Y.
FN uint scene_finish(GLOBAL const Scene *scene, GLOBAL const uint *light, GLOBAL const uint *ui, uint x, uint y)
{
    const Frame f = scene->frame;
    const uint u = ui[(y * UI_Y / TV_Y) * UI_X + x * UI_X / TV_X], cover = scene->classic ? 255u : u >> 24;
    float3 c = f3s(0.0f);
    if (cover < 255u) {
        // Soft edges: along the edge, not across it.
        float3 n, s, w, e;
        if (f.width == TV_X) { const int px = (int)x, py = (int)y; c = tap(f, light, px, py); n = tap(f, light, px, py - 1); s = tap(f, light, px, py + 1); w = tap(f, light, px - 1, py); e = tap(f, light, px + 1, py); }
        else {
            const float px = ((float)x + 0.5f) * (float)f.width / TV_X - 0.5f, py = ((float)y + 0.5f) * (float)f.height / TV_Y - 0.5f;
            c = between(f, light, px, py); n = between(f, light, px, py - 0.7f); s = between(f, light, px, py + 0.7f); w = between(f, light, px - 0.7f, py); e = between(f, light, px + 0.7f, py);
        }
        const float ln = luma(n), ls = luma(s), lw = luma(w), le = luma(e), m = luma(c);
        const float low = g_min(m, g_min(g_min(ln, ls), g_min(lw, le))), high = g_max(m, g_max(g_max(ln, ls), g_max(lw, le))), step_ = high - low;
        if (step_ > 0.035f + 0.08f * high) {
            const bool level = g_abs(ln + ls - 2.0f * m) >= g_abs(lw + le - 2.0f * m);
            const float3 a = level ? w : n, b = level ? e : s, across = level ? (g_abs(ln - m) > g_abs(ls - m) ? n : s) : (g_abs(lw - m) > g_abs(le - m) ? w : e);
            const float k = g_sat(g_abs((ln + ls + lw + le) * 0.25f - m) / step_);
            c = mix3(c, mix3((a + b) * 0.5f, across, 0.5f), 0.75f * g_smooth(0.0f, 1.0f, k) + 0.12f);
        }
        const float qx = ((float)x + 0.5f) / TV_X - 0.5f, qy = ((float)y + 0.5f) / TV_Y - 0.5f;
        c = c * (1.0f - (0.50f + scene->focus.w) * (qx * qx + qy * qy) * 1.1f);
        c += f3s((unit(hash3(x, y, f.number)) - 0.5f) * (1.6f / 255.0f));
        if (g_abs(qy) > 0.5f - 0.07f * scene->focus.z) c = f3s(0.0f);
    }
    const float a = (float)cover * (1.0f / 255.0f);
    const float3 over = f3((float)(u >> 16 & 255u), (float)(u >> 8 & 255u), (float)(u & 255u)) * (1.0f / 255.0f);
    c = mix3(c, over, a);
    const uint p = ui[UI_X * UI_Y + y * TV_X + x];   // the page of letters.h, its colours already multiplied by how much it covers
    c = c * (1.0f - (float)(p >> 24) * (1.0f / 255.0f)) + f3((float)(p >> 16 & 255u), (float)(p >> 8 & 255u), (float)(p & 255u)) * (1.0f / 255.0f);
    return 0xff000000u | (uint)(g_sat(c.z) * 255.0f + 0.5f) << 16 | (uint)(g_sat(c.y) * 255.0f + 0.5f) << 8 | (uint)(g_sat(c.x) * 255.0f + 0.5f);
}
