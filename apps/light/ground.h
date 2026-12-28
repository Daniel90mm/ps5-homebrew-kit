// Island ground materials for the PS5 ray marcher, written against gpuc.h (OpenCL C on the chip, C11 on a laptop).
// Ground kinds match enum Ground in apps/island/world.h (0 SEA .. 12 LAMPTILE).
// Cost estimate: about 700 to 1,100 instructions for one ground_surface path and 250 to 450 for one ground_detail
// path; with three detail taps for the normal, about 1,800 to 3,000 instructions per ground pixel. check_chip.sh was
// not run here (podman is absent); all helpers are FN, there are no loops, no local arrays, no globals that change and
// no calls, so ground_look is the chip check target:
//   check_chip.sh ground.h ground_look
// Limits: this is the ground material only. The height field, sea plane, sky, lamps, rain and lighthouse live in the
// scene; detail is a micro height in metres for normal perturbation, not a change to the ray hit height.
#pragma once
#include "gpuc.h"

#define GK_SEA 0
#define GK_SAND 1
#define GK_MEADOW 2
#define GK_BLOOM 3
#define GK_ROAD 4
#define GK_DOCK 5
#define GK_TREE 6
#define GK_ROCK 7
#define GK_HOUSE 8
#define GK_WELL 9
#define GK_TOWER 10
#define GK_STALL 11
#define GK_LAMP 12

// 0 on flat ground, 1 on a steep face (cliff, rock side).
FN float ground_steep(float3 n)
{
    return 1.0f - g_smooth(0.58f, 0.86f, n.y);
}

FN float ground_night(Frame f)
{
    const float wrap = g_min(f.day, 1.0f - f.day);
    return 1.0f - g_smooth(0.18f, 0.30f, wrap);
}

FN float ground_fbm(float2 p)
{
    float s = noise2(p) * 0.58f;
    s += noise2(p * 2.07f + f2(13.1f, 7.3f)) * 0.28f;
    s += noise2(p * 4.19f + f2(2.9f, 19.7f)) * 0.14f;
    return s;
}

FN float ground_puddle_mask(float2 q)
{
    const float n = noise2(q * 0.72f + f2(3.1f, 7.7f)) * 0.55f
                  + noise2(q * 1.73f + f2(11.0f, 2.0f)) * 0.30f
                  + noise2(q * 4.10f + f2(5.0f, 13.0f)) * 0.15f;
    return g_smooth(0.55f, 0.66f, n);
}

FN float ground_sand_wet(Frame f, float y, float2 q)
{
    const float rain = g_sat(f.storm);
    const float line = (noise2(q * 0.60f + f2(4.7f, 9.2f)) - 0.5f) * 0.16f;
    const float edge = g_smooth(0.46f, 0.14f, y + line);
    const float splash = g_smooth(0.66f, 0.14f, y + line) * g_sat(rain * 0.75f);
    return g_clamp(g_max(g_max(edge * 0.95f, splash * 0.65f), rain * 0.55f), 0.0f, 1.0f);
}

// Micro height in metres for normal perturbation and close-range bumps.
FN float ground_detail(Frame f, float3 p, int kind, float steep)
{
    const float2 q = f2(p.x, p.z);
    const float t = f.time;
    const float rain = g_sat(f.storm);
    const int rock = kind == GK_ROCK || (steep > 0.50f && p.y > 0.75f && kind != GK_DOCK && kind != GK_SEA);
    if (rock) {
        const float strata = g_sin(p.y * 7.5f + noise2(q * 0.8f) * 3.0f);
        const float grain = noise2(q * 5.3f) + 0.5f * noise2(q * 13.1f + f2(5.0f, 2.0f));
        return 0.090f * (grain - 0.75f) + 0.032f * strata;
    }
    if (kind == GK_DOCK) {
        const float seam = g_fract(p.x / 0.281f);
        const float groove = g_smooth(0.10f, 0.0f, g_min(seam, 1.0f - seam));
        const float grain = noise2(f2(p.x * 2.2f, p.z * 24.0f));
        return -0.014f * groove + 0.007f * (grain - 0.5f) + 0.005f * g_sin(p.x * 3.0f + p.z * 1.2f);
    }
    if (kind == GK_ROAD) {
        const float pud = ground_puddle_mask(q) * g_smooth(0.10f, 0.45f, rain);
        const float gravel = noise2(q * 6.5f) - 0.5f;
        const float mud = noise2(q * 2.2f + f2(1.7f, 4.1f)) - 0.5f;
        const float micro = 0.012f * gravel + 0.020f * mud;
        const float ripple = 0.0070f * g_sin(p.x * 15.0f + g_sin(p.z * 3.1f + t * 0.8f) * 2.5f + t * 2.3f)
                           * g_sin(p.z * 12.5f - g_sin(p.x * 2.7f - t * 0.6f) * 2.2f - t * 1.7f);
        return g_mix(micro, -0.020f + ripple, g_sat(pud));
    }
    if (kind == GK_SAND) {
        const float wet = ground_sand_wet(f, p.y, q);
        const float warp = noise2(q * 0.75f + f2(2.3f, 8.1f));
        const float ridge = g_sin(q.x * 9.5f + q.y * 5.2f + warp * 5.0f);
        const float fine = g_sin(q.x * 3.1f - q.y * 7.3f + warp * 2.0f);
        const float amp = 1.0f - 0.72f * wet;
        return amp * (0.022f * ridge + 0.008f * fine) + 0.006f * (noise2(q * 12.0f) - 0.5f);
    }
    if (kind == GK_MEADOW || kind == GK_BLOOM || kind == GK_TREE) {
        const float clump = noise2(q * 3.7f) - 0.5f;
        const float blade = g_sin(p.x * 23.0f + p.z * 7.0f) * g_sin(p.z * 19.0f - p.x * 5.0f);
        float h = 0.045f * clump + 0.012f * blade;
        if (kind == GK_BLOOM) h += 0.018f * g_smooth(0.55f, 0.75f, noise2(q * 6.1f + f2(8.0f, 3.0f))) - 0.004f;
        if (kind == GK_TREE) h += 0.06f * (noise2(q * 5.2f) - 0.5f) + 0.012f * g_sin(q.x * 12.0f + q.y * 9.0f);
        return h;
    }
    if (kind == GK_SEA) {
        return 0.015f * g_sin(p.x * 5.3f + t * 1.8f + p.z * 2.1f)
             + 0.010f * g_sin(p.z * 7.7f - t * 1.1f);
    }
    const float stone = g_fract(p.x / 0.55f) * g_fract(p.z / 0.47f);
    const float grain = noise2(q * 7.3f) - 0.5f;
    return 0.010f * grain + 0.008f * (stone - 0.25f);
}

FN Surface ground_surface(Frame f, float3 p, float3 n, int kind)
{
    const float2 q = f2(p.x, p.z);
    const float rain = g_sat(f.storm);
    const float steep = ground_steep(n);
    const float night = ground_night(f);
    const int rock = kind == GK_ROCK || (steep > 0.50f && p.y > 0.75f && kind != GK_DOCK && kind != GK_SEA);
    float3 color;
    float rough, wet;

    if (rock) {
        const float strata = 0.5f + 0.5f * g_sin(p.y * 6.3f + noise2(q * 0.55f) * 5.0f);
        const float flake = ground_fbm(q * 1.7f);
        const float crack = g_abs(noise2(q * 4.8f + f2(3.0f, 9.0f)) * 2.0f - 1.0f);
        color = mix3(f3(0.032f, 0.043f, 0.041f), f3(0.158f, 0.180f, 0.166f), g_sat(flake * 1.2f + strata * 0.3f));
        color = mix3(color, f3(0.270f, 0.212f, 0.142f), g_sat(strata * 0.52f - 0.08f + (flake - 0.5f) * 0.35f));
        color = color * (0.50f + 0.50f * g_smooth(0.15f, 0.60f, crack));
        const float lich = noise3(f3(q.x * 3.4f, p.y * 3.2f, q.y * 3.4f) + f3(7.0f, 1.0f, 3.0f));
        const float lich_mask = g_smooth(0.65f, 0.78f, lich) * g_smooth(0.24f, 0.58f, n.y + 0.18f);
        const float lich2 = g_smooth(0.66f, 0.80f, noise3(f3(q.x * 4.7f, p.y * 4.1f, q.y * 4.7f) + f3(12.0f, 5.0f, 9.0f)));
        const float3 lich_col = mix3(f3(0.190f, 0.320f, 0.095f), f3(0.560f, 0.280f, 0.050f), lich2);
        color = mix3(color, lich_col, g_sat(lich_mask * 0.42f));
        wet = g_clamp(g_max(g_max(rain * 0.72f, g_smooth(0.70f, 0.05f, p.y) * 0.85f), night * 0.30f) * (0.55f + 0.45f * steep), 0.0f, 1.0f);
        color = color * (1.0f - 0.30f * wet);
        const float surf = g_smooth(0.42f, 0.05f, p.y) * (0.45f + 0.35f * noise2(q * 3.1f + f2(2.0f, 6.0f)));
        color = mix3(color, f3(0.48f, 0.54f, 0.52f), g_sat(surf * 0.55f));
        rough = g_mix(0.68f, 0.22f, wet) + 0.10f * flake;
    } else if (kind == GK_SAND) {
        wet = g_clamp(g_max(ground_sand_wet(f, p.y, q), night * 0.22f), 0.0f, 1.0f);
        const float grain = noise2(q * 13.0f) * 0.6f + noise2(q * 37.0f + f2(3.0f, 5.0f)) * 0.4f;
        const float patch = ground_fbm(q * 0.65f);
        const float warp = noise2(q * 0.75f + f2(2.3f, 8.1f));
        const float ripple = 0.5f + 0.5f * g_sin(q.x * 9.5f + q.y * 5.2f + warp * 5.0f);
        float3 dry = mix3(f3(0.700f, 0.500f, 0.215f), f3(0.530f, 0.355f, 0.128f), g_sat(patch * 1.1f - 0.05f));
        dry = dry * (0.88f + 0.20f * ripple) + f3(0.012f, 0.012f, 0.010f) * (grain - 0.5f);
        const float3 wetc = mix3(f3(0.262f, 0.155f, 0.070f), f3(0.440f, 0.290f, 0.130f), g_sat(patch * 1.1f + grain * 0.2f));
        color = mix3(dry, wetc, wet);
        const float shell = g_smooth(0.84f, 0.93f, noise2(q * 24.0f + f2(9.0f, 2.0f)));
        color = mix3(color, f3(0.855f, 0.7835f, 0.6172f), shell * 0.55f);
        const float foamwob = 0.024f * g_sin(q.x * 2.1f + f.time * 1.6f) + 0.018f * g_sin(q.y * 2.6f - f.time * 1.1f);
        const float foamline = g_smooth(0.032f, 0.0f, g_abs(p.y - 0.195f - foamwob));
        color = mix3(color, f3(0.80f, 0.84f, 0.78f), foamline * 0.50f * g_smooth(0.65f, 0.25f, p.y));
        rough = g_mix(0.74f, 0.20f, wet) + 0.10f * grain;
    } else if (kind == GK_MEADOW || kind == GK_BLOOM || kind == GK_TREE) {
        wet = g_clamp(g_max(rain * 0.78f, night * 0.30f), 0.0f, 1.0f);
        if (kind == GK_TREE) {
            const float litter = ground_fbm(q * 1.1f);
            color = mix3(f3(0.0252f, 0.1441f, 0.0802f), f3(0.1946f, 0.0844f, 0.0369f), g_sat(litter * 1.3f - 0.1f));
            const float moss = g_smooth(0.50f, 0.75f, noise2(q * 1.9f + f2(6.0f, 2.0f)));
            color = mix3(color, f3(0.1022f, 0.3515f, 0.0865f), moss * 0.55f);
            color = mix3(color, f3(0.3712f, 0.2232f, 0.0953f), g_smooth(0.78f, 0.92f, noise2(q * 7.5f)) * 0.4f);
            wet = g_max(rain * 0.55f, night * 0.28f);
            rough = g_mix(0.90f, 0.55f, wet);
        } else {
            const float patch = ground_fbm(q * 0.9f);
            const float blade = noise2(q * 5.3f + f2(1.2f, 9.4f));
            const float blade2 = noise2(q * 14.0f);
            color = mix3(f3(0.0252f, 0.1441f, 0.0802f), f3(0.1022f, 0.3515f, 0.0865f), g_sat(patch * 1.15f + blade * 0.20f));
            color = mix3(color, f3(0.1746f, 0.4508f, 0.0908f), g_sat(blade * 0.62f + blade2 * 0.30f - 0.30f));
            color = mix3(color, f3(0.2918f, 0.5711f, 0.1070f), g_sat(blade * 0.35f + blade2 * 0.25f - 0.30f));
            color = mix3(color, f3(0.325f, 0.260f, 0.090f), g_smooth(0.68f, 0.84f, noise2(q * 1.05f + f2(7.0f, 3.0f))) * 0.34f);
            color = mix3(color, f3(0.0252f, 0.1441f, 0.0802f), g_smooth(0.62f, 0.80f, noise2(q * 1.9f + f2(4.0f, 8.0f))) * 0.45f);
            if (kind == GK_BLOOM) {
                const float2 cq = q * 2.10f + f2(0.37f, 0.61f);
                const float2 ci = f2(g_floor(cq.x), g_floor(cq.y));
                const uint hh = hash2((uint)(int)ci.x, (uint)(int)ci.y);
                const float present = unit(hh);
                const float2 off = f2(unit(hash1(hh + 17u)) - 0.5f, unit(hash1(hh + 59u)) - 0.5f) * 0.72f;
                const float2 dd = f2(cq.x - ci.x - 0.5f - off.x, cq.y - ci.y - 0.5f - off.y);
                const float rad = 0.18f + 0.13f * unit(hash1(hh + 91u));
                const float dotm = g_smooth(rad, rad * 0.35f, g_sqrt(dot2(dd, dd))) * (present < 0.62f ? 1.0f : 0.0f);
                const float pick = unit(hash1(hh + 131u));
                const float3 fc = pick < 0.35f ? f3(1.0000f, 0.5583f, 0.0423f)
                                : pick < 0.62f ? f3(0.9047f, 0.8388f, 0.6939f)
                                : pick < 0.82f ? f3(0.8308f, 0.2918f, 0.3813f)
                                : f3(1.0000f, 0.2582f, 0.0467f);
                color = mix3(color, fc, dotm * 0.92f);
            }
            color = mix3(color, color * f3(0.62f, 0.72f, 0.68f), wet * 0.55f);
            rough = g_mix(0.86f, 0.42f, wet);
        }
    } else if (kind == GK_ROAD) {
        const float low = ground_puddle_mask(q);
        const float pud = low * g_smooth(0.10f, 0.45f, rain);
        const float stone = noise2(q * 8.5f);
        const float dirt = ground_fbm(q * 1.4f);
        color = mix3(f3(0.2623f, 0.0704f, 0.0144f), f3(0.4452f, 0.3712f, 0.2747f), g_sat(dirt * 0.9f + 0.1f));
        const float rut = g_smooth(0.55f, 0.75f, noise2(f2(q.x * 0.35f, q.y * 1.3f) + f2(2.0f, 5.0f)));
        color = mix3(color, f3(0.1946f, 0.0844f, 0.0369f), rut * 0.45f);
        color = mix3(color, f3(0.3231f, 0.3663f, 0.3325f), g_smooth(0.82f, 0.92f, stone) * 0.55f);
        const float3 pcol = mix3(f3(0.012f, 0.062f, 0.095f), f3(0.024f, 0.115f, 0.155f), dirt);
        color = mix3(color, pcol, g_sat(pud * 0.90f));
        wet = g_clamp(g_max(g_max(rain * 0.62f, pud * 0.95f), night * 0.58f), 0.0f, 1.0f);
        color = color * (1.0f - 0.36f * g_sat(g_max(rain, night * 0.8f) * (1.0f - pud)));
        rough = g_mix(g_mix(0.92f, 0.48f, g_max(rain, night * 0.85f)), 0.045f, g_sat(pud * 1.2f));
    } else if (kind == GK_DOCK) {
        const float seam = g_fract(p.x / 0.281f);
        const float board = g_floor(p.x / 0.281f);
        const float bid = unit(hash1((uint)(int)board * 2654435761u + 7u));
        const float groove = g_smooth(0.09f, 0.0f, g_min(seam, 1.0f - seam));
        const float grain = noise2(f2(p.x * 2.5f, p.z * 22.0f)) * 0.6f + noise2(f2(p.x * 8.0f, p.z * 45.0f)) * 0.4f;
        float3 wood = mix3(f3(0.1946f, 0.0844f, 0.0369f), f3(0.4621f, 0.1946f, 0.0844f), g_sat(bid * 0.7f + grain * 0.3f));
        wood = mix3(wood, f3(0.0953f, 0.0395f, 0.0160f), groove * 0.7f);
        const float nz = g_fract(p.z / 0.62f);
        const float nail = g_smooth(0.08f, 0.02f, g_sqrt((seam - 0.5f) * (seam - 0.5f) * 0.6f + (nz - 0.5f) * (nz - 0.5f) * 0.05f));
        wood = mix3(wood, f3(0.10f, 0.10f, 0.09f), nail * 0.5f);
        const float moss = g_smooth(0.62f, 0.80f, noise2(q * 2.3f + f2(1.0f, 7.0f))) * groove;
        wood = mix3(wood, f3(0.1022f, 0.3515f, 0.0865f), moss * 0.7f);
        wet = g_clamp(g_max(rain * 0.78f + 0.12f, night * 0.32f), 0.0f, 1.0f);
        color = wood * (1.0f - 0.30f * g_sat(g_max(rain, night * 0.8f)));
        rough = g_mix(0.66f, 0.26f, wet) + 0.12f * (1.0f - grain);
    } else if (kind == GK_SEA) {
        color = mix3(f3(0.020f, 0.080f, 0.070f), f3(0.190f, 0.160f, 0.100f), noise2(q * 1.1f));
        wet = 1.0f;
        rough = 0.15f;
    } else {
        const float cx = g_fract(p.x / 0.45f), cz = g_fract(p.z / 0.45f);
        const float seam = g_min(g_min(cx, 1.0f - cx), g_min(cz, 1.0f - cz));
        const float stone = g_smooth(0.06f, 0.14f, seam);
        const float hue = noise2(f2(g_floor(p.x / 0.45f) * 3.7f, g_floor(p.z / 0.45f) * 5.3f));
        float3 cob = mix3(f3(0.1384f, 0.1683f, 0.1590f), f3(0.3231f, 0.3663f, 0.3325f), hue);
        cob = mix3(f3(0.060f, 0.070f, 0.060f), cob, stone);
        if (kind == GK_HOUSE || kind == GK_STALL) {
            const float mud = noise2(q * 3.1f);
            cob = mix3(f3(0.1946f, 0.0844f, 0.0369f), f3(0.3712f, 0.2232f, 0.0953f), mud);
            cob = mix3(cob, f3(0.1384f, 0.1683f, 0.1590f), g_smooth(0.72f, 0.90f, noise2(q * 7.0f)) * 0.5f);
        }
        color = cob;
        wet = g_clamp(g_max(rain * 0.72f + 0.05f, night * 0.34f), 0.0f, 1.0f);
        rough = g_mix(0.82f, 0.30f, wet);
    }

    color = f3(g_sat(color.x), g_sat(color.y), g_sat(color.z));
    Surface s;
    s.color = color;
    s.rough = g_sat(rough);
    s.glow = 0.0f;
    s.wet = g_sat(wet);
    return s;
}

// Simple flat plane look for check_chip.sh: four ground kinds in 4 m blocks.
FN float3 ground_look(Frame f, float x, float y)
{
    const float3 ro = f.eye;
    const float3 rd = view_ray(f, x, y);
    if (rd.y > -0.001f) return mix3(f3(0.04f, 0.10f, 0.16f), f3(0.12f, 0.22f, 0.30f), g_sat(rd.y));
    const float t = (0.45f - ro.y) / rd.y;
    const float3 p = ro + rd * t;
    const int ix = (int)g_floor(p.x / 4.0f), iz = (int)g_floor(p.z / 4.0f);
    const uint h = hash2((uint)(ix + 64), (uint)(iz + 64));
    const int kind = h % 4u == 0u ? GK_SAND : h % 4u == 1u ? GK_MEADOW : h % 4u == 2u ? GK_BLOOM : GK_ROAD;
    const float steep = ground_steep(f3(0.0f, 1.0f, 0.0f));
    const float d0 = ground_detail(f, p, kind, steep);
    const float dx = ground_detail(f, p + f3(0.03f, 0.0f, 0.0f), kind, steep);
    const float dz = ground_detail(f, p + f3(0.0f, 0.0f, 0.03f), kind, steep);
    const float3 n = normal3(f3(-(dx - d0) / 0.03f, 1.0f, -(dz - d0) / 0.03f));
    const Surface s = ground_surface(f, p, n, kind);
    const float3 l = normal3(f.sun.y > -0.05f ? f.sun : f.moon);
    const float shade = g_max(dot3(n, l), 0.0f) * 0.8f + 0.35f;
    return s.color * shade;
}
