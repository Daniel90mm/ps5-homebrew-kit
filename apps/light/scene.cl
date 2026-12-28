// The six passes of the island in light: scene.h says what each does. Buffers: 0 struct Island, 1 struct Between, 2 the game's
// own drawing (UI_X x UI_Y), 3 the TV's picture. Groups: near for NEAR_X x NEAR_Y, finish for the TV, the rest for the frame.
#include "kernel.h"
#include "scene_tables.h"
#define PIXEL(l, b, at) \
    const uint wide = pass->frame.width; \
    if (X >= wide || Y >= pass->frame.height) return; \
    const Land l = land_of(BUFFER(const Island, 0)); GLOBAL Between *restrict b = BUFFER(Between, 1); const uint at = Y * wide + X; \
    const float x = (float)X + 0.5f, y = (float)Y + 0.5f

FN Hit hit_of(uint2 v) { Hit h; h.t = g_float(v.x); h.what = v.y & 4095u; return h; }

KERNEL(near) { if (X < NEAR_X && Y < NEAR_Y) BUFFER(Between, 1)->near_[Y * NEAR_X + X] = scene_near(land_of(BUFFER(const Island, 0)), X, Y); }
KERNEL(find) { PIXEL(l, b, at); b->found[at] = scene_find(l, x, y, b->near_[Y / NEAR_SIZE * NEAR_X + X / NEAR_SIZE]); }
KERNEL(light)
{
    PIXEL(l, b, at);
    const uint2 v = b->found[at]; float wet;
    b->light[at] = pack_light(max3(scene_light(l, x, y, hit_of(v), &wet), 0.0f));
    if (wet > 0.0f) b->found[at].y = v.y | (uint)(g_sat(wet) * 255.0f) << 24;
}
KERNEL(mirror)
{
    PIXEL(l, b, at);
    const uint2 v = b->found[at]; const Hit h = hit_of(v); const uint wet = v.y >> 24;
    if (h.what == THE_SEA || wet > 4u) b->light[at] = pack_light(max3(scene_mirror(l, x, y, h, (float)wet * (1.0f / 255.0f), unpack_light(b->light[at])), 0.0f));
}
KERNEL(air) { PIXEL(l, b, at); b->light[at] = pack_light(max3(scene_air(l, x, y, hit_of(b->found[at]), unpack_light(b->light[at])), 0.0f)); }
KERNEL(finish) { if (X < TV_X && Y < TV_Y) BUFFER(uint, 3)[tv_place(X, Y)] = scene_finish(&BUFFER(const Island, 0)->scene, BUFFER(const Between, 1)->light, BUFFER(const uint, 2), X, Y); }
