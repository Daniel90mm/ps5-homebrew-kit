// The passes of light.elf. LOOK_FILE and LOOK name the look that is shown (build.sh).
#include "kernel.h"
#include LOOK_FILE

// Shows that numbers reach the chip as the laptop thinks: groups, threads, the pass and its frame. Buffer 0: 64 x 64 words.
KERNEL(probe) { BUFFER(uint, 0)[Y * 64 + X] = (X | Y << 8 | pass->frame.seed << 16) ^ g_bits(pass->frame.forward.z); }

// Buffer 0: the picture in linear light.
KERNEL(scene)
{
    const Frame f = pass->frame;
    const float3 c = LOOK(f, (float)X + 0.5f, (float)Y + 0.5f);
    BUFFER(float4, 0)[Y * f.width + X] = f4(c.x, c.y, c.z, 1.0f);
}

// Buffer 0 to the TV's buffer 1: the curve of preview.h, 8 bits a colour, red lowest, in the TV's own order.
KERNEL(show)
{
    const float4 from = BUFFER(float4, 0)[Y * pass->frame.width + X];
    float3 c = max3(from.xyz * pass->frame.exposure, 0.0f);
    c = c * (c * 2.51f + 0.03f) / (c * (c * 2.43f + 0.59f) + 0.14f);
    const uint noise = hash3(X, Y, pass->frame.number);                 // under one step of 8 bits: no bands in the sky
    const float shift = unit(noise);
    const uint r = (uint)(g_pow(g_min(c.x, 1.0f), 1 / 2.2f) * 254.99f + shift);
    const uint g = (uint)(g_pow(g_min(c.y, 1.0f), 1 / 2.2f) * 254.99f + shift);
    const uint b = (uint)(g_pow(g_min(c.z, 1.0f), 1 / 2.2f) * 254.99f + shift);
    BUFFER(uint, 1)[tv_place(X, Y)] = r | g << 8 | b << 16 | 0xff000000u;
}
