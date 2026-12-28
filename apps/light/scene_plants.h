// Trees for the scene: the great tree, the colours and the light through the leaves come from plants.h, but with a tenth of its
// instructions, for there are eighty of them. Included by scene.h, which has stick, blend, egg and matter.
#pragma once

#define LEAF 2.0f            // Surface.rough above 1: leaves, which let light through
#define NEEDLE 3.0f
#define PINE_LOW 1.95f       // metres: people and the camera walk under the branches
FN float leafy(float3 p, float size) { return size * (g_sin(p.x * 4.3f + 1.0f) * g_sin(p.y * 4.9f) * g_sin(p.z * 4.6f + 2.0f) + 0.40f * g_sin(p.x * 11.0f + p.y * 3.0f) * g_sin(p.y * 12.0f + 1.0f) * g_sin(p.z * 10.0f - p.y * 2.0f)); }
FN float ball(float3 p, float x, float y, float z, float r) { return length3(p - f3(x, y, z)) - r; }
FN float3 tree_sway(Frame f, uint kind, uint style, float3 p)  // the wind, and each tree leans its own way
{
    const float up = g_max(p.y, 0.0f), slow = kind == A_GIANT ? 0.4f : 1.0f;
    p.x -= up * up * (0.0015f * f.wind * (1.0f + 0.5f * g_sin(f.time * 1.3f * slow + (float)(style & 15u))) + 0.010f) * slow;
    return p;
}
FN float fir_skirt(float r, float y, float low, float top)     // one layer of branches: a cone whose edge hangs down
{
    const float wide = (top - low) * 0.46f;
    return g_max(((r - wide) * 1.25f + (y - low)) * 0.62f, (low + (wide - r) * 0.45f - y) * 0.91f);
}
FN float tree_crown(uint kind, uint style, float3 p)           // p after tree_sway
{
    const float k = unit(style * 2654435761u);
    if (kind == A_PINE) {
        const float top = 5.0f + 0.7f * k, step_ = 0.66f, low = PINE_LOW + step_ * g_clamp(g_floor((p.y - PINE_LOW) / step_), 0.0f, 3.0f);
        const float r = length2(p.xz) + 0.07f * g_sin(p.x * 5.0f + low * 3.0f) * g_sin(p.z * 5.0f + low * 5.0f);
        return (g_min(fir_skirt(r, p.y, low, top), fir_skirt(r, p.y, low + step_, top + 0.12f)) + leafy(p * 1.7f, 0.030f) - 0.045f) * 0.75f;
    }
    if (kind == A_GIANT) {
        float d = egg(p - f3(0.1f, 8.5f, 0.0f), 2.8f, 1.7f, 2.6f);
        d = blend(d, egg(p - f3(-3.4f, 7.5f, 0.5f), 1.9f, 1.35f, 1.85f), 0.3f); d = blend(d, egg(p - f3(3.3f, 7.6f, -0.25f), 1.95f, 1.3f, 1.85f), 0.3f);
        d = blend(d, egg(p - f3(0.6f, 7.1f, 2.9f), 1.75f, 1.15f, 1.6f), 0.3f); d = blend(d, egg(p - f3(-0.8f, 7.5f, -2.8f), 1.9f, 1.2f, 1.7f), 0.3f);
        d = blend(d, egg(p - f3(1.1f, 9.5f, 0.1f), 1.8f, 1.1f, 1.6f), 0.3f); d = blend(d, egg(p - f3(-2.7f, 6.1f, 1.5f), 1.3f, 0.9f, 1.25f), 0.3f);
        d = blend(d, egg(p - f3(2.4f, 5.9f, -1.4f), 1.3f, 0.85f, 1.2f), 0.3f);
        return (d + leafy(p, 0.15f)) * 0.68f;
    }
    float d = ball(p, 0.0f, 3.50f + 0.3f * k, 0.0f, 1.05f);
    d = blend(d, ball(p, 0.88f, 2.95f, 0.30f + 0.2f * k, 0.72f), 0.16f); d = blend(d, ball(p, -0.82f, 3.05f + 0.3f * k, -0.25f, 0.80f), 0.16f);
    d = blend(d, ball(p, -0.20f, 2.75f, 0.88f, 0.70f), 0.16f); d = blend(d, ball(p, 0.15f, 2.90f, -0.88f, 0.70f), 0.16f);
    d = blend(d, ball(p, 0.28f, 4.25f + 0.4f * k, 0.12f, 0.70f), 0.16f);
    return (g_max(d, (2.25f - p.y) * 0.9f) + leafy(p, 0.10f)) * 0.70f;
}
FN float tree_trunk(uint kind, float3 p)
{
    const float up = g_clamp(p.y, -0.5f, kind == A_GIANT ? 6.5f : kind == A_PINE ? 3.5f : 2.7f), r = length3(f3(p.x, p.y - up, p.z));
    if (kind == A_GIANT) {
        const float foot = g_exp(-g_max(up, 0.0f) * 1.3f), ribs = 0.16f * foot * p.x * p.z / (p.x * p.x + p.z * p.z + 0.05f);
        float d = (r - 0.72f + 0.045f * up - 0.42f * foot - ribs) * 0.85f;
        d = blend(d, stick(p, f3(0, 3.4f, 0), f3(3.0f, 6.6f, -0.2f), 0.36f, 0.14f), 0.3f); d = blend(d, stick(p, f3(0, 3.2f, 0), f3(-3.0f, 6.6f, 0.6f), 0.36f, 0.14f), 0.3f);
        return blend(d, stick(p, f3(0, 3.9f, 0), f3(0.5f, 6.8f, 2.5f), 0.30f, 0.12f), 0.3f);
    }
    float d = (r - 0.17f + 0.028f * up - 0.12f * g_exp(-g_max(up, 0.0f) * 3.0f)) * 0.9f;
    if (kind == A_TREE) { d = blend(d, stick(p, f3(0, 1.35f, 0), f3(0.75f, 2.55f, 0.25f), 0.085f, 0.05f), 0.12f); d = blend(d, stick(p, f3(0, 1.55f, 0), f3(-0.65f, 2.60f, -0.2f), 0.080f, 0.05f), 0.12f); }
    return d;
}
FN float tree_distance(Frame f, uint kind, uint style, float3 p) { p = tree_sway(f, kind, style, p); return g_min(tree_crown(kind, style, p), tree_trunk(kind, p)); }
FN Surface tree_surface(Frame f, uint kind, uint style, float3 p, float3 n)
{
    p = tree_sway(f, kind, style, p);
    const float t = grain2(f2(p.x + p.z, p.y) * 3.0f), k = unit(style * 97u);
    if (tree_trunk(kind, p) < tree_crown(kind, style, p)) {
        const float ridge = noise2(f2((g_abs(p.x) > g_abs(p.z) ? p.z : p.x) * 13.0f, p.y * 2.2f));
        Surface s = matter(0.10f + 0.13f * ridge, 0.058f + 0.085f * ridge, 0.032f + 0.052f * ridge, 0.95f);
        s.color = mix3(s.color, f3(0.08f, 0.14f, 0.055f), 0.6f * g_smooth(0.9f, 0.2f, p.y + t * 0.6f)); return s;
    }
    const float high = kind == A_GIANT ? g_sat((p.y - 5.0f) * 0.18f) : kind == A_PINE ? g_fract((p.y - PINE_LOW) / 0.66f) * 0.6f + 0.15f : g_sat((p.y - 2.1f) * 0.40f);
    const float3 low = kind == A_PINE ? f3(0.014f, 0.052f, 0.042f) : f3(0.022f, 0.075f, 0.026f);
    float3 top = kind == A_PINE ? f3(0.060f, 0.155f, 0.075f) : mix3(f3(0.13f, 0.27f, 0.060f), f3(0.27f, 0.26f, 0.055f), k * k);
    if (kind == A_TREE && k > 0.90f) top = f3(0.42f, 0.17f, 0.035f);            // one in ten has turned
    Surface s = matter(0, 0, 0, kind == A_PINE ? NEEDLE : LEAF); s.color = mix3(low, top, g_sat(high * 0.75f + (t - 0.4f) * 0.7f + 0.18f * n.y)); return s;
}
// Single leaves, painted on: a new way for the surface in xyz, and in w how bright. at: metres. size: leaves a metre.
FN float4 leaf_paint(float3 at, float3 n, float size, float thin, float strong)
{
    const float3 a = f3(g_abs(n.x), g_abs(n.y), g_abs(n.z));
    const float2 p = (a.y > a.x && a.y > a.z ? at.xz : a.x > a.z ? at.zy : at.xy) * size;
    float best = 0.0f; uint of = 0u;
    for (int i = 0; i < 3; i++) {                    // three layers of leaves; the one that lies highest here is seen
        const float2 q = f2(p.x * 0.8f + p.y * 0.6f, p.y * 0.8f - p.x * 0.6f) * (1.0f + 0.17f * (float)i) + 0.37f * (float)i;
        const float2 c = f2(g_floor(q.x), g_floor(q.y));
        const uint r = hash3((uint)(int)c.x, (uint)(int)c.y, (uint)i);
        const float2 o = turn2(q - c - 0.5f + f2(unit(r) - 0.5f, unit(r * 7u) - 0.5f) * 0.25f, unit(r * 13u) * 6.28f);
        const float h = 1.0f - (o.x * o.x * 4.2f + o.y * o.y * thin) + 0.35f * unit(r * 31u);
        if (h > best) best = h, of = r;
    }
    const float3 tilt = f3(unit(of * 3u) - 0.5f, unit(of * 5u) - 0.35f, unit(of * 11u) - 0.5f);
    const float3 m = normal3(n + tilt * (1.1f * strong));
    return f4(m.x, m.y, m.z, 1.0f + strong * (0.45f * g_sat(best) + 0.35f * unit(of * 17u) - 0.50f));
}
