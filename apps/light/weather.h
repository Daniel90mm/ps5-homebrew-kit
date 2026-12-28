// Screen-space weather over a rendered colour and depth, in linear light.
// Rain in three parallax layers, splashes, sea spray, lens drops, snow, petals,
// fireflies, wet darkening, puddles and a warm lighthouse beam.
// Flags in Frame.unused: WEATHER_LENS, WEATHER_SNOW, WEATHER_PETALS, WEATHER_FIREFLIES.
// Fireflies come on by themselves on still nights. Costs roughly 1200 to 1800
// chip instructions per pixel by estimate with every branch active;
// check_chip.sh weather.h weather_probe is the measure.
#pragma once
#include "gpuc.h"

#define WEATHER_LENS 1u
#define WEATHER_SNOW 2u
#define WEATHER_PETALS 4u
#define WEATHER_FIREFLIES 8u

// One layer of slanted rain streaks in a scrolling cell grid. Returns coverage, 0 to 1.
FN float weather_rain_layer(Frame f, float2 uv, float scale, float speed, uint seed, float thick)
{
    const float vx = f.wind * 0.030f;
    const float slant = vx / g_max(speed, 0.2f);
    const float2 q = f2((uv.x - uv.y * slant) * scale - f.time * vx * scale,
                        uv.y * scale - f.time * speed * scale);
    const float ix = g_floor(q.x), iy = g_floor(q.y);
    const float fx = q.x - ix, fy = q.y - iy;
    const uint h = hash2((uint)(int)ix + seed, (uint)(int)iy ^ seed);
    const float cx = 0.18f + 0.64f * unit(h);
    const float cy = 0.34f + 0.32f * unit(h * 0x9e3779b9u);
    const float len = 0.20f + 0.22f * unit(h * 0x85ebca6bu);
    const float bright = 0.55f + 0.45f * unit(h * 0x165667b1u);
    const float dx = g_abs(fx - cx);
    const float ay = g_max(g_abs(fy - cy) - 0.5f * len, 0.0f);
    const float body = (1.0f - g_smooth(0.0f, thick, dx)) * (1.0f - g_smooth(0.0f, thick * 2.0f, ay));
    const float taper = g_sat(0.5f + (fy - cy) / g_max(len, 0.01f));
    const float edge = 1.0f - g_smooth(0.37f, 0.47f, g_abs(fy - 0.5f));
    return body * (0.30f + 0.70f * taper) * edge * bright;
}

// A short-lived ring and crown on the ground around a world point p (x, z).
FN float weather_splash(float2 p, float time, uint seed)
{
    const float2 q = p * 2.05f;
    const float ix = g_floor(q.x), iy = g_floor(q.y);
    const float fx = q.x - ix, fy = q.y - iy;
    const uint h = hash2((uint)(int)ix + seed, (uint)(int)iy ^ seed);
    const float on = unit(h * 0x165667b1u) < 0.52f ? 1.0f : 0.0f;
    const float age = g_fract(time * 1.7f + unit(h) * 5.0f);
    const float life = 0.42f;
    const float alive = g_smooth(0.0f, 0.03f, age) * g_smooth(life, life * 0.55f, age);
    const float r = age * 0.62f;
    const float2 c = f2(0.34f + 0.32f * unit(h * 0x9e3779b9u), 0.34f + 0.32f * unit(h * 0x85ebca6bu));
    const float l = length2(f2(fx - c.x, fy - c.y));
    const float ring = g_exp(-g_abs(l - r) * 45.0f);
    const float crown = g_exp(-l * l * 520.0f) * g_smooth(0.18f, 0.04f, age);
    return (ring * 0.85f + crown * 0.62f) * alive * on;
}

// One layer of drops on a virtual lens. Returns the colour with the drops laid over it.
FN float3 weather_lens_layer(float3 color, Frame f, float2 uv, float scale, float speed, uint seed, float chance)
{
    const float2 q = uv * scale;
    const float ix = g_floor(q.x), iy = g_floor(q.y);
    const float fx = q.x - ix, fy = q.y - iy;
    const uint h = hash2((uint)(int)ix + seed, (uint)(int)iy ^ seed);
    const float on = unit(h) < chance ? 1.0f : 0.0f;
    const float r1 = unit(h * 0x9e3779b9u);
    const float r2 = unit(h * 0x85ebca6bu);
    const float r3 = unit(h * 0x27d4eb2fu);
    const float phase = g_fract(f.time * speed * (0.75f + 0.5f * r1) + r2 * 7.0f);
    const float hy = phase * 1.18f - 0.09f;
    const float cx = 0.28f + 0.44f * r1 + 0.020f * g_sin(f.time * (1.1f + r2) + phase * 9.0f);
    const float edge = g_smooth(0.0f, 0.10f, fy) * g_smooth(1.0f, 0.90f, fy)
                     * g_smooth(0.0f, 0.08f, fx) * g_smooth(1.0f, 0.92f, fx);
    const float2 d = f2((fx - cx) / 0.095f, (fy - hy) / 0.125f);
    const float rr = length2(d);
    const float head = g_smooth(1.12f, 0.76f, rr);
    const float rim = g_exp(-g_abs(rr - 0.93f) * 12.0f);
    const float trailLen = 0.15f + 0.18f * r3;
    const float gl = g_clamp((hy - fy) / trailLen, 0.0f, 1.0f);
    const float wig = cx + 0.012f * g_sin((fy - hy) * 26.0f + r2 * 6.0f);
    const float trailWidth = 0.012f * (1.0f - 0.6f * gl) + 0.004f;
    const float trail = (1.0f - g_smooth(0.0f, trailWidth, g_abs(fx - wig)))
                      * (1.0f - gl) * (1.0f - g_smooth(0.80f, 1.0f, gl));
    const float headMask = g_sat(head * on * edge);
    const float trailMask = g_sat(trail * on * edge);
    const float rimMask = rim * on * edge;
    const float l = luma(max3(color, 0.0f));
    const float3 drop = color * 1.05f + f3(0.026f, 0.037f, 0.043f) * (0.5f + 0.5f * g_min(l, 1.5f));
    const float3 rimCol = color * 0.58f + f3(0.010f, 0.016f, 0.019f);
    const float hx = fx - (cx - 0.026f), hy2 = fy - (hy - 0.036f);
    const float hi = g_exp(-(hx * hx + hy2 * hy2) * 2600.0f) * on * edge;
    color = mix3(color, drop, headMask * 0.66f);
    color = mix3(color, rimCol, rimMask * 0.56f);
    color += f3(0.30f, 0.37f, 0.40f) * hi;
    color = mix3(color, rimCol, trailMask * 0.42f);
    color += f3(0.055f, 0.072f, 0.082f) * trailMask;
    return color;
}

// Soft snow layer. Returns coverage over the cell grid.
FN float weather_snow_layer(Frame f, float2 uv, float scale, float fall, uint seed, float amount)
{
    const float vx = f.wind * 0.018f;
    const float slant = vx / g_max(fall, 0.08f);
    const float2 q = f2((uv.x - uv.y * slant) * scale - f.time * vx * scale,
                        uv.y * scale - f.time * fall * scale);
    const float ix = g_floor(q.x), iy = g_floor(q.y);
    const float fx = q.x - ix, fy = q.y - iy;
    const uint h = hash2((uint)(int)ix + seed, (uint)(int)iy ^ seed);
    const float on = unit(h) < 0.42f ? 1.0f : 0.0f;
    const float cx = 0.24f + 0.52f * unit(h * 0x9e3779b9u) + 0.020f * g_sin(f.time * 0.8f + unit(h) * 6.0f);
    const float cy = 0.24f + 0.52f * unit(h * 0x85ebca6bu) + 0.025f * g_cos(f.time * 0.6f + unit(h) * 9.0f);
    const float rad = 0.030f + 0.038f * unit(h * 0x27d4eb2fu);
    const float l = length2(f2(fx - cx, fy - cy));
    const float edge = g_smooth(0.0f, 0.08f, fy) * g_smooth(1.0f, 0.92f, fy)
                     * g_smooth(0.0f, 0.08f, fx) * g_smooth(1.0f, 0.92f, fx);
    const float core = g_smooth(rad, rad * 0.25f, l);
    const float halo = g_exp(-l * l / (rad * rad * 3.2f)) * 0.16f;
    return g_sat((core + halo) * on * edge * amount);
}

// One layer of tumbling petals. Returns premultiplied colour and alpha in (r, g, b, a).
FN float4 weather_petal_layer(Frame f, float2 uv, float scale, float fall, uint seed, float amount, float3 lit)
{
    const float vx = f.wind * 0.035f;
    const float slant = vx / g_max(fall, 0.08f);
    const float2 q = f2((uv.x - uv.y * slant) * scale - f.time * vx * scale,
                        uv.y * scale - f.time * fall * scale);
    const float ix = g_floor(q.x), iy = g_floor(q.y);
    const float fx = q.x - ix, fy = q.y - iy;
    const uint h = hash2((uint)(int)ix + seed, (uint)(int)iy ^ seed);
    const float on = unit(h) < 0.50f ? 1.0f : 0.0f;
    const float r1 = unit(h * 0x9e3779b9u), r2 = unit(h * 0x85ebca6bu), r3 = unit(h * 0x27d4eb2fu);
    const float cx = 0.25f + 0.50f * r2 + 0.040f * g_sin(f.time * 1.2f + r1 * 6.0f);
    const float cy = 0.25f + 0.50f * r3 + 0.030f * g_sin(f.time * 0.9f + r2 * 5.0f);
    const float ang = f.time * (0.8f + r1) + r3 * 6.2831853f;
    const float ca = g_cos(ang), sa = g_sin(ang);
    const float dx = fx - cx, dy = fy - cy;
    const float rx = ca * dx - sa * dy, ry = sa * dx + ca * dy;
    const float tumble = 0.55f + 0.45f * g_abs(g_cos(f.time * (1.1f + r1) + r2 * 5.0f));
    const float ux = rx / 0.18f;
    const float l = length2(f2(ux * (1.0f + 0.25f * ux * ux), ry / (0.075f * tumble)));
    const float edge = g_smooth(0.0f, 0.08f, fy) * g_smooth(1.0f, 0.92f, fy)
                     * g_smooth(0.0f, 0.08f, fx) * g_smooth(1.0f, 0.92f, fx);
    const float a = g_sat(g_smooth(1.0f, 0.30f, l) * on * edge * amount);
    const float vein = 0.80f + 0.20f * g_smooth(0.0f, 0.75f, l);
    const float3 col = mix3(f3(0.95f, 0.45f, 0.42f), f3(1.0f, 0.78f, 0.66f), r1) * lit * vein;
    return f4(col.x * a, col.y * a, col.z * a, a);
}

// Fireflies on a still night: two layers of slow green-gold sparks with halos.
FN float3 weather_fireflies(Frame f, float2 uv, float amount)
{
    float3 sum = f3s(0.0f);
    for (int i = 0; i < 2; i++)
    {
        const float fi = (float)i;
        const float scale = 4.7f + fi * 2.8f;
        const float2 q = uv * scale;
        const float ix = g_floor(q.x), iy = g_floor(q.y);
        const float fx = q.x - ix, fy = q.y - iy;
        const uint h = hash2((uint)(int)ix + 601u + (uint)i * 131u, (uint)(int)iy ^ (733u + (uint)i * 97u));
        const float on = unit(h) < 0.21f ? 1.0f : 0.0f;
        const float r1 = unit(h * 0x9e3779b9u), r2 = unit(h * 0x85ebca6bu), r3 = unit(h * 0x27d4eb2fu);
        const float ph = r1 * 6.2831853f;
        const float cx = 0.5f + 0.20f * g_sin(f.time * (0.35f + 0.35f * r2) + ph);
        const float cy = 0.5f + 0.20f * g_sin(f.time * (0.27f + 0.30f * r3) + ph * 1.7f + 1.0f);
        const float l = length2(f2(fx - cx, fy - cy));
        float b = 0.5f + 0.5f * g_sin(f.time * (1.7f + 1.2f * r1) + ph * 2.0f);
        b = 0.25f + 0.75f * b * b;
        const float core = g_exp(-l * l * 6200.0f);
        const float halo = g_exp(-l * l * 520.0f) * 0.18f;
        const float3 col = mix3(f3(1.0f, 0.82f, 0.28f), f3(0.58f, 1.0f, 0.38f), r3);
        sum += col * (on * b * amount * (core + halo) * 1.00f);
    }
    return sum;
}

FN float3 weather_over(Frame f, float x, float y, float3 color, float depth, float3 dir)
{
    const float invH = 1.0f / (float)f.height;
    const float2 uv = f2(x * invH, y * invH);
    const uint flags = g_bits(f.unused);
    const float dayUp = g_smooth(0.22f, 0.34f, f.day) * (1.0f - g_smooth(0.66f, 0.78f, f.day));
    const float night = 1.0f - dayUp;
    const float rain = g_smooth(0.12f, 0.70f, f.storm);
    const float wet = g_sat(f.storm * 1.25f + f.fog * 0.18f - 0.04f);
    const float sprayAmt = g_sat(f.storm * 0.45f + f.fog * 0.22f + f.wind * 0.015f - 0.02f);
    const float beamOn = f.beam >= 0.0f ? 1.0f : 0.0f;
    const float3 bdir = normal3(f3(g_cos(f.beam), -0.02f, g_sin(f.beam)));
    const float3 sceneCol = max3(color, 0.0f);
    const float sceneL = luma(sceneCol);
    const float warm = g_sat((sceneCol.x - sceneCol.z) / (sceneL + 0.06f) * 1.35f - 0.10f);
    const float lampLit = g_smooth(0.06f, 0.60f, sceneL) * warm;
    const float lightOn = g_sat(lampLit * 0.85f + beamOn * g_pow(g_sat(dot3(dir, bdir)), 48.0f) * 1.5f);

    // Wet surfaces: darken, puddles reflect sky, beam, moon or sun, and rain ripples.
    const float surf = (depth > 0.05f && depth < 250.0f) ? 1.0f : 0.0f;
    if (wet > 0.001f && surf > 0.0f)
    {
        const float3 p = f.eye + dir * depth;
        const float flat = g_smooth(0.04f, 0.22f, -dir.y);
        const float dark = 1.0f - 0.38f * wet * surf;
        color = color * f3(dark * 0.98f, dark, dark * 1.03f);
        const float pn = noise2(f2(p.x * 0.33f + f.time * f.wind * 0.01f, p.z * 0.31f) + f2(5.2f, 1.7f));
        const float pd = g_smooth(0.52f, 0.68f, pn) * flat * wet * surf;
        if (pd > 0.001f)
        {
            const float3 rdir = reflect3(dir, f3(0.0f, 1.0f, 0.0f));
            const float3 horizon = mix3(f3(0.025f, 0.070f, 0.085f), f3(0.28f, 0.36f, 0.38f), dayUp) * (1.0f - 0.35f * f.storm);
            const float3 zenith = mix3(f3(0.005f, 0.016f, 0.028f), f3(0.10f, 0.22f, 0.34f), dayUp) * (1.0f - 0.45f * f.storm);
            const float3 skyRefl = mix3(horizon, zenith, g_sat(rdir.y * 1.6f));
            const float beamRefl = g_pow(g_sat(dot3(rdir, bdir)), 120.0f) * beamOn;
            const float moonSpot = g_pow(g_sat(dot3(rdir, f.moon)), 48.0f) * night;
            const float sunSpot = g_pow(g_sat(dot3(rdir, f.sun)), 48.0f) * dayUp * (1.0f - 0.6f * f.storm);
            const float rip = weather_splash(p.xz * 0.80f, f.time, 29u);
            float3 refl = skyRefl * (0.75f + 0.35f * rip)
                        + f3(1.40f, 0.75f, 0.30f) * beamRefl * 1.0f
                        + f3(0.65f, 0.78f, 0.85f) * moonSpot * 1.2f
                        + f3(1.00f, 0.82f, 0.58f) * sunSpot;
            color = mix3(color, refl, pd * 0.72f);
        }
        const float splash = weather_splash(p.xz, f.time, 53u) * flat * rain * wet * surf;
        if (splash > 0.0f)
        {
            const float3 splashCol = mix3(f3(0.35f, 0.52f, 0.56f), f3(1.25f, 0.78f, 0.35f), lightOn)
                                   * (0.65f + 0.6f * dayUp);
            color += splashCol * splash * 0.74f;
        }
    }

    // Drifting sea spray and low rain mist, in wind-blown noise layers.
    if (sprayAmt > 0.001f)
    {
        const float drift = f.time * (0.015f + 0.022f * f.wind);
        const float n1 = noise2(f2(uv.x * 0.95f - drift * 1.2f, uv.y * 4.8f + 0.3f) + f2(3.1f, 7.7f));
        const float n2 = noise2(f2((uv.x - uv.y * 0.18f) * 2.0f - drift * 2.2f, uv.y * 9.0f - f.time * 0.05f) + f2(11.3f, 2.9f));
        const float wisps = g_smooth(0.48f, 0.76f, n1 * 0.68f + n2 * 0.32f);
        const float band = g_smooth(0.34f, 0.52f, uv.y) * g_smooth(0.82f, 0.64f, uv.y);
        const float far = g_smooth(1.5f, 18.0f, depth);
        const float amount = sprayAmt * wisps * band * (0.25f + 0.75f * far);
        const float3 sprayCol = mix3(mix3(f3(0.32f, 0.44f, 0.46f), f3(0.62f, 0.72f, 0.74f), dayUp),
                                     f3(1.45f, 0.82f, 0.36f), lightOn) * (0.60f + 0.40f * dayUp + 0.50f * lightOn);
        color = mix3(color, sprayCol, g_sat(amount * 0.78f));
        color += sprayCol * amount * 0.11f;
    }

    // The lighthouse beam scatters in fog, rain and spray.
    const float scatter = 0.10f * f.fog + 0.30f * rain + 0.28f * sprayAmt;
    if (beamOn > 0.0f && scatter > 0.001f)
    {
        const float beamCone = g_pow(g_sat(dot3(dir, bdir)), 48.0f);
        const float tex = 0.65f + 0.35f * noise2(f2(uv.x * 6.0f + f.time * 0.15f, uv.y * 9.0f - f.time * 0.35f));
        color += f3(1.20f, 0.64f, 0.25f) * beamCone * scatter * tex * 0.18f;
    }

    // Snow or petals on special days.
    if ((flags & WEATHER_SNOW) != 0u)
    {
        float a = 0.0f;
        for (int i = 0; i < 2; i++)
        {
            const float fi = (float)i;
            a += weather_snow_layer(f, uv, 10.5f + fi * 6.5f, 0.22f + fi * 0.15f, 421u + (uint)i * 131u, 0.92f - fi * 0.20f);
        }
        const float3 snowCol = mix3(mix3(f3(0.32f, 0.40f, 0.47f), f3(0.86f, 0.90f, 0.95f), dayUp),
                                    f3(1.25f, 0.72f, 0.32f), lightOn);
        a = g_sat(a * 0.86f);
        color = mix3(color, snowCol, a) + snowCol * a * 0.10f;
    }
    if ((flags & WEATHER_PETALS) != 0u)
    {
        const float3 lit = mix3(f3(0.34f, 0.36f, 0.40f), f3(0.92f, 0.88f, 0.82f), dayUp) + f3(1.15f, 0.68f, 0.30f) * lightOn;
        for (int i = 0; i < 2; i++)
        {
            const float fi = (float)i;
            const float4 o = weather_petal_layer(f, uv, 5.0f + fi * 3.2f, 0.20f + fi * 0.14f, 811u + (uint)i * 173u, 0.92f - fi * 0.22f, lit);
            color = color * (1.0f - o.w) + f3(o.x, o.y, o.z);
        }
    }

    // Fireflies on still nights, or when their flag asks for them.
    const float quiet = g_smooth(0.20f, 0.02f, f.storm) * g_smooth(3.0f, 1.0f, f.wind) * g_smooth(0.75f, 0.25f, f.fog);
    const float forceFly = (flags & WEATHER_FIREFLIES) != 0u ? 1.0f : 0.0f;
    const float fireAmt = night * g_max(quiet, forceFly * (1.0f - 0.65f * f.storm));
    if (fireAmt > 0.001f) color += weather_fireflies(f, uv, fireAmt);

    // Rain streaks in three parallax layers.
    if (rain > 0.001f)
    {
        float cover = 0.0f;
        for (int i = 0; i < 3; i++)
        {
            const float fi = (float)i;
            cover += weather_rain_layer(f, uv, 9.5f + fi * 6.5f, 1.25f + fi * 0.55f,
                                        101u + (uint)i * 977u, 0.046f - fi * 0.010f) * (0.92f - fi * 0.22f);
        }
        const float3 rainCool = mix3(f3(0.22f, 0.36f, 0.42f), f3(0.55f, 0.68f, 0.72f), dayUp);
        const float3 rainWarm = f3(1.45f, 0.86f, 0.36f);
        const float3 rainCol = mix3(rainCool, rainWarm, lightOn) * (0.38f + 1.25f * lightOn + 0.16f * dayUp);
        color += rainCol * (cover * rain * 0.58f);
    }

    // Drops running down the virtual lens, switchable by flag.
    if ((flags & WEATHER_LENS) != 0u)
    {
        color = weather_lens_layer(color, f, uv, 3.3f, 0.09f, 211u, 0.36f);
        color = weather_lens_layer(color, f, uv, 5.4f, 0.14f, 223u, 0.25f);
    }
    return color;
}

// Ready probe for check_chip.sh, which calls a three-argument look.
FN float3 weather_probe(Frame f, float x, float y)
{
    const float3 dir = view_ray(f, x, y);
    return weather_over(f, x, y, f3(0.18f, 0.22f, 0.24f), 12.0f, dir);
}
