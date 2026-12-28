// The same play on every platform, so that their pictures can be compared: what the player holds at each frame.
#pragma once
#include <stdint.h>
#include <stdio.h>

struct Held { uint32_t buttons; uint8_t leftX, leftY, rightX; };

// glass: also click the touchpad, which opens the Glass Box.
static Held heldAt(long frame, bool glass)
{
    static uint32_t dice = 88172645u;
    static Held held = {0, 128, 128, 128};
    static long until = 0;
    if (frame < 20) return {frame == 10 ? 0x4000u : 0, 128, 128, 128};   // New island
    held.buttons = 0;
    if (frame >= until) {
        dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
        until = frame + 4 + dice % 40;
        static const uint8_t push[4] = {0, 128, 128, 255};
        held.leftX = push[dice >> 8 & 3], held.leftY = push[dice >> 10 & 3], held.rightX = push[dice >> 12 & 3];
        static const uint32_t once[16] = {0x4000, 0x4000, 0x4000, 0x4000, 0x4000, 0x2000, 0x2000, 0x2000, 0x40, 0x40, 0x4, 0x8000, 0x400, 0x100, 0x1000, 0x8};
        held.buttons = once[dice >> 16 & 15];
        if (glass && (dice >> 20 & 7) == 0) held.buttons = 0x100000;
    }
    if (dice >> 24 & 1) held.buttons |= 0x200;                             // runs
    return held;
}

static uint64_t hash = 1469598103934665603u;
static void addPicture(const uint32_t *at, int step, int down)            // step: how many dots a dot of the game takes
{
    for (int y = 0; y < 270; y++)
        for (int x = 0; x < 480; x++) hash = (hash ^ (at[y * step * down + x * step] & 0xFFFFFF)) * 1099511628211u;
}
