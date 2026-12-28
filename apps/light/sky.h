// Analytic sky dome: scattering, clouds, moon, stars, Milky Way, aurora and lightning.
// All colours are linear light. dir and normal are unit vectors.
// sky_light(f, dir): sky radiance. sky_ambient(f, normal): ambient sky light.
// Cost: estimate about 520 chip instructions for sky_light and 160 for sky_ambient.
#pragma once
#include "gpuc.h"

// Cheap lattice hash, unit float and smooth 2D value noise.
FN uint sky_hash(uint x, uint y)
{
    uint h = x * 0x9e3779b1u + y * 0x85ebca6bu;
    h ^= h >> 15;
    return h;
}
FN float sky_unit(uint h) { return g_float(0x3f800000u | (h >> 9)) - 1.0f; }
FN float sky_noise(float2 p)
{
    const float ix = g_floor(p.x), iy = g_floor(p.y);
    const float fx = p.x - ix, fy = p.y - iy;
    const uint x = (uint)(int)ix, y = (uint)(int)iy;
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = sky_unit(sky_hash(x, y)), b = sky_unit(sky_hash(x + 1u, y));
    const float c = sky_unit(sky_hash(x, y + 1u)), d = sky_unit(sky_hash(x + 1u, y + 1u));
    const float ab = a + (b - a) * ux, cd = c + (d - c) * ux;
    return ab + (cd - ab) * uy;
}

// Sky radiance along dir. dir must have unit length (view_ray returns one).
FN float3 sky_light(Frame f, float3 dir)
{
    // dir is the unit view direction.
    const float sy = f.sun.y;
    const float clear = 1.0f - 0.82f * f.storm;
    const float day = g_sat((sy + 0.18f) * 3.125f);
    const float night = 1.0f - day;
    const float dusk = g_sat(1.0f - g_abs(sy + 0.02f) * 3.6f);
    const float y = g_max(dir.y, 0.0f);
    const float elev = g_exp2(-5.4f * y);
    const float near = g_sat(0.5f + 0.65f * dot2(dir.xz, f.sun.xz));
    float3 col = f3(0.003f, 0.007f, 0.022f)
               + day * f3(0.015f + 0.137f * elev, 0.063f + 0.225f * elev, 0.278f + 0.260f * elev);
    col *= 1.0f - 0.72f * f.storm;
    col *= f3(1.0f - 0.15f * dusk, 1.0f - 0.45f * dusk, 1.0f - 0.70f * dusk);
    const float glowBand = dusk * g_exp2(-8.0f * y) * clear * (0.40f + 0.60f * near);
    col += f3(0.62f, 0.18f, 0.06f) * glowBand;
    const float sd = g_sat(dot3(dir, f.sun));
    const float s2 = sd * sd, s4 = s2 * s2, s8 = s4 * s4, s16 = s8 * s8, s32 = s16 * s16, s64 = s32 * s32;
    const float sunUp = g_sat((sy + 0.04f) * 16.7f);
    const float sunHigh = g_sat(sy * 2.0f);
    const float3 sunTint = f3(1.0f, 0.30f + 0.62f * sunHigh, 0.09f + 0.71f * sunHigh);
    col += sunTint * ((s4 * 0.05f + s64 * 0.65f) * (sunUp * clear));
    const float astro = g_sat((-sy - 0.04f) * 4.5f) * clear * (1.0f - 0.80f * f.fog);

    if (astro > 0.002f)
    {
        const float spin = f.time * 0.012f + f.day * 6.2831853f;
        const float cs = g_cos(spin), sn = g_sin(spin);
        const float3 rd = f3(dir.x * cs - dir.z * sn, dir.y, dir.x * sn + dir.z * cs);
        const float afade = astro;
        const float gb = dot3(rd, f3(0.559f, 0.771f, 0.304f));
        const float bandw = g_exp2(-gb * gb * 34.0f);

        // Star field: one jittered star per projected cell.
        const float sp = 46.0f / (rd.y + 1.25f);
        const float sxp = rd.x * sp, syp = rd.z * sp;
        const float2 cell = f2(g_floor(sxp), g_floor(syp));
        const float2 lf = f2(sxp - cell.x, syp - cell.y);
        const uint h = sky_hash((uint)(int)cell.x ^ f.seed, (uint)(int)cell.y);
        const float r0 = (float)(h & 1023u) * (1.0f / 1024.0f);
        const float r1 = (float)((h >> 10) & 1023u) * (1.0f / 1024.0f);
        const float r2 = (float)((h >> 20) & 4095u) * (1.0f / 4096.0f);
        const float2 sd = lf - f2(0.16f + 0.68f * r0, 0.16f + 0.68f * r1);
        float core = g_sat(1.0f - (sd.x * sd.x + sd.y * sd.y) * (140.0f + 170.0f * r2));
        core = core * (0.06f + 3.0f * r2 * r2);
        col += f3(0.72f, 0.82f, 1.0f) * (core * afade);

        // Milky Way: clumpy analytic band that turns with the stars.
        const float w1 = g_sin(rd.x * 13.0f + rd.y * 7.0f);
        const float mw = bandw * (0.72f + 0.42f * w1);
        col += f3(0.42f, 0.50f, 0.74f) * (mw * 0.16f * afade);

        // Aurora: rare clear nights (seed & 7 == 3), green curtains.
        if ((f.seed & 7u) == 3u)
        {
            const float wr = g_sin(dir.x * 12.0f - dir.z * 4.0f + f.time * 1.2f);
            const float bottom = 0.15f + 0.06f * wr;
            const float hy = dir.y - bottom;
            const float gate = g_sat(hy * 30.0f) * g_sat(0.46f - hy);
            float ray = wr * 0.5f + 0.5f;
            ray *= ray; ray *= ray;
            const float amt = gate * (ray + 0.03f) * g_sat((-dir.z + 0.35f) * 2.0f);
            col += f3(0.12f, 1.0f, 0.55f) * (amt * astro * 0.95f);
        }
    }

    // Moon: sphere disk with phase from sun and cratered surface.
    const float mvis = g_sat((f.moon.y + 0.04f) * 10.0f) * night;
    const float md = dot3(dir, f.moon);
    const float r2 = g_max(1.0f - md * md, 0.0f) * 330.578f;
    if (md > 0.8f && r2 < 1.2f)
    {
        const float z = g_sqrt(g_max(1.0f - r2, 0.1f));
        const float3 mt = dir - f.moon * md;
        const float2 q2 = f2(mt.x + 0.55f * mt.z, mt.y - 0.35f * mt.z) * 18.1818f;
        const float lit = g_sat((dot3(mt, f.sun) * 18.1818f - z * dot3(f.moon, f.sun) + 0.07f) * 6.25f);
        float alb = 1.0f;
#pragma clang loop unroll(disable)
        for (int j = 0; j < 4; j++)
        {
            const float t = (float)j - 1.5f;
            const float2 d = q2 - f2(0.40f * t, 0.10f * t * t + 0.12f * t - 0.28f);
            alb *= 1.0f - 0.85f * g_sat(1.0f - (d.x * d.x + d.y * d.y) * 15.0f);
        }
        const float disc = g_sat((1.04f - r2) * 20.0f);
        const float ml = alb * lit * disc * mvis;
        col += f3(1.16f, 1.13f, 1.06f) * ml;
    }

    // Cloud lighting and shape.
    const float2 cp = f2(dir.x, dir.z) * (1.0f / (y + 0.14f));
    const float pS2 = sd * sd;
    const float pM = g_max(md, 0.0f);
    const float pM2 = pM * pM;
    const float sunAmt = g_sat((sy + 0.14f) * 5.88f) * (1.0f - 0.98f * f.storm);
    const float moonAmt = g_sat(f.moon.y * 10.0f) * night * (1.0f - 0.98f * f.storm);
    const float sA = sunAmt * (0.50f + 0.50f * pS2) * 1.20f;
    const float mA = moonAmt * 0.32f;
    const float3 cloudLight = f3(sA * sunTint.x + 0.32f * mA, sA * sunTint.y + 0.42f * mA,
                                 sA * sunTint.z + 0.65f * mA);
    const float3 cloudAmb = f3(0.004f + 0.051f * day, 0.006f + 0.076f * day, 0.012f + 0.143f * day);
    const float lf2 = (sy > -0.05f) ? pS2 : pM2;

    // Lightning: deterministic struck slots.
    const float tt = f.time * 3.0f;
    const float slot = g_floor(tt);
    const float ph = tt - slot;
    const uint lh = sky_hash((uint)(int)slot + f.seed * 101u, 0x85ebca6bu);
    const float hit = g_sat((sky_unit(lh) + 0.42f * f.storm - 0.92f) * 28.0f);
    const float env = 1.0f - ph;
    const float flash = hit * env * env * f.storm;
    const float bx = (float)((lh >> 8) & 255u) * 0.015686275f - 2.0f;
    const float by = (float)((lh >> 16) & 255u) * 0.007843138f - 1.0f;

    // Clouds: warped five octave field; octaves drift at different speeds.
    const float wind = f.time * f.wind * 0.012f;
    const float wt = f.time * 0.055f * g_sat(f.wind);
    const float ws = g_sin(cp.y * 2.1f + wt);
    const float2 wp = f2(cp.x + 0.46f * ws,
                         cp.y + 0.36f * g_sin(cp.x * 1.9f - wt * 0.8f + 0.6f * ws));
    float n = 0.0f, amp = 0.46564f, sc = 1.65f;
#pragma clang loop unroll(disable)
    for (int i = 0; i < 5; i++)
    {
        const float fi = (float)i;
        const float2 q = f2((wp.x + wind * (0.62f + 0.22f * fi)) * sc + fi * 13.7f,
                            wp.y * sc * 0.82f + fi * 7.9f);
        n += amp * sky_noise(q);
        amp *= 0.56f;
        sc *= 1.92f;
    }
    const float cover = 0.52f - 0.25f * f.storm;
    const float d0 = g_sat((n - cover) * (8.5f - 3.5f * f.storm));
    const float ccFade = g_sat((dir.y - 0.015f) * 7.4f);
    const float alpha = d0 * 0.88f * ccFade;
    const float rim = 5.5f * d0 * (1.0f - d0);
    const float ambK = 1.0f - 0.62f * f.storm;
    const float3 cloudCol = cloudAmb * ambK
                          + cloudLight * (0.20f + 0.80f * d0 + rim * lf2);
    col = mix3(col, cloudCol, alpha);
    if (flash > 0.001f)
    {
        const float bd = dir.z * bx - dir.x * by;
        const float bd2 = bd - 0.36f * (g_abs(g_fract(dir.y * 17.0f + 0.2f) - 0.5f) - 0.25f);
        const float line = g_sat(1.0f - g_abs(bd2) * 60.0f);
        const float vmask = g_sat((0.58f - dir.y) * 4.0f);
        col += f3(0.52f, 0.64f, 1.05f)
             * (flash * (1.25f * line * vmask + (0.012f + 0.055f * n) * (0.45f + 1.65f * d0) * alpha));
    }

    // Horizon haze and the dark ground below the horizon.
    col += f3(0.40f, 0.47f, 0.55f)
         * (f.fog * g_exp2(-3.5f * y) * (0.08f + 0.92f * day) * (1.0f - 0.85f * f.storm));
    col *= g_sat(1.0f + 2.2f * dir.y);
    return col;
}

// Convenience wrapper for preview.h and check_chip.sh.
FN float3 sky_view(Frame f, float x, float y) { return sky_light(f, view_ray(f, x, y)); }

// Ambient sky light on a surface with normal. Cheap hemisphere fit to the same palette.
FN float3 sky_ambient(Frame f, float3 normal)
{
    normal = normal3(normal);
    const float sy = f.sun.y;
    const float day = g_smooth(-0.22f, 0.16f, sy);
    const float night = 1.0f - day;
    const float dusk = g_smooth(-0.30f, -0.04f, sy) * (1.0f - g_smooth(-0.04f, 0.22f, sy));
    const float3 zen = mix3(mix3(f3(0.0035f, 0.0075f, 0.024f), f3(0.055f, 0.18f, 0.52f), day),
                            f3(0.055f, 0.060f, 0.20f), dusk * 0.55f);
    const float3 hor = mix3(mix3(f3(0.010f, 0.024f, 0.046f), f3(0.46f, 0.66f, 0.90f), day),
                            f3(0.62f, 0.24f, 0.18f), dusk * 0.80f);
    const float up = g_sat(0.5f + 0.5f * normal.y);
    const float3 sky = mix3(hor, zen, g_sat(normal.y));
    const float3 ground = mix3(f3(0.004f, 0.006f, 0.007f), f3(0.070f, 0.085f, 0.070f), day);
    float3 c = mix3(ground, sky, up);
    const float sn = g_sat(dot3(normal, f.sun));
    const float3 sunTint = mix3(f3(1.0f, 0.30f, 0.09f), f3(1.0f, 0.92f, 0.80f), g_smooth(0.02f, 0.30f, sy));
    c += sunTint * (sn * sn * 0.35f * g_smooth(-0.08f, 0.05f, sy));
    const float mn = g_sat(dot3(normal, f.moon));
    c += f3(0.25f, 0.32f, 0.50f)
       * (mn * mn * 0.15f * g_smooth(0.0f, 0.10f, f.moon.y) * night);
    c *= 1.0f - 0.55f * f.storm;
    const float3 fogC = mix3(f3(0.012f, 0.018f, 0.024f), f3(0.45f, 0.50f, 0.55f), day);
    return mix3(c, fogC, 0.55f * f.fog);
}
