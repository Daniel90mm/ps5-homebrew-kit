// Air for Island's headland: analytic height fog, a lighthouse beam cone, lantern halos, cloud-gated
// sunrise shafts and dust/rain glints, plus the five-scene look used by test_beam.c.
//
// Cost estimate (not measured on the chip): about 800 to 1300 GPU instructions per pixel for look() with
// the beam and shafts active; air_light() is about 400 to 650 of them, with at most 12 exp2 calls on the
// beam path.  air_light() has 8 fixed procedural evaluations (1 fog bank noise, 2 shaft value-noise,
// 1 beam wisp noise, 4 dust/rain glint hash samples) and no octave loop.  No stack, no calls, no globals
// that change.  check_chip.sh was not run here because podman is absent; run check_chip.sh beam.h look.
//
// Contract: look(Frame f, float x, float y) returns linear light; preview.h applies f.exposure.
// air_light(Frame f, float3 from, float3 dir, float distance, float dither) returns float4(rgb, transmittance),
// with dir unit length, from.y >= 0, distance to the opaque hit (or far sky).  Composite: c * T + light.
#pragma once
#include "gpuc.h"

// ---- Island's fixed geometry and air constants (metres) ----
#define AIR_SEA_H 7.0f
#define AIR_HAZE_H 34.0f
#define AIR_CLOUD_Y 95.0f
#define AIR_BEAM_SPAN 250.0f
#define AIR_BEAM_TILT -0.10f
#define AIR_BEAM_COS2 0.9746f
#define AIR_BEAM_TAN 0.1614f
#define AIR_MAX_NOISE_STEPS 8

FN float3 air_lamp(void) { return f3(0.0f, 24.0f, 0.0f); }

FN float air_dome(float x, float z, float cx, float cy, float cz, float rx, float ry, float rz)
{
    const float dx = (x - cx) / rx, dz = (z - cz) / rz;
    const float q = 1.0f - dx * dx - dz * dz;
    return q > 0.0f ? cy + ry * g_sqrt(q) : -100.0f;
}

FN float air_ground(float x, float z)
{
    float h = 0.0f;
    h = g_max(h, air_dome(x, z, 0.0f, -12.0f, 0.0f, 26.0f, 19.0f, 22.0f));      // headland, top 7 m
    h = g_max(h, air_dome(x, z, -42.0f, -11.0f, 18.0f, 28.0f, 21.0f, 34.0f));   // west ridge, top 10 m
    h = g_max(h, air_dome(x, z, 42.0f, -12.0f, 26.0f, 30.0f, 22.0f, 32.0f));    // east ridge, top 10 m
    h = g_max(h, air_dome(x, z, 0.0f, -2.0f, 45.0f, 13.0f, 3.0f, 50.0f));       // low path and valley floor, top 1.0 m
    return h;
}

FN float3 air_hill_c(int i)
{
    if (i == 0) return f3(0.0f, -12.0f, 0.0f);
    if (i == 1) return f3(-42.0f, -11.0f, 18.0f);
    if (i == 2) return f3(42.0f, -12.0f, 26.0f);
    return f3(0.0f, -2.0f, 45.0f);
}

FN float3 air_hill_r(int i)
{
    if (i == 0) return f3(26.0f, 19.0f, 22.0f);
    if (i == 1) return f3(28.0f, 21.0f, 34.0f);
    if (i == 2) return f3(30.0f, 22.0f, 32.0f);
    return f3(13.0f, 3.0f, 50.0f);
}

FN float2 air_lantern_xz(int i)
{
    if (i == 0) return f2(-5.4f, 22.0f);
    if (i == 1) return f2(5.6f, 34.0f);
    if (i == 2) return f2(-6.0f, 48.0f);
    return f2(6.0f, 68.0f);
}

FN float3 air_lantern(int i)
{
    const float2 q = air_lantern_xz(i);
    return f3(q.x, air_ground(q.x, q.y) + 2.7f, q.y);
}

// ---- Fog: two exponential height layers, closed-form optical depth along a ray ----
FN float air_fog_sea(Frame f) { return 0.0014f + 0.038f * f.fog + 0.028f * f.storm; }
FN float air_fog_haze(Frame f) { return 0.0008f + 0.006f * f.fog + 0.010f * f.storm; }

FN float air_layer_od(float base, float dy, float span, float invH)
{
    const float a = dy * span * invH;
    float f = 1.0f - 0.5f * a + a * a * (1.0f / 6.0f) - a * a * a * (1.0f / 24.0f);
    if (g_abs(a) > 0.02f) f = (1.0f - g_exp(-a)) / a;
    return base * span * f;
}

FN float air_fog_od_bases(Frame f, float bs, float bh, float3 dir, float distance)
{
    return air_fog_sea(f) * air_layer_od(bs, dir.y, distance, 1.0f / AIR_SEA_H)
         + air_fog_haze(f) * air_layer_od(bh, dir.y, distance, 1.0f / AIR_HAZE_H);
}

FN float air_fog_od(Frame f, float3 from, float3 dir, float distance)
{
    const float yy = g_max(from.y, 0.0f);
    return air_fog_od_bases(f, g_exp(-yy / AIR_SEA_H), g_exp(-yy / AIR_HAZE_H), dir, distance);
}

FN float air_fog_ext(Frame f, float y)
{
    const float yy = g_max(y, 0.0f);
    return air_fog_sea(f) * g_exp(-yy / AIR_SEA_H) + air_fog_haze(f) * g_exp(-yy / AIR_HAZE_H);
}

// Closed-form entry and exit of a ray inside a finite forward cone (apex P, unit axis A).
// Returns (t0, t1); empty when t1 <= t0.
FN float2 air_cone(float3 o, float3 d, float3 P, float3 A, float cos2, float span, float maxT)
{
    const float3 w = o - P;
    const float wd = dot3(w, A), wv = dot3(w, d), dv = dot3(d, A);
    const float Aq = dv * dv - cos2 * dot3(d, d);
    const float Bq = 2.0f * (dv * wd - cos2 * wv);
    const float Cq = wd * wd - cos2 * dot3(w, w);
    float lo = 0.0f, hi = g_min(span, maxT);
    if (hi <= 0.0f) return f2(1.0f, 0.0f);
    if (g_abs(dv) > 1e-5f) {
        const float ts = -wd / dv;
        if (dv > 0.0f) lo = g_max(lo, ts); else hi = g_min(hi, ts);
    } else if (wd < 0.0f) return f2(1.0f, 0.0f);
    if (hi <= lo) return f2(1.0f, 0.0f);
    if (g_abs(Aq) < 1e-6f) {
        if (g_abs(Bq) < 1e-7f) {
            if (Cq < 0.0f) return f2(1.0f, 0.0f);
        } else {
            const float t = -Cq / Bq;
            if (Bq > 0.0f) lo = g_max(lo, t); else hi = g_min(hi, t);
        }
    } else {
        const float disc = Bq * Bq - 4.0f * Aq * Cq;
        if (disc <= 0.0f) {
            if (Aq < 0.0f) return f2(1.0f, 0.0f);
        } else {
            const float sd = g_sqrt(disc);
            const float r1 = (-Bq - sd) / (2.0f * Aq);
            const float r2 = (-Bq + sd) / (2.0f * Aq);
            const float ta = g_min(r1, r2), tb = g_max(r1, r2);
            if (Aq < 0.0f) {
                lo = g_max(lo, ta);
                hi = g_min(hi, tb);
            } else {
                const float h1 = g_min(hi, ta), l2 = g_max(lo, tb);
                if (h1 > lo && h1 - lo >= hi - l2) hi = h1;
                else if (hi > l2) lo = l2;
                else return f2(1.0f, 0.0f);
            }
        }
    }
    return hi > lo ? f2(lo, hi) : f2(1.0f, 0.0f);
}

FN float3 air_beam_axis(float angle)
{
    return normal3(f3(g_cos(angle), AIR_BEAM_TILT, g_sin(angle)));
}

FN float air_beam_profile(float3 p, float3 P, float3 A)
{
    const float3 v = p - P;
    const float s = dot3(v, A);
    if (s <= 0.0f) return 0.0f;
    const float r2 = g_max(dot3(v, v) - s * s, 0.0f);
    const float u = g_sqrt(r2) / (s * AIR_BEAM_TAN);
    const float e = g_sat(1.0f - u);
    return e * e * (0.35f + 0.65f * e);
}

// One fixed hash step for a dust mote or rain drip in the beam.
FN float3 air_glint(Frame f, float3 p, float storm)
{
    const float3 q = f3(p.x + f.wind * f.time * 0.55f, p.y + f.time * 0.35f, p.z) * 7.0f;
    const uint h = hash3((uint)(int)g_floor(q.x), (uint)(int)g_floor(q.y), (uint)(int)g_floor(q.z));
    const float r = unit(h);
    const float tw = 0.55f + 0.45f * g_sin(f.time * (4.0f + r * 6.0f) + r * 53.0f);
    const float dust = g_smooth(0.90f, 0.985f, r) * tw;
    const float3 qr = f3(p.x + f.wind * f.time * 0.25f, 0.0f, p.z) * 3.2f;
    const uint hr = hash2((uint)(int)g_floor(qr.x), (uint)(int)g_floor(qr.z));
    const float rr = unit(hr);
    const float ph = g_fract(p.y * 0.85f + f.time * 6.5f + rr * 3.0f);
    const float drop = g_smooth(0.42f, 0.50f, ph) * (1.0f - g_smooth(0.50f, 0.58f, ph));
    const float rain = g_smooth(0.84f, 0.96f, rr) * drop;
    return f3(1.0f, 0.80f, 0.46f) * dust * (1.0f - 0.85f * storm)
         + f3(0.82f, 0.90f, 1.00f) * rain * storm;
}

// Fast atan on the whole line, max error about 1e-4 rad.
FN float air_atan(float x)
{
    const float s = x < 0.0f ? -1.0f : 1.0f;
    float a = g_abs(x);
    float base = 0.0f;
    if (a > 1.0f) { a = 1.0f / a; base = 1.5707963f; }
    const float x2 = a * a;
    const float p = a * (0.9998660f + x2 * (-0.3302995f + x2 * (0.1801410f + x2 * (-0.0851330f + x2 * 0.0208351f))));
    return s * (base > 0.0f ? base - p : p);
}

// Analytic point-light halo in fog: integral of 1 / (d_perp^2 + (t - tc)^2) along the ray,
// localised by reach so the warm tail does not wash out the whole picture.
FN float3 air_halo(float3 o, float3 d, float distance, float3 L, float radius, float reach, float3 color, float power)
{
    const float3 v = L - o;
    const float tc = dot3(v, d);
    const float d2 = g_max(dot3(v, v) - tc * tc, 0.0f);
    const float de = g_sqrt(d2 + radius * radius);
    const float a = air_atan((distance - tc) / de);
    const float b = air_atan(tc / de);
    const float integral = g_max(a + b, 0.0f) / de;
    const float loc = 1.0f / (1.0f + d2 / (reach * reach));
    return color * (power * integral * loc);
}

// ---- Palette and sky ----
FN float3 air_sun_color(Frame f)
{
    const float low = g_sat(1.0f - f.sun.y * 0.60f);
    return mix3(f3(1.0f, 0.90f, 0.74f), f3(1.0f, 0.58f, 0.0f), low);
}

FN float3 air_sky_gradient(Frame f, float3 dir)
{
    const float day = g_sat(f.sun.y * 2.8f);
    const float tw = g_sat(1.0f - g_abs(f.sun.y) * 4.2f);
    const float storm = g_sat(f.storm);
    const float3 nightZen = f3(0.0012f, 0.0045f, 0.011f);
    const float3 nightHor = f3(0.004f, 0.015f, 0.025f);
    const float3 dayZen = f3(0.030f, 0.105f, 0.20f);
    const float3 dayHor = f3(0.075f, 0.155f, 0.22f);
    float3 zen = mix3(nightZen, dayZen, day);
    float3 hor = mix3(nightHor, dayHor, day);
    const float sd = g_max(dot3(dir, f.sun), 0.0f);
    const float sd2 = sd * sd, sd4 = sd2 * sd2, sd8 = sd4 * sd4;
    const float low = 1.0f - 0.70f * g_sat(dir.y * 1.8f);
    const float warm = 0.20f * sd2 + 0.80f * sd8;
    hor = mix3(hor, f3(0.55f, 0.28f, 0.03f), tw * low * warm * 0.88f);
    zen = mix3(zen, f3(0.018f, 0.045f, 0.105f), tw * 0.55f);
    float3 c = mix3(hor, zen, g_sqrt(g_sat(dir.y)));
    c = mix3(c, f3(0.004f, 0.007f, 0.010f), storm * 0.72f * g_sat(0.35f + dir.y));
    return c;
}

FN float air_atan2(float y, float x)
{
    if (x > 0.0f) return air_atan(y / x);
    if (x < 0.0f) return air_atan(y / x) + (y >= 0.0f ? PI : -PI);
    return y >= 0.0f ? 0.5f * PI : -0.5f * PI;
}

FN float air_value1(float x, uint salt)
{
    const float ix = g_floor(x), f = x - ix;
    const float u = f * f * (3.0f - 2.0f * f);
    const uint k = (uint)(int)ix * 2654435761u + salt;
    return g_mix(unit(hash1(k)), unit(hash1(k + 1u)), u);
}

// Sun shafts: parallel sheets of light around the sun axis, so they converge on the sun in view.
FN float air_shaft_mask(Frame f, float3 p)
{
    const float3 sun = f.sun;
    const float3 e1 = normal3(cross3(sun, f3(0.0f, 1.0f, 0.0f)));
    const float3 e2 = cross3(e1, sun);
    const float3 u = p - sun * dot3(p, sun);
    const float ang = air_atan2(dot3(u, e2), dot3(u, e1)) * 0.159154943f + 0.5f;
    const float wob = 0.15f * g_sin(ang * 6.2831853f * 1.5f + f.time * 0.05f);
    const float n = air_value1(ang * 6.5f + wob + f.time * 0.015f, 17u);
    return g_smooth(0.40f, 0.70f, n);
}

FN float air_cloud_noise(Frame f, float3 dir)
{
    const float d = g_max(dir.y, 0.0f) + 0.32f;
    const float2 q0 = f2(dir.x / d, dir.z / d) * 2.3f;
    const float2 q = f2(q0.x * 0.88f - q0.y * 0.48f - f.wind * f.time * 0.020f,
                        q0.x * 0.48f + q0.y * 0.88f + f.time * 0.010f);
    const float n = 0.75f * noise2(q) + 0.25f * noise2(q * 2.6f + f2(11.0f, 5.0f));
    const float cover = 0.31f + 0.18f * g_sat(f.storm);
    return g_smooth(cover, cover + 0.25f, n);
}

FN float3 air_ambient(Frame f, float3 dir)
{
    const float day = g_sat(f.sun.y * 2.8f);
    const float tw = g_sat(1.0f - g_abs(f.sun.y) * 4.2f);
    const float storm = g_sat(f.storm);
    const float3 nightHor = f3(0.005f, 0.016f, 0.028f);
    const float3 dayHor = f3(0.070f, 0.150f, 0.225f);
    float3 hor = mix3(nightHor, dayHor, day);
    const float sd = g_max(dot3(dir, f.sun), 0.0f);
    const float sd2 = sd * sd, sd4 = sd2 * sd2, sd8 = sd4 * sd4;
    hor = mix3(hor, f3(0.52f, 0.25f, 0.02f), tw * (0.20f * sd2 + 0.80f * sd8) * 0.14f);
    const float moonUp = g_sat(-f.sun.y * 2.5f);
    const float md = g_max(dot3(dir, f.moon), 0.0f);
    hor += f3(0.012f, 0.020f, 0.028f) * moonUp * (0.25f + md * md * md);
    hor = hor * (1.0f - 0.42f * storm) + f3(0.006f, 0.009f, 0.012f) * storm;
    return hor;
}

FN float3 air_sky_color(Frame f, float3 dir)
{
    const float storm = g_sat(f.storm);
    const float sunY = f.sun.y;
    const float night = g_sat(-sunY * 2.5f);
    float3 c = air_sky_gradient(f, dir);
    if (dir.y < 0.0f) return air_sky_gradient(f, f3(dir.x, 0.02f, dir.z));
    if (night > 0.01f && dir.y > 0.03f && storm < 0.6f) {
        const float3 sp = dir * 180.0f;
        const uint h = hash3((uint)(int)g_floor(sp.x), (uint)(int)g_floor(sp.y), (uint)(int)g_floor(sp.z));
        const float r = unit(h);
        const float star = g_smooth(0.9965f, 0.9995f, r);
        const float tw = 0.65f + 0.35f * g_sin(f.time * (1.3f + r * 3.0f) + r * 44.0f);
        c += f3(0.68f, 0.82f, 0.98f) * (star * tw * night * (1.0f - storm) * 1.8f);
    }
    float cl = 0.0f;
    if (dir.y > 0.01f) {
        cl = air_cloud_noise(f, dir);
        const float day = g_sat(sunY * 2.0f);
        const float tw = g_sat(1.0f - g_abs(sunY) * 4.2f);
        const float sd = g_max(dot3(dir, f.sun), 0.0f);
        const float sd2 = sd * sd, sd4 = sd2 * sd2, sd8 = sd4 * sd4;
        float3 lit = mix3(f3(0.008f, 0.012f, 0.018f), f3(0.24f, 0.29f, 0.33f), day);
        lit = mix3(lit, f3(0.85f, 0.42f, 0.04f), tw * (0.16f * sd2 + 0.84f * sd8) * 0.78f);
        lit = mix3(lit, f3(0.008f, 0.012f, 0.016f), storm * 0.75f);
        const float md = g_max(dot3(dir, f.moon), 0.0f);
        lit += f3(0.020f, 0.030f, 0.042f) * night * (0.25f + md * md * md);
        lit *= 1.0f - 0.38f * cl;
        c = mix3(c, lit, cl * g_smooth(0.015f, 0.12f, dir.y) * (0.78f + 0.22f * storm));
    }
    const float moonUp = g_sat(f.moon.y * 4.0f);
    if (moonUp > 0.0f) {
        const float md = dot3(dir, f.moon);
        const float m = g_sat(md);
        const float m2 = m * m, m4 = m2 * m2, m8 = m4 * m4, m16 = m8 * m8, m32 = m16 * m16;
        const float disk = g_smooth(0.99955f, 0.99980f, md);
        const float glow = m4 * 0.02f + m16 * 0.05f + m32 * 0.12f;
        const float vis = (1.0f - 0.65f * cl) * (1.0f - 0.75f * storm) * (0.30f + 0.70f * night);
        c += f3(0.72f, 0.84f, 1.00f) * ((disk * 3.0f + glow) * moonUp * vis);
    }
    const float sunUp = g_sat(sunY * 6.0f + 0.12f);
    if (sunUp > 0.0f) {
        const float sd = dot3(dir, f.sun);
        const float s = g_sat(sd);
        const float s2 = s * s, s4 = s2 * s2, s8 = s4 * s4, s16 = s8 * s8, s32 = s16 * s16, s64 = s32 * s32;
        const float disk = g_smooth(0.99955f, 0.99982f, sd);
        const float glow = s16 * 0.03f + s32 * 0.06f + s64 * 0.14f;
        const float vis = (1.0f - 0.72f * cl) * (1.0f - 0.80f * storm);
        c += air_sun_color(f) * ((disk * 5.0f + glow) * sunUp * vis);
    }
    return c;
}

// ---- Scene intersection helpers ----
FN float air_ellipsoid_hit(float3 o, float3 d, float3 c, float3 r, float maxT)
{
    const float3 pc = (o - c) / r, dc = d / r;
    const float a = dot3(dc, dc), b = dot3(pc, dc), cc = dot3(pc, pc) - 1.0f;
    const float disc = b * b - a * cc;
    if (disc < 0.0f) return maxT;
    const float t = (-b - g_sqrt(disc)) / a;
    return t > 0.001f && t < maxT ? t : maxT;
}

FN float air_cyl_hit(float3 o, float3 d, float cx, float cz, float radius, float y0, float y1, float maxT)
{
    const float ox = o.x - cx, oz = o.z - cz;
    const float a = d.x * d.x + d.z * d.z;
    if (a < 1e-8f) return maxT;
    const float b = ox * d.x + oz * d.z;
    const float c = ox * ox + oz * oz - radius * radius;
    const float disc = b * b - a * c;
    if (disc < 0.0f) return maxT;
    const float t = (-b - g_sqrt(disc)) / a;
    if (t <= 0.0f || t >= maxT) return maxT;
    const float y = o.y + d.y * t;
    return y >= y0 && y <= y1 ? t : maxT;
}

FN float air_sphere_hit(float3 o, float3 d, float3 c, float radius, float maxT)
{
    const float3 v = o - c;
    const float b = dot3(v, d);
    const float cc = dot3(v, v) - radius * radius;
    const float disc = b * b - cc;
    if (disc < 0.0f) return maxT;
    const float t = -b - g_sqrt(disc);
    return t > 0.0f && t < maxT ? t : maxT;
}

FN float air_disc_hit(float3 o, float3 d, float cx, float cz, float y, float radius, float maxT)
{
    if (g_abs(d.y) < 1e-5f) return maxT;
    const float t = (y - o.y) / d.y;
    if (t <= 0.0f || t >= maxT) return maxT;
    const float dx = o.x + d.x * t - cx, dz = o.z + d.z * t - cz;
    return dx * dx + dz * dz <= radius * radius ? t : maxT;
}

FN float air_cone_hit(float3 o, float3 d, float cx, float cz, float ybase, float ytop, float rb, float maxT)
{
    const float k = rb / (ytop - ybase), k2 = k * k;
    const float ox = o.x - cx, oz = o.z - cz, oy = o.y - ytop;
    const float a = d.x * d.x + d.z * d.z - k2 * d.y * d.y;
    const float b = 2.0f * (ox * d.x + oz * d.z - k2 * oy * d.y);
    const float c = ox * ox + oz * oz - k2 * oy * oy;
    if (g_abs(a) < 1e-7f) {
        if (g_abs(b) < 1e-7f) return maxT;
        const float t = -c / b;
        const float y = o.y + d.y * t;
        return t > 0.0f && t < maxT && y >= ybase && y <= ytop ? t : maxT;
    }
    const float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return maxT;
    const float sq = g_sqrt(disc);
    const float t1 = (-b - sq) / (2.0f * a), t2 = (-b + sq) / (2.0f * a);
    const float ta = g_min(t1, t2), tb = g_max(t1, t2);
    float y = o.y + d.y * ta;
    if (ta > 0.0f && ta < maxT && y >= ybase && y <= ytop) return ta;
    y = o.y + d.y * tb;
    if (tb > 0.0f && tb < maxT && y >= ybase && y <= ytop) return tb;
    return maxT;
}

// ---- Surface shading ----
FN float3 air_light_surface(Frame f, float3 p, float3 n, float3 albedo)
{
    const float day = g_sat(f.sun.y * 2.8f);
    const float storm = g_sat(f.storm);
    const float open = 1.0f - 0.72f * storm;
    const float sunUp = g_sat(f.sun.y * 5.0f + 0.08f) * open;
    const float moonUp = g_sat(f.moon.y * 3.0f) * (1.0f - 0.5f * storm);
    const float3 amb = mix3(f3(0.010f, 0.024f, 0.034f), f3(0.12f, 0.19f, 0.24f), day) * (1.0f - 0.35f * storm);
    const float dSun = g_max(dot3(n, f.sun), 0.0f);
    const float dMoon = g_max(dot3(n, f.moon), 0.0f);
    float sunGate = 1.0f;
    if (f.sun.y > -0.02f) sunGate = 0.48f + 0.52f * air_shaft_mask(f, p);
    float3 l = amb + air_sun_color(f) * (sunUp * dSun * 1.7f * sunGate) + f3(0.50f, 0.66f, 0.86f) * (moonUp * dMoon * 0.45f);
    float3 c = albedo * l;
    for (int i = 0; i < 4; i++) {
        const float3 lp = air_lantern(i);
        const float3 v = lp - p;
        const float d2 = dot3(v, v);
        const float nl = g_max(dot3(n, v), 0.0f) * g_rsqrt(g_max(d2, 1e-4f));
        const float att = 1.0f / (1.0f + d2 * (1.0f / 49.0f));
        c += albedo * f3(1.0f, 0.42f, 0.13f) * (nl * att * 8.5f);
    }
    if (f.beam >= 0.0f) {
        const float3 lp = air_lamp();
        const float3 v = lp - p;
        const float d2 = dot3(v, v);
        const float nl = g_max(dot3(n, v), 0.0f) * g_rsqrt(g_max(d2, 1e-4f));
        const float att = 1.0f / (1.0f + d2 * (1.0f / 16.0f));
        c += albedo * f3(1.0f, 0.66f, 0.30f) * (nl * att * 4.5f);
    }
    return c;
}

FN float3 air_terrain_albedo(Frame f, float3 p, float3 n, int hill)
{
    const float day = g_sat(f.sun.y * 2.8f);
    const float storm = g_sat(f.storm);
    float3 grass = mix3(f3(0.006f, 0.022f, 0.016f), f3(0.035f, 0.14f, 0.055f), day);
    const float3 rock = mix3(f3(0.010f, 0.016f, 0.020f), f3(0.13f, 0.13f, 0.115f), day);
    const float3 sand = mix3(f3(0.028f, 0.024f, 0.016f), f3(0.36f, 0.25f, 0.13f), day);
    grass = mix3(grass, grass * f3(0.55f, 0.65f, 0.70f), storm);
    float3 c = mix3(rock, grass, g_smooth(0.50f, 0.82f, n.y));
    c = mix3(c, sand, g_smooth(1.15f, 0.35f, p.y) * g_smooth(0.35f, 0.65f, n.y));
    const float pathX = g_abs(p.x + 1.8f * g_sin(p.z * 0.09f));
    const float path = g_smooth(3.6f, 1.4f, pathX) * g_smooth(8.0f, 16.0f, p.z) * g_smooth(0.55f, 0.75f, n.y);
    c = mix3(c, mix3(f3(0.028f, 0.022f, 0.014f), f3(0.30f, 0.21f, 0.11f), day), path * 0.75f);
    if (hill == 0) c = mix3(c, rock, 0.35f * g_smooth(4.0f, 7.0f, p.y));
    const float patch = 0.80f + 0.24f * g_sin(p.x * 0.63f + g_sin(p.z * 0.47f) * 1.7f)
                             + 0.13f * g_sin(p.z * 1.31f - p.x * 0.87f)
                             + 0.08f * g_sin(p.x * 2.2f + p.z * 1.9f);
    return c * patch;
}

FN float3 air_sea_color(Frame f, float3 dir, float t)
{
    const float3 p = f.eye + dir * t;
    const float day = g_sat(f.sun.y * 2.8f);
    const float storm = g_sat(f.storm);
    const float amp = 0.08f + 0.14f * storm;
    const float wx = p.x * 0.55f + f.time * 1.1f;
    const float wz = p.z * 0.42f - f.time * 0.85f;
    const float3 n = normal3(f3(amp * g_sin(wx) + 0.5f * amp * g_sin(wz * 2.3f + p.x * 0.25f),
                               1.0f,
                               amp * g_sin(wz) + 0.5f * amp * g_sin(wx * 1.9f + p.z * 0.30f)));
    const float3 deep = mix3(f3(0.0015f, 0.007f, 0.013f), f3(0.012f, 0.065f, 0.10f), day);
    float3 r = reflect3(dir, n);
    r = normal3(f3(r.x, g_max(r.y, 0.02f), r.z));
    const float3 skyR = air_sky_gradient(f, r);
    const float cosv = g_sat(-dot3(dir, n));
    const float om = 1.0f - cosv, om2 = om * om;
    const float fres = 0.05f + 0.95f * om2 * om2 * om;
    float3 c = mix3(deep, skyR, g_sat(0.22f + 0.55f * fres));
    const float nz = noise2(f2(p.x * 0.75f - f.wind * f.time * 0.55f, p.z * 0.55f + f.time * 0.35f));
    const float sm = g_sat(dot3(r, f.moon));
    const float sm2 = sm * sm, sm8 = sm2 * sm2 * sm2 * sm2, sm64 = sm8 * sm8 * sm8 * sm8;
    const float ss = g_sat(dot3(r, f.sun));
    const float ss2 = ss * ss, ss8 = ss2 * ss2 * ss2 * ss2, ss64 = ss8 * ss8 * ss8 * ss8;
    const float glint = 0.55f + 0.9f * g_smooth(0.62f, 0.86f, nz);
    const float sunUp = g_sat(f.sun.y * 5.0f + 0.08f) * (1.0f - 0.75f * storm);
    const float moonUp = g_sat(f.moon.y * 3.0f) * (1.0f - 0.6f * storm);
    c += f3(0.62f, 0.78f, 0.95f) * (sm64 * moonUp * glint * 2.2f);
    c += air_sun_color(f) * (ss64 * sunUp * glint * 3.0f);
    c += f3(0.11f, 0.15f, 0.17f) * (storm * g_smooth(0.66f, 0.86f, nz) * (0.4f + 0.6f * day));
    c *= 0.88f + 0.16f * g_sin(p.x * 0.9f + p.z * 1.4f + f.time * 1.7f)
                   * g_sin(p.z * 0.7f - p.x * 0.5f - f.time * 1.1f);
    return c;
}

FN float3 air_structure(Frame f, float3 p, float3 n, int part)
{
    const float day = g_sat(f.sun.y * 2.8f);
    const float storm = g_sat(f.storm);
    if (part == 4) {
        if (f.beam >= 0.0f) return f3(3.6f, 1.60f, 0.42f) * (1.0f - 0.15f * storm);
        return air_light_surface(f, p, n, f3(0.020f, 0.035f, 0.045f));
    }
    if (part == 1) {
        const int band = (int)g_floor((p.y - 7.0f) * 0.34f);
        const float white = (band & 1) == 0 ? 1.0f : 0.0f;
        const float3 cream = mix3(f3(0.10f, 0.095f, 0.080f), f3(0.58f, 0.50f, 0.40f), day);
        const float3 paint = mix3(f3(0.055f, 0.010f, 0.009f), f3(0.42f, 0.030f, 0.024f), day);
        float3 c = air_light_surface(f, p, n, mix3(paint, cream, white));
        if (f.beam >= 0.0f) {
            const float wx = g_abs(p.x - 0.35f), wy = g_abs(p.y - 15.8f);
            const float win = g_smooth(0.48f, 0.34f, wx) * g_smooth(0.62f, 0.46f, wy) * g_smooth(2.30f, 2.55f, p.z);
            c = mix3(c, f3(2.6f, 1.15f, 0.32f), win);
        }
        return c;
    }
    if (part == 2) return air_light_surface(f, p, n, f3(0.035f, 0.040f, 0.045f));
    if (part == 3) return air_light_surface(f, p, n, f3(0.020f, 0.024f, 0.028f));
    return air_light_surface(f, p, n, f3(0.070f, 0.020f, 0.016f));
}

// Stylised storm rain, screen space: sparse slanted dashes from hashed grid cells.
FN float air_rain_screen(Frame f, float x, float y)
{
    const float storm = g_sat(f.storm);
    if (storm < 0.02f) return 0.0f;
    float v = 0.0f;
    const float side = dot3(f.right, f3(1.0f, 0.0f, 0.0f)) >= 0.0f ? 1.0f : -1.0f;
    const float slant = side * (0.42f + 0.024f * f.wind);
    for (int k = 0; k < 2; k++) {
        const float sc = 1.0f + 0.55f * (float)k;
        const float s = x + y * slant + f.time * (45.0f + 22.0f * (float)k);
        const float t = y - f.time * (420.0f + 160.0f * (float)k);
        const float u = s / (3.6f * sc), w = t / (26.0f * sc);
        const float cu = g_floor(u), cw = g_floor(w);
        const uint h = hash2((uint)(int)cu + (uint)(k * 89), (uint)(int)cw + f.seed * 3u);
        const float r = unit(h);
        const float column = g_smooth(0.80f, 0.96f, r);
        const float line = 1.0f - g_smooth(0.08f, 0.22f, g_abs(g_fract(u) - 0.5f));
        const float fy = g_fract(w);
        const float seg = g_smooth(0.02f, 0.16f, fy) * (1.0f - g_smooth(0.62f, 0.94f, fy));
        v += column * line * seg / sc;
    }
    return v * storm * 0.055f;
}

// ---- Air light: returns rgb in-scatter and w transmittance ----
FN float4 air_light(Frame f, float3 from, float3 dir, float distance, float dither)
{
    if (!(distance > 0.0f)) return f4(0.0f, 0.0f, 0.0f, 1.0f);
    const float storm = g_sat(f.storm);
    const float dth = g_sat(dither);
    const float tb = g_min(distance * 0.30f, 40.0f);
    const float3 pb = from + dir * tb;
    const float bankN = noise2(f2((pb.x - f.wind * f.time * 0.45f) * 0.020f, (pb.z + f.time * 0.35f) * 0.020f));
    const float bank = 0.62f + 0.76f * bankN;
    const float yy = g_max(from.y, 0.0f);
    const float baseS = g_exp(-yy / AIR_SEA_H), baseH = g_exp(-yy / AIR_HAZE_H);
    const float od = air_fog_od_bases(f, baseS, baseH, dir, distance) * bank;
    const float T = g_exp(-od);
    const float scat = 1.0f - T;
    float3 light = air_ambient(f, dir) * (scat * 0.85f);

    // Cloud-gated sun shafts: two fixed samples, part of the noise cap.
    if (f.sun.y > -0.02f) {
        const float sunUp = g_sat(f.sun.y * 5.0f + 0.12f);
        if (sunUp > 0.0f) {
            const float t1 = g_min(distance * 0.25f, 70.0f);
            const float t2 = g_min(distance * 0.65f, 160.0f);
            const float g1 = air_shaft_mask(f, from + dir * t1);
            const float g2 = air_shaft_mask(f, from + dir * t2);
            const float gap = 0.4f * g1 + 0.6f * g2;
            const float open = 1.0f - 0.85f * storm;
            const float sunny = g_sat(f.sun.y * 12.0f + 0.1f);
            const float cs = g_sat(dot3(dir, f.sun) * 0.5f + 0.5f);
            const float c2 = cs * cs, c4 = c2 * c2, c8 = c4 * c4;
            const float phase = 0.30f + 0.90f * c4 + 0.60f * c8;
            const float shaf = gap * gap;
            light += air_sun_color(f) * (scat * open * sunny * phase * (0.04f + 0.96f * shaf) * 0.40f);
        }
    }
    // Moon glow in the fog (no extra noise step).
    const float moonUp = g_sat(f.moon.y * 2.5f) * (1.0f - 0.9f * storm);
    if (moonUp > 0.0f) {
        const float cm = g_sat(dot3(dir, f.moon) * 0.5f + 0.5f);
        const float cm2 = cm * cm, cm4 = cm2 * cm2;
        light += f3(0.55f, 0.72f, 0.92f) * (scat * moonUp * (0.10f + 0.45f * cm4) * 0.12f);
    }

    // Beam cone: closed-form crossing, two Gauss profile samples, four glint steps.
    if (f.beam >= 0.0f) {
        const float3 P = air_lamp();
        const float3 A = air_beam_axis(f.beam);
        const float2 seg = air_cone(from, dir, P, A, AIR_BEAM_COS2, AIR_BEAM_SPAN, distance);
        if (seg.y > seg.x) {
            const float tm = 0.5f * (seg.x + seg.y);
            const float3 pm = from + dir * tm;
            const float Tcam = g_exp(-air_fog_od_bases(f, baseS, baseH, dir, tm) * bank);
            const float s = g_max(dot3(pm - P, A), 1e-3f);
            const float ymid = 0.5f * (P.y + pm.y);
            const float mist = 0.0040f * (0.4f + f.fog + 0.6f * storm);
            const float sg = air_fog_ext(f, ymid) * 1.6f + mist * g_exp(-g_max(ymid, 0.0f) / 55.0f);
            const float Tlp = g_exp(-s * sg * 0.85f);
            const float fall = 1.0f / (1.0f + s * s * (1.0f / 12000.0f));
            const float phase = 0.55f + 0.45f * g_sat(-dot3(dir, A));
            const float3 col = f3(1.0f, 0.64f, 0.26f);
            const float wisp = 0.72f + 0.56f * noise2(f2((pm.x - f.wind * f.time * 0.45f) * 0.055f,
                                                          (pm.z + f.time * 0.30f) * 0.055f));
            const float3 glow = col * (sg * Tlp * Tcam * fall * phase * wisp);
            float prof = 0.0f;
            float3 glints = f3(0.0f, 0.0f, 0.0f);
            for (int i = 0; i < 4; i++) {
                const float u = ((float)i + 0.5f + (dth - 0.5f) * 0.7f) * 0.25f;
                const float3 pg = from + dir * (seg.x + (seg.y - seg.x) * u);
                const float pr = air_beam_profile(pg, P, A);
                prof += pr;
                glints += air_glint(f, pg, storm) * pr;
            }
            float3 beamL = glow * (prof * (seg.y - seg.x) * 0.25f * 20.0f);
            beamL += col * (glints * (sg * Tlp * Tcam * fall * (seg.y - seg.x) * 1.0f));
            const float bl = luma(beamL);
            if (bl > 2.1f) beamL = beamL * (2.1f / bl);
            light += beamL;
        }
    }

    // Warm halos round the four path lanterns, and the lamp when the beam is lit.
    for (int i = 0; i < 4; i++) {
        const float3 L = air_lantern(i);
        const float sig = air_fog_ext(f, L.y);
        light += air_halo(from, dir, distance, L, 0.12f, 4.2f, f3(1.0f, 0.44f, 0.14f), sig * 1.35f);
    }
    if (f.beam >= 0.0f) {
        const float3 L = air_lamp();
        const float sig = air_fog_ext(f, L.y);
        light += air_halo(from, dir, distance, L, 0.60f, 16.0f, f3(1.0f, 0.68f, 0.32f), sig * 5.0f);
    }
    return f4(light.x, light.y, light.z, T);
}

// ---- The look: Island's headland, lighthouse, path lanterns, sea, sky ----
FN float3 look(Frame f, float x, float y)
{
    const float3 dir = view_ray(f, x, y);
    const float dither = unit(hash2((uint)x + f.seed * 13u, (uint)y + f.seed * 29u));
    float tHit = 600.0f;
    int kind = 0, id = 0, hill = 0;
    if (dir.y < -1e-4f) {
        const float t = -f.eye.y / dir.y;
        if (t > 0.05f && t < tHit) { tHit = t; kind = 2; }
    }
    for (int i = 0; i < 4; i++) {
        const float t = air_ellipsoid_hit(f.eye, dir, air_hill_c(i), air_hill_r(i), tHit);
        if (t < tHit) { tHit = t; kind = 1; hill = i; }
    }
    float t;
    t = air_cyl_hit(f.eye, dir, 0.0f, 0.0f, 2.7f, 7.0f, 21.2f, tHit);
    if (t < tHit) { tHit = t; kind = 3; id = 1; }
    t = air_cyl_hit(f.eye, dir, 0.0f, 0.0f, 3.7f, 21.2f, 21.8f, tHit);
    if (t < tHit) { tHit = t; kind = 3; id = 2; }
    t = air_disc_hit(f.eye, dir, 0.0f, 0.0f, 21.2f, 3.7f, tHit);
    if (t < tHit) { tHit = t; kind = 3; id = 3; }
    t = air_cyl_hit(f.eye, dir, 0.0f, 0.0f, 2.0f, 21.8f, 24.6f, tHit);
    if (t < tHit) { tHit = t; kind = 3; id = 4; }
    t = air_cone_hit(f.eye, dir, 0.0f, 0.0f, 24.6f, 28.0f, 3.0f, tHit);
    if (t < tHit) { tHit = t; kind = 3; id = 5; }
    for (int i = 0; i < 4; i++) {
        const float3 lp = air_lantern(i);
        const float gy = air_ground(lp.x, lp.z);
        t = air_cyl_hit(f.eye, dir, lp.x, lp.z, 0.065f, gy, lp.y - 0.1f, tHit);
        if (t < tHit) { tHit = t; kind = 4; id = i; }
        t = air_sphere_hit(f.eye, dir, lp, 0.17f, tHit);
        if (t < tHit) { tHit = t; kind = 5; id = i; }
    }
    float3 col;
    if (kind == 0) {
        col = air_sky_color(f, dir);
    } else {
        const float3 p = f.eye + dir * tHit;
        if (kind == 2) col = air_sea_color(f, dir, tHit);
        else if (kind == 1) {
            const float3 c = air_hill_c(hill), r = air_hill_r(hill);
            const float3 n = normal3((p - c) / (r * r));
            col = air_light_surface(f, p, n, air_terrain_albedo(f, p, n, hill));
        } else if (kind == 3) {
            float3 n;
            if (id == 1 || id == 2 || id == 4) n = normal3(f3(p.x, 0.0f, p.z));
            else if (id == 3) n = f3(0.0f, -1.0f, 0.0f);
            else {
                const float k = 3.0f / 3.4f;
                n = normal3(f3(p.x, k * k * (28.0f - p.y), p.z));
            }
            col = air_structure(f, p, n, id);
        } else if (kind == 4) {
            const float3 lp = air_lantern(id);
            const float3 n = normal3(f3(p.x - lp.x, 0.0f, p.z - lp.z));
            col = air_light_surface(f, p, n, f3(0.030f, 0.026f, 0.024f));
        } else {
            col = f3(3.6f, 1.50f, 0.42f);
        }
    }
    const float4 air = air_light(f, f.eye, dir, tHit, dither);
    col = col * air.w + air.xyz;
    if (f.storm > 0.02f) {
        col += f3(0.42f, 0.55f, 0.70f) * air_rain_screen(f, x, y);
    }
    return col;
}
