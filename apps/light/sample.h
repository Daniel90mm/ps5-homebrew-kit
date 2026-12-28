// The first picture: a dusk sky over a moving sea. A sample that shows the engine, not one of the game's looks.
// Cost: see "bash apps/light/check_chip.sh apps/light/sample.h sample".
#pragma once
#include "gpuc.h"

FN float3 sample_sky(Frame f, float3 d)
{
    const float up = g_max(d.y, 0.0f), toward = g_max(dot3(d, f.sun), 0.0f);
    float3 c = mix3(f3(0.30f, 0.16f, 0.09f), f3(0.016f, 0.05f, 0.075f), 1.0f - g_exp(-up * 5.0f));
    c += f3(0.9f, 0.36f, 0.12f) * (0.5f * g_pow(toward, 12.0f) * g_exp(-up * 6.0f));
    c += f3(6.0f, 3.2f, 1.4f) * g_smooth(0.9994f, 0.9997f, toward);
    const float2 p = f2(d.x, d.z) * (1.0f / (up + 0.12f)) + f2(f.time * 0.01f, 0.0f);
    const float cloud = noise2(p * 1.3f) * 0.55f + noise2(p * 2.9f) * 0.3f + noise2(p * 6.1f) * 0.15f;
    return mix3(c, c * 0.45f + f3(0.10f, 0.045f, 0.035f) * (0.3f + toward), g_smooth(0.5f, 0.75f, cloud) * g_smooth(0.0f, 0.12f, up));
}

FN float3 sample(Frame f, float x, float y)
{
    float3 d = view_ray(f, x, y);
    if (d.y > -0.0005f) return sample_sky(f, d);
    const float far = f.eye.y / -d.y;
    const float2 p = f2(f.eye.x + d.x * far, f.eye.z + d.z * far);
    float2 slope = f2(0.0f, 0.0f);
    float size = 0.09f, wide = 0.22f, turn = 0.3f;
    for (int i = 0; i < 7; i++) {               // seven trains of waves, each shorter and flatter; far away the short ones fade
        const float2 along = f2(g_cos(turn), g_sin(turn));
        const float phase = dot2(p, along) * wide + f.time * g_sqrt(9.8f * wide) + (float)i * 1.7f;
        slope += along * (g_cos(phase) * size * g_exp(-far * wide * 0.004f));
        wide *= 1.72f; turn += 1.1f; size *= 0.88f;
    }
    const float3 n = normal3(f3(-slope.x, 1.0f, -slope.y));
    const float facing = g_max(-dot3(d, n), 0.0f), away = 1.0f - facing;
    float3 r = reflect3(d, n);
    r.y = g_abs(r.y);
    const float mirror = 0.02f + 0.98f * away * away * away * away * away;
    const float3 deep = f3(0.004f, 0.022f, 0.028f) + f3(0.01f, 0.05f, 0.045f) * g_max(slope.x + slope.y, 0.0f);
    const float3 c = mix3(deep, sample_sky(f, r), mirror);
    d.y = 0.0f;
    return mix3(c, sample_sky(f, normal3(d)), 1.0f - g_exp(-far * 0.0012f));
}
