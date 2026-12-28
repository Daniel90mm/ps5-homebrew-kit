// The village of the island as distance functions with surfaces: five villagers' houses, a well, a market stall,
// lamp posts, a dock with posts and ropes, a rowing boat, and the old lighthouse with its gallery and Fresnel lens.
// Own spaces: metres, origin on the ground in the middle, front towards +z. World: sea level y = 0; the island top
// is y = 0.5. Colours are linear light. Estimated 8-12k instructions a pixel for the geometry march; no stack,
// calls, arrays, globals that change or heap. Check with check_chip.sh houses.h houses_look.
#pragma once
#include "gpuc.h"

#define Y0 0.5f

// ---- Linear palette, converted from apps/island/art.h ----
#define C_WARM       f3(1.0000f, 0.6795f, 0.1441f)
#define C_ORANGE     f3(1.0000f, 0.2582f, 0.0467f)
#define C_CORAL      f3(0.7605f, 0.0467f, 0.0395f)
#define C_RED_DARK   f3(0.3916f, 0.0232f, 0.0296f)
#define C_TEAL       f3(0.0284f, 0.1746f, 0.2831f)
#define C_BLUE       f3(0.0284f, 0.1878f, 0.5776f)
#define C_BLUE_DARK  f3(0.0168f, 0.1046f, 0.1946f)
#define C_DEEP       f3(0.0086f, 0.0319f, 0.0242f)
#define C_DEEP2      f3(0.0137f, 0.0561f, 0.0409f)
#define C_CREAM      f3(0.9047f, 0.8388f, 0.6939f)
#define C_PLASTER    f3(0.6867f, 0.6105f, 0.4564f)
#define C_SAND       f3(0.7835f, 0.5841f, 0.2582f)
#define C_SAND2      f3(0.5972f, 0.4020f, 0.1500f)
#define C_WOOD       f3(0.1946f, 0.0844f, 0.0369f)
#define C_WOOD_DARK  f3(0.0953f, 0.0395f, 0.0160f)
#define C_STONE      f3(0.2623f, 0.3325f, 0.3095f)
#define C_STONE_DARK f3(0.1046f, 0.1470f, 0.1329f)
#define C_GREY       f3(0.1384f, 0.1683f, 0.1590f)
#define C_MOSS       f3(0.0497f, 0.3813f, 0.1470f)
#define C_GREEN      f3(0.0561f, 0.2664f, 0.0999f)
#define C_LEAF       f3(0.2918f, 0.5711f, 0.1070f)
#define C_PURPLE     f3(0.1356f, 0.0561f, 0.2122f)
#define C_PURPLE_L   f3(0.2623f, 0.1022f, 0.3419f)
#define C_COPPER     f3(0.5841f, 0.1144f, 0.0130f)
#define C_BRASS      f3(1.0000f, 0.5583f, 0.0423f)
#define C_SKY        f3(0.0284f, 0.1878f, 0.5776f)
#define C_PALE       f3(0.5210f, 0.7682f, 0.7011f)
#define C_INK        f3(0.0044f, 0.0137f, 0.0110f)
#define C_WATER      f3(0.0110f, 0.0685f, 0.1500f)
#define C_WATER_L    f3(0.0452f, 0.3095f, 0.4020f)
#define C_WHITE      f3(0.8550f, 0.8550f, 0.8550f)

// ---- Geometry primitives ----
FN float3 clamp3(float3 c) { return f3(g_sat(c.x), g_sat(c.y), g_sat(c.z)); }
FN float signf(float x) { return x < 0.0f ? -1.0f : 1.0f; }

FN float sd_box(float3 p, float3 b)
{
    const float3 q = f3(g_abs(p.x) - b.x, g_abs(p.y) - b.y, g_abs(p.z) - b.z);
    const float3 m = f3(g_max(q.x, 0.0f), g_max(q.y, 0.0f), g_max(q.z, 0.0f));
    return length3(m) + g_min(g_max(q.x, g_max(q.y, q.z)), 0.0f);
}
FN float sd_round_box(float3 p, float3 b, float r) { return sd_box(p, f3(b.x - r, b.y - r, b.z - r)) - r; }
FN float sd_sphere(float3 p, float r) { return length3(p) - r; }
FN float sd_cyl_y(float3 p, float r, float h)
{
    const float2 q = f2(length2(f2(p.x, p.z)) - r, g_abs(p.y) - h);
    return g_min(g_max(q.x, q.y), 0.0f) + length2(f2(g_max(q.x, 0.0f), g_max(q.y, 0.0f)));
}
FN float sd_cone_y(float3 p, float y0, float height, float r1, float r2)
{
    const float hh = 0.5f * height;
    const float2 w = f2(length2(f2(p.x, p.z)), p.y - y0 - hh);
    const float2 k1 = f2(r2, hh);
    const float2 k2 = f2(r2 - r1, height);
    const float2 ca = f2(w.x - g_min(w.x, w.y < 0.0f ? r1 : r2), g_abs(w.y) - hh);
    const float t = g_clamp(dot2(f2(k1.x - w.x, k1.y - w.y), k2) / g_max(dot2(k2, k2), 1e-8f), 0.0f, 1.0f);
    const float2 cb = f2(w.x - k1.x + k2.x * t, w.y - k1.y + k2.y * t);
    const float s = (cb.x < 0.0f && ca.y < 0.0f) ? -1.0f : 1.0f;
    return s * g_sqrt(g_min(dot2(ca, ca), dot2(cb, cb)));
}
FN float sd_capsule(float3 p, float3 a, float3 b, float r)
{
    const float3 pa = p - a, ba = b - a;
    const float h = g_sat(dot3(pa, ba) / g_max(dot3(ba, ba), 1e-8f));
    return length3(pa - ba * h) - r;
}
FN float sd_torus_y(float3 p, float R, float r)
{
    const float2 q = f2(length2(f2(p.x, p.z)) - R, p.y);
    return length2(q) - r;
}
FN float sd_torus_z(float3 p, float R, float r)
{
    const float2 q = f2(length2(f2(p.x, p.y)) - R, p.z);
    return length2(q) - r;
}
FN float sd_ellipsoid_safe(float3 p, float3 r)
{
    const float m = g_min(r.x, g_min(r.y, r.z));
    return (length3(f3(p.x / r.x, p.y / r.y, p.z / r.z)) - 1.0f) * m;
}
FN float sd_tri2(float2 p, float2 p0, float2 p1, float2 p2)
{
    const float2 e0 = f2(p1.x - p0.x, p1.y - p0.y), e1 = f2(p2.x - p1.x, p2.y - p1.y), e2 = f2(p0.x - p2.x, p0.y - p2.y);
    const float2 v0 = f2(p.x - p0.x, p.y - p0.y), v1 = f2(p.x - p1.x, p.y - p1.y), v2 = f2(p.x - p2.x, p.y - p2.y);
    const float2 pq0 = f2(v0.x - e0.x * g_sat(dot2(v0, e0) / g_max(dot2(e0, e0), 1e-8f)), v0.y - e0.y * g_sat(dot2(v0, e0) / g_max(dot2(e0, e0), 1e-8f)));
    const float2 pq1 = f2(v1.x - e1.x * g_sat(dot2(v1, e1) / g_max(dot2(e1, e1), 1e-8f)), v1.y - e1.y * g_sat(dot2(v1, e1) / g_max(dot2(e1, e1), 1e-8f)));
    const float2 pq2 = f2(v2.x - e2.x * g_sat(dot2(v2, e2) / g_max(dot2(e2, e2), 1e-8f)), v2.y - e2.y * g_sat(dot2(v2, e2) / g_max(dot2(e2, e2), 1e-8f)));
    const float s = signf(e0.x * e2.y - e0.y * e2.x);
    const float3 d = f3(dot2(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x),
                        g_min(g_min(dot2(pq1, pq1), dot2(pq2, pq2)), 1e30f));
    const float d1 = s * (v1.x * e1.y - v1.y * e1.x), d2 = s * (v2.x * e2.y - v2.y * e2.x);
    const float dm = g_min(d.y, g_min(d1, d2));
    const float dist = g_min(d.x, g_min(dot2(pq1, pq1), dot2(pq2, pq2)));
    return -g_sqrt(dist) * signf(dm);
}
// deep: how far the gable's wall lies back under the edge of the roof, 0 for none.
FN float sd_gable_z(float3 p, float hw, float hd, float h, float deep)  // ridge along z, base y = 0
{
    const float d2 = sd_tri2(f2(p.x, p.y), f2(-hw, 0.0f), f2(hw, 0.0f), f2(0.0f, h));
    const float dz = g_abs(p.z) - hd;
    const float d = length2(f2(g_max(d2, 0.0f), g_max(dz, 0.0f))) + g_min(g_max(d2, dz), 0.0f);
    return g_max(d, -g_max(d2 + 0.16f, -deep - dz));
}
FN float sd_gable_x(float3 p, float hx, float hd, float h, float deep)  // ridge along x, base y = 0
{
    const float d2 = sd_tri2(f2(p.z, p.y), f2(-hd, 0.0f), f2(hd, 0.0f), f2(0.0f, h));
    const float dx = g_abs(p.x) - hx;
    const float d = length2(f2(g_max(d2, 0.0f), g_max(dx, 0.0f))) + g_min(g_max(d2, dx), 0.0f);
    return g_max(d, -g_max(d2 + 0.16f, -deep - dx));
}
FN float3 rot_y(float3 p, float a)
{
    const float c = g_cos(a), s = g_sin(a);
    return f3(c * p.x - s * p.z, p.y, s * p.x + c * p.z);
}
FN float3 rot_x(float3 p, float a)
{
    const float c = g_cos(a), s = g_sin(a);
    return f3(p.x, c * p.y - s * p.z, s * p.y + c * p.z);
}
FN float2 fold8(float x, float z)
{
    float a = g_abs(x), b = g_abs(z);
    if (a < b) { const float t = a; a = b; b = t; }
    return f2(a, b);
}

// Doors: hinge at hx, bottom at by, front plane at hz; open swings the free edge towards +z.
FN float3 door_local(float3 p, float hx, float by, float hz, float open)
{
    const float3 q = p - f3(hx, by, hz);
    const float c = g_cos(open), s = g_sin(open);
    return f3(c * q.x + s * q.z, q.y, -s * q.x + c * q.z);
}
FN float door_sd(float3 p, float hx, float by, float hz, float w, float h, float open)
{
    return sd_box(f3(door_local(p, hx, by, hz, open).x - w * 0.5f, door_local(p, hx, by, hz, open).y - h * 0.5f,
                     door_local(p, hx, by, hz, open).z), f3(w * 0.5f, h * 0.5f, 0.045f)) - 0.012f;
}

FN float but_door(float d, float3 p, float dx, float dw, float wall)  // a footing that leaves the way to the door free
{
    return g_max(d, g_min(dw * 0.5f + 0.06f - g_abs(p.x - dx), p.z - wall));
}

// ---- Window and doorway surfaces: warm room behind glass with a cheap parallax shift ----
FN Surface miss_surface(void)
{
    Surface s;
    s.color = f3(0.0f, 0.0f, 0.0f);
    s.rough = 1.0f;
    s.glow = -1.0f;
    s.wet = 0.0f;
    return s;
}
FN float3 interior_color(float2 s, int style, float time)
{
    float3 c = f3(0.55f, 0.30f, 0.11f) * (0.45f + 0.55f * g_sat(0.55f - 0.30f * s.y));
    if (style == 0) {                                           // fisher: lamp, table and a boat on the wall
        const float dl = length2(f2(s.x - 0.20f, s.y - 0.14f));
        c = mix3(c, f3(0.96f, 0.72f, 0.34f), g_smooth(0.24f, 0.06f, dl));
        c += f3(0.22f, 0.12f, 0.04f) * g_smooth(0.14f, 0.02f, g_abs(s.y + 0.34f)) * g_smooth(0.55f, 0.40f, g_abs(s.x));
        const float hull = g_smooth(0.10f, 0.02f, g_abs(s.y + 0.08f + 0.28f * s.x * s.x)) * g_smooth(0.52f, 0.38f, g_abs(s.x));
        c = mix3(c, f3(0.055f, 0.075f, 0.065f), hull * 0.72f);
    } else if (style == 1) {                                    // forge: fire, flicker and an anvil
        c = f3(0.46f, 0.15f, 0.035f) * (0.55f + 0.45f * g_sat(0.45f - s.y));
        const float fire = g_smooth(0.58f, 0.02f, length2(f2(s.x + 0.24f, s.y + 0.22f)));
        const float flick = 0.86f + 0.14f * g_sin(time * 9.0f + s.x * 7.0f);
        c += f3(1.00f, 0.52f, 0.10f) * fire * flick * 0.95f;
        const float anv = g_smooth(0.09f, 0.02f, g_abs(s.y + 0.14f)) * g_smooth(0.34f, 0.22f, g_abs(s.x - 0.22f));
        c = mix3(c, f3(0.04f, 0.035f, 0.03f), anv * 0.85f);
    } else if (style == 2) {                                    // shop: shelves, book spines and a lamp
        c = f3(0.66f, 0.50f, 0.28f) * (0.68f + 0.32f * g_sat(0.55f - 0.22f * s.y));
        const float rows = g_smooth(0.055f, 0.01f, g_abs(s.y - 0.30f)) + g_smooth(0.055f, 0.01f, g_abs(s.y)) + g_smooth(0.055f, 0.01f, g_abs(s.y + 0.30f));
        c = mix3(c, f3(0.10f, 0.055f, 0.028f), g_sat(rows) * 0.62f);
        const float books = g_smooth(-0.05f, 0.08f, s.x) * g_smooth(0.52f, 0.42f, s.y) * g_smooth(-0.46f, -0.36f, s.y);
        const float spine = 0.55f + 0.75f * g_fract(s.x * 8.0f);
        const float3 bookcol = mix3(f3(0.46f, 0.10f, 0.05f), f3(0.09f, 0.24f, 0.20f), g_fract(s.x * 3.0f + 0.2f));
        c = mix3(c, bookcol * spine, books * 0.58f * (1.0f - g_sat(rows) * 0.6f));
        const float dl = length2(f2(s.x + 0.40f, s.y - 0.10f));
        c = mix3(c, f3(1.0f, 0.80f, 0.42f), g_smooth(0.20f, 0.05f, dl));
    } else if (style == 3) {                                    // keeper: quiet lamp on a table, chair back
        c = f3(0.42f, 0.22f, 0.08f) * (0.55f + 0.45f * g_sat(0.5f - 0.25f * s.y));
        const float dl = length2(f2(s.x - 0.26f, s.y + 0.06f));
        c = mix3(c, f3(0.98f, 0.74f, 0.36f), g_smooth(0.26f, 0.06f, dl));
        c = mix3(c, f3(0.07f, 0.055f, 0.04f),
                 g_smooth(0.07f, 0.02f, g_abs(s.y + 0.30f)) * g_smooth(0.60f, 0.45f, g_abs(s.x)) * 0.7f);
        c = mix3(c, f3(0.08f, 0.06f, 0.045f),
                 g_smooth(0.05f, 0.015f, g_abs(s.x + 0.42f)) * g_smooth(0.45f, 0.35f, g_abs(s.y - 0.02f)) * 0.55f);
    } else if (style == 4) {                                    // child: bright room and a bunting of paper flags
        c = f3(0.86f, 0.62f, 0.26f) * (0.62f + 0.38f * g_sat(0.5f - 0.2f * s.y));
        const float dl = length2(f2(s.x - 0.12f, s.y - 0.10f));
        c = mix3(c, f3(1.0f, 0.86f, 0.52f), g_smooth(0.34f, 0.10f, dl));
        const float fx = g_fract((s.x + 0.9f) * 2.6f) - 0.5f;
        const float bunt = g_smooth(0.66f, 0.60f, s.y) * g_smooth(0.50f, 0.58f, s.y) * g_smooth(0.26f, 0.05f, g_abs(fx + 0.15f * g_sin(s.x * 13.0f)));
        c = mix3(c, mix3(f3(0.80f, 0.14f, 0.10f), f3(0.22f, 0.42f, 0.72f), g_fract((s.x + 0.9f) * 2.6f)), bunt * 0.75f);
        c = mix3(c, f3(0.20f, 0.12f, 0.06f), g_smooth(0.06f, 0.02f, g_abs(s.y + 0.32f - 0.2f * g_sin(s.x * 4.0f))) * 0.55f);
    } else if (style == 5) {                                    // plain candle behind a curtain
        const float dl = length2(f2(s.x, s.y + 0.08f));
        c = mix3(c, f3(0.98f, 0.76f, 0.38f), g_smooth(0.30f, 0.05f, dl));
        c = mix3(c, f3(0.10f, 0.07f, 0.04f), g_smooth(0.07f, 0.02f, g_abs(s.x)) * g_smooth(-0.10f, -0.25f, s.y) * 0.6f);
    } else if (style == 6) {                                    // lighthouse stairwell
        c = f3(0.48f, 0.23f, 0.07f) * (0.50f + 0.50f * g_sat(0.65f - 0.30f * s.y));
        const float dl = length2(f2(s.x - 0.10f, s.y + 0.18f));
        c = mix3(c, f3(1.0f, 0.74f, 0.34f), g_smooth(0.38f, 0.06f, dl));
        const float stair = g_smooth(0.10f, 0.03f, g_abs(s.y + 0.30f - 0.45f * s.x));
        c = mix3(c, f3(0.08f, 0.06f, 0.045f), stair * 0.55f);
    } else if (style == 7) {                                    // forge vent
        const float flick = 0.84f + 0.16f * g_sin(time * 10.0f + s.y * 9.0f);
        c = f3(0.55f, 0.16f, 0.035f) * (0.5f + 0.5f * g_sat(0.45f - 0.4f * s.y));
        c += f3(1.0f, 0.48f, 0.08f) * g_smooth(0.55f, 0.0f, length2(f2(s.x, s.y + 0.15f))) * flick;
    } else {                                                    // doorway: dim hall with a warm far room
        c = f3(0.28f, 0.13f, 0.055f) * (0.45f + 0.55f * g_sat(0.45f - 0.25f * s.y));
        const float dl = length2(f2(s.x - 0.05f, s.y + 0.05f));
        c = mix3(c, f3(0.70f, 0.42f, 0.18f), g_smooth(0.55f, 0.10f, dl) * 0.7f);
        c = mix3(c, f3(0.035f, 0.03f, 0.025f),
                 g_smooth(0.08f, 0.02f, g_abs(s.x + 0.38f)) * g_smooth(0.20f, 0.40f, s.y) * 0.85f);
    }
    return clamp3(c);
}
FN Surface window_rect(float3 p, float3 n, int face, float cu, float cv, float hw, float hh, int style,
                       float3 frame, float3 dir, float night, float time)
{
    Surface miss = miss_surface();
    float u = 0.0f, v = 0.0f, du = 0.0f, dv = 0.0f, dn = 0.0f;
    if (face == 0) {
        if (n.z < 0.5f) return miss;
        u = p.x - cu; v = p.y - cv; du = dir.x; dv = dir.y; dn = dir.z;
    } else if (face == 1) {
        if (n.x < 0.5f) return miss;
        u = p.z - cu; v = p.y - cv; du = dir.z; dv = dir.y; dn = dir.x;
    } else if (face == 2) {
        if (n.x > -0.5f) return miss;
        u = p.z - cu; v = p.y - cv; du = dir.z; dv = dir.y; dn = dir.x;
    } else {
        if (n.z > -0.5f) return miss;
        u = p.x - cu; v = p.y - cv; du = dir.x; dv = dir.y; dn = dir.z;
    }
    if (g_abs(u) > hw || g_abs(v) > hh) return miss;
    const float2 q = f2(u / hw, v / hh);
    const float cross = style == 4 || style == 6 ? 0.0f : 1.0f;
    const float border = g_max(g_max(g_smooth(0.84f, 0.899f, g_abs(q.x)), g_smooth(0.82f, 0.879f, g_abs(q.y))),
                               g_smooth(0.075f, 0.04f, g_abs(q.x)) * cross);
    const float mullion = cross * g_max(g_smooth(0.065f, 0.035f, g_abs(q.y - 0.04f)), 0.0f);
    const float fm = g_sat(g_max(border, mullion));
    Surface s;
    if (fm > 0.45f) {
        const float grain = noise3(f3(p.x * 3.1f, p.y * 3.1f, p.z * 3.1f + 2.0f));
        s.color = frame * (0.72f + 0.28f * grain) * (0.72f + 0.28f * night);
        s.rough = 0.58f;
        s.glow = 0.03f * night;
        s.wet = 0.55f;
        return s;
    }
    const float tpar = g_min(0.90f / g_max(-dn, 0.18f), 3.0f);
    const float2 sp = f2(q.x + (du / hw) * tpar, q.y + (dv / hh) * tpar);
    float3 c = interior_color(sp, style, time);
    const float side = g_smooth(0.62f, 0.78f, g_abs(q.x));
    const float fold = 0.72f + 0.28f * g_sin(q.x * 36.0f + q.y * 4.0f);
    const float3 curtain = mix3(f3(0.30f, 0.075f, 0.035f), f3(0.74f, 0.44f, 0.20f), fold) * 0.80f;
    c = mix3(c, curtain, side * 0.72f);
    const float3 dark = c * 0.13f + f3(0.012f, 0.022f, 0.028f);
    c = mix3(dark, c, g_sat(0.12f + 0.88f * night));
    const float strength = style == 1 || style == 7 ? 2.35f : style == 6 ? 1.45f : style == 4 ? 1.65f : 1.40f;
    float glow = night * strength;
    if (style == 7) glow = (0.28f + 0.72f * night) * strength;
    s.color = clamp3(c);
    s.rough = 0.13f;
    s.glow = glow * (1.0f - side * 0.25f);
    s.wet = 0.65f;
    return s;
}
// The opening behind a door, on the wall at z = wall only: cu its middle, cb its foot, hw half its width.
FN Surface doorway_rect(float3 p, float3 n, float wall, float cu, float cb, float hw, float high, float3 frame,
                        float3 dir, float night, float time)
{
    Surface miss = miss_surface();
    if (n.z < 0.5f || p.z > wall + 0.03f) return miss;
    const float hh = high * 0.5f;
    const float u = p.x - cu, v = p.y - (cb + hh);
    if (g_abs(u) > hw + 0.10f || g_abs(v) > hh + 0.10f) return miss;
    Surface s;
    if (g_abs(u) > hw - 0.005f || g_abs(v) > hh - 0.005f) {
        s.color = frame * (0.62f + 0.25f * night);
        s.rough = 0.70f;
        s.glow = 0.02f * night;
        s.wet = 0.25f;
        return s;
    }
    const float2 q = f2(u / hw, v / hh);
    const float tpar = g_min(0.90f / g_max(-dir.z, 0.18f), 3.0f);
    const float2 sp = f2(q.x + (dir.x / hw) * tpar, q.y + (dir.y / hh) * tpar);
    float3 c = interior_color(sp, 8, time);
    const float3 dark = c * 0.16f + f3(0.008f, 0.010f, 0.010f);
    c = mix3(dark, c, g_sat(0.15f + 0.85f * night));
    s.color = clamp3(c);
    s.rough = 0.85f;
    s.glow = night * 0.48f;
    s.wet = 0.10f;
    return s;
}

// ---- Shared material helpers ----
FN float3 stone_color(float3 p, float3 n, float seed, float wet)
{
    const float along = g_abs(n.z) > 0.5f ? p.x : p.z;
    const float2 uv = f2(along * 2.2f + 0.5f * g_floor(p.y * 3.2f), p.y * 3.2f);
    const float fx = g_fract(uv.x), fy = g_fract(uv.y);
    const float mortar = g_smooth(0.085f, 0.0f, g_min(g_min(fx, 1.0f - fx), g_min(fy, 1.0f - fy)));
    const float grain = noise3(f3(p.x * 2.7f + seed, p.y * 2.3f, p.z * 2.7f - seed));
    float3 c = mix3(C_STONE * 0.95f, C_STONE_DARK, g_sat(grain * 0.95f + 0.12f));
    c = mix3(c, C_PLASTER * 0.55f, g_sat(grain - 0.50f) * 0.62f);
    c = mix3(c, C_DEEP * 0.85f, mortar * 0.90f);
    const float moss = g_smooth(0.85f, 0.35f, p.y) * g_smooth(0.42f, 0.75f, grain + wet * 0.18f);
    c = mix3(c, C_MOSS * 0.78f, moss * 0.66f);
    return c;
}
FN Surface trim_surface(float3 c, float night, float wet)
{
    (void)night;
    Surface s;
    s.color = clamp3(c);
    s.rough = 0.62f;
    s.glow = 0.0f;
    s.wet = wet * 0.55f;
    return s;
}
FN Surface metal_surface(float3 c, float rough, float night, float wet)
{
    (void)night;
    Surface s;
    s.color = clamp3(c);
    s.rough = rough;
    s.glow = 0.0f;
    s.wet = wet * 0.75f;
    return s;
}

// Rows of roof tiles: along the ridge and up, in metres. No two have the same colour; moss where it is damp.
FN Surface roof_tiles(float3 c, float along, float up, float wet)
{
    const float row = up * 4.4f, k = g_floor(row), line = row - k, col = along * 2.5f + 0.5f * (float)((int)k & 1), i = g_floor(col);
    const float one = unit(hash2((uint)(int)k, (uint)(int)i)), gap = g_smooth(0.0f, 0.09f, 0.5f - g_abs(col - i - 0.5f));
    const float damp = 0.65f * noise2(f2(along * 0.9f, up * 1.5f)) + 0.35f * noise2(f2(along * 5.0f, up * 6.0f));
    Surface s;
    s.color = c * ((0.62f + 0.60f * one) * (0.50f + 0.50f * g_smooth(0.0f, 0.22f, line)) * (0.60f + 0.40f * gap));
    s.color = mix3(s.color, f3(0.10f, 0.15f, 0.06f), 0.55f * g_smooth(0.60f, 0.80f, damp + 0.1f * wet));
    s.rough = 0.75f; s.glow = 0.0f; s.wet = wet * 0.8f;
    return s;
}

// ================================================================================================================
// 1. Mira the fisher: low broad blue clapboard house, red door, porch, oars and hanging floats.
// ================================================================================================================
#define MIRA_W 3.5f
#define MIRA_D 2.6f
#define MIRA_H 2.75f
#define MIRA_R 2.15f
#define MIRA_DX -0.20f
#define MIRA_DW 0.95f
#define MIRA_DH 2.05f

FN float house_mira_distance(float3 p, float open)
{
    float d = sd_box(p - f3(0.0f, MIRA_H * 0.5f, 0.0f), f3(MIRA_W, MIRA_H * 0.5f, MIRA_D));
    d = g_min(d, but_door(sd_box(p - f3(0.0f, 0.22f, 0.0f), f3(MIRA_W + 0.13f, 0.22f, MIRA_D + 0.13f)), p, MIRA_DX, MIRA_DW, MIRA_D));
    d = g_min(d, sd_gable_x(p - f3(0.0f, MIRA_H, 0.0f), MIRA_W + 0.45f, MIRA_D + 0.42f, MIRA_R, 0.42f) - 0.035f);
    d = g_min(d, sd_box(p - f3(1.85f, MIRA_H + 1.80f, -0.55f), f3(0.32f, 0.90f, 0.32f)));
    d = g_min(d, sd_box(p - f3(1.85f, MIRA_H + MIRA_R + 0.52f, -0.55f), f3(0.41f, 0.075f, 0.41f)));
    // porch deck, posts and sloping roof
    d = g_min(d, sd_box(p - f3(MIRA_DX, 0.16f, MIRA_D + 0.65f), f3(1.35f, 0.16f, 0.65f)));
    d = g_min(d, sd_box(p - f3(MIRA_DX - 1.15f, 1.47f, MIRA_D + 1.12f), f3(0.07f, 1.15f, 0.07f)));
    d = g_min(d, sd_box(p - f3(MIRA_DX + 1.15f, 1.47f, MIRA_D + 1.12f), f3(0.07f, 1.15f, 0.07f)));
    d = g_min(d, sd_box(rot_x(p - f3(MIRA_DX, 2.62f, MIRA_D + 0.62f), -0.22f), f3(1.50f, 0.075f, 0.82f)));
    // door, step, sills
    d = g_min(d, door_sd(p, MIRA_DX - MIRA_DW * 0.5f, 0.02f, MIRA_D + 0.07f, MIRA_DW, MIRA_DH, open));
    d = g_min(d, sd_box(p - f3(MIRA_DX, 0.09f, MIRA_D + 0.30f), f3(MIRA_DW * 0.5f + 0.22f, 0.09f, 0.26f)));
    d = g_min(d, sd_box(p - f3(-2.45f, 0.86f, MIRA_D + 0.07f), f3(0.66f, 0.07f, 0.13f)));
    d = g_min(d, sd_box(p - f3(2.35f, 0.86f, MIRA_D + 0.07f), f3(0.66f, 0.07f, 0.13f)));
    // two oars against the east wall, and floats by the eave
    d = g_min(d, sd_capsule(p, f3(MIRA_W + 0.18f, 0.16f, 1.55f), f3(MIRA_W + 0.18f, 2.35f, 0.65f), 0.045f));
    d = g_min(d, sd_capsule(p, f3(MIRA_W + 0.18f, 0.16f, 1.15f), f3(MIRA_W + 0.18f, 2.28f, 0.30f), 0.045f));
    d = g_min(d, sd_sphere(p - f3(2.72f, 2.32f, MIRA_D + 0.52f), 0.13f));
    d = g_min(d, sd_sphere(p - f3(2.42f, 2.20f, MIRA_D + 0.52f), 0.11f));
    d = g_min(d, sd_sphere(p - f3(3.00f, 2.12f, MIRA_D + 0.52f), 0.10f));
    return d;
}
FN Surface house_mira_surface(float3 p, float3 n, float open, float night, float wet, float time, float3 dir)
{
    const float3 dc = door_local(p, MIRA_DX - MIRA_DW * 0.5f, 0.02f, MIRA_D + 0.07f, open);
    if (dc.x > -0.02f && dc.x < MIRA_DW + 0.02f && dc.y > 0.0f && dc.y < MIRA_DH + 0.02f && g_abs(dc.z) < 0.065f) {
        Surface s;
        const float plank = 0.72f + 0.28f * g_sin(dc.x * 48.0f);
        const float chip = g_smooth(0.62f, 0.78f, noise3(f3(dc.x * 5.0f, dc.y * 3.5f, 1.7f)));
        float3 c = mix3(C_CORAL, C_RED_DARK, g_sat(0.25f + plank * 0.45f));
        c = mix3(c, C_WOOD, chip * 0.65f);
        const float knob = length2(f2(dc.x - (MIRA_DW - 0.16f), dc.y - 1.02f));
        c = mix3(c, C_BRASS, g_smooth(0.075f, 0.035f, knob));
        const float port = length2(f2(dc.x - MIRA_DW * 0.5f, dc.y - 1.52f));
        float glow = 0.0f;
        if (port < 0.17f) {
            const float3 inner = interior_color(f2((dc.x - MIRA_DW * 0.5f) / 0.17f, (dc.y - 1.52f) / 0.17f), 5, time);
            c = mix3(C_WOOD_DARK, inner, g_sat(0.15f + 0.85f * night));
            glow = night * 1.25f;
        }
        s.color = clamp3(c);
        s.rough = 0.58f;
        s.glow = glow;
        s.wet = wet * 0.45f;
        return s;
    }
    if (p.y > MIRA_H + 0.005f) {
        if (p.x > 1.45f && p.x < 2.25f && p.z > -0.95f && p.z < -0.15f && p.y > MIRA_H + 0.75f)
            return trim_surface(stone_color(p, n, 3.0f, wet), night, wet);
        if (g_abs(n.x) > 0.55f) {
            const float beam = g_smooth(0.09f, 0.045f, g_abs(p.y - (MIRA_H + 0.38f)));
            return trim_surface(mix3(C_CREAM * 0.72f, C_WOOD_DARK, beam * 0.8f), night, wet);
        }
        return roof_tiles(f3(0.055f, 0.20f, 0.29f), p.x, p.y, wet);
    }
    Surface dw = doorway_rect(p, n, MIRA_D, MIRA_DX, 0.02f, MIRA_DW * 0.5f, MIRA_DH, C_CREAM * 0.85f, dir, night, time);
    if (dw.glow >= 0.0f) return dw;
    Surface w = window_rect(p, n, 0, -2.45f, 1.54f, 0.54f, 0.62f, 0, C_CREAM * 0.85f, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, 2.35f, 1.54f, 0.54f, 0.62f, 0, C_CREAM * 0.85f, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 1, 0.30f, 1.54f, 0.50f, 0.58f, 5, C_CREAM * 0.85f, dir, night, time);
    if (w.glow >= 0.0f) return w;
    if (g_abs(p.x) <= MIRA_W + 0.01f && g_abs(p.z) <= MIRA_D + 0.01f) {
        if (p.y < 0.44f) return trim_surface(stone_color(p, n, 1.0f, wet), night, wet);
        if (n.y > 0.55f) return trim_surface(C_CREAM * 0.78f, night, wet);
    } else {
        if (p.y < 0.45f && g_abs(p.x) <= MIRA_W + 0.15f && p.z <= MIRA_D + 0.15f) return trim_surface(stone_color(p, n, 1.0f, wet), night, wet);
        if (p.y < 0.20f && p.z > MIRA_D) return trim_surface(C_WOOD * 0.9f, night, wet);
        return trim_surface(C_WOOD, night, wet);
    }
    const float grain = noise3(f3(p.x * 1.3f, p.y * 1.7f, p.z * 1.3f));
    float3 c = mix3(C_TEAL, C_BLUE_DARK, g_sat(0.25f + grain * 0.65f));
    c = mix3(c, C_PALE * 0.35f, g_smooth(0.60f, 0.82f, grain) * 0.55f);
    const float clap = g_smooth(0.455f, 0.5f, g_fract(p.y * 6.4f));
    c = mix3(c, C_DEEP, clap * 0.36f);
    const float damp = g_smooth(0.65f, 0.15f, p.y) * (0.35f + 0.45f * wet);
    c = mix3(c, C_DEEP2, damp * 0.35f);
    if (g_abs(n.x) > 0.6f && p.x > MIRA_W - 0.05f) {
        const float net = g_smooth(0.085f, 0.02f, g_min(g_abs(g_fract((p.z + p.y) * 2.3f) - 0.5f), g_abs(g_fract((p.z - p.y) * 2.3f) - 0.5f)));
        c = mix3(c, C_CREAM * 0.62f, net * 0.28f);
    }
    const float halo = g_smooth(0.45f, 0.0f, g_abs(p.y - 1.54f) - 0.62f) * g_smooth(1.05f, 0.55f, g_min(g_abs(p.x + 2.45f), g_abs(p.x - 2.35f)));
    return trim_surface(mix3(c, C_WARM, halo * night * 0.18f), night, wet);
}

// ================================================================================================================
// 2. Otto the smith and tinker: stone forge with a big chimney, brass gear over the door and a forge vent.
// ================================================================================================================
#define OTTO_W 3.7f
#define OTTO_D 2.9f
#define OTTO_H 3.0f
#define OTTO_R 2.3f
#define OTTO_DX -0.35f
#define OTTO_DW 1.15f
#define OTTO_DH 2.25f

FN float gear_sd(float3 p)
{
    float d = sd_torus_z(p, 0.52f, 0.12f);
    d = g_min(d, sd_cyl_y(f3(p.x, p.z, p.y), 0.17f, 0.12f));
    const float2 q = fold8(p.x, p.y);
    const float2 tp = f2(q.x - 0.67f * 0.92388f, q.y - 0.67f * 0.38268f);
    d = g_min(d, length3(f3(tp.x, tp.y, p.z)) - 0.115f);
    return d;
}
FN float house_otto_distance(float3 p, float open)
{
    float d = sd_box(p - f3(0.0f, OTTO_H * 0.5f, 0.0f), f3(OTTO_W, OTTO_H * 0.5f, OTTO_D));
    d = g_min(d, but_door(sd_box(p - f3(0.0f, 0.26f, 0.0f), f3(OTTO_W + 0.16f, 0.26f, OTTO_D + 0.16f)), p, OTTO_DX, OTTO_DW, OTTO_D));
    d = g_min(d, sd_gable_z(p - f3(0.0f, OTTO_H, 0.0f), OTTO_W + 0.38f, OTTO_D + 0.34f, OTTO_R, 0.31f) - 0.03f);
    d = g_min(d, sd_box(p - f3(2.45f, OTTO_H + 0.85f, -1.05f), f3(0.55f, 1.85f, 0.55f)));
    d = g_min(d, sd_box(p - f3(2.45f, OTTO_H + 2.78f, -1.05f), f3(0.68f, 0.12f, 0.68f)));
    d = g_min(d, sd_box(p - f3(-2.25f, OTTO_H + 1.55f, 0.65f), f3(0.34f, 1.15f, 0.34f)));
    // forge hood over the east vent
    d = g_min(d, sd_box(p - f3(2.40f, 2.62f, OTTO_D + 0.35f), f3(0.82f, 0.12f, 0.45f)));
    d = g_min(d, sd_box(p - f3(2.40f, 2.95f, OTTO_D + 0.12f), f3(0.52f, 0.28f, 0.18f)));
    // big door, step, sills
    d = g_min(d, door_sd(p, OTTO_DX - OTTO_DW * 0.5f, 0.03f, OTTO_D + 0.08f, OTTO_DW, OTTO_DH, open));
    d = g_min(d, sd_box(p - f3(OTTO_DX, 0.10f, OTTO_D + 0.34f), f3(OTTO_DW * 0.5f + 0.24f, 0.10f, 0.28f)));
    d = g_min(d, sd_box(p - f3(2.40f, 0.94f, OTTO_D + 0.07f), f3(0.53f, 0.08f, 0.14f)));
    d = g_min(d, sd_box(p - f3(-2.55f, 1.10f, OTTO_D + 0.07f), f3(0.48f, 0.08f, 0.13f)));
    // gear on the front gable
    d = g_min(d, gear_sd(p - f3(0.0f, OTTO_H + 0.78f, OTTO_D + 0.14f)));
    return d;
}
FN Surface house_otto_surface(float3 p, float3 n, float open, float night, float wet, float time, float3 dir)
{
    const float3 dc = door_local(p, OTTO_DX - OTTO_DW * 0.5f, 0.03f, OTTO_D + 0.08f, open);
    if (dc.x > -0.02f && dc.x < OTTO_DW + 0.02f && dc.y > 0.0f && dc.y < OTTO_DH + 0.02f && g_abs(dc.z) < 0.07f) {
        Surface s;
        const float planks = 0.68f + 0.32f * g_sin(dc.x * 30.0f);
        float3 c = mix3(C_WOOD_DARK, C_WOOD, planks * 0.55f);
        const float band = g_smooth(0.055f, 0.02f, g_abs(dc.y - 0.48f)) + g_smooth(0.055f, 0.02f, g_abs(dc.y - 1.18f)) +
                           g_smooth(0.055f, 0.02f, g_abs(dc.y - 1.88f));
        c = mix3(c, C_GREY * 0.75f, g_sat(band) * 0.8f);
        for (int k = 0; k < 5; k++) {
            const float rx = 0.14f + 0.22f * (float)k;
            const float rv = length2(f2(dc.x - rx, dc.y - (k - 2) * 0.35f - 1.18f));
            c = mix3(c, C_BRASS * 0.55f, g_smooth(0.035f, 0.015f, rv));
        }
        const float ring = g_abs(length2(f2(dc.x - (OTTO_DW - 0.20f), dc.y - 1.05f)) - 0.085f);
        c = mix3(c, C_BRASS, g_smooth(0.030f, 0.012f, ring));
        s.color = clamp3(c);
        s.rough = 0.50f;
        s.glow = 0.0f;
        s.wet = wet * 0.42f;
        return s;
    }
    if (p.y > OTTO_H + 0.005f) {
        const float rgear = length2(f2(p.x, p.y - (OTTO_H + 0.78f)));
        if (p.z > OTTO_D + 0.01f && gear_sd(p - f3(0.0f, OTTO_H + 0.78f, OTTO_D + 0.14f)) < 0.03f) {
            return metal_surface(mix3(C_BRASS, C_COPPER, g_sat(0.35f + 0.3f * g_sin(rgear * 22.0f))), 0.34f, night, wet);
        }
        if (p.x > 1.82f && p.x < 3.12f && p.z > -1.68f && p.z < -0.42f && p.y > OTTO_H + 0.5f)
            return trim_surface(stone_color(p, n, 5.0f, wet), night, wet);
        if (g_abs(n.z) > 0.55f) {
            const float beam = g_smooth(0.10f, 0.05f, g_abs(p.y - (OTTO_H + 0.58f)));
            const float brace = g_smooth(0.09f, 0.03f, g_abs(g_abs(p.x) - (p.y - OTTO_H) * 0.8f)) * g_smooth(0.15f, 0.5f, g_abs(p.x));
            return trim_surface(mix3(stone_color(p, n, 4.0f, wet) * 0.85f, C_WOOD_DARK, g_sat(g_max(beam, brace)) * 0.85f), night, wet);
        }
        return roof_tiles(f3(0.33f, 0.125f, 0.045f), p.z, p.y, wet);
    }
    Surface dw = doorway_rect(p, n, OTTO_D, OTTO_DX, 0.03f, OTTO_DW * 0.5f, OTTO_DH, C_STONE * 0.9f, dir, night, time);
    if (dw.glow >= 0.0f) return dw;
    Surface w = window_rect(p, n, 0, 2.40f, 1.48f, 0.36f, 0.46f, 7, C_STONE_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, -2.55f, 1.68f, 0.44f, 0.55f, 1, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 1, 0.20f, 1.68f, 0.46f, 0.55f, 1, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    if (g_abs(p.x) <= OTTO_W + 0.01f && g_abs(p.z) <= OTTO_D + 0.01f) {
        if (n.y > 0.55f) return trim_surface(stone_color(p, n, 6.0f, wet) * 0.8f, night, wet);
    } else if (p.y < 0.22f && p.z > OTTO_D) {
        return trim_surface(stone_color(p, n, 6.0f, wet), night, wet);
    } else if (p.z > OTTO_D && p.y > 2.3f) {
        return metal_surface(mix3(C_GREY, C_COPPER, g_smooth(0.35f, 0.8f, noise3(p * 2.0f)) * 0.65f), 0.50f, night, wet);
    } else if (p.y > 0.88f && p.y < 1.04f && p.x > 1.55f && p.x < 3.25f && p.z > OTTO_D) {
        return metal_surface(C_GREY * 0.7f, 0.5f, night, wet);
    }
    float3 stone = stone_color(p, n, 2.0f, wet);
    const float spill = g_smooth(0.55f, 0.0f, g_abs(p.y - 1.48f) - 0.46f) * g_smooth(1.25f, 0.72f, g_min(g_abs(p.x - 2.40f), g_abs(p.x + 2.55f)));
    stone = mix3(stone, C_WARM, spill * night * 0.20f);
    return trim_surface(stone, night, wet);
}

// ================================================================================================================
// 3. Bea the reader and shopkeeper: tall narrow plastered house, purple roof, timber frame, shop window and awning.
// ================================================================================================================
#define BEA_W 2.9f
#define BEA_D 2.7f
#define BEA_H 4.9f
#define BEA_R 2.6f
#define BEA_DX 1.55f
#define BEA_DW 0.90f
#define BEA_DH 2.05f

FN float house_bea_distance(float3 p, float open)
{
    float d = sd_box(p - f3(0.0f, BEA_H * 0.5f, 0.0f), f3(BEA_W, BEA_H * 0.5f, BEA_D));
    d = g_min(d, but_door(sd_box(p - f3(0.0f, 0.24f, 0.0f), f3(BEA_W + 0.12f, 0.24f, BEA_D + 0.12f)), p, BEA_DX, BEA_DW, BEA_D));
    d = g_min(d, sd_box(p - f3(0.0f, 2.50f, 0.0f), f3(BEA_W + 0.10f, 0.12f, BEA_D + 0.10f)));
    d = g_min(d, sd_gable_z(p - f3(0.0f, BEA_H, 0.0f), BEA_W + 0.40f, BEA_D + 0.36f, BEA_R, 0.33f) - 0.03f);
    d = g_min(d, sd_box(p - f3(-1.75f, BEA_H + 1.55f, -0.60f), f3(0.34f, 1.25f, 0.34f)));
    d = g_min(d, sd_box(p - f3(-1.75f, BEA_H + BEA_R + 0.45f, -0.60f), f3(0.43f, 0.08f, 0.43f)));
    // awning over the shop window
    d = g_min(d, sd_box(rot_x(p - f3(-0.90f, 2.42f, BEA_D + 0.48f), -0.24f), f3(1.46f, 0.055f, 0.68f)));
    // tail of the awning
    d = g_min(d, sd_box(p - f3(-0.90f, 2.20f, BEA_D + 1.08f), f3(1.46f, 0.10f, 0.025f)));
    // hanging sign above the door
    d = g_min(d, sd_capsule(p, f3(1.55f, 3.02f, BEA_D + 0.03f), f3(1.55f, 3.02f, BEA_D + 0.58f), 0.035f));
    d = g_min(d, sd_box(p - f3(1.55f, 2.76f, BEA_D + 0.45f), f3(0.42f, 0.28f, 0.045f)));
    d = g_min(d, sd_box(p - f3(1.55f, 2.50f, BEA_D + 0.07f), f3(0.46f, 0.07f, 0.13f)));
    d = g_min(d, sd_box(p - f3(-1.35f, 2.98f, BEA_D + 0.16f), f3(0.62f, 0.10f, 0.16f)));
    d = g_min(d, sd_box(p - f3(1.35f, 2.98f, BEA_D + 0.16f), f3(0.62f, 0.10f, 0.16f)));
    d = g_min(d, door_sd(p, BEA_DX - BEA_DW * 0.5f, 0.03f, BEA_D + 0.08f, BEA_DW, BEA_DH, open));
    d = g_min(d, sd_box(p - f3(BEA_DX, 0.10f, BEA_D + 0.34f), f3(BEA_DW * 0.5f + 0.20f, 0.10f, 0.27f)));
    d = g_min(d, sd_box(p - f3(-0.90f, 0.88f, BEA_D + 0.07f), f3(1.28f, 0.08f, 0.14f)));
    return d;
}
FN Surface house_bea_surface(float3 p, float3 n, float open, float night, float wet, float time, float3 dir)
{
    const float3 dc = door_local(p, BEA_DX - BEA_DW * 0.5f, 0.03f, BEA_D + 0.08f, open);
    if (dc.x > -0.02f && dc.x < BEA_DW + 0.02f && dc.y > 0.0f && dc.y < BEA_DH + 0.02f && g_abs(dc.z) < 0.065f) {
        Surface s;
        const float panel = g_smooth(0.10f, 0.04f, g_min(g_abs(dc.x - BEA_DW * 0.5f) - 0.30f, g_abs(dc.y - 1.05f) - 0.62f));
        float3 c = mix3(C_TEAL, C_BLUE_DARK, 0.35f + 0.35f * g_sin(dc.x * 36.0f));
        c = mix3(c, C_PURPLE_L * 0.65f, g_smooth(0.06f, 0.02f, g_abs(panel - 0.5f)) * 0.35f);
        const float knob = length2(f2(dc.x - (BEA_DW - 0.15f), dc.y - 1.03f));
        c = mix3(c, C_BRASS, g_smooth(0.070f, 0.030f, knob));
        const float plate = length2(f2(dc.x - (BEA_DW - 0.16f), dc.y - 1.10f)) - 0.085f;
        c = mix3(c, C_BRASS * 0.75f, g_smooth(0.025f, 0.0f, g_abs(plate)) * 0.5f);
        s.color = clamp3(c);
        s.rough = 0.45f;
        s.glow = 0.0f;
        s.wet = wet * 0.45f;
        return s;
    }
    // awning stripe before the generic roof/wall split
    if (p.z > BEA_D + 0.12f && p.y > 2.08f && p.y < 2.86f && p.x > -2.45f && p.x < 0.65f && (n.y > 0.15f || p.z > BEA_D + 0.9f)) {
        const float stripe = g_fract(p.x * 2.6f + 0.1f);
        const float weather = noise3(f3(p.x * 2.2f, p.y * 2.2f, p.z * 2.2f));
        float3 c = mix3(C_CORAL * 0.82f, C_CREAM * 0.86f, g_smooth(0.45f, 0.55f, stripe));
        c = mix3(c, C_PLASTER * 0.65f, g_smooth(0.55f, 0.85f, weather) * 0.35f);
        Surface s;
        s.color = clamp3(c);
        s.rough = 0.70f;
        s.glow = 0.0f;
        s.wet = wet * 0.8f;
        return s;
    }
    // hanging sign
    if (p.x > 1.05f && p.x < 2.05f && p.y > 2.42f && p.y < 3.10f && p.z > BEA_D + 0.32f && p.z < BEA_D + 0.56f) {
        Surface s;
        float3 c = C_WOOD_DARK;
        if (g_abs(n.z) > 0.4f && p.y > 2.55f && p.y < 2.97f && g_abs(p.x - 1.55f) < 0.34f) {
            const float frame = g_smooth(0.050f, 0.020f, g_min(g_abs(p.x - 1.55f) - 0.28f, g_abs(p.y - 2.76f) - 0.20f));
            c = mix3(C_CREAM * 0.75f, C_WOOD_DARK, frame * 0.6f);
            // a little book symbol
            const float book = g_smooth(0.03f, 0.01f, g_abs(g_abs(p.x - 1.55f) - 0.15f)) * g_smooth(0.16f, 0.13f, g_abs(p.y - 2.76f));
            c = mix3(c, C_TEAL, book * 0.7f);
        }
        s.color = clamp3(c);
        s.rough = 0.55f;
        s.glow = 0.0f;
        s.wet = wet * 0.6f;
        return s;
    }
    if (p.y > BEA_H + 0.005f) {
        if (p.x > -2.18f && p.x < -1.32f && p.z > -1.04f && p.z < -0.16f && p.y > BEA_H + 0.3f)
            return trim_surface(stone_color(p, n, 8.0f, wet), night, wet);
        if (g_abs(n.z) > 0.55f) {
            const float beam = g_max(g_smooth(0.09f, 0.04f, g_abs(p.y - (BEA_H + 0.55f))),
                                     g_max(g_smooth(0.08f, 0.035f, g_abs(p.x)), g_smooth(0.075f, 0.03f, g_abs(g_abs(p.x) - (p.y - BEA_H) * 0.72f))));
            const float grain = noise3(f3(p.x * 1.9f, p.y * 1.9f, p.z * 1.9f));
            float3 c = mix3(C_CREAM * 0.86f, C_PLASTER, 0.35f + 0.35f * grain);
            c = mix3(c, C_WOOD_DARK, g_sat(beam) * 0.88f);
            return trim_surface(c, night, wet);
        }
        return roof_tiles(f3(0.23f, 0.095f, 0.29f), p.z, p.y, wet);
    }
    Surface dw = doorway_rect(p, n, BEA_D, BEA_DX, 0.03f, BEA_DW * 0.5f, BEA_DH, C_WOOD_DARK, dir, night, time);
    if (dw.glow >= 0.0f) return dw;
    Surface w = window_rect(p, n, 0, -0.90f, 1.58f, 1.20f, 0.80f, 2, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, -1.35f, 3.78f, 0.52f, 0.68f, 5, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, 1.35f, 3.78f, 0.52f, 0.68f, 5, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 1, -0.20f, 3.85f, 0.46f, 0.60f, 3, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    // round attic window in the gable
    if (p.z > BEA_D - 0.05f && n.z > 0.5f && p.y > BEA_H + 0.2f && p.y < BEA_H + 1.8f) {
        const float rr = length2(f2(p.x, p.y - (BEA_H + 0.92f)));
        if (rr < 0.36f) {
            Surface s;
            float3 c = interior_color(f2(p.x / 0.34f, (p.y - BEA_H - 0.92f) / 0.34f), 5, time);
            const float3 dark = c * 0.13f + f3(0.012f, 0.022f, 0.028f);
            c = mix3(dark, c, g_sat(0.12f + 0.88f * night));
            if (rr > 0.28f) c = mix3(C_WOOD_DARK, c, 0.2f);
            s.color = clamp3(c);
            s.rough = 0.15f;
            s.glow = night * 2.2f;
            s.wet = 0.6f;
            return s;
        }
    }
    if (p.y < 0.44f) return trim_surface(stone_color(p, n, 7.0f, wet), night, wet);
    if (g_abs(p.x) <= BEA_W + 0.01f && g_abs(p.z) <= BEA_D + 0.01f) {
        if (n.y > 0.55f) return trim_surface(C_CREAM * 0.76f, night, wet);
        // timber frame on plaster
        const float along = g_abs(n.z) > 0.5f ? p.x : p.z;
        const float grain = noise3(f3(p.x * 1.7f, p.y * 1.5f, p.z * 1.7f));
        float3 c = mix3(C_CREAM * 0.92f, C_PLASTER, 0.25f + 0.45f * grain);
        const float frame = g_max(g_smooth(0.11f, 0.06f, g_abs(p.y - 2.62f)),
                                  g_max(g_smooth(0.10f, 0.05f, g_abs(g_abs(along) - (BEA_W - 0.18f))),
                                        g_smooth(0.085f, 0.04f, g_abs(g_abs(along) - 1.45f)) * g_smooth(2.45f, 2.75f, p.y) * 0.9f));
        const float brace = g_smooth(0.085f, 0.04f, g_abs(g_abs(along) - (p.y - 2.60f) * 0.9f)) * g_smooth(3.2f, 2.9f, p.y) * g_smooth(1.2f, 1.6f, g_abs(along));
        c = mix3(c, C_WOOD_DARK * 1.4f, g_sat(g_max(frame, brace)) * 0.88f);
        c = mix3(c, C_PLASTER * 0.58f, g_smooth(0.55f, 0.85f, grain) * 0.30f);
        c = mix3(c, C_DEEP2, g_smooth(0.8f, 0.15f, p.y) * 0.22f);
        const float halo = g_smooth(0.55f, 0.0f, g_abs(p.y - 1.58f) - 0.80f) * g_smooth(1.45f, 0.95f, g_abs(p.x + 0.90f));
        return trim_surface(mix3(c, C_WARM, halo * night * 0.16f), night, wet);
    }
    if (p.z > BEA_D && p.y > 2.45f) return trim_surface(C_WOOD_DARK, night, wet);
    if (p.z > BEA_D && p.y < 0.25f) return trim_surface(stone_color(p, n, 7.0f, wet), night, wet);
    if (p.x > BEA_W && g_abs(p.z) < 0.2f) return trim_surface(C_WOOD_DARK, night, wet);
    return trim_surface(C_CREAM * 0.80f, night, wet);
}

// ================================================================================================================
// 4. Sten the old keeper: stone cottage with a steep slate roof and a little copper cupola like a tiny lighthouse.
// ================================================================================================================
#define STEN_W 3.6f
#define STEN_D 3.0f
#define STEN_H 2.5f
#define STEN_R 2.4f
#define STEN_DX 0.10f
#define STEN_DW 0.92f
#define STEN_DH 1.98f

FN float house_sten_distance(float3 p, float open)
{
    float d = sd_box(p - f3(0.0f, STEN_H * 0.5f, 0.0f), f3(STEN_W, STEN_H * 0.5f, STEN_D));
    d = g_min(d, but_door(sd_box(p - f3(0.0f, 0.24f, 0.0f), f3(STEN_W + 0.15f, 0.24f, STEN_D + 0.15f)), p, STEN_DX, STEN_DW, STEN_D));
    d = g_min(d, sd_gable_x(p - f3(0.0f, STEN_H, 0.0f), STEN_W + 0.38f, STEN_D + 0.38f, STEN_R, 0.35f) - 0.035f);
    // cupola on the west end of the ridge
    d = g_min(d, sd_cyl_y(p - f3(-2.05f, 4.92f, 0.0f), 0.62f, 0.68f));
    d = g_min(d, sd_cyl_y(p - f3(-2.05f, 5.58f, 0.0f), 0.78f, 0.08f));
    d = g_min(d, sd_cone_y(p - f3(-2.05f, 5.64f, 0.0f), 0.0f, 0.78f, 0.80f, 0.05f));
    d = g_min(d, sd_capsule(p, f3(-2.05f, 6.40f, 0.0f), f3(-2.05f, 6.85f, 0.0f), 0.035f));
    // chimney
    d = g_min(d, sd_box(p - f3(2.35f, STEN_H + 1.72f, -0.45f), f3(0.34f, 0.92f, 0.34f)));
    d = g_min(d, sd_box(p - f3(2.35f, STEN_H + STEN_R + 0.38f, -0.45f), f3(0.43f, 0.08f, 0.43f)));
    // door, step, sills and a bench under the east window
    d = g_min(d, door_sd(p, STEN_DX - STEN_DW * 0.5f, 0.03f, STEN_D + 0.08f, STEN_DW, STEN_DH, open));
    d = g_min(d, sd_box(p - f3(STEN_DX, 0.10f, STEN_D + 0.34f), f3(STEN_DW * 0.5f + 0.20f, 0.10f, 0.27f)));
    d = g_min(d, sd_box(p - f3(-1.90f, 0.84f, STEN_D + 0.07f), f3(0.64f, 0.07f, 0.13f)));
    d = g_min(d, sd_box(p - f3(1.90f, 0.84f, STEN_D + 0.07f), f3(0.64f, 0.07f, 0.13f)));
    d = g_min(d, sd_box(p - f3(1.90f, 0.42f, STEN_D + 0.34f), f3(0.72f, 0.07f, 0.22f)));
    d = g_min(d, sd_box(p - f3(1.28f, 0.22f, STEN_D + 0.34f), f3(0.06f, 0.22f, 0.18f)));
    d = g_min(d, sd_box(p - f3(2.52f, 0.22f, STEN_D + 0.34f), f3(0.06f, 0.22f, 0.18f)));
    // wall lantern beside the door
    d = g_min(d, sd_box(p - f3(0.92f, 1.62f, STEN_D + 0.18f), f3(0.10f, 0.16f, 0.10f)));
    d = g_min(d, sd_box(p - f3(0.92f, 1.80f, STEN_D + 0.18f), f3(0.13f, 0.04f, 0.13f)));
    d = g_min(d, sd_box(p - f3(0.92f, 1.54f, STEN_D + 0.08f), f3(0.035f, 0.035f, 0.10f)));
    return d;
}
FN Surface house_sten_surface(float3 p, float3 n, float open, float night, float wet, float time, float3 dir)
{
    const float3 dc = door_local(p, STEN_DX - STEN_DW * 0.5f, 0.03f, STEN_D + 0.08f, open);
    if (dc.x > -0.02f && dc.x < STEN_DW + 0.02f && dc.y > 0.0f && dc.y < STEN_DH + 0.02f && g_abs(dc.z) < 0.065f) {
        Surface s;
        float3 c = mix3(C_WOOD, C_WOOD_DARK, 0.45f + 0.30f * g_sin(dc.x * 40.0f));
        c = mix3(c, C_STONE, g_smooth(0.62f, 0.78f, noise3(f3(dc.x * 5.0f, dc.y * 3.0f, 4.0f))) * 0.35f);
        const float hinge = g_smooth(0.04f, 0.02f, g_abs(dc.y - 0.55f)) + g_smooth(0.04f, 0.02f, g_abs(dc.y - 1.45f));
        c = mix3(c, C_GREY * 0.6f, g_sat(hinge) * 0.75f);
        const float knob = length2(f2(dc.x - (STEN_DW - 0.16f), dc.y - 1.00f));
        c = mix3(c, C_BRASS, g_smooth(0.075f, 0.030f, knob));
        const float port = length2(f2(dc.x - STEN_DW * 0.5f, dc.y - 1.48f));
        float glow = 0.0f;
        if (port < 0.16f) {
            c = mix3(C_WOOD_DARK, interior_color(f2((dc.x - STEN_DW * 0.5f) / 0.16f, (dc.y - 1.48f) / 0.16f), 3, time), night);
            glow = night * 1.15f;
        }
        s.color = clamp3(c);
        s.rough = 0.62f;
        s.glow = glow;
        s.wet = wet * 0.40f;
        return s;
    }
    // wall lantern
    if (p.x > 0.78f && p.x < 1.06f && p.y > 1.44f && p.y < 1.84f && p.z > STEN_D + 0.05f && p.z < STEN_D + 0.32f) {
        if (p.y > 1.50f && p.y < 1.78f && p.z > STEN_D + 0.11f) {
            Surface s;
            s.color = clamp3(mix3(C_WARM, C_ORANGE, 0.35f + 0.25f * g_sin(time * 8.0f + p.y * 12.0f)));
            s.rough = 0.22f;
            s.glow = night * 3.4f;
            s.wet = 0.25f;
            return s;
        }
        return metal_surface(C_GREY * 0.65f, 0.42f, night, wet);
    }
    if (p.y > STEN_H + 0.005f) {
        // cupola
        const float rc = length2(f2(p.x + 2.05f, p.z));
        if (rc < 0.82f && p.y > 4.2f) {
            if (p.y > 6.30f) return metal_surface(C_COPPER, 0.35f, night, wet);
            if (p.y > 5.58f && p.y < 6.30f) {
                const float pat = noise3(p * 3.0f);
                return metal_surface(mix3(C_COPPER * 0.8f, C_MOSS * 0.75f, g_sat(0.2f + pat * 0.7f)), 0.45f, night, wet);
            }
            Surface cw = window_rect(p, n, 0, -2.05f, 5.02f, 0.24f, 0.34f, 6, C_WOOD_DARK, dir, night, time);
            if (cw.glow >= 0.0f) return cw;
            if (rc > 0.66f) {
                return metal_surface(mix3(C_GREY * 0.7f, C_COPPER, g_smooth(0.4f, 0.8f, noise3(p * 2.7f)) * 0.5f), 0.45f, night, wet);
            }
        }
        if (p.x > 1.85f && p.x < 2.85f && p.z > -0.95f && p.z < 0.05f && p.y > STEN_H + 0.65f)
            return trim_surface(stone_color(p, n, 11.0f, wet), night, wet);
        if (g_abs(n.x) > 0.55f) {
            const float beam = g_smooth(0.09f, 0.04f, g_abs(p.y - (STEN_H + 0.42f)));
            return trim_surface(mix3(stone_color(p, n, 12.0f, wet) * 0.82f, C_WOOD_DARK, beam * 0.8f), night, wet);
        }
        return roof_tiles(f3(0.12f, 0.18f, 0.18f), p.x, p.y, wet);
    }
    Surface dw = doorway_rect(p, n, STEN_D, STEN_DX, 0.03f, STEN_DW * 0.5f, STEN_DH, C_STONE_DARK, dir, night, time);
    if (dw.glow >= 0.0f) return dw;
    Surface w = window_rect(p, n, 0, -1.90f, 1.50f, 0.52f, 0.62f, 3, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, 1.90f, 1.50f, 0.52f, 0.62f, 3, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 2, 0.20f, 1.52f, 0.46f, 0.58f, 5, C_WOOD_DARK, dir, night, time);
    if (w.glow >= 0.0f) return w;
    // shutters on the front windows
    if (n.z > 0.5f && p.y > 0.82f && p.y < 2.62f) {
        const float sx = g_abs(p.x);
        const float sh = g_smooth(0.16f, 0.10f, g_min(g_abs(sx - 1.25f), g_abs(sx - 2.55f))) * g_smooth(0.78f, 0.86f, p.y) * g_smooth(2.36f, 2.28f, p.y);
        if (sh > 0.35f) {
            const float slat = 0.70f + 0.30f * g_sin(p.y * 26.0f);
            return trim_surface(mix3(C_DEEP2, C_WOOD_DARK, 0.5f) * slat, night, wet);
        }
    }
    if (g_abs(p.x) <= STEN_W + 0.01f && g_abs(p.z) <= STEN_D + 0.01f) {
        if (p.y < 0.46f) {
            float3 c = stone_color(p, n, 10.0f, wet);
            c = mix3(c, C_CREAM * 0.65f, g_smooth(0.3f, 0.6f, noise3(p * 2.5f)) * 0.35f);
            return trim_surface(c, night, wet);
        }
        if (n.y > 0.55f) return trim_surface(stone_color(p, n, 10.0f, wet) * 0.84f, night, wet);
        float3 c = stone_color(p, n, 9.0f, wet);
        c = mix3(c, C_CREAM * 0.62f, g_smooth(0.35f, 0.62f, noise3(f3(p.x * 1.4f, p.y * 1.2f, p.z * 1.4f))) * 0.48f);
        const float damp = g_smooth(0.75f, 0.20f, p.y) * (0.3f + 0.55f * wet);
        c = mix3(c, C_DEEP2, damp * 0.35f);
        const float spill = g_smooth(0.55f, 0.0f, g_abs(p.y - 1.50f) - 0.64f) * g_smooth(1.20f, 0.60f, g_abs(g_abs(p.x) - 1.90f));
        c = mix3(c, C_WARM, spill * night * 0.22f);
        return trim_surface(c, night, wet);
    }
    if (p.z > STEN_D + 0.16f && p.y < 0.75f) return trim_surface(C_WOOD, night, wet);
    return trim_surface(stone_color(p, n, 10.0f, wet), night, wet);
}

// ================================================================================================================
// 5. Pip the child: tiny bright front-gabled house, blue door, coral roof, round attic window and a pennant.
// ================================================================================================================
#define PIP_W 2.2f
#define PIP_D 2.0f
#define PIP_H 2.0f
#define PIP_R 1.7f
#define PIP_DX 0.95f
#define PIP_DW 0.74f
#define PIP_DH 1.68f

FN float house_pip_distance(float3 p, float open)
{
    float d = sd_box(p - f3(0.0f, PIP_H * 0.5f, 0.0f), f3(PIP_W, PIP_H * 0.5f, PIP_D));
    d = g_min(d, but_door(sd_box(p - f3(0.0f, 0.19f, 0.0f), f3(PIP_W + 0.12f, 0.19f, PIP_D + 0.12f)), p, PIP_DX, PIP_DW, PIP_D));
    d = g_min(d, sd_gable_z(p - f3(0.0f, PIP_H, 0.0f), PIP_W + 0.34f, PIP_D + 0.32f, PIP_R, 0.29f) - 0.03f);
    d = g_min(d, sd_box(p - f3(-1.30f, PIP_H + 1.20f, -0.45f), f3(0.24f, 0.72f, 0.24f)));
    d = g_min(d, sd_box(p - f3(-1.30f, PIP_H + PIP_R + 0.35f, -0.45f), f3(0.31f, 0.06f, 0.31f)));
    // flag pole and pennant on the ridge
    d = g_min(d, sd_capsule(p, f3(0.0f, PIP_H + PIP_R, 0.0f), f3(0.0f, PIP_H + PIP_R + 0.92f, 0.0f), 0.035f));
    d = g_min(d, sd_box(p - f3(0.30f, PIP_H + PIP_R + 0.74f, 0.0f), f3(0.28f, 0.12f, 0.015f)));
    // door, step, sill
    d = g_min(d, door_sd(p, PIP_DX - PIP_DW * 0.5f, 0.02f, PIP_D + 0.07f, PIP_DW, PIP_DH, open));
    d = g_min(d, sd_box(p - f3(PIP_DX, 0.075f, PIP_D + 0.28f), f3(PIP_DW * 0.5f + 0.16f, 0.075f, 0.22f)));
    d = g_min(d, sd_box(p - f3(-1.25f, 0.62f, PIP_D + 0.06f), f3(0.48f, 0.06f, 0.11f)));
    // pot by the door
    d = g_min(d, sd_cone_y(p - f3(0.25f, 0.0f, PIP_D + 0.30f), 0.0f, 0.30f, 0.15f, 0.20f));
    d = g_min(d, sd_sphere(p - f3(0.25f, 0.38f, PIP_D + 0.30f), 0.19f));
    return d;
}
FN Surface house_pip_surface(float3 p, float3 n, float open, float night, float wet, float time, float3 dir)
{
    const float3 dc = door_local(p, PIP_DX - PIP_DW * 0.5f, 0.02f, PIP_D + 0.07f, open);
    if (dc.x > -0.02f && dc.x < PIP_DW + 0.02f && dc.y > 0.0f && dc.y < PIP_DH + 0.02f && g_abs(dc.z) < 0.065f) {
        Surface s;
        float3 c = mix3(C_BLUE, C_TEAL, 0.25f + 0.35f * g_sin(dc.x * 36.0f));
        const float ring = g_abs(length2(f2(dc.x - PIP_DW * 0.5f, dc.y - 1.18f)) - 0.15f);
        c = mix3(c, C_CREAM * 0.85f, g_smooth(0.045f, 0.015f, ring) * 0.75f);
        const float star = g_smooth(0.055f, 0.02f, g_abs(length2(f2(dc.x - PIP_DW * 0.5f, dc.y - 1.18f)) - 0.06f));
        c = mix3(c, C_WARM, star * 0.85f);
        const float knob = length2(f2(dc.x - (PIP_DW - 0.13f), dc.y - 0.86f));
        c = mix3(c, C_BRASS, g_smooth(0.055f, 0.025f, knob));
        s.color = clamp3(c);
        s.rough = 0.42f;
        s.glow = 0.0f;
        s.wet = wet * 0.40f;
        return s;
    }
    if (p.y > PIP_H + 0.005f) {
        if (p.x > -1.68f && p.x < -0.92f && p.z > -0.78f && p.z < -0.10f && p.y > PIP_H + 0.15f)
            return trim_surface(stone_color(p, n, 14.0f, wet), night, wet);
        if (p.y > PIP_H + PIP_R + 0.45f && g_abs(n.z) < 0.4f) {
            if (g_abs(p.z) < 0.06f && p.x > -0.1f && p.x < 0.75f)
                return trim_surface(mix3(C_CORAL, C_WARM, 0.35f + 0.35f * g_sin(time * 3.0f + p.x * 4.0f)), night, wet);
            return metal_surface(C_WOOD_DARK, 0.5f, night, wet);
        }
        if (g_abs(n.z) > 0.55f) {
            // round attic window
            const float rr = length2(f2(p.x, p.y - (PIP_H + 0.72f)));
            if (rr < 0.33f) {
                Surface s;
                float3 c = interior_color(f2(p.x / 0.30f, (p.y - PIP_H - 0.72f) / 0.30f), 4, time);
                const float3 dark = c * 0.13f + f3(0.012f, 0.022f, 0.028f);
                c = mix3(dark, c, g_sat(0.12f + 0.88f * night));
                if (rr > 0.25f) c = mix3(C_WARM * 0.9f, c, 0.15f);
                s.color = clamp3(c);
                s.rough = 0.13f;
                s.glow = night * 2.6f;
                s.wet = 0.62f;
                return s;
            }
            const float beam = g_smooth(0.10f, 0.045f, g_abs(p.x)) * g_smooth(PIP_H + 0.1f, PIP_H + 0.45f, p.y);
            const float trim = g_smooth(0.13f, 0.07f, g_abs(p.y - (PIP_H + 0.12f)));
            return trim_surface(mix3(C_CREAM * 0.92f, C_BLUE_DARK, g_max(beam * 0.8f, trim * 0.5f)), night, wet);
        }
        return roof_tiles(f3(0.60f, 0.125f, 0.045f), p.z, p.y, wet);
    }
    Surface dw = doorway_rect(p, n, PIP_D, PIP_DX, 0.02f, PIP_DW * 0.5f, PIP_DH, C_BLUE_DARK, dir, night, time);
    if (dw.glow >= 0.0f) return dw;
    Surface w = window_rect(p, n, 0, -1.25f, 1.12f, 0.40f, 0.44f, 4, C_WARM * 0.85f, dir, night, time);
    if (w.glow >= 0.0f) return w;
    if (p.z > PIP_D + 0.05f && p.y > 0.0f && p.y < 0.52f && length2(f2(p.x - 0.25f, p.z - (PIP_D + 0.30f))) < 0.28f) {
        if (p.y > 0.22f) return trim_surface(mix3(C_MOSS, C_LEAF, g_smooth(0.35f, 0.6f, noise3(p * 5.0f))) * 0.7f, night, wet);
        return trim_surface(C_COPPER * 0.8f, night, wet);
    }
    if (g_abs(p.x) <= PIP_W + 0.01f && g_abs(p.z) <= PIP_D + 0.01f) {
        if (p.y < 0.36f) return trim_surface(stone_color(p, n, 13.0f, wet), night, wet);
        if (n.y > 0.55f) return trim_surface(C_CREAM * 0.82f, night, wet);
        const float grain = noise3(f3(p.x * 2.0f, p.y * 2.0f, p.z * 2.0f));
        float3 c = mix3(C_CREAM * 0.96f, C_PLASTER, 0.2f + 0.35f * grain);
        const float beam = g_smooth(0.11f, 0.05f, g_abs(g_abs(p.x) - (PIP_W - 0.16f))) * g_smooth(PIP_H + 0.05f, PIP_H - 0.1f, p.y);
        const float band = g_smooth(0.10f, 0.05f, g_abs(p.y - (PIP_H - 0.12f)));
        c = mix3(c, C_BLUE_DARK * 1.25f, g_sat(g_max(beam, band)) * 0.75f);
        const float box = g_smooth(0.12f, 0.05f, g_min(g_abs(p.y - 0.62f), g_abs(p.x + 1.25f) - 0.48f));
        c = mix3(c, C_BLUE, box * 0.45f);
        const float spill = g_smooth(0.45f, 0.0f, g_abs(p.y - 1.12f) - 0.46f) * g_smooth(0.85f, 0.35f, g_abs(p.x + 1.25f));
        c = mix3(c, C_WARM, spill * night * 0.22f);
        return trim_surface(c, night, wet);
    }
    if (p.z > PIP_D && p.y < 0.19f) return trim_surface(stone_color(p, n, 13.0f, wet), night, wet);
    if (p.z > PIP_D && p.y > 0.32f && p.y < 0.44f && p.x < 0.6f) return trim_surface(C_WOOD, night, wet);
    return trim_surface(C_CREAM * 0.85f, night, wet);
}

// ================================================================================================================
// The old lighthouse: tapered painted tower, gallery and railing, lantern room with a stacked Fresnel lens,
// copper roof, worn paint, base window slits, stone plinth, door and steps.
// ================================================================================================================
#define LH_X 25.0f
#define LH_Z 4.0f
#define LH_DX 0.0f
#define LH_DW 0.96f
#define LH_DH 2.08f
#define LH_BY 0.95f
#define LH_HZ 2.86f

FN float lighthouse_distance(float3 p, float open)
{
    float d = sd_cone_y(p, 0.92f, 11.68f, 2.85f, 2.00f);
#ifndef HOUSES_PARTS_ONLY                            // in the game people walk where these steps are
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 0.18f, 0.0f), 4.35f, 0.18f));
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 0.64f, 0.0f), 3.85f, 0.30f));
    d = g_min(d, sd_box(p - f3(0.0f, 0.22f, 4.72f), f3(1.05f, 0.22f, 0.55f)));
#endif
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 4.50f, 0.0f), 2.67f, 0.13f));
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 8.30f, 0.0f), 2.39f, 0.13f));
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 12.52f, 0.0f), 2.12f, 0.14f));
    // gallery deck, corbels, railing
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 12.72f, 0.0f), 3.45f, 0.16f));
    const float2 fq = fold8(p.x, p.z);
    const float2 cb = f2(fq.x - 2.62f * 0.92388f, fq.y - 2.62f * 0.38268f);
    d = g_min(d, sd_round_box(f3(cb.x, p.y - 12.32f, cb.y), f3(0.20f, 0.32f, 0.20f), 0.04f));
    const float2 rp = f2(fq.x - 3.15f * 0.92388f, fq.y - 3.15f * 0.38268f);
    const float rdist = length2(rp) - 0.055f;
    const float rq = g_abs(p.y - 13.38f) - 0.50f;
    d = g_min(d, g_min(g_max(rdist, rq), 0.0f) + length2(f2(g_max(rdist, 0.0f), g_max(rq, 0.0f))));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 13.88f, 0.0f), 3.20f, 0.075f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 13.40f, 0.0f), 3.20f, 0.045f));
    // lantern room frame: base rim, rings, eight mullions
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 13.06f, 0.0f), 2.05f, 0.10f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 13.18f, 0.0f), 1.88f, 0.075f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 16.02f, 0.0f), 1.88f, 0.085f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 14.56f, 0.0f), 1.84f, 0.040f));
    const float2 mp = f2(fq.x - 1.84f * 0.92388f, fq.y - 1.84f * 0.38268f);
    const float mdist = length2(mp) - 0.055f;
    const float mq = g_abs(p.y - 14.60f) - 1.44f;
    d = g_min(d, g_min(g_max(mdist, mq), 0.0f) + length2(f2(g_max(mdist, 0.0f), g_max(mq, 0.0f))));
    // Fresnel lens: core and five stacked glass prism rings
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 14.62f, 0.0f), 0.42f, 1.06f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 15.36f, 0.0f), 0.50f, 0.12f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 15.02f, 0.0f), 0.70f, 0.15f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 14.62f, 0.0f), 0.86f, 0.21f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 14.22f, 0.0f), 0.70f, 0.15f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 13.88f, 0.0f), 0.50f, 0.12f));
    // copper roof, finial, rod
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 16.08f, 0.0f), 2.22f, 0.10f));
    d = g_min(d, sd_cone_y(p, 16.08f, 1.55f, 2.18f, 0.10f));
    d = g_min(d, sd_sphere(p - f3(0.0f, 17.72f, 0.0f), 0.16f));
    d = g_min(d, sd_capsule(p, f3(0.0f, 17.65f, 0.0f), f3(0.0f, 18.25f, 0.0f), 0.035f));
    // door frame, door, step
    d = g_min(d, sd_box(p - f3(-0.65f, 2.02f, 2.82f), f3(0.11f, 1.10f, 0.18f)));
    d = g_min(d, sd_box(p - f3(0.65f, 2.02f, 2.82f), f3(0.11f, 1.10f, 0.18f)));
    d = g_min(d, sd_box(p - f3(0.0f, 3.12f, 2.82f), f3(0.74f, 0.12f, 0.20f)));
    d = g_min(d, door_sd(p, LH_DX - LH_DW * 0.5f, LH_BY, LH_HZ, LH_DW, LH_DH, open));
    return d;
}
FN Surface lighthouse_surface(float3 p, float3 n, float open, float night, float wet, float time, float3 dir, float beam)
{
    const float lamp = beam >= 0.0f ? 1.0f : 0.0f;
    const float rr = length2(f2(p.x, p.z));
    const float3 dc = door_local(p, LH_DX - LH_DW * 0.5f, LH_BY, LH_HZ, open);
    if (dc.x > -0.02f && dc.x < LH_DW + 0.02f && dc.y > 0.0f && dc.y < LH_DH + 0.02f && g_abs(dc.z) < 0.065f) {
        Surface s;
        float3 c = mix3(C_TEAL * 0.95f, C_BLUE_DARK, 0.35f + 0.35f * g_sin(dc.x * 42.0f));
        const float band = g_smooth(0.055f, 0.02f, g_abs(dc.y - 0.40f)) + g_smooth(0.055f, 0.02f, g_abs(dc.y - 1.10f)) +
                           g_smooth(0.055f, 0.02f, g_abs(dc.y - 1.80f));
        c = mix3(c, C_GREY * 0.75f, g_sat(band) * 0.75f);
        c = mix3(c, C_WOOD, g_smooth(0.65f, 0.82f, noise3(f3(dc.x * 5.0f, dc.y * 3.0f, 9.0f))) * 0.35f);
        const float ring = g_abs(length2(f2(dc.x - (LH_DW - 0.19f), dc.y - 1.02f)) - 0.085f);
        c = mix3(c, C_BRASS, g_smooth(0.035f, 0.012f, ring));
        const float port = length2(f2(dc.x - LH_DW * 0.5f, dc.y - 1.52f));
        float glow = 0.0f;
        if (port < 0.20f) {
            c = mix3(C_DEEP, interior_color(f2((dc.x - LH_DW * 0.5f) / 0.20f, (dc.y - 1.52f) / 0.20f), 6, time), g_sat(0.2f + 0.8f * night));
            glow = night * 1.15f;
        }
        s.color = clamp3(c);
        s.rough = 0.55f;
        s.glow = glow;
        s.wet = wet * 0.45f;
        return s;
    }
    // Fresnel lens and bright core
    if (rr < 1.14f && p.y > 13.20f && p.y < 16.08f) {
        const float3 bdir = normal3(f3(g_cos(beam < 0.0f ? 0.0f : beam), 0.0f, g_sin(beam < 0.0f ? 0.0f : beam)));
        const float facing = g_sat(0.5f + 0.5f * dot3(normal3(f3(p.x, 0.15f * n.y, p.z)), bdir));
        const float facet = 0.5f + 0.5f * g_sin(p.y * 26.0f + p.x * 11.0f - p.z * 9.0f);
        const float ring = 0.5f + 0.5f * g_sin(p.y * 18.0f + 0.7f);
        const float prism = 0.5f + 0.5f * g_sin(p.y * 44.0f + p.x * 7.0f);
        float3 c = mix3(f3(0.44f, 0.19f, 0.035f), f3(0.96f, 0.67f, 0.28f), g_sat(0.18f + 0.34f * n.y + 0.30f * facet + 0.18f * ring));
        c = mix3(c, f3(0.12f, 0.40f, 0.44f), 0.34f * (1.0f - lamp) * g_sat(n.y * 0.5f + 0.5f));
        c = mix3(c, f3(1.0f, 0.90f, 0.66f), 0.22f * ring * g_sat(facing + 0.4f));
        Surface s;
        s.color = clamp3(c);
        s.rough = 0.11f;
        s.glow = 0.02f + lamp * (0.66f + 0.78f * facing + 0.50f * g_smooth(0.60f, 0.30f, rr) + 0.10f * g_sin(time * 10.0f)) * (0.66f + 0.34f * ring) * (0.86f + 0.14f * prism);
        if (rr < 0.53f) {
            s.glow *= 0.26f;
            s.color = mix3(s.color, f3(0.30f, 0.13f, 0.03f), 0.65f);
        }
        s.wet = 0.85f;
        return s;
    }
    // gallery deck and railing
    if (p.y > 12.45f && p.y < 12.92f && rr < 3.56f) {
        const float plank = 0.70f + 0.30f * g_sin(p.x * 26.0f + 0.4f * g_sin(p.z * 7.0f));
        float3 c = mix3(C_WOOD_DARK, C_GREY * 0.8f, 0.25f + 0.35f * noise3(p * 2.4f));
        c = mix3(c, C_STONE_DARK, (1.0f - plank) * 0.35f);
        Surface s;
        s.color = clamp3(c);
        s.rough = 0.56f;
        s.glow = 0.0f;
        s.wet = wet * 0.8f;
        return s;
    }
    if (p.y >= 12.92f && p.y < 13.98f && rr > 2.90f) {
        const float rust = g_smooth(0.48f, 0.78f, noise3(f3(p.x * 3.2f, p.y * 3.2f, p.z * 3.2f)));
        return metal_surface(mix3(C_DEEP2, C_COPPER * 0.65f, rust * 0.55f) * 0.85f, 0.46f, night, wet);
    }
    // lantern room iron frame
    if (p.y > 12.92f && p.y < 16.22f && rr > 1.68f && rr < 2.12f) {
        const float pat = noise3(p * 3.1f);
        return metal_surface(mix3(C_DEEP2, C_MOSS * 0.55f, g_sat(pat - 0.42f) * 0.7f) * 0.9f, 0.45f, night, wet);
    }
    // roof and finial
    if (p.y > 16.00f) {
        if (p.y > 17.55f || (rr < 0.28f && p.y > 16.2f)) return metal_surface(C_BRASS * 0.85f, 0.34f, night, wet);
        const float pat = noise3(f3(p.x * 2.2f, p.y * 2.2f, p.z * 2.2f));
        const float seam = g_smooth(0.07f, 0.02f, g_abs(g_fract((p.x + p.z) * 2.2f) - 0.5f) - 0.43f);
        float3 c = mix3(C_COPPER * 1.00f, C_MOSS * 0.72f, g_sat(0.10f + pat * 0.60f));
        c = mix3(c, C_BRASS * 0.35f, g_smooth(0.55f, 0.85f, pat) * 0.30f);
        c = mix3(c, C_DEEP2, seam * 0.35f);
        Surface s;
        s.color = clamp3(c);
        s.rough = 0.44f;
        s.glow = 0.04f * lamp * g_smooth(17.3f, 16.3f, p.y);
        s.wet = wet * 0.85f;
        return s;
    }
    // doorway and tower windows
    if (p.y > LH_BY && p.y < LH_BY + LH_DH + 0.15f && g_abs(p.x) < LH_DW * 0.5f + 0.15f && p.z > 2.40f) {
        Surface dw = doorway_rect(p, n, 9.0f, LH_DX, LH_BY, LH_DW * 0.5f, LH_DH, C_STONE_DARK, dir, night, time);
        if (dw.glow >= 0.0f) return dw;
    }
    Surface w = window_rect(p, n, 0, 0.48f, 5.25f, 0.26f, 0.46f, 6, C_DEEP2, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, -0.36f, 8.05f, 0.26f, 0.46f, 6, C_DEEP2, dir, night, time);
    if (w.glow >= 0.0f) return w;
    w = window_rect(p, n, 0, 0.32f, 10.75f, 0.26f, 0.46f, 6, C_DEEP2, dir, night, time);
    if (w.glow >= 0.0f) return w;
    // stone plinth and steps
    if (p.y < 0.98f) return trim_surface(stone_color(p, n, 21.0f, wet), night, wet);
    if (p.y > 12.32f && p.y < 12.56f && rr > 1.8f) return trim_surface(C_CORAL * 0.72f, night, wet);
    // tower wall: painted bands, worn paint, streaks and moss
    const float grain = noise3(f3(p.x * 4.2f + p.z * 0.5f, p.y * 1.75f, p.z * 4.2f - p.x * 0.45f));
    const float drip = noise2(f2((p.x + p.z) * 5.2f, p.y * 0.55f));
    const float patch = g_smooth(0.66f, 0.78f, grain + 0.15f * g_smooth(drip, 0.15f, 0.85f) * g_smooth(3.4f, 1.0f, p.y) + 0.10f * g_smooth(1.3f, 0.22f, p.y));
    const float band = g_max(g_smooth(0.16f, 0.115f, g_abs(p.y - 4.50f)), g_smooth(0.16f, 0.115f, g_abs(p.y - 8.30f)));
    float3 paint = mix3(C_CREAM * 0.88f, C_PLASTER * 0.92f, g_sat(grain * 0.45f + g_smooth(4.0f, 0.9f, p.y) * 0.26f));
    const float streak = g_smooth(0.55f, 0.82f, noise2(f2((p.x + p.z) * 2.7f, p.y * 0.16f)));
    paint = mix3(paint, C_STONE * 0.72f, streak * 0.34f);
    const float moss = g_smooth(1.55f, 0.92f, p.y) * g_smooth(0.35f, 0.72f, noise3(f3(p.x * 3.1f, p.y * 3.1f, p.z * 3.1f)));
    paint = mix3(paint, C_MOSS * 0.68f, moss * 0.50f);
    const float3 red = mix3(C_CORAL * 0.78f, C_RED_DARK, g_sat(grain * 0.45f + streak * 0.25f));
    float3 c = mix3(paint, red, band * 0.90f);
    const float3 under = mix3(C_STONE * 0.95f, C_PLASTER * 0.68f, g_sat(grain * 0.65f));
    c = mix3(c, under, patch * 0.52f);
    c = mix3(c, C_DEEP2, g_smooth(0.55f, 0.85f, streak) * 0.12f);
    if (g_abs(p.x) < 1.0f && p.y < 3.35f && p.z > 2.35f) c = mix3(c, C_STONE * 0.85f, 0.65f);
    if (n.z > 0.35f) {
        const float spill = g_smooth(0.50f, 0.0f, g_min(g_abs(p.y - 5.25f) - 0.48f, g_abs(p.y - 8.05f) - 0.48f)) *
                            g_smooth(0.75f, 0.25f, g_min(g_abs(p.x - 0.48f), g_abs(p.x + 0.36f) + 0.72f));
        c = mix3(c, C_WARM, g_sat(spill) * night * 0.18f);
    }
    Surface s;
    s.color = clamp3(c);
    s.rough = 0.58f;
    s.glow = 0.0f;
    s.wet = wet * 0.80f;
    return s;
}

// ---- The well ----
FN float well_distance(float3 p)
{
    const float outer = sd_cyl_y(p - f3(0.0f, 0.42f, 0.0f), 1.05f, 0.42f);
    const float rim = sd_torus_y(p - f3(0.0f, 0.84f, 0.0f), 0.88f, 0.10f);
    const float inner = sd_cyl_y(p - f3(0.0f, 0.50f, 0.0f), 0.70f, 0.75f);
    float d = g_max(g_min(outer, rim), -inner);
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 0.16f, 0.0f), 0.72f, 0.025f));           // water
    d = g_min(d, sd_box(p - f3(-0.95f, 1.18f, 0.0f), f3(0.075f, 1.18f, 0.075f)));
    d = g_min(d, sd_box(p - f3(0.95f, 1.18f, 0.0f), f3(0.075f, 1.18f, 0.075f)));
    d = g_min(d, sd_capsule(p, f3(-1.05f, 2.28f, 0.0f), f3(1.05f, 2.28f, 0.0f), 0.065f));
    d = g_min(d, sd_capsule(p, f3(0.0f, 2.24f, 0.0f), f3(0.0f, 1.18f, 0.0f), 0.022f));
    d = g_min(d, sd_cone_y(p - f3(0.0f, 0.88f, 0.0f), 0.0f, 0.30f, 0.14f, 0.19f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 1.17f, 0.0f), 0.185f, 0.022f));
    d = g_min(d, sd_capsule(p, f3(1.05f, 2.28f, 0.0f), f3(1.30f, 2.42f, 0.0f), 0.035f));
    d = g_min(d, sd_gable_z(p - f3(0.0f, 2.36f, 0.0f), 1.18f, 0.92f, 0.66f, 0.0f) - 0.02f);
    return d;
}
FN Surface well_surface(float3 p, float3 n, float night, float wet, float time)
{
    (void)night;
    const float rr = length2(f2(p.x, p.z));
    if (rr < 0.75f && p.y < 0.25f) {
        Surface s;
        s.color = mix3(C_WATER, C_DEEP2, 0.35f + 0.25f * g_sin(p.x * 9.0f + time * 0.8f));
        s.rough = 0.06f;
        s.glow = 0.0f;
        s.wet = 1.0f;
        return s;
    }
    if (rr < 0.70f && p.y < 0.86f) {
        Surface s;
        s.color = stone_color(p, f3(0.0f, 0.0f, 1.0f), 31.0f, wet) * 0.55f;
        s.rough = 0.85f;
        s.glow = 0.0f;
        s.wet = wet * 0.7f;
        return s;
    }
    // bucket, rope, windlass handle and posts
    if (rr < 0.28f && p.y > 0.78f && p.y < 1.30f) {
        Surface s;
        const float band = g_smooth(0.035f, 0.01f, g_min(g_abs(p.y - 0.92f), g_abs(p.y - 1.19f)));
        float3 c = mix3(C_WOOD, C_WOOD_DARK, 0.4f + 0.3f * g_sin(rr * 30.0f + p.x * 18.0f));
        c = mix3(c, C_GREY * 0.8f, band * 0.85f);
        s.color = clamp3(c);
        s.rough = 0.58f;
        s.glow = 0.0f;
        s.wet = wet * 0.7f;
        return s;
    }
    if (rr < 0.09f && p.y > 1.15f && p.y < 2.31f) {
        Surface s;
        s.color = mix3(C_SAND2, C_CREAM * 0.55f, 0.5f + 0.4f * g_sin(p.y * 45.0f));
        s.rough = 0.85f;
        s.glow = 0.0f;
        s.wet = wet * 0.6f;
        return s;
    }
    if (p.y > 2.33f && g_abs(p.z) < 0.96f && g_abs(p.x) < 1.24f && (g_abs(n.y) > 0.25f || p.y > 2.47f)) {
        const float row = g_floor((p.y - 2.36f) * 6.0f);
        const float seam = g_smooth(0.44f, 0.50f, g_abs(g_fract(p.z * 2.8f + 0.35f * row) - 0.5f) + 0.37f);
        const float grain = noise3(f3(p.x * 2.2f, p.y * 2.6f, p.z * 2.2f));
        float3 c = mix3(C_DEEP2, C_BLUE_DARK, 0.2f + 0.55f * grain);
        c = mix3(c, C_MOSS * 0.75f, g_smooth(0.46f, 0.75f, grain + wet * 0.15f) * 0.48f);
        c = mix3(c, C_DEEP, seam * 0.38f);
        Surface s;
        s.color = clamp3(c);
        s.rough = 0.55f;
        s.glow = 0.0f;
        s.wet = wet * 0.8f;
        return s;
    }
    if ((g_abs(g_abs(p.x) - 0.95f) < 0.11f && g_abs(p.z) < 0.13f) || (p.y > 2.18f && p.y < 2.36f && g_abs(p.z) < 0.1f)) {
        Surface s;
        s.color = mix3(C_WOOD_DARK, C_WOOD, 0.35f + 0.35f * noise3(p * 3.0f));
        s.rough = 0.68f;
        s.glow = 0.0f;
        s.wet = wet * 0.65f;
        return s;
    }
    Surface s;
    s.color = clamp3(stone_color(p, n, 30.0f, wet));
    s.rough = 0.82f;
    s.glow = 0.0f;
    s.wet = wet * 0.75f;
    return s;
}

// ---- The market stall ----
#define STALL_LX -1.25f
#define STALL_LY 1.82f
#define STALL_LZ 0.55f

FN float stall_distance(float3 p)
{
    float d = sd_box(p - f3(0.0f, 0.45f, 0.0f), f3(1.45f, 0.45f, 0.55f));
    d = g_min(d, sd_box(p - f3(-1.45f, 1.16f, -0.50f), f3(0.07f, 1.16f, 0.07f)));
    d = g_min(d, sd_box(p - f3(1.45f, 1.16f, -0.50f), f3(0.07f, 1.16f, 0.07f)));
    d = g_min(d, sd_box(p - f3(-1.45f, 1.16f, 0.50f), f3(0.07f, 1.16f, 0.07f)));
    d = g_min(d, sd_box(p - f3(1.45f, 1.16f, 0.50f), f3(0.07f, 1.16f, 0.07f)));
    d = g_min(d, sd_box(rot_x(p - f3(0.0f, 2.28f, 0.04f), -0.18f), f3(1.80f, 0.045f, 0.86f)));
    d = g_min(d, sd_box(p - f3(0.0f, 2.06f, 0.86f), f3(1.78f, 0.12f, 0.025f)));
    d = g_min(d, sd_box(p - f3(-0.82f, 1.00f, 0.02f), f3(0.36f, 0.11f, 0.30f)));
    d = g_min(d, sd_box(p - f3(0.78f, 0.99f, 0.0f), f3(0.40f, 0.10f, 0.28f)));
    d = g_min(d, sd_sphere(p - f3(-0.24f, 1.00f, 0.10f), 0.10f));
    d = g_min(d, sd_sphere(p - f3(0.02f, 1.01f, -0.06f), 0.105f));
    d = g_min(d, sd_sphere(p - f3(0.22f, 0.99f, 0.14f), 0.095f));
    // hanging lantern and its hook
    d = g_min(d, sd_capsule(p, f3(STALL_LX, 2.16f, STALL_LZ), f3(STALL_LX, 1.98f, STALL_LZ), 0.022f));
    d = g_min(d, sd_box(p - f3(STALL_LX, STALL_LY, STALL_LZ), f3(0.11f, 0.14f, 0.11f)) - 0.015f);
    d = g_min(d, sd_box(p - f3(STALL_LX, STALL_LY + 0.17f, STALL_LZ), f3(0.14f, 0.035f, 0.14f)));
    // sign board on the counter front
    d = g_min(d, sd_box(p - f3(0.0f, 1.42f, 0.56f), f3(0.56f, 0.18f, 0.035f)));
    return d;
}
FN Surface stall_surface(float3 p, float3 n, float night, float wet, float time)
{
    const float3 lp = f3(p.x - STALL_LX, p.y - STALL_LY, p.z - STALL_LZ);
    if (length3(lp) < 0.20f) {
        Surface s;
        s.color = clamp3(mix3(C_WARM, C_ORANGE, 0.25f + 0.20f * g_sin(time * 9.0f + p.y * 13.0f)));
        s.rough = 0.20f;
        s.glow = night * 3.6f;
        s.wet = 0.25f;
        return s;
    }
    if (length3(lp) < 0.29f) return metal_surface(C_COPPER * 0.85f, 0.38f, night, wet);
    if (p.y > 2.18f && p.y < 2.40f && g_abs(p.z - 0.04f) < 0.90f && g_abs(p.x) < 1.86f)
        return trim_surface(C_WOOD_DARK, night, wet);
    // sign
    if (p.z > 0.50f && p.y > 1.22f && p.y < 1.62f && g_abs(p.x) < 0.58f) {
        Surface s;
        float3 c = mix3(C_CREAM * 0.85f, C_WOOD_DARK, g_smooth(0.045f, 0.02f, g_abs(g_max(g_abs(p.x) - 0.48f, g_abs(p.y - 1.42f) - 0.12f))));
        const float body = ((p.x) * (p.x) / (0.24f * 0.24f) + (p.y - 1.42f) * (p.y - 1.42f) / (0.075f * 0.075f));
        const float tail = g_smooth(0.06f, 0.01f, g_abs(p.y - 1.42f - 0.35f * (p.x - 0.30f))) * g_smooth(0.44f, 0.30f, p.x) * g_smooth(0.24f, 0.30f, p.x);
        c = mix3(c, C_TEAL, (g_smooth(1.05f, 0.85f, body) + tail * 0.7f) * 0.85f);
        const float eye = length2(f2(p.x + 0.13f, p.y - 1.44f));
        c = mix3(c, C_CREAM, g_smooth(0.030f, 0.012f, eye));
        s.color = clamp3(c);
        s.rough = 0.55f;
        s.glow = 0.0f;
        s.wet = wet * 0.5f;
        return s;
    }
    // awning and valance
    if (p.y > 1.92f && g_abs(p.x) < 1.86f && p.z > -0.92f && p.z < 1.02f && !(p.y < 2.38f && g_abs(g_abs(p.x) - 1.45f) < 0.12f && g_abs(g_abs(p.z) - 0.5f) < 0.12f)) {
        Surface s;
        const float stripe = g_fract(p.x * 1.85f + 0.08f);
        const float weather = noise3(f3(p.x * 2.3f, p.y * 2.3f, p.z * 2.3f));
        float3 c = mix3(C_CORAL * 0.82f, C_CREAM * 0.88f, g_smooth(0.45f, 0.55f, stripe));
        if (stripe < 0.08f) c = mix3(c, C_TEAL * 1.25f, 0.65f);
        c = mix3(c, C_PLASTER * 0.6f, g_smooth(0.55f, 0.86f, weather) * 0.35f);
        s.color = clamp3(c);
        s.rough = 0.72f;
        s.glow = 0.0f;
        s.wet = wet * 0.85f;
        return s;
    }
    // posts
    if (g_abs(g_abs(p.x) - 1.45f) < 0.11f && g_abs(g_abs(p.z) - 0.50f) < 0.11f && p.y < 2.40f) {
        Surface s;
        s.color = clamp3(mix3(C_WOOD_DARK, C_WOOD, 0.35f + 0.4f * noise3(p * 4.0f)));
        s.rough = 0.68f;
        s.glow = 0.0f;
        s.wet = wet * 0.7f;
        return s;
    }
    // counter and cloth
    if (g_abs(p.x) < 1.50f && g_abs(p.z) < 0.60f && p.y < 0.93f) {
        if (p.y > 0.87f && g_abs(p.x) < 0.62f && g_abs(p.z) < 0.58f) {
            return trim_surface(mix3(C_CREAM * 0.85f, C_PLASTER, 0.3f + 0.3f * noise3(p * 4.0f)), night, wet);
        }
        Surface s;
        const float along = g_abs(n.z) > 0.5f ? p.x : p.z;
        const float plank = g_smooth(0.46f, 0.5f, g_abs(g_fract(along * 4.2f) - 0.5f) + 0.36f);
        const float grain = noise3(f3(p.x * 3.0f, p.y * 4.0f, p.z * 3.0f));
        float3 c = mix3(C_WOOD, C_WOOD_DARK, 0.35f + 0.4f * grain);
        c = mix3(c, C_DEEP, plank * 0.42f);
        c = mix3(c, C_PLASTER, g_smooth(0.6f, 0.85f, grain) * 0.22f);
        s.color = clamp3(c);
        s.rough = 0.72f;
        s.glow = 0.0f;
        s.wet = wet * 0.65f;
        return s;
    }
    // crates and fruit
    if (p.y > 0.88f && p.y < 1.28f && p.x > -1.35f && p.x < 1.35f && g_abs(p.z) < 0.55f) {
        const float crate = g_max(g_smooth(0.42f, 0.34f, g_abs(p.x + 0.82f)), g_smooth(0.46f, 0.38f, g_abs(p.x - 0.78f)));
        if (crate > 0.45f) {
            Surface s;
            const float slat = g_smooth(0.07f, 0.02f, g_abs(g_fract(p.y * 14.0f) - 0.5f) - 0.38f);
            float3 c = mix3(C_WOOD, C_SAND2, 0.25f + 0.35f * noise3(p * 4.0f));
            c = mix3(c, C_WOOD_DARK, slat * 0.7f);
            s.color = clamp3(c);
            s.rough = 0.70f;
            s.glow = 0.0f;
            s.wet = wet * 0.6f;
            return s;
        }
        Surface s;
        const float grain = noise3(p * 7.0f + f3(2.0f, 0.0f, 1.0f));
        float3 c = mix3(C_CORAL, C_WARM, g_smooth(0.35f, 0.65f, grain));
        c = mix3(c, C_LEAF * 0.75f, g_smooth(0.60f, 0.82f, noise3(p * 9.0f)) * 0.45f);
        s.color = clamp3(c);
        s.rough = 0.42f;
        s.glow = 0.0f;
        s.wet = wet * 0.55f;
        return s;
    }
    Surface s = metal_surface(C_GREY * 0.6f, 0.45f, night, wet);
    return s;
}

// ---- Lamp posts ----
FN float lamp_distance(float3 p)
{
    float d = sd_cone_y(p, 0.0f, 0.36f, 0.17f, 0.11f);
    d = g_min(d, sd_cyl_y(p - f3(0.0f, 1.45f, 0.0f), 0.060f, 1.14f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 0.38f, 0.0f), 0.11f, 0.035f));
    d = g_min(d, sd_torus_y(p - f3(0.0f, 2.48f, 0.0f), 0.10f, 0.04f));
    d = g_min(d, sd_box(p - f3(0.0f, 2.69f, 0.0f), f3(0.15f, 0.025f, 0.15f)));
    d = g_min(d, sd_round_box(p - f3(0.0f, 2.88f, 0.0f), f3(0.145f, 0.19f, 0.145f), 0.015f));
    d = g_min(d, sd_cone_y(p - f3(0.0f, 3.08f, 0.0f), 0.0f, 0.20f, 0.23f, 0.035f));
    d = g_min(d, sd_sphere(p - f3(0.0f, 3.31f, 0.0f), 0.055f));
    return d;
}
FN Surface lamp_surface(float3 p, float3 n, float night, float wet, float time)
{
    if (p.y > 2.70f && p.y < 3.075f && g_abs(p.x) < 0.20f && g_abs(p.z) < 0.20f) {
        if (p.y < 3.08f && g_abs(p.x) < 0.165f && g_abs(p.z) < 0.165f) {
            Surface s;
            const float flick = 0.90f + 0.10f * g_sin(time * 11.0f + p.x * 7.0f + p.z * 5.0f);
            s.color = clamp3(mix3(C_WARM, C_ORANGE, 0.18f + 0.18f * g_sin(p.y * 20.0f + time * 2.0f)));
            s.rough = 0.18f;
            s.glow = night * 3.4f * flick;
            s.wet = 0.25f;
            return s;
        }
    }
    if (p.y < 0.37f) return trim_surface(stone_color(p, n, 41.0f, wet) * 0.85f, night, wet);
    if (p.y > 3.08f) {
        const float pat = g_smooth(0.45f, 0.78f, noise3(p * 6.0f));
        return metal_surface(mix3(C_DEEP2, C_COPPER * 0.75f, pat * 0.6f), 0.42f, night, wet);
    }
    const float rust = g_smooth(0.5f, 0.82f, noise3(f3(p.x * 5.0f, p.y * 3.0f, p.z * 5.0f)));
    return metal_surface(mix3(C_DEEP2, C_COPPER * 0.65f, rust * 0.55f) * 0.9f, 0.48f, night, wet);
}

// ---- The dock: planks, repeated posts and sagging rope handrails ----
#define DOCK_HW 1.35f
#define DOCK_HL 7.50f

FN float dock_post_sd(float3 p)
{
    const float zc = p.z - 3.0f * g_floor(p.z / 3.0f + 0.5f);
    const float ax = g_abs(p.x) - 1.15f;
    const float radial = g_sqrt(ax * ax + zc * zc) - 0.13f;
    const float qy = g_abs(p.y + 0.20f) - 1.20f;
    return g_min(g_max(radial, qy), 0.0f) + length2(f2(g_max(radial, 0.0f), g_max(qy, 0.0f)));
}
FN float dock_rope_sd(float3 p)
{
    const float zc = p.z - (3.0f * g_floor((p.z - 1.5f) / 3.0f + 0.5f) + 1.5f);
    const float3 q = f3(g_abs(p.x) - 1.15f, p.y, zc);
    const float a = sd_capsule(q, f3(0.0f, 0.85f, -1.5f), f3(0.0f, 0.60f, 0.0f), 0.032f);
    const float b = sd_capsule(q, f3(0.0f, 0.60f, 0.0f), f3(0.0f, 0.85f, 1.5f), 0.032f);
    return g_min(a, b);
}
FN float dock_distance(float3 p)
{
    float d = sd_box(p - f3(0.0f, 0.24f, 0.0f), f3(DOCK_HW, 0.10f, DOCK_HL));
    d = g_min(d, sd_box(p - f3(0.0f, 0.06f, 0.0f), f3(DOCK_HW - 0.12f, 0.08f, DOCK_HL - 0.10f)));
    d = g_min(d, dock_post_sd(p));
    d = g_min(d, dock_rope_sd(p));
    // a little ladder on the east side near the end
    d = g_min(d, sd_capsule(p, f3(DOCK_HW + 0.03f, 0.35f, 5.60f), f3(DOCK_HW + 0.03f, -0.55f, 5.60f), 0.035f));
    d = g_min(d, sd_capsule(p, f3(DOCK_HW + 0.03f, 0.35f, 6.20f), f3(DOCK_HW + 0.03f, -0.55f, 6.20f), 0.035f));
    d = g_min(d, sd_capsule(p, f3(DOCK_HW + 0.03f, -0.25f, 5.60f), f3(DOCK_HW + 0.03f, -0.25f, 6.20f), 0.028f));
    d = g_min(d, sd_capsule(p, f3(DOCK_HW + 0.03f, 0.05f, 5.60f), f3(DOCK_HW + 0.03f, 0.05f, 6.20f), 0.028f));
    return d;
}
FN Surface dock_surface(float3 p, float3 n, float night, float wet, float time)
{
    (void)time;
    if (p.y > 0.13f && p.y < 0.37f && g_abs(p.x) < DOCK_HW + 0.02f && g_abs(p.z) < DOCK_HL + 0.02f) {
        Surface s;
        const float seam = g_smooth(0.045f, 0.01f, g_abs(g_fract(p.z * 3.1f) - 0.5f) - 0.46f);
        const float grain = noise3(f3(p.x * 2.2f, p.y * 4.0f, p.z * 2.2f));
        const float edge = g_smooth(0.25f, 0.0f, DOCK_HW - g_abs(p.x) + 0.35f * (grain - 0.5f));
        float3 c = mix3(C_WOOD, C_GREY * 0.9f, g_sat(0.35f + 0.45f * grain));
        c = mix3(c, C_SAND2, g_smooth(0.55f, 0.82f, grain) * 0.30f);
        c = mix3(c, C_DEEP, seam * 0.55f);
        c = mix3(c, C_MOSS * 0.7f, edge * (0.25f + 0.45f * wet));
        const float nail = g_smooth(0.04f, 0.01f, length2(f2(g_abs(p.x) - 1.18f, g_fract(p.z * 3.1f) - 0.18f)));
        c = mix3(c, C_STONE_DARK, nail * 0.5f);
        s.color = clamp3(c);
        s.rough = 0.62f;
        s.glow = 0.0f;
        s.wet = wet * 0.85f;
        return s;
    }
    if (p.y < 0.20f && g_abs(p.x) < DOCK_HW - 0.05f && g_abs(p.z) < DOCK_HL - 0.1f && n.y < -0.5f) {
        Surface s;
        s.color = clamp3(C_WOOD_DARK * 0.85f);
        s.rough = 0.78f;
        s.glow = 0.0f;
        s.wet = wet * 0.6f;
        return s;
    }
    const float post = dock_post_sd(p);
    if (p.y < 0.55f || g_abs(post) < 0.07f || (g_abs(g_abs(p.x) - 1.15f) < 0.17f && g_abs(p.y - 0.25f) < 0.3f)) {
        Surface s;
        const float grain = noise3(f3(p.x * 4.0f, p.y * 2.0f, p.z * 4.0f));
        float3 c = mix3(C_WOOD_DARK, C_WOOD, g_sat(0.25f + 0.5f * grain));
        const float algae = g_smooth(-0.18f, -0.62f, p.y) * g_smooth(-0.95f, -0.55f, p.y);
        c = mix3(c, C_MOSS * 0.72f, g_sat(algae * (0.55f + 0.4f * grain)));
        c = mix3(c, C_DEEP2, g_smooth(-0.55f, -0.95f, p.y) * 0.6f);
        if (p.y > 0.86f) c = mix3(c, C_STONE * 0.75f, 0.25f);
        s.color = clamp3(c);
        s.rough = 0.68f;
        s.glow = 0.0f;
        s.wet = g_sat(wet * 0.8f + g_smooth(0.10f, -0.45f, p.y) * 0.5f);
        return s;
    }
    if (g_abs(p.x) > DOCK_HW + 0.01f && p.y < 0.40f) {
        return trim_surface(C_GREY * 0.55f, night, wet);
    }
    if (p.x > DOCK_HW - 0.02f && p.z > 5.45f && p.z < 6.35f && p.y < 0.40f) {
        return trim_surface(mix3(C_WOOD, C_GREY * 0.8f, 0.4f), night, wet);
    }
    // rope handrail
    Surface s;
    const float twist = 0.5f + 0.45f * g_sin(p.z * 70.0f + p.y * 40.0f);
    s.color = clamp3(mix3(C_SAND2, C_CREAM * 0.55f, twist * 0.55f));
    s.rough = 0.86f;
    s.glow = 0.0f;
    s.wet = wet * 0.75f;
    return s;
}

// ---- The rowing boat ----
#define BOAT_X 14.85f
#define BOAT_Z 21.60f
#define BOAT_A 0.18f

FN float boat_distance(float3 p)
{
    const float outer = sd_ellipsoid_safe(p - f3(0.0f, 0.36f, 0.0f), f3(0.78f, 0.50f, 2.15f));
    const float cut = g_max(outer, p.y - 0.58f);
    const float inner = sd_ellipsoid_safe(p - f3(0.0f, 0.48f, 0.02f), f3(0.65f, 0.47f, 1.88f));
    float d = g_max(cut, -inner);
    d = g_min(d, sd_box(p - f3(0.0f, 0.31f, -0.68f), f3(0.58f, 0.04f, 0.14f)));
    d = g_min(d, sd_box(p - f3(0.0f, 0.31f, 0.66f), f3(0.58f, 0.04f, 0.14f)));
    d = g_min(d, sd_box(p - f3(0.0f, 0.51f, -1.55f), f3(0.44f, 0.055f, 0.11f)));
    // oars resting along the gunwales
    d = g_min(d, sd_capsule(p, f3(-0.38f, 0.60f, -1.20f), f3(-0.38f, 0.60f, 1.55f), 0.032f));
    d = g_min(d, sd_capsule(p, f3(0.38f, 0.60f, -1.15f), f3(0.38f, 0.60f, 1.60f), 0.032f));
    d = g_min(d, sd_box(p - f3(-0.38f, 0.60f, 1.52f), f3(0.075f, 0.022f, 0.30f)));
    d = g_min(d, sd_box(p - f3(0.38f, 0.60f, 1.56f), f3(0.075f, 0.022f, 0.30f)));
    // coiled rope in the bow
    d = g_min(d, sd_torus_y(p - f3(0.0f, 0.31f, 1.34f), 0.16f, 0.035f));
    // stern lantern
    d = g_min(d, sd_capsule(p, f3(0.0f, 0.48f, -1.68f), f3(0.0f, 1.04f, -1.68f), 0.026f));
    d = g_min(d, sd_round_box(p - f3(0.0f, 1.12f, -1.68f), f3(0.085f, 0.115f, 0.085f), 0.010f));
    d = g_min(d, sd_cone_y(p - f3(0.0f, 1.23f, -1.68f), 0.0f, 0.11f, 0.13f, 0.025f));
    return d;
}
FN Surface boat_surface(float3 p, float3 n, float night, float wet, float time)
{
    (void)n;
    // lantern
    const float3 lc = p - f3(0.0f, 1.12f, -1.68f);
    if (length3(lc) < 0.16f) {
        if (p.y > 1.10f && p.y < 1.22f) {
            Surface s;
            s.color = clamp3(mix3(C_WARM, C_ORANGE, 0.22f + 0.2f * g_sin(time * 10.0f)));
            s.rough = 0.20f;
            s.glow = night * 3.4f;
            s.wet = 0.25f;
            return s;
        }
        return metal_surface(C_COPPER * 0.8f, 0.4f, night, wet);
    }
    if (p.y > 0.40f && p.y < 1.10f && length2(f2(p.x, p.z + 1.68f)) < 0.07f) {
        return metal_surface(C_DEEP2, 0.5f, night, wet);
    }
    // coiled rope
    if (length2(f2(length2(f2(p.x, p.z - 1.34f)) - 0.16f, p.y - 0.31f)) < 0.075f && p.y > 0.25f && p.y < 0.42f) {
        Surface s;
        s.color = clamp3(mix3(C_SAND2, C_CREAM * 0.55f, 0.5f + 0.4f * g_sin(p.x * 90.0f + p.z * 70.0f)));
        s.rough = 0.85f;
        s.glow = 0.0f;
        s.wet = wet * 0.7f;
        return s;
    }
    // oars
    if (g_abs(g_abs(p.x) - 0.38f) < 0.09f && g_abs(p.z) < 1.92f && p.y > 0.52f && p.y < 0.68f) {
        Surface s;
        s.color = clamp3(mix3(C_WOOD, C_SAND2, 0.25f + 0.35f * noise3(p * 6.0f)));
        s.rough = 0.62f;
        s.glow = 0.0f;
        s.wet = wet * 0.65f;
        return s;
    }
    // inner cavity and thwarts
    const float inner = sd_ellipsoid_safe(p - f3(0.0f, 0.48f, 0.02f), f3(0.65f, 0.47f, 1.88f));
    if (inner < 0.015f || (p.y > 0.25f && p.y < 0.40f && g_abs(g_abs(p.z) - 0.67f) < 0.18f && g_abs(p.x) < 0.62f)) {
        Surface s;
        const float plank = g_smooth(0.10f, 0.02f, g_abs(g_fract(p.x * 5.5f) - 0.5f) - 0.38f);
        float3 c = mix3(C_WOOD, C_SAND2, 0.28f + 0.35f * noise3(f3(p.x * 4.0f, p.y * 4.0f, p.z * 3.0f)));
        c = mix3(c, C_WOOD_DARK, plank * 0.45f);
        s.color = clamp3(c);
        s.rough = 0.78f;
        s.glow = 0.0f;
        s.wet = g_sat(wet * 0.55f + g_smooth(0.28f, 0.12f, p.y) * 0.3f);
        return s;
    }
    // hull outside: worn blue-green paint, cream stripe, wood at the rim, algae at the waterline
    const float grain = noise3(f3(p.x * 2.5f, p.y * 2.8f, p.z * 2.0f));
    const float peel = g_smooth(0.58f, 0.74f, grain);
    float3 c = mix3(C_TEAL * 0.85f, C_BLUE_DARK * 0.9f, 0.3f + 0.5f * grain);
    const float stripe = g_smooth(0.055f, 0.025f, g_abs(p.y - 0.48f));
    c = mix3(c, C_CREAM * 0.82f, stripe * 0.78f * (1.0f - peel * 0.65f));
    c = mix3(c, C_WOOD, peel * 0.67f);
    const float rim = g_smooth(0.52f, 0.575f, p.y);
    c = mix3(c, C_WOOD, rim * 0.75f);
    const float algae = g_smooth(0.22f, 0.06f, p.y) * g_smooth(-0.15f, 0.02f, p.y);
    c = mix3(c, C_MOSS * 0.72f, g_sat(algae * (0.5f + 0.4f * grain)));
    c = mix3(c, C_DEEP2 * 0.8f, g_smooth(0.08f, -0.08f, p.y) * 0.55f);
    Surface s;
    s.color = clamp3(c);
    s.rough = 0.55f;
    s.glow = 0.0f;
    s.wet = g_sat(wet * 0.75f + g_smooth(0.24f, 0.05f, p.y) * 0.45f);
    return s;
}

#ifndef HOUSES_PARTS_ONLY                             // scene_houses.h takes the things and leaves the village around them
// ================================================================================================================
// Island ground, village layout, scene map
// ================================================================================================================
#define H_OTTO_X -24.0f
#define H_OTTO_Z -6.0f
#define H_OTTO_A -0.04f
#define H_BEA_X -14.5f
#define H_BEA_Z -8.0f
#define H_BEA_A 0.03f
#define H_STEN_X -4.5f
#define H_STEN_Z -7.5f
#define H_STEN_A -0.03f
#define H_PIP_X 4.5f
#define H_PIP_Z -5.5f
#define H_PIP_A 0.06f
#define H_MIRA_X 14.0f
#define H_MIRA_Z -7.0f
#define H_MIRA_A -0.05f

#define WELL_X -4.5f
#define WELL_Z 3.5f
#define STALL_X -10.5f
#define STALL_Z 2.0f
#define STALL_A 0.12f
#define DOCK_X 12.5f
#define DOCK_Z 19.0f

#define LAMP1_X -19.5f
#define LAMP1_Z 1.0f
#define LAMP2_X -9.5f
#define LAMP2_Z 4.0f
#define LAMP3_X 1.0f
#define LAMP3_Z 3.8f
#define LAMP4_X 10.0f
#define LAMP4_Z 1.8f
#define LAMP5_X 12.6f
#define LAMP5_Z 10.2f
#define LAMP6_X 19.0f
#define LAMP6_Z 6.5f

#define LAMP1_P f3(LAMP1_X, Y0 + 2.90f, LAMP1_Z)
#define LAMP2_P f3(LAMP2_X, Y0 + 2.90f, LAMP2_Z)
#define LAMP3_P f3(LAMP3_X, Y0 + 2.90f, LAMP3_Z)
#define LAMP4_P f3(LAMP4_X, Y0 + 2.90f, LAMP4_Z)
#define LAMP5_P f3(LAMP5_X, Y0 + 2.90f, LAMP5_Z)
#define LAMP6_P f3(LAMP6_X, Y0 + 2.90f, LAMP6_Z)
#define STALL_LAMP_P f3(-11.75f, Y0 + 1.82f, 2.35f)
#define LENS_P f3(LH_X, Y0 + 14.62f, LH_Z)
#define ROPE_A f3(13.65f, Y0 + 0.88f, 22.0f)
#define ROPE_M f3(14.16f, 0.30f, 22.70f)
#define ROPE_B f3(14.67f, 0.48f, 23.42f)

FN float island_distance(float3 p)
{
    float d = sd_round_box(p - f3(0.0f, 0.175f, 0.0f), f3(30.2f, 0.325f, 17.4f), 0.30f);
    d = g_min(d, sd_round_box(p - f3(0.0f, -1.52f, 0.0f), f3(32.8f, 2.0f, 18.9f), 1.85f));
    d = g_min(d, sd_ellipsoid_safe(p - f3(-24.0f, 0.0f, 18.7f), f3(2.4f, 1.1f, 1.7f)));
    d = g_min(d, sd_ellipsoid_safe(p - f3(-9.5f, -0.05f, 18.9f), f3(2.0f, 0.95f, 1.5f)));
    d = g_min(d, sd_ellipsoid_safe(p - f3(4.5f, 0.0f, 19.0f), f3(1.7f, 0.8f, 1.3f)));
    d = g_min(d, sd_ellipsoid_safe(p - f3(21.0f, 0.05f, 17.3f), f3(2.2f, 1.1f, 1.5f)));
    d = g_min(d, sd_ellipsoid_safe(p - f3(31.5f, 0.1f, -3.0f), f3(1.4f, 1.25f, 2.2f)));
    d = g_min(d, sd_ellipsoid_safe(p - f3(-31.2f, -0.1f, -8.0f), f3(1.5f, 1.1f, 1.9f)));
    return d;
}
FN float seg2dist(float2 a, float2 b, float2 p)
{
    const float2 pa = f2(p.x - a.x, p.y - a.y), ba = f2(b.x - a.x, b.y - a.y);
    const float h = g_sat(dot2(pa, ba) / g_max(dot2(ba, ba), 1e-8f));
    return length2(f2(pa.x - ba.x * h, pa.y - ba.y * h)) ;
}
FN float path_value(float x, float z)
{
    const float2 p = f2(x, z);
    float m = seg2dist(f2(-29.0f, 0.4f), f2(20.5f, 0.75f), p) - 1.45f;
    m = g_min(m, seg2dist(f2(13.85f, 0.3f), f2(13.85f, -3.10f), p) - 0.82f);
    m = g_min(m, seg2dist(f2(-24.30f, 0.35f), f2(-24.30f, -2.55f), p) - 0.90f);
    m = g_min(m, seg2dist(f2(-13.45f, 0.35f), f2(-13.45f, -4.55f), p) - 0.78f);
    m = g_min(m, seg2dist(f2(-4.40f, 0.35f), f2(-4.40f, -4.00f), p) - 0.80f);
    m = g_min(m, seg2dist(f2(5.45f, 0.35f), f2(5.45f, -2.75f), p) - 0.70f);
    m = g_min(m, seg2dist(f2(-4.5f, 0.5f), f2(-4.5f, 3.5f), p) - 0.82f);
    m = g_min(m, seg2dist(f2(-10.5f, 0.5f), f2(-10.5f, 2.0f), p) - 0.70f);
    m = g_min(m, seg2dist(f2(12.5f, 0.5f), f2(12.5f, 11.6f), p) - 1.18f);
    m = g_min(m, seg2dist(f2(20.0f, 0.7f), f2(23.0f, 3.2f), p) - 1.05f);
    m = g_min(m, seg2dist(f2(23.0f, 3.2f), f2(25.0f, 4.0f), p) - 1.05f);
    // a worn ring around the well
    const float wellr = g_abs(length2(f2(x + 4.5f, z - 3.5f)) - 1.85f) - 0.30f;
    m = g_min(m, wellr);
    return m;
}
FN Surface island_surface(float3 p, float3 n, float night, float wet, float time)
{
    (void)time;
    Surface s;
    if (p.y < 0.28f) {                                             // damp sand at the waterline
        const float grain = noise2(f2(p.x * 1.7f, p.z * 1.7f));
        float3 c = mix3(C_SAND2 * 0.72f, C_SAND * 0.78f, g_sat(0.25f + 0.55f * grain));
        c = mix3(c, C_STONE_DARK, g_smooth(0.35f, 0.05f, p.y) * 0.72f);
        c = mix3(c, C_MOSS * 0.65f, g_smooth(0.28f, 0.06f, p.y) * grain * 0.5f);
        s.color = clamp3(c);
        s.rough = g_mix(0.80f, 0.25f, g_smooth(0.25f, 0.05f, p.y) * wet);
        s.glow = 0.0f;
        s.wet = g_sat(0.45f + wet * 0.50f);
        return s;
    }
    const float grain = noise3(f3(p.x * 0.23f, p.y * 0.4f, p.z * 0.23f));
    const float fine = noise3(f3(p.x * 1.8f, p.y * 1.2f, p.z * 1.8f));
    if (p.y > Y0 + 0.035f || n.y < 0.62f) {                        // shore boulders and steep cliffs
        float3 c = mix3(C_STONE * 0.8f, C_STONE_DARK, g_sat(0.25f + 0.65f * fine));
        c = mix3(c, C_PLASTER * 0.34f, g_smooth(0.55f, 0.85f, grain) * 0.28f);
        c = mix3(c, C_MOSS * 0.70f, g_smooth(0.42f, 0.75f, grain + 0.15f * wet) * g_smooth(0.35f, 0.8f, n.y) * 0.65f);
        c = mix3(c, C_DEEP2, g_smooth(0.85f, 0.65f, n.y) * g_smooth(0.35f, 0.1f, p.y) * 0.45f);
        s.color = clamp3(c);
        s.rough = g_mix(0.82f, 0.35f, wet * 0.7f);
        s.glow = 0.0f;
        s.wet = g_sat(wet * 0.82f);
        return s;
    }
    const float path = 1.0f - g_smooth(-0.18f, 0.16f, path_value(p.x, p.z) + 0.26f * (noise2(f2(p.x * 1.1f, p.z * 1.1f)) - 0.5f));
    const float pudn = noise2(f2(p.x * 0.34f + 4.0f, p.z * 0.34f - 2.0f));
    const float puddle = g_smooth(0.62f, 0.80f, pudn) * g_smooth(0.30f, 0.78f, wet);
    float3 grass = mix3(C_DEEP2 * 0.48f, C_GREEN * 0.78f, g_sat(0.16f + 0.55f * grain + 0.30f * fine));
    grass = mix3(grass, C_MOSS * 0.72f, g_smooth(0.42f, 0.78f, grain * 0.7f + fine * 0.3f) * 0.48f);
    grass = mix3(grass, C_LEAF * 0.44f, g_smooth(0.60f, 0.88f, grain * 0.50f + fine * 0.50f) * 0.34f);
    grass = mix3(grass, C_STONE_DARK * 0.55f, g_smooth(0.50f, 0.14f, grain) * 0.38f);
    grass = mix3(grass, C_SAND2 * 0.36f, g_smooth(0.55f, 0.82f, fine + 0.2f * grain) * 0.22f);
    grass = mix3(grass, C_DEEP2 * 0.42f, g_smooth(0.45f, 0.72f, fine) * 0.32f);
    const float flower = g_smooth(0.975f, 0.995f, unit(hash2((uint)(int)g_floor(p.x * 3.1f), (uint)(int)g_floor(p.z * 3.1f))));
    grass = mix3(grass, f3(0.90f, 0.78f, 0.34f) * (0.55f * night + 0.35f), flower * 0.55f);
    float3 dirt = mix3(C_SAND2 * 0.44f, C_STONE * 0.52f, g_sat(0.25f + 0.55f * fine));
    dirt = mix3(dirt, C_WOOD * 0.78f, g_smooth(0.55f, 0.85f, grain) * 0.42f);
    dirt = mix3(dirt, C_PLASTER * 0.34f, g_smooth(0.20f, 0.05f, fine) * 0.42f);
    float3 c = mix3(grass, dirt, path) * 0.66f;
    const float beach = g_smooth(Y0 - 0.03f, 0.30f, p.y) * (1.0f - g_smooth(0.30f, 0.47f, p.y));
    float3 sand = mix3(C_SAND2 * 0.62f, C_SAND * 0.72f, g_sat(0.25f + 0.55f * fine));
    sand = mix3(sand, C_STONE * 0.65f, g_smooth(0.45f, 0.78f, grain + 0.15f * wet) * 0.55f);
    sand = mix3(sand, C_MOSS * 0.55f, g_smooth(0.55f, 0.82f, fine) * 0.28f);
    c = mix3(c, sand, beach * 0.88f);
    c = mix3(c, C_DEEP2 * 0.55f, puddle * 0.58f);
    c = mix3(c, C_DEEP * 0.5f, g_smooth(0.25f, 0.75f, wet) * 0.12f);
    s.color = clamp3(c);
    s.rough = g_mix(g_mix(0.88f, 0.74f, path), 0.08f, puddle);
    s.glow = 0.0f;
    s.wet = g_sat(wet * (0.45f + 0.45f * path) + puddle * 0.40f);
    return s;
}

typedef struct Hit { float d; int id; } Hit;
enum { ID_ISLAND, ID_MIRA, ID_OTTO, ID_BEA, ID_STEN, ID_PIP, ID_LIGHTHOUSE, ID_WELL, ID_STALL, ID_LAMP, ID_DOCK, ID_BOAT, ID_ROPE };

FN Hit village_map(float3 p, float open)
{
    Hit h;
    h.d = island_distance(p);
    h.id = ID_ISLAND;
    // houses
    {
        const float b = length3(p - f3(H_MIRA_X, Y0 + 2.8f, H_MIRA_Z + 0.4f)) - 7.0f;
        if (b < h.d) {
            const float d = house_mira_distance(rot_y(p - f3(H_MIRA_X, Y0, H_MIRA_Z), -H_MIRA_A), open);
            if (d < h.d) { h.d = d; h.id = ID_MIRA; }
        }
    }
    {
        const float b = length3(p - f3(H_OTTO_X, Y0 + 2.8f, H_OTTO_Z)) - 6.6f;
        if (b < h.d) {
            const float d = house_otto_distance(rot_y(p - f3(H_OTTO_X, Y0, H_OTTO_Z), -H_OTTO_A), open);
            if (d < h.d) { h.d = d; h.id = ID_OTTO; }
        }
    }
    {
        const float b = length3(p - f3(H_BEA_X, Y0 + 4.0f, H_BEA_Z)) - 6.7f;
        if (b < h.d) {
            const float d = house_bea_distance(rot_y(p - f3(H_BEA_X, Y0, H_BEA_Z), -H_BEA_A), open);
            if (d < h.d) { h.d = d; h.id = ID_BEA; }
        }
    }
    {
        const float b = length3(p - f3(H_STEN_X, Y0 + 3.0f, H_STEN_Z)) - 6.7f;
        if (b < h.d) {
            const float d = house_sten_distance(rot_y(p - f3(H_STEN_X, Y0, H_STEN_Z), -H_STEN_A), open);
            if (d < h.d) { h.d = d; h.id = ID_STEN; }
        }
    }
    {
        const float b = length3(p - f3(H_PIP_X, Y0 + 2.0f, H_PIP_Z)) - 4.7f;
        if (b < h.d) {
            const float d = house_pip_distance(rot_y(p - f3(H_PIP_X, Y0, H_PIP_Z), -H_PIP_A), open);
            if (d < h.d) { h.d = d; h.id = ID_PIP; }
        }
    }
    // lighthouse
    {
        const float b = length3(p - f3(LH_X, Y0 + 9.0f, LH_Z)) - 11.4f;
        if (b < h.d) {
            const float d = lighthouse_distance(p - f3(LH_X, Y0, LH_Z), open);
            if (d < h.d) { h.d = d; h.id = ID_LIGHTHOUSE; }
        }
    }
    // well
    {
        const float b = length3(p - f3(WELL_X, Y0 + 1.4f, WELL_Z)) - 2.4f;
        if (b < h.d) {
            const float d = well_distance(p - f3(WELL_X, Y0, WELL_Z));
            if (d < h.d) { h.d = d; h.id = ID_WELL; }
        }
    }
    // stall
    {
        const float b = length3(p - f3(STALL_X, Y0 + 1.2f, STALL_Z)) - 2.7f;
        if (b < h.d) {
            const float d = stall_distance(rot_y(p - f3(STALL_X, Y0, STALL_Z), -STALL_A));
            if (d < h.d) { h.d = d; h.id = ID_STALL; }
        }
    }
    // lamps
    {
        const float b1 = length3(p - f3(LAMP1_X, Y0 + 1.7f, LAMP1_Z)) - 1.9f;
        if (b1 < h.d) { const float d = lamp_distance(p - f3(LAMP1_X, Y0, LAMP1_Z)); if (d < h.d) { h.d = d; h.id = ID_LAMP; } }
        const float b2 = length3(p - f3(LAMP2_X, Y0 + 1.7f, LAMP2_Z)) - 1.9f;
        if (b2 < h.d) { const float d = lamp_distance(p - f3(LAMP2_X, Y0, LAMP2_Z)); if (d < h.d) { h.d = d; h.id = ID_LAMP; } }
        const float b3 = length3(p - f3(LAMP3_X, Y0 + 1.7f, LAMP3_Z)) - 1.9f;
        if (b3 < h.d) { const float d = lamp_distance(p - f3(LAMP3_X, Y0, LAMP3_Z)); if (d < h.d) { h.d = d; h.id = ID_LAMP; } }
        const float b4 = length3(p - f3(LAMP4_X, Y0 + 1.7f, LAMP4_Z)) - 1.9f;
        if (b4 < h.d) { const float d = lamp_distance(p - f3(LAMP4_X, Y0, LAMP4_Z)); if (d < h.d) { h.d = d; h.id = ID_LAMP; } }
        const float b5 = length3(p - f3(LAMP5_X, Y0 + 1.7f, LAMP5_Z)) - 1.9f;
        if (b5 < h.d) { const float d = lamp_distance(p - f3(LAMP5_X, Y0, LAMP5_Z)); if (d < h.d) { h.d = d; h.id = ID_LAMP; } }
        const float b6 = length3(p - f3(LAMP6_X, Y0 + 1.7f, LAMP6_Z)) - 1.9f;
        if (b6 < h.d) { const float d = lamp_distance(p - f3(LAMP6_X, Y0, LAMP6_Z)); if (d < h.d) { h.d = d; h.id = ID_LAMP; } }
    }
    // dock
    {
        const float3 q = p - f3(DOCK_X, Y0 + 0.05f, DOCK_Z);
        const float b = sd_box(q, f3(2.1f, 2.1f, 8.5f));
        if (b < h.d) {
            const float d = dock_distance(p - f3(DOCK_X, Y0, DOCK_Z));
            if (d < h.d) { h.d = d; h.id = ID_DOCK; }
        }
    }
    // boat
    {
        const float b = length3(p - f3(BOAT_X, 0.55f, BOAT_Z)) - 3.0f;
        if (b < h.d) {
            const float d = boat_distance(rot_y(p - f3(BOAT_X, -0.12f, BOAT_Z), -BOAT_A));
            if (d < h.d) { h.d = d; h.id = ID_BOAT; }
        }
    }
    // mooring rope
    {
        const float b = length3(p - f3(14.1f, 0.75f, 22.1f)) - 1.6f;
        if (b < h.d) {
            const float d = g_min(sd_capsule(p, ROPE_A, ROPE_M, 0.030f), sd_capsule(p, ROPE_M, ROPE_B, 0.030f));
            if (d < h.d) { h.d = d; h.id = ID_ROPE; }
        }
    }
    return h;
}

FN Surface village_surface(int id, float3 p, float3 n, float open, float night, float wet, float time, float3 dir, float beam)
{
    if (id == ID_ISLAND) return island_surface(p, n, night, wet, time);
    if (id == ID_ROPE) {
        Surface s;
        s.color = clamp3(mix3(C_SAND2, C_CREAM * 0.55f, 0.5f + 0.4f * g_sin(p.x * 80.0f + p.y * 50.0f)));
        s.rough = 0.85f;
        s.glow = 0.0f;
        s.wet = wet * 0.75f;
        return s;
    }
    if (id == ID_MIRA) {
        const float3 c = f3(H_MIRA_X, Y0, H_MIRA_Z);
        return house_mira_surface(rot_y(p - c, -H_MIRA_A), rot_y(n, -H_MIRA_A), open, night, wet, time, rot_y(dir, -H_MIRA_A));
    }
    if (id == ID_OTTO) {
        const float3 c = f3(H_OTTO_X, Y0, H_OTTO_Z);
        return house_otto_surface(rot_y(p - c, -H_OTTO_A), rot_y(n, -H_OTTO_A), open, night, wet, time, rot_y(dir, -H_OTTO_A));
    }
    if (id == ID_BEA) {
        const float3 c = f3(H_BEA_X, Y0, H_BEA_Z);
        return house_bea_surface(rot_y(p - c, -H_BEA_A), rot_y(n, -H_BEA_A), open, night, wet, time, rot_y(dir, -H_BEA_A));
    }
    if (id == ID_STEN) {
        const float3 c = f3(H_STEN_X, Y0, H_STEN_Z);
        return house_sten_surface(rot_y(p - c, -H_STEN_A), rot_y(n, -H_STEN_A), open, night, wet, time, rot_y(dir, -H_STEN_A));
    }
    if (id == ID_PIP) {
        const float3 c = f3(H_PIP_X, Y0, H_PIP_Z);
        return house_pip_surface(rot_y(p - c, -H_PIP_A), rot_y(n, -H_PIP_A), open, night, wet, time, rot_y(dir, -H_PIP_A));
    }
    if (id == ID_LIGHTHOUSE) return lighthouse_surface(p - f3(LH_X, Y0, LH_Z), n, open, night, wet, time, dir, beam);
    if (id == ID_WELL) return well_surface(p - f3(WELL_X, Y0, WELL_Z), n, night, wet, time);
    if (id == ID_STALL) {
        const float3 q = rot_y(p - f3(STALL_X, Y0, STALL_Z), -STALL_A);
        return stall_surface(q, rot_y(n, -STALL_A), night, wet, time);
    }
    if (id == ID_LAMP) {
        float3 q = p - f3(LAMP1_X, Y0, LAMP1_Z);
        float bd = length3(q);
        const float3 q2 = p - f3(LAMP2_X, Y0, LAMP2_Z);
        const float b2 = length3(q2);
        if (b2 < bd) { q = q2; bd = b2; }
        const float3 q3 = p - f3(LAMP3_X, Y0, LAMP3_Z);
        const float b3 = length3(q3);
        if (b3 < bd) { q = q3; bd = b3; }
        const float3 q4 = p - f3(LAMP4_X, Y0, LAMP4_Z);
        const float b4 = length3(q4);
        if (b4 < bd) { q = q4; bd = b4; }
        const float3 q5 = p - f3(LAMP5_X, Y0, LAMP5_Z);
        const float b5 = length3(q5);
        if (b5 < bd) { q = q5; bd = b5; }
        const float3 q6 = p - f3(LAMP6_X, Y0, LAMP6_Z);
        const float b6 = length3(q6);
        if (b6 < bd) { q = q6; }
        return lamp_surface(q, n, night, wet, time);
    }
    if (id == ID_DOCK) return dock_surface(p - f3(DOCK_X, Y0, DOCK_Z), n, night, wet, time);
    if (id == ID_BOAT) {
        const float3 q = rot_y(p - f3(BOAT_X, -0.12f, BOAT_Z), -BOAT_A);
        return boat_surface(q, rot_y(n, -BOAT_A), night, wet, time);
    }
    Surface s = miss_surface();
    s.color = f3(0.2f, 0.2f, 0.2f);
    s.glow = 0.0f;
    return s;
}

// ================================================================================================================
// Sky, fog, light and the full look
// ================================================================================================================
FN float night_amount(Frame f) { return 1.0f - g_smooth(-0.05f, 0.25f, f.sun.y); }
FN float3 sun_light(Frame f)
{
    const float low = g_smooth(0.45f, 0.03f, f.sun.y);
    return mix3(f3(1.0f, 0.92f, 0.78f) * 1.95f, f3(1.0f, 0.42f, 0.14f) * 1.55f, low);
}
FN float3 ambient_light(Frame f, float3 n, float night, float storm)
{
    const float day = 1.0f - night;
    float3 zen = mix3(f3(0.0012f, 0.0028f, 0.0060f), f3(0.045f, 0.115f, 0.235f), day);
    float3 hor = mix3(f3(0.0026f, 0.0052f, 0.0088f), f3(0.155f, 0.220f, 0.235f), day);
    zen = mix3(zen, f3(0.010f, 0.018f, 0.024f) * (0.6f + 0.5f * day), storm * 0.88f);
    hor = mix3(hor, f3(0.026f, 0.040f, 0.048f) * (0.6f + 0.5f * day), storm * 0.84f);
    const float up = g_sat(n.y * 0.5f + 0.5f);
    float3 c = mix3(hor, zen, up) * (0.78f + 0.30f * up);
    const float dusk = g_exp(-g_abs(f.sun.y) * 6.5f);
    c += f3(0.15f, 0.060f, 0.020f) * dusk * (0.30f + 0.70f * g_sat(n.y)) * (1.0f - storm * 0.6f) * 0.60f;
    return c * (1.0f - 0.35f * storm);
}
FN float3 sky_gradient(Frame f, float3 d, float night, float storm)
{
    const float day = 1.0f - night;
    float3 zen = mix3(f3(0.0012f, 0.0035f, 0.0090f), f3(0.020f, 0.095f, 0.300f), day);
    float3 hor = mix3(f3(0.0035f, 0.0085f, 0.0140f), f3(0.200f, 0.330f, 0.360f), day);
    zen = mix3(zen, f3(0.007f, 0.014f, 0.020f) * (0.6f + 0.5f * day), storm * 0.92f);
    hor = mix3(hor, f3(0.022f, 0.034f, 0.042f) * (0.6f + 0.5f * day), storm * 0.92f);
    const float hz = g_exp(-g_max(d.y, 0.0f) * 3.1f);
    float3 col = mix3(zen, hor, hz);
    const float2 sh = f2(f.sun.x, f.sun.z);
    const float2 dh = f2(d.x, d.z);
    const float azdot = dot2(sh, dh) / g_max(length2(sh) * length2(dh), 1e-4f);
    const float az = g_sat(0.5f + 0.5f * azdot);
    const float dusk = g_exp(-g_abs(f.sun.y) * 6.5f);
    const float low = g_exp(-g_max(d.y, 0.0f) * 16.0f);
    const float lowwide = g_exp(-g_max(d.y, 0.0f) * 4.5f);
    col += f3(1.0f, 0.36f, 0.12f) * dusk * (1.0f - storm * 0.97f) * low * (0.10f + 0.90f * g_pow(az, 2.2f)) * 1.85f;
    col += f3(0.035f, 0.115f, 0.130f) * dusk * (1.0f - storm * 0.85f) * lowwide * (0.35f + 0.65f * (1.0f - az)) * 0.55f;
    if (f.sun.y > -0.03f && storm < 0.92f) {
        const float sd = dot3(d, f.sun);
        const float disc = g_smooth(0.99935f, 0.99985f, sd);
        const float halo = g_pow(g_sat(sd), 42.0f);
        col += f3(1.0f, 0.72f, 0.36f) * (disc * 20.0f + halo * 0.50f) * (1.0f - storm * 0.92f) *
               g_smooth(-0.03f, 0.06f, f.sun.y) * g_sat((d.y + 0.04f) / 0.08f);
    }
    const float moonup = night * (1.0f - storm * 0.72f) * g_smooth(0.0f, 0.12f, d.y);
    const float md = dot3(d, f.moon);
    col += f3(0.55f, 0.70f, 1.0f) * (g_smooth(0.99935f, 0.99985f, md) * 7.0f + g_pow(g_sat(md), 40.0f) * 0.20f) * moonup;
    return col;
}
FN float3 sky_full(Frame f, float3 d, float time, float night, float storm)
{
    float3 col = sky_gradient(f, d, night, storm);
    const float2 sh = f2(f.sun.x, f.sun.z), dh = f2(d.x, d.z);
    const float azdot = dot2(sh, dh) / g_max(length2(sh) * length2(dh), 1e-4f);
    const float az = g_sat(0.5f + 0.5f * azdot);
    const float dusk = g_exp(-g_abs(f.sun.y) * 6.5f);
    // clouds: two octaves for the body, one fine for torn edges
    const float2 cuv = f2(d.x, d.z) / (g_max(d.y, -0.04f) + 0.24f);
    const float ws = f.wind * time * 0.010f;
    const float2 cp = f2(cuv.x * 0.74f + ws, cuv.y * 0.74f + time * 0.006f);
    const float2 cw = f2(cp.x + 0.30f * g_sin(cp.y * 1.7f + 0.4f * time), cp.y + 0.18f * g_sin(cp.x * 2.3f + 1.0f));
    const float n = noise2(cw) * 0.50f + noise2(cw * 2.07f + f2(17.3f, 3.1f)) * 0.28f + noise2(cw * 4.15f + f2(5.0f, 11.0f)) * 0.15f + noise2(cw * 8.3f + f2(9.0f, 2.0f)) * 0.07f;
    const float th = g_mix(0.61f, 0.38f, storm);
    const float nfine = noise2(cw * 5.7f + f2(4.3f, 8.1f));
    const float cloud = g_smooth(th, th + 0.17f, n + 0.12f * (nfine - 0.5f)) * g_smooth(0.02f, 0.10f, d.y);
    const float dayc = 1.0f - night;
    const float2 cwh = f2(cuv.x * 1.42f - ws * 0.55f + 5.2f, cuv.y * 0.95f + time * 0.004f + 11.7f);
    const float nh = noise2(cwh) * 0.55f + noise2(cwh * 2.4f + f2(3.0f, 8.0f)) * 0.30f + noise2(cwh * 4.8f + f2(1.0f, 4.0f)) * 0.15f;
    const float thh = g_mix(0.62f, 0.43f, storm);
    const float high = g_smooth(thh, thh + 0.14f, nh) * g_smooth(0.08f, 0.28f, d.y) * (1.0f - cloud * 0.7f);
    float3 ccol = mix3(f3(0.012f, 0.020f, 0.038f), f3(0.34f, 0.36f, 0.36f), dayc);
    ccol = mix3(ccol, f3(0.028f, 0.050f, 0.078f), dusk * 0.55f * (1.0f - storm * 0.85f));
    ccol *= 0.18f + 0.82f * dayc;
    ccol = mix3(ccol, f3(0.014f, 0.022f, 0.034f) * (0.65f + 0.55f * dayc), storm * 0.90f);
    ccol *= 0.50f + 0.95f * g_smooth(0.22f, 0.74f, n + 0.22f * (nfine - 0.5f));
    const float warmcloud = dusk * (0.04f + 0.96f * az) * (0.05f + 0.95f * g_exp(-g_max(d.y, 0.0f) * 10.0f)) * (1.0f - storm * 0.985f);
    ccol = mix3(ccol, f3(1.00f, 0.34f, 0.07f) * 0.92f, warmcloud * 0.96f);
    ccol += f3(0.003f, 0.006f, 0.012f) * night * (1.0f - storm * 0.5f);
    col = mix3(col, ccol, cloud * (0.72f + 0.24f * storm));
    const float3 hcol = mix3(f3(0.020f, 0.030f, 0.046f), f3(0.50f, 0.51f, 0.50f), dayc) * (0.42f + 0.58f * dayc);
    col = mix3(col, hcol, high * 0.42f * (0.55f + 0.45f * dayc + 0.25f * storm));
    // stars on clear parts of the night dome
    const float starvis = night * (1.0f - storm) * (1.0f - cloud * 0.85f) * (1.0f - high * 0.55f) * g_smooth(0.0f, 0.18f, d.y);
    if (starvis > 0.02f) {
        const float2 sp = f2(d.x, d.z) / (d.y + 0.35f) * 34.0f;
        const float2 cell = f2(g_floor(sp.x), g_floor(sp.y));
        const float2 fr = f2(sp.x - cell.x, sp.y - cell.y);
        const uint cx = (uint)(int)cell.x, cy = (uint)(int)cell.y;
        const uint hh = hash2(cx, cy);
        const float r1 = unit(hash2(cx + 13u, cy + 7u));
        const float2 sc = f2(0.15f + 0.7f * r1, 0.15f + 0.7f * unit(hash2(cx + 5u, cy + 29u)));
        const float star = g_smooth(0.11f, 0.0f, length2(f2(fr.x - sc.x, fr.y - sc.y)));
        const float tw = 0.72f + 0.28f * g_sin(time * (1.7f + 2.5f * r1) + r1 * 31.0f);
        col += f3(0.72f, 0.84f, 1.0f) * star * starvis * tw * (0.50f + 0.80f * unit(hash2(cx + 3u, cy + 11u))) *
               ((unit(hh) > 0.955f) ? 1.0f : 0.0f);
    }
    return col;
}
FN float3 fog_color(Frame f, float night, float storm)
{
    const float day = 1.0f - night;
    float3 c = mix3(f3(0.004f, 0.009f, 0.014f), f3(0.145f, 0.205f, 0.235f), day);
    c = mix3(c, f3(0.017f, 0.028f, 0.036f) * (0.6f + 0.5f * day), storm * 0.90f);
    c += f3(0.26f, 0.085f, 0.025f) * g_exp(-g_abs(f.sun.y) * 7.5f) * (1.0f - storm * 0.97f) * 0.55f;
    return c;
}
FN float fog_trans(float3 ro, float3 rd, float t, float storm, float fog)
{
    const float ymid = ro.y + rd.y * t * 0.5f;
    const float dens = (0.0055f + fog * 0.020f + storm * 0.015f) * g_exp(-g_max(ymid, 0.0f) * 0.025f);
    return g_exp(-dens * t);
}
FN float soft_shadow(float3 ro, float3 rd, float max_t, float open, float k)
{
    float res = 1.0f, t = 0.10f;
    for (int i = 0; i < 26; i++) {
        if (t < max_t && res > 0.02f) {
            const float h = village_map(ro + rd * t, open).d;
            res = g_min(res, g_clamp(k * h / t, 0.0f, 1.0f));
            if (h < 0.0015f) res = 0.0f;
            t += g_clamp(h * 0.86f, 0.055f, 2.4f);
        }
    }
    return g_sat(res);
}
FN float3 point_light(float3 p, float3 n, float3 rd, float3 lp, float3 lc, float power, float rough, Surface s)
{
    const float3 v = lp - p;
    const float r2 = dot3(v, v);
    const float r = g_sqrt(g_max(r2, 1e-4f));
    const float3 L = v / r;
    const float ndl = g_sat(dot3(n, L) * 0.85f + 0.15f);
    const float att = power / (1.0f + 0.18f * r + 0.105f * r2);
    const float3 h = normal3(L - rd);
    const float spec = g_pow(g_sat(dot3(n, h)), g_mix(140.0f, 7.0f, rough)) * (1.0f - rough) * (0.4f + 0.75f * s.wet);
    return lc * att * (s.color * ndl + f3(spec, spec, spec) * 0.65f);
}
FN float3 shade_surface(Frame f, float3 p, float3 n, float3 rd, Surface s, float night, float wet, float open, float ao)
{
    (void)wet;
    const float storm = f.storm;
    const float rough = g_mix(s.rough, 0.07f, s.wet * 0.85f);
    float3 col = s.color * ambient_light(f, n, night, storm) * ao;
    if (f.sun.y > -0.02f && storm < 0.95f) {
        const float3 L = f.sun;
        const float ndl = g_sat(dot3(n, L) * 0.85f + 0.15f);
        const float sh = soft_shadow(p + n * 0.06f, L, 40.0f, open, 9.0f);
        const float3 sc = sun_light(f) * (1.0f - 0.80f * storm);
        col += s.color * sc * (ndl * sh * 0.85f);
        const float3 hv = normal3(L - rd);
        const float spec = g_pow(g_sat(dot3(n, hv)), g_mix(180.0f, 9.0f, rough)) * (1.0f - rough);
        col += sc * spec * sh * (0.35f + 0.65f * s.wet) * 0.65f;
    }
    if (night > 0.04f && f.moon.y > 0.0f) {
        const float3 L = f.moon;
        const float ndl = g_sat(dot3(n, L) * 0.80f + 0.20f);
        const float sh = soft_shadow(p + n * 0.06f, L, 34.0f, open, 8.0f);
        const float3 mc = f3(0.42f, 0.60f, 0.95f) * (0.115f * night * (1.0f - 0.68f * storm));
        col += s.color * mc * (ndl * sh * 0.85f);
        const float3 hv = normal3(L - rd);
        const float spec = g_pow(g_sat(dot3(n, hv)), g_mix(120.0f, 8.0f, rough)) * (1.0f - rough);
        col += mc * spec * sh * s.wet * 0.45f;
    }
    const float lp = g_sat(night * 1.15f);
    const float3 wc = f3(1.0f, 0.50f, 0.17f);
    const float flick = 0.92f + 0.08f * g_sin(f.time * 9.0f);
    col += point_light(p, n, rd, LAMP1_P, wc, 2.5f * lp, rough, s);
    col += point_light(p, n, rd, LAMP2_P, wc, 2.5f * lp, rough, s);
    col += point_light(p, n, rd, LAMP3_P, wc, 2.5f * lp, rough, s);
    col += point_light(p, n, rd, LAMP4_P, wc, 2.5f * lp, rough, s);
    col += point_light(p, n, rd, LAMP5_P, wc, 2.5f * lp, rough, s);
    col += point_light(p, n, rd, LAMP6_P, wc, 2.5f * lp, rough, s);
    col += point_light(p, n, rd, STALL_LAMP_P, f3(1.0f, 0.55f, 0.20f), 2.2f * lp * flick, rough, s);
    const float lamp_on = f.beam >= 0.0f ? 1.0f : 0.0f;
    if (length3(p - LENS_P) > 1.45f) col += point_light(p, n, rd, LENS_P, f3(1.0f, 0.68f, 0.28f), 3.8f * lamp_on, rough, s);
    if (s.wet > 0.02f) {
        const float3 rr0 = reflect3(rd, n);
        const float3 rr = normal3(f3(rr0.x, g_max(rr0.y, 0.03f), rr0.z));
        const float fres = 0.04f + 0.96f * g_pow(1.0f - g_sat(-dot3(rd, n)), 5.0f);
        const float3 refl = sky_gradient(f, rr, night, storm);
        col += refl * fres * s.wet * (1.0f - rough) * 0.80f;
    }
    col += s.color * s.glow;
    return max3(col, 0.0f);
}
FN float3 shade_sea(Frame f, float3 p, float3 rd, float night, float time, float lamp_on)
{
    const float storm = f.storm;
    const float amp = 0.055f + 0.40f * storm;
    const float spd = 0.90f + 0.06f * f.wind;
    const float2 w = f2(p.x, p.z);
    const float ph1 = w.x * 0.31f + w.y * 0.19f + time * spd * 0.9f;
    const float ph2 = w.x * 0.47f - w.y * 0.36f + time * spd * 1.4f;
    const float ph3 = -w.x * 0.71f + w.y * 0.52f + time * spd * 2.1f;
    const float ph4 = w.x * 1.90f + w.y * 1.30f + time * spd * 3.2f;
    const float a1 = amp, a2 = amp * 0.62f, a3 = amp * 0.38f, a4 = amp * storm * 0.45f;
    const float dx = a1 * 0.31f * g_cos(ph1) + a2 * 0.47f * g_cos(ph2) - a3 * 0.71f * g_cos(ph3) + a4 * 1.90f * g_cos(ph4);
    const float dz = a1 * 0.19f * g_cos(ph1) - a2 * 0.36f * g_cos(ph2) + a3 * 0.52f * g_cos(ph3) + a4 * 1.30f * g_cos(ph4);
    const float hsum = a1 * g_sin(ph1) + a2 * g_sin(ph2) + a3 * g_sin(ph3) + a4 * g_sin(ph4);
    const float3 n = normal3(f3(-dx, 1.0f, -dz));
    const float isl = island_distance(f3(p.x, 0.0f, p.z));
    const float shallow = g_smooth(7.0f, 0.4f, isl);
    const float3 body = mix3(mix3(f3(0.010f, 0.045f, 0.062f), f3(0.004f, 0.020f, 0.032f), storm),
                             f3(0.018f, 0.080f, 0.096f), shallow * 0.42f * (1.0f - 0.60f * storm));
    float3 col = body + f3(0.018f, 0.065f, 0.075f) * g_sat(hsum / (amp * 3.0f) + 0.45f) * (0.45f + 0.55f * (1.0f - storm));
    const float3 rr0 = reflect3(rd, n);
    const float3 rr = normal3(f3(rr0.x, g_max(rr0.y, 0.02f), rr0.z));
    float3 refl = sky_gradient(f, rr, night, storm) * (0.45f + 0.55f * (1.0f - storm));
    const float fres = 0.02f + 0.98f * g_pow(1.0f - g_sat(-dot3(rd, n)), 5.0f);
    col = mix3(col, refl, fres);
    const float day = f.sun.y > -0.02f ? 1.0f : 0.0f;
    const float3 L = day > 0.5f ? f.sun : f.moon;
    const float3 sc = day > 0.5f ? sun_light(f) * (1.0f - 0.76f * storm)
                                  : f3(0.42f, 0.58f, 0.90f) * (0.55f * night * (1.0f - 0.65f * storm));
    const float3 hv = normal3(L - rd);
    const float spec = g_pow(g_sat(dot3(n, hv)), g_mix(380.0f, 55.0f, storm)) * 2.2f;
    col += sc * spec;
    if (lamp_on > 0.5f) {
        const float3 lv0 = LENS_P - p;
        const float ld2 = dot3(lv0, lv0);
        const float ld = g_sqrt(g_max(ld2, 1e-4f));
        const float3 lv = lv0 / ld;
        const float3 lh = normal3(lv - rd);
        const float ls = g_pow(g_sat(dot3(n, lh)), g_mix(260.0f, 45.0f, storm));
        const float lw = 9.0f / (1.0f + 0.018f * ld2);
        col += f3(1.0f, 0.62f, 0.24f) * ls * lw * 0.38f;
        col += f3(1.0f, 0.45f, 0.14f) * g_pow(g_sat(dot3(n, lh)), 8.0f) * lw * 0.025f;
    }
    const float crest = g_sat(hsum / (amp * 2.6f) * 0.5f + 0.5f);
    const float wn = noise2(f2(w.x * 0.9f + time * 0.25f * f.wind * 0.1f, w.y * 0.9f - time * 0.18f));
    const float wn2 = noise2(f2(w.x * 2.4f - time * 0.33f, w.y * 2.4f + time * 0.21f));
    float foam = g_smooth(0.72f, 0.93f, wn * 0.42f + wn2 * 0.30f + crest * 0.34f + storm * 0.07f) * (0.18f + 0.82f * storm);
    const float shore = g_smooth(0.75f, 0.04f, isl + 0.22f * (wn - 0.5f)) * (0.14f + 0.86f * g_smooth(0.42f, 0.80f, wn2));
    foam = g_sat(foam + shore * (0.28f + 0.18f * storm));
    const float3 foamc = f3(0.50f, 0.63f, 0.64f) * (0.46f + 0.44f * (1.0f - night));
    col = mix3(col, foamc, foam * 0.72f);
    return max3(col, 0.0f);
}
FN float3 beam_shaft(Frame f, float3 ro, float3 rd, float tmax, float night)
{
    if (f.beam < 0.0f) return f3s(0.0f);
    const float3 O = LENS_P;
    const float3 D = normal3(f3(g_cos(f.beam), -0.045f, g_sin(f.beam)));
    const float3 w0 = ro - O;
    const float b = dot3(rd, D);
    const float d0 = dot3(rd, w0);
    const float e0 = dot3(D, w0);
    const float den = g_max(1.0f - b * b, 1e-4f);
    float t = (b * e0 - d0) / den;
    float s = (e0 - b * d0) / den;
    if (s < 0.0f) { s = 0.0f; t = -d0; }
    if (t < 0.0f) t = 0.0f;
    const float3 q = w0 + rd * t - D * s;
    const float bdist = length3(q);
    const float rad = 0.20f + 0.050f * s;
    const float core = g_exp(-(bdist * bdist) / (rad * rad));
    const float soft = g_exp(-(bdist * bdist) / (rad * rad * 9.0f));
    const float fall = g_exp(-s * 0.021f) / (1.0f + 0.015f * s);
    const float vis = g_smooth(tmax + 0.8f, tmax - 2.0f, t);
    const float atmo = 0.15f + f.fog * 0.80f + f.storm * 0.38f;
    const float amt = atmo * fall * (core + 0.11f * soft) * vis * (0.55f + 0.45f * night);
    return f3(1.0f, 0.60f, 0.22f) * (amt * 2.5f);
}
FN float3 point_halo(float3 ro, float3 rd, float tmax, float3 lp, float3 lc, float power)
{
    const float3 v = lp - ro;
    const float tc = dot3(v, rd);
    if (tc <= 0.0f || tc > tmax + 0.6f) return f3s(0.0f);
    const float3 q = v - rd * tc;
    const float b2 = dot3(q, q);
    const float vis = g_smooth(tmax + 0.6f, tmax - 0.2f, tc);
    const float halo = power / (0.10f + b2 * 1.35f) + power * 0.55f / (0.02f + b2 * 9.0f);
    return lc * (halo * vis);
}
FN float3 halo_points(Frame f, float3 ro, float3 rd, float tmax, float night)
{
    const float atmo = 0.05f + f.fog * 0.55f + f.storm * 0.35f;
    const float lp = g_sat(night * 1.1f) * atmo;
    float3 sum = f3s(0.0f);
    sum += point_halo(ro, rd, tmax, LAMP1_P, f3(1.0f, 0.50f, 0.17f), 0.34f * lp);
    sum += point_halo(ro, rd, tmax, LAMP2_P, f3(1.0f, 0.50f, 0.17f), 0.34f * lp);
    sum += point_halo(ro, rd, tmax, LAMP3_P, f3(1.0f, 0.50f, 0.17f), 0.34f * lp);
    sum += point_halo(ro, rd, tmax, LAMP4_P, f3(1.0f, 0.50f, 0.17f), 0.34f * lp);
    sum += point_halo(ro, rd, tmax, LAMP5_P, f3(1.0f, 0.50f, 0.17f), 0.34f * lp);
    sum += point_halo(ro, rd, tmax, LAMP6_P, f3(1.0f, 0.50f, 0.17f), 0.34f * lp);
    sum += point_halo(ro, rd, tmax, STALL_LAMP_P, f3(1.0f, 0.55f, 0.20f), 0.28f * lp);
    const float lamp_on = f.beam >= 0.0f ? 1.0f : 0.0f;
    sum += point_halo(ro, rd, tmax, LENS_P, f3(1.0f, 0.68f, 0.28f), 1.2f * lamp_on * (0.15f + atmo));
    return sum;
}
FN float3 village_render(Frame f, float x, float y, float open)
{
    const float3 ro = f.eye;
    const float3 rd = view_ray(f, x, y);
    const float night = night_amount(f);
    const float wet = g_sat(0.035f + f.storm * 1.18f);
    const float tsea = (rd.y < -0.0001f && ro.y > 0.0f) ? (0.0f - ro.y) / rd.y : 1e9f;
    const float tmax = g_min(90.0f, tsea > 0.0f ? tsea : 90.0f);
    float t = 0.15f;
    int id = -1;
    for (int i = 0; i < 110; i++) {
        if (t >= tmax) break;
        const Hit h = village_map(ro + rd * t, open);
        if (h.d < 0.0007f + 0.0008f * t) { id = h.id; break; }
        t += g_max(h.d * 0.82f, 0.0018f);
    }
    const float lamp_on = f.beam >= 0.0f ? 1.0f : 0.0f;
    float3 col;
    if (id >= 0 && t < tmax + 0.05f) {
        const float3 p = ro + rd * t;
        const float eps = g_max(0.006f, 0.0009f * t);
        const float d1 = village_map(p + f3(eps, -eps, -eps), open).d;
        const float d2 = village_map(p + f3(-eps, -eps, eps), open).d;
        const float d3 = village_map(p + f3(-eps, eps, -eps), open).d;
        const float d4 = village_map(p + f3(eps, eps, eps), open).d;
        const float3 n = normal3(f3(d1 - d2 - d3 + d4, -d1 - d2 + d3 + d4, -d1 + d2 - d3 + d4));
        const Surface s = village_surface(id, p, n, open, night, wet, f.time, rd, f.beam);
        const float ao_d = village_map(p + n * 0.30f, open).d;
        const float ao = g_sat(0.42f + 0.58f * ao_d / 0.30f);
        col = shade_surface(f, p, n, rd, s, night, wet, open, ao);
        const float trans = fog_trans(ro, rd, t, f.storm, f.fog);
        const float3 fogc = fog_color(f, night, f.storm);
        col = col * trans + fogc * (1.0f - trans);
        col += (beam_shaft(f, ro, rd, t, night) + halo_points(f, ro, rd, t, night)) * (0.65f + 0.35f * trans);
    } else if (tsea < 90.0f) {
        const float3 p = ro + rd * tsea;
        col = shade_sea(f, p, rd, night, f.time, lamp_on);
        const float trans = fog_trans(ro, rd, tsea, f.storm, f.fog);
        const float3 fogc = fog_color(f, night, f.storm);
        col = col * trans + fogc * (1.0f - trans);
        col += (beam_shaft(f, ro, rd, tsea, night) + halo_points(f, ro, rd, tsea, night)) * (0.65f + 0.35f * trans);
    } else {
        col = sky_full(f, rd, f.time, night, f.storm);
        const float3 fogc = fog_color(f, night, f.storm);
        const float hz = g_exp(-g_max(rd.y, 0.0f) * 4.0f);
        col = mix3(col, fogc, hz * (1.0f - fog_trans(ro, rd, 26.0f, f.storm, f.fog)) * 0.55f);
        col += beam_shaft(f, ro, rd, 80.0f, night);
    }
    if (f.storm > 0.20f) {
        const float sf = g_smooth(0.20f, 0.85f, f.storm);
        for (int layer = 0; layer < 2; layer++) {
            const float fy0 = (float)layer;
            const float colx = x + y * (0.26f + 0.08f * fy0) + f.time * (55.0f + 35.0f * fy0);
            const float cx = g_floor(colx / 1.9f);
            const float fxp = g_fract(colx / 1.9f);
            const uint ch = hash2((uint)(int)cx + f.seed * 13u + (uint)layer * 41u, 9u);
            const float spd = 150.0f + 190.0f * unit(ch);
            const float len = 7.0f + 21.0f * unit(hash2((uint)(int)cx + 5u, 3u + (uint)layer));
            const float yy = y - f.time * spd * (0.35f + 0.35f * unit(ch)) + fy0 * 17.0f;
            const float sy = g_floor(yy / len);
            const float fyp = g_fract(yy / len);
            const float on = unit(hash2((uint)(int)cx + 11u, (uint)(int)sy + 19u + (uint)layer * 7u)) > 0.92f ? 1.0f : 0.0f;
            const float streak = g_smooth(0.5f, 0.16f, g_abs(fxp - 0.5f)) * g_smooth(0.0f, 0.20f, fyp) * g_smooth(1.0f, 0.68f, fyp);
            col += f3(0.38f, 0.48f, 0.55f) * streak * on * sf * (layer == 0 ? 0.026f : 0.045f);
        }
    }
    return max3(col, 0.0f);
}
FN float3 houses_look(Frame f, float x, float y)
{
    const float open = g_sat(0.62f + 0.42f * g_sin(f.time * 0.65f)) * 1.12f;
    return village_render(f, x, y, open);
}
#endif
