// The houses and the lighthouse of houses.h, put where the game has them: a house's tiles are 8 x 6 m around the middle with its
// door on the front (+z) at x = -1; the tower's are the same with its door at x = 1. Included by scene.h.
#pragma once
#define HOUSES_PARTS_ONLY
#include "houses.h"

#define HOUSE_SIZE 0.92f     // so that they fit in their tiles
#define TOWER_SIZE 1.1f      // only upwards: at its foot there is no room to be wider
#define TOWER_DOWN 0.95f     // of houses.h's metres under the ground: its steps would be where people walk
#define TOWER_LAMP ((14.62f - TOWER_DOWN) * TOWER_SIZE)   // height of the lamp over the ground
#define TOWER_TURN 0.24f     // its door looks at the door tile

// From the tile's space to the house's own. Three are seen in a mirror, else they would stand outside their tiles.
FN float house_side(uint who) { return who >= 2u ? -1.0f : 1.0f; }
FN float3 house_shift(uint who)                      // where the house's own middle is, so that the back is at z = -3
{
    return who == 0u ? f3(-0.82f, 0, -0.49f) : who == 1u ? f3(-0.68f, 0, -0.18f) : who == 2u ? f3(0.43f, 0, -0.40f) : who == 4u ? f3(-0.13f, 0, -0.60f) : f3(-0.91f, 0, -0.10f);
}
FN float3 house_own(float3 p, uint who) { p = (p - house_shift(who)) * (1.0f / HOUSE_SIZE); p.x *= house_side(who); return p; }
// who: 0 Mira, 1 Otto, 2 Bea, 3 Sten, 4 Pip, 5 the house that was not there. door: 0 shut to 1 open.
FN float house_distance(float3 p, uint who, float door)
{
    const float3 q = house_own(p, who); const float open = door * 1.2f;
    const float d = who == 0u ? house_mira_distance(q, open) : who == 1u ? house_otto_distance(q, open) : who == 2u ? house_bea_distance(q, open)
                  : who == 4u ? house_pip_distance(q, open) : house_sten_distance(q, open);
    return g_min(d, sd_box(q - f3(0, -0.45f, 0), f3(2.2f, 0.5f, 2.0f))) * HOUSE_SIZE;   // a footing, for ground that is not level
}
FN Surface house_surface(float3 p, float3 n, float3 dir, uint who, float light, float door, float storm, float time)
{
    const float3 q = house_own(p, who); const float open = door * 1.2f, m = house_side(who);
    n.x *= m; dir.x *= m;
    Surface s = who == 0u ? house_mira_surface(q, n, open, light, storm, time, dir) : who == 1u ? house_otto_surface(q, n, open, light, storm, time, dir)
              : who == 2u ? house_bea_surface(q, n, open, light, storm, time, dir) : who == 4u ? house_pip_surface(q, n, open, light, storm, time, dir)
              : house_sten_surface(q, n, open, light, storm, time, dir);
    if (who == 5u) s.color = s.color * f3(0.22f, 0.25f, 0.26f);
    s.glow *= 0.42f; s.wet = 0.0f; return s;         // the mirrors of the scene are only for what lies flat
}

FN float tower_distance(float3 p) { return lighthouse_distance(f3(p.x, p.y / TOWER_SIZE + TOWER_DOWN, p.z), 0.0f); }
FN Surface tower_surface(float3 p, float3 n, float3 dir, uint lit, float storm, float time, float beam)
{
    Surface s = lighthouse_surface(f3(p.x, p.y / TOWER_SIZE + TOWER_DOWN, p.z), n, 0.0f, lit ? 1.0f : 0.0f, storm, time, dir, lit ? beam : -1.0f);
    s.wet = 0.0f; return s;
}
#undef Y0                                            // names that the scene and the game use too
#undef C_WARM
#undef C_ORANGE
#undef C_CORAL
#undef C_RED_DARK
#undef C_TEAL
#undef C_BLUE
#undef C_BLUE_DARK
#undef C_DEEP
#undef C_DEEP2
#undef C_CREAM
#undef C_PLASTER
#undef C_SAND
#undef C_SAND2
#undef C_WOOD
#undef C_WOOD_DARK
#undef C_STONE
#undef C_STONE_DARK
#undef C_GREY
#undef C_MOSS
#undef C_GREEN
#undef C_LEAF
#undef C_PURPLE
#undef C_PURPLE_L
#undef C_COPPER
#undef C_BRASS
#undef C_SKY
#undef C_PALE
#undef C_INK
#undef C_WATER
#undef C_WATER_L
#undef C_WHITE
