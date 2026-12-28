// Laptop only: calls a look for every pixel and writes a PPM picture. float3 look(Frame f, float x, float y), linear light.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include "gpuc.h"

static Frame frame_at(uint width, uint height, float day, float3 eye, float3 target)
{
    Frame f = {0};
    f.width = width; f.height = height; f.day = day; f.beam = -1.0f; f.wind = 5.0f; f.exposure = 1.0f; f.seed = 1;
    const float a = (day - 0.25f) * 2.0f * PI;
    f.sun = normal3(f3(cosf(a), sinf(a), -0.35f));
    f.moon = normal3(f3(-cosf(a), -sinf(a), -0.25f));
    const float3 ahead = normal3(target - eye);
    f.eye = eye; f.right = normal3(cross3(ahead, f3(0, 1, 0))); f.up = cross3(f.right, ahead); f.forward = ahead * 1.8f;
    return f;
}

static double preview(const char *file, Frame f, float3 (*look)(Frame, float, float))  // returns the mean brightness, 0 to 1
{
    FILE *out = fopen(file, "wb");
    if (!out) { perror(file); exit(1); }
    fprintf(out, "P6\n%u %u\n255\n", f.width, f.height);
    double sum = 0;
    for (uint y = 0; y < f.height; y++) for (uint x = 0; x < f.width; x++) {
        float3 c = look(f, (float)x + 0.5f, (float)y + 0.5f) * f.exposure;
        if (!(isfinite(c.x) && isfinite(c.y) && isfinite(c.z))) { fprintf(stderr, "%s: not a number at %u, %u\n", file, x, y); exit(1); }
        c = max3(c, 0.0f);
        c = c * (c * 2.51f + 0.03f) / (c * (c * 2.43f + 0.59f) + 0.14f);
        const float v[3] = {c.x, c.y, c.z};
        for (int i = 0; i < 3; i++) { const float s = powf(fminf(v[i], 1.0f), 1 / 2.2f); sum += s; fputc((int)(s * 255 + 0.5f), out); }
    }
    if (fclose(out)) { perror(file); exit(1); }
    return sum / (3.0 * f.width * f.height);
}
