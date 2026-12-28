// The 8 opening scenes (13 pages, AT_QUAY to AT_BOAT) drawn in 3D ray-marching on the graphics chip and laptop.
// Included by scene.h after people, sea, sky, air, and rain. Same strict OpenCL rules: FN only, no tables, no stack, no recursion.
// World coordinates per scene: camera near (0, y, 0) looking roughly along -z; +x is screen right, +y is up, -z is forward.
#pragma once

enum OpeningScene { OP_QUAY = 0, OP_KIKO, OP_NIGHT, OP_BRIDGE, OP_STORM, OP_ROCK, OP_DECK, OP_BOAT };
#define OP_LIGHT_DIES 5.0f

// Hit IDs returned by opening_find (stored in the 12-bit what field alongside NOTHING=0 and THE_SEA=4095).
enum OpeningMat {
    OM_NONE = 0,
    OM_QUAY_STONE = 10, OM_QUAY_EDGE, OM_IRON, OM_WOOD, OM_CRATE, OM_ROPE, OM_LEATHER, OM_BRASS,
    OM_LAMP_GLOW, OM_TOWN_WALL, OM_TOWN_ROOF, OM_TOWN_HILL, OM_TOWN_WIN,
    OM_SHIP_HULL, OM_SHIP_HOUSE, OM_SHIP_ROOF, OM_SHIP_DECK, OM_SHIP_FUNNEL_RED, OM_SHIP_FUNNEL_BLK, OM_SHIP_WHITE,
    OM_SHIP_WIN, OM_SHIP_GREEN, OM_SHIP_ROPE, OM_LIFEBOAT,
    OM_ISLE_ROCK, OM_ISLE_WET, OM_ISLE_TREE, OM_TOWER_WALL, OM_TOWER_RED, OM_TOWER_IRON, OM_TOWER_LAMP,
    OM_CABIN_WALL, OM_CABIN_FRAME, OM_CABIN_CEIL, OM_CHART, OM_CHART_INK, OM_BUOY_WHITE, OM_BUOY_RED,
    OM_DECK_CANVAS, OM_BOAT_WOOD, OM_BOAT_BENCH, OM_OAR, OM_SPRAY,
    OM_MOVER = 100
};

typedef struct OpenState {
    uint scene, part, page, talking;
    float st, pt, clock, flash, storm, lit;
    float ship_roll, ship_pitch, ship_bob;
    float3 isle_at, ship_at;
    float ship_yaw;
} OpenState;

FN float op_bolt(float t, float every, uint seed)
{
    const float lap = g_floor(t / every);
    const float age = t - lap * every - 0.72f * unit(hash2((uint)(int)lap, seed)) * (every - 1.0f);
    if (age < 0.0f || age > 0.75f) return 0.0f;
    return g_sat(1.0f - age * 9.0f) + 0.70f * g_sat(1.0f - g_abs(age - 0.24f) * 11.0f) + 0.22f * g_sat(1.0f - age * 1.5f);
}
FN OpenState op_state(Land l, Frame f)
{
    OpenState o;
    const uint pack = l.scene->spare[0];
    o.scene = (pack & 15u) - 1u;
    o.part = pack >> 4 & 15u;
    o.talking = pack >> 8 & 1u;
    o.page = pack >> 12 & 255u;
    o.st = g_float(l.scene->spare[1]);
    o.pt = l.scene->focus.x;
    o.clock = f.time;
    o.storm = f.storm;
    o.flash = (o.scene == OP_STORM || o.scene == OP_ROCK || o.scene == OP_DECK || o.scene == OP_BOAT)
        ? g_clamp(op_bolt(o.clock, 6.2f, 17u) + 0.6f * op_bolt(o.clock + 2.7f, 9.5f, 31u), 0.0f, 1.3f) : 0.0f;
    // Lighthouse burns on night/bridge, dies after 5 s in storm (flickers 4.5..5.0), dark on rock/deck/boat.
    if (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) o.lit = 1.0f;
    else if (o.scene == OP_STORM) {
        if (o.st < 4.4f) o.lit = 1.0f;
        else if (o.st < OP_LIGHT_DIES) o.lit = g_sin(o.st * 42.0f) + 0.5f * g_sin(o.st * 77.0f) > 0.0f ? 0.85f : 0.05f;
        else o.lit = 0.0f;
    } else o.lit = 0.0f;
    o.ship_bob = o.scene == OP_QUAY ? 0.06f * g_sin(o.clock * 0.9f)
        : o.scene == OP_NIGHT ? 0.16f * g_sin(o.clock * 0.85f)
        : o.scene == OP_STORM ? 0.52f * g_sin(o.clock * 1.15f)
        : o.scene == OP_ROCK ? 0.12f * g_sin(o.clock * 2.2f) : 0.0f;
    o.ship_pitch = o.scene == OP_NIGHT ? 0.018f * g_sin(o.clock * 0.7f + 0.5f)
        : o.scene == OP_STORM ? 0.075f * g_sin(o.clock * 1.05f)
        : o.scene == OP_ROCK ? -0.09f : 0.0f;
    o.ship_roll = o.scene == OP_QUAY ? 0.008f * g_sin(o.clock * 0.7f)
        : o.scene == OP_NIGHT ? 0.025f * g_sin(o.clock * 0.8f)
        : o.scene == OP_STORM ? 0.11f * g_sin(o.clock * 1.3f + 0.4f)
        : o.scene == OP_ROCK ? 0.16f : 0.0f;
    o.isle_at = o.scene == OP_NIGHT ? f3(30.0f, 0.0f, -135.0f)
        : o.scene == OP_BRIDGE ? f3(36.0f, -7.8f, -165.0f)
        : o.scene == OP_STORM ? f3(30.0f, 0.0f, -125.0f)
        : f3(-28.0f, 0.0f, -145.0f);
    o.ship_at = o.scene == OP_QUAY ? f3(4.2f, -0.55f + o.ship_bob, -17.5f)
        : o.scene == OP_NIGHT ? f3(-5.5f, -0.42f + o.ship_bob, -34.0f)
        : o.scene == OP_STORM ? f3(-5.0f, -0.25f + o.ship_bob, -32.0f)
        : f3(-3.8f, -0.10f + o.ship_bob, -29.0f);
    o.ship_yaw = o.scene == OP_QUAY ? 1.5708f
        : o.scene == OP_ROCK ? 1.88f : 2.02f;
    return o;
}

// Local coordinate transforms (all inlined, zero stack).
FN float3 op_into(float3 p, float3 o, float yaw) { const float3 q = p - o; const float2 r = turn2(q.xz, yaw); return f3(r.x, q.y, r.y); }
FN float3 op_roll(float3 p, float a) { const float2 r = turn2(p.xy, a); return f3(r.x, r.y, p.z); }
FN float3 op_pitch(float3 p, float a) { const float2 r = turn2(p.yz, a); return f3(p.x, r.x, r.y); }
FN float3 op_ship_local(float3 p, OpenState o)
{
    float3 q = op_into(p, o.ship_at, o.ship_yaw);
    q = op_pitch(q, o.ship_pitch);
    q = op_roll(q, o.ship_roll);
    return q;
}
FN float op_hoop_xy(float3 p, float major, float minor) { return length2(f2(length2(p.xy) - major, p.z)) - minor; }
FN float op_hoop_xz(float3 p, float major, float minor) { return length2(f2(length2(p.xz) - major, p.y)) - minor; }
FN float op_hull(float3 p, float hx, float hy, float hz, float sharp)
{
    const float u = g_clamp(p.z / hz, -1.0f, 1.0f);
    const float bow = u > 0.0f ? g_pow(g_max(1.0f - u, 0.0f), 0.58f) : g_pow(g_max(1.0f + u * 0.55f, 0.0f), 0.45f);
    const float flare = 0.62f + 0.38f * g_sat((p.y + hy * 0.35f) / hy);
    const float half_w = g_max(hx * bow * flare * (1.0f - 0.10f * sharp * u * u), 0.10f);
    const float sheer = hy * (0.48f + 0.16f * u * u + (u > 0.0f ? 0.14f * u : 0.0f));
    const float side = (length2(f2(p.x / half_w, g_min(p.y - sheer, 0.0f) / (hy * 0.85f))) - 1.0f) * g_min(half_w, hy * 0.6f);
    return g_max(g_max(side, p.y - sheer), g_abs(p.z) - hz) * 0.82f;
}
FN float op_hollow_boat(float3 p, float hx, float hy, float hz)
{
    const float outer = op_hull(p, hx, hy, hz, 0.4f);
    const float inner = op_hull(p - f3(0, 0.09f, 0), hx - 0.08f, hy - 0.04f, hz - 0.14f, 0.4f);
    return g_max(outer, -inner);
}

// Keep closer hit (distance, material).
FN float2 op_min(float2 a, float d, uint m) { return d < a.x ? f2(d, (float)m) : a; }

// ---- Reusable Opening Geometry ----
// Supply ship: 24 m long along local +z (bow at +12), water at y = 0, deck at y = 1.65.
FN float2 op_supply_ship(float3 q)
{
    // Quick bounding box guard.
    const float bound = box3(q - f3(0, 3.6f, 0.0f), 4.0f, 5.8f, 13.0f);
    if (bound > 0.9f) return f2(bound, (float)OM_NONE);
    const float deck = 1.65f;
    float2 r = f2(op_hull(q - f3(0, 0.7f, 0), 2.9f, 2.3f, 12.0f, 0.5f), (float)OM_SHIP_HULL);
    // Deck house & bridge
    r = op_min(r, box3(q - f3(0, deck + 1.05f, -6.5f), 1.80f, 1.05f, 2.95f) - 0.06f, OM_SHIP_HOUSE);
    r = op_min(r, box3(q - f3(0, deck + 2.15f, -6.4f), 2.08f, 0.07f, 3.25f) - 0.03f, OM_SHIP_ROOF);
    r = op_min(r, box3(q - f3(0, deck + 3.22f, -5.2f), 1.48f, 1.02f, 1.45f) - 0.05f, OM_SHIP_HOUSE);
    r = op_min(r, box3(q - f3(0, deck + 4.32f, -5.15f), 1.78f, 0.07f, 1.78f) - 0.04f, OM_SHIP_ROOF);
    // Warm bridge windows (pushed out cleanly so they never z-fight into the cabin walls)
    const float3 wf = f3(g_abs(q.x) - 0.82f, q.y - (deck + 3.50f), q.z + 3.69f);
    r = op_min(r, g_min(box3(f3(q.x, q.y - (deck + 3.50f), q.z + 3.69f), 0.34f, 0.32f, 0.09f), box3(wf, 0.32f, 0.32f, 0.09f)), OM_SHIP_WIN);
    const float3 ws = f3(g_abs(q.x) - 1.54f, q.y - (deck + 3.50f), g_abs(q.z + 5.15f) - 0.56f);
    r = op_min(r, box3(ws, 0.09f, 0.34f, 0.42f), OM_SHIP_WIN);
    // Side cabin portholes (axis along x!)
    const float3 ph1 = f3(q.y - (deck + 1.25f), q.z + 5.05f, g_abs(q.x) - 1.87f);
    const float3 ph2 = f3(q.y - (deck + 1.25f), q.z + 7.75f, g_abs(q.x) - 1.87f);
    r = op_min(r, length2(ph1.xy) < 0.28f ? g_abs(ph1.z) - 0.08f : length2(f2(length2(ph1.xy) - 0.28f, ph1.z)), OM_SHIP_WIN);
    r = op_min(r, length2(ph2.xy) < 0.28f ? g_abs(ph2.z) - 0.08f : length2(f2(length2(ph2.xy) - 0.28f, ph2.z)), OM_SHIP_WIN);
    // Funnel: red base, white stripe, black top
    const float3 fn = q - f3(0, deck + 3.45f, -8.2f);
    r = op_min(r, tube(fn + f3(0, 0.45f, 0), 0.58f, 0.90f), OM_SHIP_FUNNEL_RED);
    r = op_min(r, tube(fn - f3(0, 0.48f, 0), 0.60f, 0.22f), OM_SHIP_WHITE);
    r = op_min(r, tube(fn - f3(0, 1.02f, 0), 0.57f, 0.34f), OM_SHIP_FUNNEL_BLK);
    // Cargo hold, crates & small orange lifeboat
    r = op_min(r, box3(q - f3(0, deck + 0.36f, 1.1f), 1.35f, 0.36f, 2.3f) - 0.05f, OM_SHIP_DECK);
    r = op_min(r, box3(q - f3(0, deck + 0.74f, 1.1f), 1.44f, 0.06f, 2.4f) - 0.03f, OM_SHIP_GREEN);
    r = op_min(r, box3(q - f3(-0.45f, deck + 1.12f, 0.2f), 0.44f, 0.34f, 0.45f), OM_CRATE);
    r = op_min(r, box3(q - f3(0.42f, deck + 1.02f, 1.2f), 0.38f, 0.28f, 0.40f), OM_CRATE);
    r = op_min(r, op_hull(q - f3(1.55f, deck + 2.45f, -8.4f), 0.62f, 0.55f, 1.65f, 0.3f), OM_LIFEBOAT);
    // Mast, boom, stays, and mast lights
    r = op_min(r, stick(q, f3(0, deck, 4.7f), f3(0, deck + 7.5f, 4.55f), 0.14f, 0.07f), OM_WOOD);
    r = op_min(r, stick(q, f3(0, deck + 1.6f, 4.5f), f3(0, deck + 4.5f, -0.8f), 0.09f, 0.06f), OM_WOOD);
    r = op_min(r, stick(q, f3(0, deck + 7.1f, 4.56f), f3(0, 2.2f, 11.4f), 0.028f, 0.028f), OM_IRON);
    r = op_min(r, stick(q, f3(0, deck + 7.1f, 4.56f), f3(0, deck + 4.5f, -5.0f), 0.028f, 0.028f), OM_IRON);
    r = op_min(r, stick(q, f3(0, deck + 5.7f, 4.6f), f3(0, deck + 4.5f, -0.8f), 0.025f, 0.025f), OM_IRON);
    r = op_min(r, length3(q - f3(0, deck + 7.65f, 4.55f)) - 0.17f, OM_LAMP_GLOW);
    r = op_min(r, length3(q - f3(0, deck + 5.15f, 4.82f)) - 0.16f, OM_LAMP_GLOW);
    // Rope fenders hanging along the dark blue hull sides
    const float fz = g_clamp(g_floor((q.z + 1.5f) / 3.6f + 0.5f) * 3.6f - 1.5f, -6.0f, 4.8f);
    r = op_min(r, stick(f3(g_abs(q.x), q.y, q.z), f3(2.90f, 1.4f, fz), f3(2.90f, 0.85f, fz), 0.14f, 0.14f), OM_SHIP_ROPE);
    return r;
}

// Far island & white-and-red lighthouse on a rocky cliff.
FN float2 op_island(float3 p, OpenState o)
{
    const float3 q = p - o.isle_at;
    const float bound = box3(q - f3(0, 14.0f, 0), 68.0f, 34.0f, 42.0f);
    if (bound > 2.0f) return f2(bound, (float)OM_NONE);
    const float bump = 1.6f * g_sin(q.x * 0.14f) * g_cos(q.z * 0.15f);
    float rock = egg(q - f3(4.0f, -3.5f, 2.0f), 36.0f, 17.0f, 26.0f) + bump;
    rock = blend(rock, egg(q - f3(-28.0f, -4.5f, 5.0f), 28.0f, 11.5f, 20.0f) + bump * 0.7f, 6.0f);
    rock = blend(rock, egg(q - f3(36.0f, -5.0f, 2.0f), 22.0f, 10.5f, 18.0f), 5.0f);
    float2 r = f2(rock * 0.85f, (float)OM_ISLE_ROCK);
    // Lighthouse on top of the main ridge
    const float3 t = q - f3(6.0f, 11.8f, 0.0f);
    const float ty = t.y;
    const float rad = g_mix(3.6f, 2.35f, g_sat(ty / 20.0f));
    const float body = g_max(length2(t.xz) - rad, g_max(-ty, ty - 20.0f));
    const uint tmat = (ty > 8.2f && ty < 12.2f) ? OM_TOWER_RED : OM_TOWER_WALL;
    r = op_min(r, body, tmat);
    r = op_min(r, tube(t - f3(0, 20.4f, 0), 3.4f, 0.45f), OM_TOWER_IRON);
    r = op_min(r, tube(t - f3(0, 22.5f, 0), 1.85f, 1.85f), o.lit > 0.1f ? OM_TOWER_LAMP : OM_TOWER_IRON);
    const float dome = g_max(length3(t - f3(0, 24.1f, 0)) - 2.35f, 24.0f - ty);
    r = op_min(r, dome, OM_TOWER_RED);
    // Keeper's house silhouette next to the tower
    r = op_min(r, box3(q - f3(-6.0f, 12.2f, 2.0f), 4.2f, 2.2f, 3.0f), OM_TOWN_WALL);
    r = op_min(r, g_max(g_abs(q.z - 2.0f) * 0.72f + (q.y - 16.4f), g_max(g_abs(q.x + 6.0f) - 4.6f, 14.0f - q.y)), OM_TOWN_ROOF);
    // Dark coastal pines on the left ridge
    const float tr = egg(q - f3(-24.0f, 8.2f, 2.0f), 9.0f, 4.8f, 6.0f) + 0.9f * g_sin(q.x * 0.9f);
    r = op_min(r, tr * 0.85f, OM_ISLE_TREE);
    return r;
}

// Per-scene geometry dispatcher.
FN float2 op_world(float3 p, OpenState o)
{
    float2 r = f2(1000.0f, (float)OM_NONE);
    if (o.scene == OP_QUAY) {
        // Stone quay foreground, bollards, crates, barrel, lamp post, leather bag
        if (p.z > -12.8f) {
            r = op_min(r, box3(p - f3(0, -0.55f, -5.2f), 26.0f, 0.55f, 6.1f) - 0.03f, OM_QUAY_STONE);
            r = op_min(r, box3(p - f3(0, -0.05f, -11.35f), 26.0f, 0.16f, 0.32f) - 0.04f, OM_QUAY_EDGE);
            // Bollards
            const float bx = g_abs(p.x - 2.4f) < 4.5f ? (p.x < 2.0f ? -1.1f : 6.1f) : 99.0f;
            r = op_min(r, tube(p - f3(bx, 0.24f, -10.7f), 0.19f, 0.24f), OM_IRON);
            r = op_min(r, egg(p - f3(bx, 0.50f, -10.7f), 0.25f, 0.10f, 0.25f), OM_IRON);
            // Crates & barrel
            r = op_min(r, box3(p - f3(3.0f, 0.42f, -8.9f), 0.55f, 0.42f, 0.45f) - 0.02f, OM_CRATE);
            r = op_min(r, box3(p - f3(4.15f, 0.36f, -9.1f), 0.44f, 0.36f, 0.40f) - 0.02f, OM_CRATE);
            r = op_min(r, box3(p - f3(3.2f, 1.12f, -8.95f), 0.40f, 0.28f, 0.36f) - 0.02f, OM_CRATE);
            r = op_min(r, tube(p - f3(5.2f, 0.44f, -9.0f), 0.30f, 0.44f), OM_WOOD);
            // Rope coil
            r = op_min(r, op_hoop_xz(p - f3(-0.05f, 0.09f, -9.6f), 0.32f, 0.07f), OM_ROPE);
            // Quay lamp post
            r = op_min(r, stick(p, f3(-3.9f, 0.0f, -6.8f), f3(-3.9f, 3.35f, -6.8f), 0.08f, 0.05f), OM_IRON);
            r = op_min(r, stick(p, f3(-3.9f, 3.32f, -6.8f), f3(-3.52f, 3.70f, -6.8f), 0.045f, 0.045f), OM_IRON);
            r = op_min(r, tube(p - f3(-3.52f, 3.66f, -6.8f), 0.26f, 0.08f), OM_IRON);
            r = op_min(r, length3(p - f3(-3.52f, 3.45f, -6.8f)) - 0.14f, OM_LAMP_GLOW);
            // Leather bag next to the player
            const float3 bg = op_into(p, f3(-1.35f, 0.0f, -6.5f), -0.3f);
            r = op_min(r, box3(bg - f3(0, 0.22f, 0), 0.30f, 0.15f, 0.12f) - 0.07f, OM_LEATHER);
            r = op_min(r, op_hoop_xy(bg - f3(0, 0.42f, 0), 0.09f, 0.016f), OM_IRON);
        }
        // Supply ship moored right behind the quay
        {
            const float2 s = op_supply_ship(op_ship_local(p, o));
            r = op_min(r, s.x, (uint)s.y);
        }
        // Far harbour town across the water (closer so warm windows silhouette cleanly against sunset)
        if (p.z > -66.0f) {
            r = op_min(r, p.z + 65.0f, OM_NONE);
        } else {
            const float hill = egg(p - f3(-36.0f, -5.0f, -108.0f), 64.0f, 18.0f, 22.0f);
            const float hill2 = egg(p - f3(46.0f, -7.0f, -112.0f), 54.0f, 16.0f, 20.0f);
            r = op_min(r, g_min(hill, hill2), OM_TOWN_HILL);
            r = op_min(r, box3(p - f3(-8.0f, -0.8f, -78.0f), 58.0f, 1.3f, 3.0f), OM_QUAY_EDGE);
            // Repeating harbour houses along x
            const float span = 9.0f;
            const float idx = g_floor(p.x / span);
            const float hx = idx * span + 4.5f;
            if (g_abs(hx + 4.0f) < 52.0f) {
                const uint h = hash1((uint)(int)(idx + 100.0f));
                const float tall = 3.0f + 2.6f * unit(h);
                const float wide = 3.2f + 0.8f * unit(h * 3u);
                const float3 b = p - f3(hx, tall * 0.5f, -84.0f);
                r = op_min(r, box3(b, wide, tall * 0.5f + 0.5f, 3.4f), OM_TOWN_WALL);
                const float3 rf = f3(p.x - hx, p.y - (tall + 0.8f), p.z + 84.0f);
                r = op_min(r, g_max(g_abs(rf.x) * 0.65f + rf.y - 1.8f, g_max(g_abs(rf.z) - 3.7f, -rf.y)), OM_TOWN_ROOF);
                // Warm lit window grid on front face
                const float wx = g_abs(p.x - hx) - 1.3f;
                const float wy = g_abs(p.y - 2.2f);
                if ((h & 3u) != 0u) r = op_min(r, box3(f3(wx, wy, p.z + 80.4f), 0.50f, 0.70f, 0.16f), OM_TOWN_WIN);
            }
        }
        return r;
    }
    if (o.scene == OP_KIKO) {
        // Close-up wooden crate and leather bag right beside the player
        const float3 bg = op_into(p, f3(0.42f, 0.545f, -1.45f), -0.15f);
        r = op_min(r, box3(bg, 0.30f, 0.115f, 0.11f) - 0.065f, OM_LEATHER);
        // Dark leather straps wrapping crisply around the bag
        const float3 st = f3(g_abs(bg.x) - 0.17f, bg.y, bg.z);
        r = op_min(r, box3(st, 0.022f, 0.184f, 0.178f) - 0.015f, OM_IRON);
        r = op_min(r, box3(f3(g_abs(bg.x) - 0.17f, bg.y - 0.02f, bg.z - 0.180f), 0.030f, 0.028f, 0.008f), OM_BRASS);
        // Brass handle arch on top of the bag
        r = op_min(r, op_hoop_xy(bg - f3(0.0f, 0.18f, 0.0f), 0.075f, 0.013f), OM_BRASS);
        r = op_min(r, box3(p - f3(0.42f, 0.14f, -1.48f), 0.55f, 0.27f, 0.32f) - 0.01f, OM_CRATE);
        return r;
    }
    if (o.scene == OP_NIGHT || o.scene == OP_STORM) {
        const float2 s = op_supply_ship(op_ship_local(p, o));
        r = op_min(r, s.x, (uint)s.y);
        const float2 il = op_island(p, o);
        r = op_min(r, il.x, (uint)il.y);
        return r;
    }
    if (o.scene == OP_BRIDGE) {
        // Far island visible right through the front wheelhouse window
        const float2 il = op_island(p, o);
        r = op_min(r, il.x, (uint)il.y);
        if (p.z < -25.0f) return r;
        // Wheelhouse interior frame angled toward the island (+0.58 rad clockwise from -z => toward (+0.55, -0.84))
        const float3 q = op_into(p, f3(-0.45f, 0.0f, -2.50f), -0.58f);
        // Front wall sits at local z = -1.42 (facing outward toward -z); skipper faces -z!
        r = op_min(r, box3(q - f3(0, 0.50f, -1.42f), 2.15f, 0.50f, 0.06f), OM_CABIN_WALL);
        r = op_min(r, box3(q - f3(0, 2.38f, -1.42f), 2.15f, 0.14f, 0.06f), OM_CABIN_WALL);
        // Window mullions
        const float mx = g_clamp(g_floor(q.x / 0.96f + 0.5f), -2.0f, 2.0f) * 0.96f;
        r = op_min(r, box3(q - f3(mx, 1.64f, -1.42f), 0.048f, 0.62f, 0.05f), OM_CABIN_FRAME);
        r = op_min(r, box3(q - f3(0, 1.03f, -1.36f), 2.15f, 0.032f, 0.10f), OM_CABIN_FRAME);
        r = op_min(r, box3(q - f3(0, 2.24f, -1.38f), 2.15f, 0.032f, 0.06f), OM_CABIN_FRAME);
        // Left side wall, floor, ceiling
        r = op_min(r, box3(q - f3(-1.95f, 1.25f, 0.45f), 0.06f, 1.28f, 2.15f), OM_CABIN_WALL);
        r = op_min(r, box3(q - f3(0, -0.05f, 0.35f), 2.15f, 0.06f, 2.15f), OM_CABIN_WALL);
        r = op_min(r, box3(q - f3(0, 2.48f, 0.35f), 2.15f, 0.04f, 2.15f), OM_CABIN_CEIL);
        // Chart & lifebuoy on left wall
        const float3 ch = q - f3(-1.87f, 1.66f, 0.35f);
        r = op_min(r, box3(ch, 0.015f, 0.28f, 0.40f), OM_CHART);
        const float3 by = q - f3(-1.85f, 1.58f, -0.68f);
        const float bh = length2(f2(length2(by.yz) - 0.22f, by.x)) - 0.052f;
        r = op_min(r, bh, g_abs(by.y) > g_abs(by.z) ? OM_BUOY_RED : OM_BUOY_WHITE);
        // Ship's wheel pedestal & brass-rimmed wooden wheel directly in front of the skipper
        r = op_min(r, box3(q - f3(0, 0.48f, -0.96f), 0.13f, 0.48f, 0.10f), OM_CABIN_FRAME);
        const float3 wh = op_pitch(q - f3(0, 1.06f, -0.68f), -0.14f);
        r = op_min(r, op_hoop_xy(wh, 0.31f, 0.025f), OM_CABIN_FRAME);
        r = op_min(r, length3(wh) - 0.058f, OM_BRASS);
        r = op_min(r, stick(wh, f3(0, 0, 0), f3(0, 0, -0.26f), 0.032f, 0.032f), OM_BRASS);
        // 8 wheel spokes (using 4-fold symmetry)
        const float2 sp = f2(g_abs(wh.x), g_abs(wh.y));
        const float sp1 = g_min(stick(f3(sp.x, sp.y, wh.z), f3(0.05f, 0, 0), f3(0.41f, 0, 0), 0.014f, 0.018f),
                                stick(f3(sp.x, sp.y, wh.z), f3(0, 0.05f, 0), f3(0, 0.41f, 0), 0.014f, 0.018f));
        const float sp2 = stick(f3(sp.x, sp.y, wh.z), f3(0.04f, 0.04f, 0), f3(0.29f, 0.29f, 0), 0.014f, 0.018f);
        r = op_min(r, g_min(sp1, sp2), OM_CABIN_FRAME);
        // Brass compass on shelf & engine telegraph lever
        r = op_min(r, tube(q - f3(0.66f, 1.09f, -1.20f), 0.09f, 0.06f), OM_BRASS);
        r = op_min(r, tube(q - f3(-0.74f, 1.02f, -1.10f), 0.045f, 0.14f), OM_BRASS);
        r = op_min(r, length3(q - f3(-0.74f, 1.24f, -1.10f)) - 0.10f, OM_BRASS);
        // Overhead hanging wheelhouse lamp
        r = op_min(r, stick(p, f3(0.25f, 2.50f, -2.0f), f3(0.25f, 2.26f, -2.0f), 0.010f, 0.010f), OM_IRON);
        r = op_min(r, tube(p - f3(0.25f, 2.24f, -2.0f), 0.13f, 0.04f), OM_IRON);
        r = op_min(r, length3(p - f3(0.25f, 2.15f, -2.0f)) - 0.065f, OM_LAMP_GLOW);
        return r;
    }
    if (o.scene == OP_ROCK) {
        const float2 s = op_supply_ship(op_ship_local(p, o));
        r = op_min(r, s.x, (uint)s.y);
        // Jagged wet sea rocks at the bow and foreground teeth
        const float jag = 0.65f * g_sin(p.x * 0.9f + p.z * 0.6f) * g_cos(p.y * 1.1f);
        float rk = egg(p - f3(9.5f, 0.2f, -30.0f), 4.6f, 4.6f, 3.6f) + jag;
        rk = blend(rk, egg(p - f3(13.8f, -0.4f, -31.5f), 4.2f, 3.1f, 3.2f) + jag, 0.9f);
        rk = g_min(rk, egg(p - f3(6.8f, -0.35f, -22.5f), 2.3f, 2.3f, 1.8f) + jag * 0.6f);
        rk = g_min(rk, egg(p - f3(10.2f, -0.25f, -23.5f), 1.9f, 1.7f, 1.6f) + jag * 0.5f);
        rk = g_min(rk, egg(p - f3(3.8f, -0.45f, -22.0f), 1.6f, 1.15f, 1.2f) + jag * 0.4f);
        r = op_min(r, rk * 0.78f, OM_ISLE_WET);
        // Spray mist at the struck bow is rendered softly in opening_air (no hard cutout blob!)
        return r;
    }
    if (o.scene == OP_DECK) {
        // Tilted ship deck railing, wet wooden mast, coiled rope, stays, crate, hanging lantern
        const float3 q = op_roll(p, -0.10f);
        const float rx = g_clamp(g_floor(q.x / 1.1f + 0.5f), -4.0f, 4.0f) * 1.1f;
        r = op_min(r, stick(q, f3(rx, 0.1f, -5.0f), f3(rx, 1.12f, -5.0f), 0.036f, 0.036f), OM_SHIP_WHITE);
        r = op_min(r, stick(q, f3(-5.5f, 1.12f, -5.0f), f3(5.5f, 1.12f, -5.0f), 0.034f, 0.034f), OM_SHIP_WHITE);
        r = op_min(r, stick(q, f3(-5.5f, 0.70f, -5.0f), f3(5.5f, 0.70f, -5.0f), 0.028f, 0.028f), OM_SHIP_WHITE);
        r = op_min(r, box3(q - f3(0, 0.16f, -5.0f), 5.5f, 0.22f, 0.06f), OM_SHIP_WHITE);
        // Mast and rigging stays
        r = op_min(r, stick(q, f3(0.18f, 0.0f, -4.1f), f3(0.24f, 5.5f, -4.1f), 0.12f, 0.10f), OM_WOOD);
        r = op_min(r, stick(q, f3(0.24f, 5.0f, -4.1f), f3(-3.2f, 0.9f, -4.9f), 0.022f, 0.022f), OM_IRON);
        r = op_min(r, stick(q, f3(0.24f, 5.0f, -4.1f), f3(3.4f, 0.9f, -4.9f), 0.022f, 0.022f), OM_IRON);
        // Canvas-covered crate & wood crate
        r = op_min(r, box3(q - f3(-1.85f, 0.44f, -4.2f), 0.55f, 0.44f, 0.40f) - 0.03f, OM_DECK_CANVAS);
        r = op_min(r, box3(q - f3(2.1f, 0.36f, -4.2f), 0.42f, 0.36f, 0.35f) - 0.02f, OM_CRATE);
        // Overhead swaying lantern casting warm light onto both terrified faces
        const float sway = 0.07f * g_sin(o.clock * 2.1f);
        const float3 ln = p - f3(sway, 1.92f, -1.65f);
        r = op_min(r, tube(ln - f3(0, 0.09f, 0), 0.065f, 0.028f), OM_IRON);
        r = op_min(r, tube(ln + f3(0, 0.08f, 0), 0.056f, 0.015f), OM_IRON);
        r = op_min(r, tube(ln, 0.038f, 0.065f), OM_LAMP_GLOW);
        r = op_min(r, stick(p, f3(sway, 2.01f, -1.65f), f3(0.0f, 2.65f, -1.65f), 0.007f, 0.007f), OM_IRON);
        return r;
    }
    // OP_BOAT: rowing boat, bag, lantern, animated oars, far dark island
    const float2 il = op_island(p, o);
    r = op_min(r, il.x, (uint)il.y);
    if (p.z < -30.0f) return r;
    const float bob = 0.09f * g_sin(o.clock * 1.4f);
    const float3 q = op_roll(op_into(p, f3(0.0f, -0.18f + bob, -4.8f), 0.08f), 0.06f * g_sin(o.clock * 1.15f));
    r = op_min(r, op_hollow_boat(q - f3(0, 0.22f, 0), 0.82f, 0.72f, 1.95f), OM_BOAT_WOOD);
    // Thwart benches (narrowed so they stay cleanly inside the curved hull) & leather bag
    r = op_min(r, box3(q - f3(0, 0.45f, 0.05f), 0.56f, 0.022f, 0.13f), OM_BOAT_BENCH);
    r = op_min(r, box3(q - f3(0, 0.45f, 1.18f), 0.42f, 0.022f, 0.14f), OM_BOAT_BENCH);
    r = op_min(r, box3(q - f3(-0.14f, 0.34f, 0.90f), 0.19f, 0.09f, 0.10f) - 0.05f, OM_LEATHER);
    // Gunwale lantern on the left (screen left = -x)
    r = op_min(r, stick(q, f3(-0.56f, 0.65f, 0.96f), f3(-0.56f, 0.98f, 0.96f), 0.014f, 0.014f), OM_IRON);
    r = op_min(r, length3(q - f3(-0.56f, 1.06f, 0.96f)) - 0.062f, OM_LAMP_GLOW);
    r = op_min(r, tube(q - f3(-0.56f, 1.13f, 0.96f), 0.07f, 0.022f), OM_IRON);
    // Rowlocks & animated wooden oars
    const float stroke = g_sin(o.clock * 2.1f);
    const float dip = 0.08f * g_cos(o.clock * 2.1f);
    const float sweep = 0.22f * stroke;
    const float3 lock = f3(0.74f, 0.74f, 0.32f);
    const float3 aq = f3(g_abs(q.x), q.y, q.z);
    r = op_min(r, stick(aq, f3(0.74f, 0.64f, 0.32f), f3(0.74f, 0.78f, 0.32f), 0.022f, 0.022f), OM_IRON);
    const float3 hand = f3(0.24f, 0.80f - dip * 0.4f, 0.25f - sweep * 0.45f);
    const float3 way = normal3(lock - hand + f3(0, dip, sweep * 0.35f));
    const float3 tip = lock + way * 1.45f;
    r = op_min(r, stick(aq, hand - way * 0.08f, tip, 0.023f, 0.020f), OM_OAR);
    r = op_min(r, stick(aq, tip, tip + way * 0.42f, 0.032f, 0.056f), OM_OAR);
    return r;
}

// ---- People and Kiko movers per scene (reuses scene_people.h directly!) ----
FN uint op_mover_count(OpenState o)
{
    if (o.scene == OP_QUAY) return 2u;    // player + Kiko
    if (o.scene == OP_KIKO) return 2u;    // player + Kiko
    if (o.scene == OP_BRIDGE) return 1u;  // skipper
    if (o.scene == OP_DECK) return 3u;    // skipper + player + Kiko
    if (o.scene == OP_BOAT) return 2u;    // player + Kiko
    return 0u;
}
FN Mover op_mover(OpenState o, uint i)
{
    Mover m;
    m.at = f4(0, -90, 0, 0); m.pose = f4(0, 0, 0, 0); m.mind = f4(0, 0, 0, 0);
    m.radius = 0.55f; m.height = 1.95f; m.kind = M_PERSON; m.who = 5u;
    const float blink = g_fract(o.clock * 0.27f + (float)i * 0.43f) < 0.035f ? 1.0f : 0.0f;
    const float talk = o.talking && (g_sin(o.pt * 16.0f) + 0.6f * g_sin(o.pt * 11.3f + 1.0f) > -0.1f) ? 0.65f : 0.0f;
    if (o.scene == OP_QUAY) {
        if (i == 0u) {
            m.kind = M_PERSON; m.who = 5u;
            m.at = f4(-2.30f, 0.0f, -6.5f, 2.38f);            // facing right-and-away toward the ship
            m.pose = f4(0, 0, 0, blink);
            m.mind = f4(0, 0, -0.25f, 0);
        } else {
            m.kind = M_PARROT; m.who = 0u; m.radius = 0.45f; m.height = 0.45f;
            // Kiko flies in across the harbour evening and lands on the leather bag!
            const float fly_u = g_sat((o.st - 0.8f) / 3.8f);
            const float ease = 1.0f - (1.0f - fly_u) * (1.0f - fly_u);
            const float in_air = fly_u < 0.99f ? 1.0f : 0.0f;
            const float3 start = f3(4.8f, 3.0f, -9.5f), end = f3(-1.35f, 0.37f, -6.5f);
            const float3 kpos = mix3(start, end, ease) + f3(0, 0.85f * g_sin(ease * PI) + 0.06f * in_air * g_sin(o.clock * 14.0f), 0);
            m.at = f4(kpos.x, kpos.y, kpos.z, in_air > 0.5f ? -1.1f : 2.1f);
            m.pose = f4(o.clock * 15.0f, in_air, 0, blink);
            m.mind = f4(1.0f, 0, 0.2f * g_sin(o.clock * 1.4f), in_air * 0.55f);
        }
    } else if (o.scene == OP_KIKO) {
        if (i == 0u) {
            m.kind = M_PERSON; m.who = 5u;
            m.at = f4(-0.48f, -0.58f, -1.62f, 0.68f);         // looking right toward Kiko on the bag
            m.pose = f4(0, 0, o.part == 1u ? 0.15f : 0.22f, blink);
            m.mind = f4(o.part == 1u ? 1.0f : 5.0f, 0.0f, 0.32f, 0.18f);
        } else {
            m.kind = M_PARROT; m.who = 0u; m.radius = 0.42f; m.height = 0.42f;
            m.at = f4(0.38f, 0.720f, -1.40f, -0.78f);         // real 0.30 m parrot perched cleanly on top of the bag
            const float speak = o.part == 1u ? g_max(talk, 0.72f) : 0.0f;
            m.pose = f4(0, 0, speak, blink);
            m.mind = f4(1.0f, 0, 0.25f * g_sin(o.clock * 1.2f), o.part == 0u ? 0.14f : 0.02f);
        }
    } else if (o.scene == OP_BRIDGE) {
        m.kind = M_PERSON; m.who = 3u;
        // Skipper faces the island through the front wheelhouse window (+0.58 rad clockwise from -z => 2.56 rad)!
        // On page 5 (part 1) he turns his head slightly toward the camera while keeping his body angled toward the island.
        const float yaw = o.part == 0u ? 2.56f : 2.18f;
        m.at = f4(-0.45f, -0.06f, -2.50f, yaw);
        m.pose = f4(0, 0, o.part == 1u ? g_max(talk, 0.48f) : 0.15f * talk, blink);
        m.mind = f4(1.0f, o.part == 1u ? 0.55f : 0.35f, o.part == 0u ? 0.0f : 0.62f, -0.03f);
    } else if (o.scene == OP_DECK) {
        if (i == 0u) {
            m.kind = M_PERSON; m.who = 3u;
            m.at = f4(-0.46f, -0.06f, -1.92f, 0.22f);         // skipper on left, facing camera, terrified
            m.pose = f4(0, 0, g_max(talk, 0.42f), blink);
            m.mind = f4(4.0f, 0.2f, 0.02f * g_sin(o.clock * 26.0f), 0.06f);
        } else if (i == 1u) {
            m.kind = M_PERSON; m.who = 5u;
            m.at = f4(0.46f, -0.02f, -1.92f, -0.22f);         // player on right, facing camera, terrified
            m.pose = f4(0, 0, 0.36f, blink);
            m.mind = f4(4.0f, 0.0f, -0.02f * g_sin(o.clock * 24.0f + 1.0f), 0.22f);
        } else {
            m.kind = M_PARROT; m.who = 0u; m.radius = 0.42f; m.height = 0.42f;
            // Kiko perched cleanly on the player's left shoulder (clear of face and hair!)
            m.at = f4(0.69f, 1.18f, -1.86f, -0.45f);
            m.pose = f4(o.clock * 11.0f, 0.18f, 0.50f, blink);
            m.mind = f4(4.0f, 0, -0.18f, 0.08f);
        }
    } else if (o.scene == OP_BOAT) {
        const float bob = 0.09f * g_sin(o.clock * 1.4f);
        if (i == 0u) {
            m.kind = M_PERSON; m.who = 5u;
            // Seated inside the boat facing camera, tilted up slightly so eyes show beneath hat brim
            m.at = f4(0.0f, -0.52f + bob, -4.75f, 0.08f);
            m.pose = f4(0, 0, 0.34f, blink);
            m.mind = f4(4.0f, 0.0f, 0.08f * g_sin(o.clock * 1.3f), 0.18f);
        } else {
            m.kind = M_PARROT; m.who = 0u; m.radius = 0.45f; m.height = 0.45f;
            // Kiko perched on right gunwale/bench, wings flapping, shouting "Ida! Ida! Ida!"
            const float shout = o.part == 0u ? g_max(talk, 0.90f) : 0.45f;
            const float flap = o.part == 0u ? 0.85f : 0.42f;
            m.at = f4(0.46f, 0.50f + bob, -3.32f, -0.68f);
            m.pose = f4(o.clock * 16.0f, flap, shout, blink);
            m.mind = f4(4.0f, 0, -0.18f, 0.15f);
        }
    }
    return m;
}

// ---- Materials ----
FN Surface op_surface(uint mat, float3 p, float3 n, OpenState o)
{
    const float t = grain2(f2(p.x * 2.5f + p.z * 2.1f, p.y * 4.5f));
    const float plank = 0.72f + 0.36f * g_smooth(0.0f, 0.12f, 0.5f - g_abs(g_fract(p.y * 4.5f + p.x * 0.4f) - 0.5f));
    Surface s = matter(0.45f, 0.45f, 0.45f, 0.8f);
    if (mat == OM_QUAY_STONE || mat == OM_QUAY_EDGE) {
        const float3 k = cobble(p.xz * 0.7f);
        const float base = mat == OM_QUAY_EDGE ? 0.22f : 0.30f;
        s = matter(base, base * 0.94f, base * 0.88f, 0.72f);
        s.color = s.color * (0.45f + 0.55f * g_smooth(0.0f, 0.08f, k.x)) * (0.85f + 0.30f * k.y);
        s.wet = mat == OM_QUAY_STONE ? 0.22f * g_smooth(0.45f, 0.75f, t) : 0.35f;
    } else if (mat == OM_IRON || mat == OM_TOWER_IRON || mat == OM_SHIP_FUNNEL_BLK) {
        s = matter(0.045f, 0.052f, 0.058f, 0.42f);
    } else if (mat == OM_WOOD || mat == OM_BOAT_BENCH || mat == OM_OAR || mat == OM_SHIP_DECK) {
        s = matter(0.26f, 0.14f, 0.065f, 0.65f);
        s.color = s.color * (0.8f + 0.4f * t) * plank;
    } else if (mat == OM_BOAT_WOOD || mat == OM_LIFEBOAT) {
        s = matter(0.24f, 0.082f, 0.036f, 0.44f);
        s.color = s.color * (0.82f + 0.35f * t) * plank;
    } else if (mat == OM_CRATE) {
        s = matter(0.32f, 0.18f, 0.085f, 0.82f);
        const float seam = g_smooth(0.0f, 0.06f, g_abs(g_fract(p.y * 5.0f) - 0.5f));
        s.color = s.color * (0.72f + 0.38f * seam) * (0.85f + 0.3f * t);
    } else if (mat == OM_ROPE || mat == OM_SHIP_ROPE) {
        s = matter(0.46f, 0.36f, 0.20f, 0.95f);
    } else if (mat == OM_LEATHER) {
        s = matter(0.22f, 0.095f, 0.040f, 0.48f);
        s.color = s.color * (0.82f + 0.36f * t);
    } else if (mat == OM_BRASS) {
        s = matter(0.80f, 0.54f, 0.16f, 0.22f);
    } else if (mat == OM_LAMP_GLOW || mat == OM_SHIP_WIN) {
        s = matter(1.0f, 0.72f, 0.28f, 0.2f);
        s.glow = mat == OM_LAMP_GLOW ? 3.8f : 1.75f;
    } else if (mat == OM_TOWN_WIN) {
        s = matter(1.0f, 0.68f, 0.26f, 0.2f);
        s.glow = 1.9f;
    } else if (mat == OM_TOWN_WALL) {
        const float h = unit(hash1((uint)(int)(g_floor(p.x / 10.5f) + 40.0f)));
        s = matter(0.35f + 0.25f * h, 0.22f + 0.15f * h, 0.18f + 0.12f * h, 0.92f);
    } else if (mat == OM_TOWN_ROOF) {
        s = matter(0.14f, 0.065f, 0.055f, 0.88f);
    } else if (mat == OM_TOWN_HILL || mat == OM_ISLE_TREE) {
        s = matter(0.04f, 0.085f, 0.055f, 0.96f);
    } else if (mat == OM_SHIP_HULL) {
        s = matter(0.045f, 0.105f, 0.185f, 0.52f);
        const float rust = g_smooth(0.58f, 0.82f, t);
        s.color = mix3(s.color, f3(0.24f, 0.09f, 0.035f), rust * 0.45f);
    } else if (mat == OM_SHIP_HOUSE || mat == OM_SHIP_WHITE || mat == OM_TOWER_WALL || mat == OM_BUOY_WHITE) {
        s = matter(0.76f, 0.72f, 0.62f, 0.75f);
        s.color = s.color * (0.88f + 0.22f * t);
    } else if (mat == OM_SHIP_ROOF) {
        s = matter(0.26f, 0.30f, 0.28f, 0.72f);
    } else if (mat == OM_SHIP_FUNNEL_RED || mat == OM_TOWER_RED || mat == OM_BUOY_RED) {
        s = matter(0.58f, 0.085f, 0.060f, 0.68f);
    } else if (mat == OM_SHIP_GREEN || mat == OM_DECK_CANVAS) {
        s = matter(0.065f, 0.20f, 0.135f, 0.72f);
    } else if (mat == OM_ISLE_ROCK || mat == OM_ISLE_WET) {
        const float b = mat == OM_ISLE_WET ? 0.11f : 0.17f;
        s = matter(b, b * 1.05f, b * 1.08f, mat == OM_ISLE_WET ? 0.26f : 0.88f);
        s.color = s.color * (0.65f + 0.70f * t);
    } else if (mat == OM_TOWER_LAMP) {
        s = matter(1.0f, 0.84f, 0.45f, 0.2f);
        s.glow = o.lit * 7.5f;
    } else if (mat == OM_CABIN_WALL) {
        s = matter(0.28f, 0.145f, 0.068f, 0.72f);
        s.color = s.color * plank * (0.86f + 0.28f * t);
    } else if (mat == OM_CABIN_FRAME) {
        s = matter(0.16f, 0.080f, 0.035f, 0.48f);
    } else if (mat == OM_CABIN_CEIL) {
        s = matter(0.55f, 0.48f, 0.36f, 0.9f);
    } else if (mat == OM_CHART) {
        s = matter(0.75f, 0.68f, 0.50f, 0.92f);
        if (grain2(p.yz * 7.0f) > 0.55f) s.color = f3(0.18f, 0.32f, 0.36f);
    } else if (mat == OM_SPRAY) {
        s = matter(0.72f, 0.80f, 0.86f, 0.55f);
        s.glow = 0.08f + 0.28f * o.flash;
    }
    if (o.scene == OP_STORM || o.scene == OP_ROCK || o.scene == OP_DECK || o.scene == OP_BOAT) {
        s.rough *= 0.65f;
        if (mat == OM_QUAY_STONE) s.wet = 0.5f;
    }
    return s;
}

// ---- Sky, sea, and lamps for each opening scene ----
FN float3 op_sky(Frame f, OpenState o, float3 d)
{
    const float h = g_sat(d.y);
    const float low = g_exp(-h * 5.2f);
    if (o.scene == OP_QUAY || o.scene == OP_KIKO) {
        // Warm golden-rose sunset harbour evening
        float3 c = mix3(f3(0.08f, 0.14f, 0.34f), f3(0.95f, 0.36f, 0.14f), low);
        const float sun = dot3(d, normal3(f3(0.55f, 0.12f, -0.82f)));
        c += f3(1.1f, 0.55f, 0.20f) * (g_pow(g_sat(sun), 16.0f) * 0.45f + g_pow(g_sat(sun), 360.0f) * 6.0f);
        if (d.y > 0.01f) {
            const float2 q = d.xz * (1.0f / (d.y + 0.16f)) + f2(o.clock * 0.008f, 0.0f);
            const float cl = g_smooth(0.46f, 0.72f, 0.6f * noise2(q * 1.4f) + 0.4f * noise2(q * 3.8f + 5.0f));
            c = mix3(c, mix3(f3(0.24f, 0.16f, 0.28f), f3(1.0f, 0.46f, 0.22f), g_pow(g_sat(sun), 3.0f)), cl * 0.65f * g_smooth(0.01f, 0.12f, d.y));
        }
        return c;
    }
    if (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) {
        // Clear deep blue moonlit night with stars
        float3 c = mix3(f3(0.006f, 0.016f, 0.045f), f3(0.048f, 0.105f, 0.20f), low);
        const float3 moon_dir = normal3(f3(-0.38f, 0.32f, -0.87f));
        const float moon = dot3(d, moon_dir);
        c += f3(0.85f, 0.90f, 0.98f) * (g_smooth(0.9990f, 0.9994f, moon) * 2.2f);
        c += f3(0.10f, 0.18f, 0.30f) * (g_pow(g_sat(moon), 16.0f) * 0.55f);
        if (d.y > 0.02f) {
            const float2 q = d.xz * (140.0f / (1.0f + d.y));
            const uint r = hash2((uint)(int)g_floor(q.x), (uint)(int)g_floor(q.y));
            if ((r & 63u) == 0u) {
                const float2 in = f2(g_fract(q.x) - 0.5f, g_fract(q.y) - 0.5f);
                c += f3(0.55f, 0.65f, 0.80f) * (g_smooth(0.22f, 0.0f, length2(in)) * g_smooth(0.02f, 0.20f, d.y));
            }
        }
        return c;
    }
    // Stormy sky with heavy cloud bands and lightning flashes
    float3 c = mix3(f3(0.010f, 0.018f, 0.032f), f3(0.055f, 0.085f, 0.125f), low);
    if (d.y > 0.0f) {
        const float2 q = d.xz * (1.0f / (d.y + 0.18f)) + f2(o.clock * 0.045f, 0.0f);
        const float cl = 0.55f * noise2(q * 1.6f) + 0.45f * noise2(q * 4.1f + 9.0f);
        c = mix3(c, f3(0.03f, 0.045f, 0.068f) + f3(0.18f, 0.22f, 0.32f) * o.flash, g_smooth(0.32f, 0.72f, cl) * 0.75f);
    }
    return c + f3(0.26f, 0.32f, 0.46f) * (o.flash * (0.28f + 0.45f * low));
}

FN float3 op_ambient(OpenState o, float3 n)
{
    const float up = n.y * 0.5f + 0.5f;
    if (o.scene == OP_QUAY || o.scene == OP_KIKO) return mix3(f3(0.065f, 0.040f, 0.048f), f3(0.18f, 0.19f, 0.30f), up);
    if (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) return mix3(f3(0.012f, 0.020f, 0.038f), f3(0.045f, 0.072f, 0.125f), up);
    if (o.scene == OP_DECK || o.scene == OP_BOAT) return mix3(f3(0.010f, 0.016f, 0.026f), f3(0.038f, 0.056f, 0.088f), up) + f3(0.12f, 0.16f, 0.25f) * (o.flash * up);
    return mix3(f3(0.014f, 0.022f, 0.035f), f3(0.050f, 0.070f, 0.105f), up) + f3(0.16f, 0.20f, 0.32f) * (o.flash * up);
}

// Direct light + simple point lamps for each opening scene (reuses shine & round_light from scene.h).
FN float3 op_point_lamp(float3 p, float3 n, float3 v, Surface s, float3 pos, float3 color, float reach)
{
    const float3 w = pos - p;
    const float d2 = dot3(w, w), d = g_sqrt(g_max(d2, 1e-4f));
    if (d > reach) return f3s(0.0f);
    const float fall = g_sat(1.0f - d2 / (reach * reach));
    const float3 way = w * (1.0f / d);
    const float att = fall * fall / (d2 + 0.45f) * round_light(dot3(n, way), 0.25f);
    const float glossy = g_max(1.0f - s.rough, 0.0f) * 0.8f;
    return color * (att * (1.0f + glossy * shine(n, v, way, s.rough)));
}

FN float3 op_light_surface(OpenState o, float3 p, float3 n, float3 dir, Surface s)
{
    const float3 v = -dir;
    float3 sum = op_ambient(o, n);
    float3 gloss = f3s(0.0f);
    const float glossy = g_max(1.0f - s.rough, 0.0f) * 0.85f;
    // Key directional light (sunset / moonlight / storm flash)
    const float3 key = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? normal3(f3(0.55f, 0.24f, 0.65f))
        : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? normal3(f3(-0.38f, 0.45f, -0.78f))
        : normal3(f3(0.32f, 0.72f, 0.52f));
    const float3 kcol = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? f3(0.75f, 0.38f, 0.20f)
        : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? f3(0.11f, 0.18f, 0.32f)
        : (o.scene == OP_DECK || o.scene == OP_BOAT) ? f3(0.06f, 0.09f, 0.15f) + f3(0.55f, 0.65f, 0.90f) * o.flash
        : f3(0.10f, 0.15f, 0.22f) + f3(0.80f, 0.90f, 1.20f) * o.flash;
    const float kf = round_light(dot3(n, key), 0.18f);
    sum += kcol * kf;
    gloss += kcol * (kf * glossy * shine(n, v, key, s.rough));
    // Practical warm lamps per scene
    if (o.scene == OP_QUAY) {
        sum += op_point_lamp(p, n, v, s, f3(-3.52f, 3.45f, -6.8f), f3(6.8f, 3.8f, 1.6f), 13.0f);
        sum += op_point_lamp(p, n, v, s, f3(4.0f, 7.1f, -15.5f), f3(8.5f, 5.0f, 2.2f), 18.0f);
    } else if (o.scene == OP_KIKO) {
        sum += op_point_lamp(p, n, v, s, f3(-0.6f, 1.9f, -0.55f), f3(1.6f, 0.95f, 0.45f), 5.5f);
        sum += op_point_lamp(p, n, v, s, f3(0.65f, 1.3f, -0.6f), f3(1.1f, 0.62f, 0.30f), 4.5f);
    } else if (o.scene == OP_NIGHT || o.scene == OP_STORM || o.scene == OP_ROCK) {
        sum += op_point_lamp(p, n, v, s, o.ship_at + f3(0.0f, 7.6f, -1.5f), f3(12.0f, 7.5f, 3.4f), 22.0f);
        sum += op_point_lamp(p, n, v, s, o.ship_at + f3(-3.0f, 5.0f, 2.0f), f3(7.0f, 4.2f, 2.0f), 16.0f);
    } else if (o.scene == OP_BRIDGE) {
        sum += op_point_lamp(p, n, v, s, f3(0.25f, 2.15f, -2.0f), f3(3.2f, 1.85f, 0.78f), 7.5f);
        sum += op_point_lamp(p, n, v, s, f3(0.25f, 1.45f, -1.35f), f3(0.95f, 0.56f, 0.24f), 4.2f);
    } else if (o.scene == OP_DECK) {
        const float sway = 0.07f * g_sin(o.clock * 2.1f);
        sum += op_point_lamp(p, n, v, s, f3(sway, 1.86f, -1.45f), f3(1.65f, 1.02f, 0.48f), 5.8f);
    } else if (o.scene == OP_BOAT) {
        const float bob = 0.09f * g_sin(o.clock * 1.4f);
        sum += op_point_lamp(p, n, v, s, f3(-0.56f, 0.90f + bob, -3.82f), f3(2.2f, 1.25f, 0.52f), 6.0f);
    }
    return s.color * (sum + f3s(s.glow)) + gloss;
}

// ---- Sea waves & beam ----
FN float3 op_sea_normal(Frame f, OpenState o, float2 xz, float dist)
{
    const float calm = o.scene == OP_QUAY ? 0.32f : o.scene == OP_NIGHT ? 0.55f : 1.0f;
    const float e = 0.25f;
    const float2 a = xz * 0.45f + f2(-o.clock * 0.8f, o.clock * 0.3f);
    const float2 b = xz * 1.35f + f2(-o.clock * 1.3f, -o.clock * 0.5f);
    const float h0 = noise2(a) + 0.45f * noise2(b);
    const float hx = noise2(a + f2(e * 0.45f, 0)) + 0.45f * noise2(b + f2(e * 1.35f, 0));
    const float hz = noise2(a + f2(0, e * 0.45f)) + 0.45f * noise2(b + f2(0, e * 1.35f));
    const float w = calm * (0.14f + 0.48f * o.storm) / (1.0f + dist * 0.015f) / e;
    return normal3(f3((h0 - hx) * w, 1.0f, (h0 - hz) * w));
}
FN float3 op_beam(OpenState o, float3 from, float3 dir, float dist)
{
    if (o.lit < 0.02f) return f3s(0.0f);
    const float3 lamp = o.isle_at + f3(6.0f, 34.3f, 0.0f);
    // Sweep beam steadily across the sky and sea in front of the island
    const float sweep = (o.scene == OP_BRIDGE) ? -0.95f + 0.35f * g_sin(o.clock * 0.55f) : o.clock * 0.72f;
    const float3 axis = normal3(f3(g_cos(sweep), -0.09f, g_sin(sweep)));
    float sum = 0.0f;
    for (int side = 0; side < 2; side++) {
        const float3 ax = side ? f3(-axis.x, axis.y, -axis.z) : axis;
        const float3 w = from - lamp;
        const float b = dot3(dir, ax), d = dot3(dir, w), e = dot3(ax, w), s2 = g_max(1.0f - b * b, 1e-4f);
        const float t = g_clamp((b * e - d) / s2, 0.0f, dist), s = e + b * t;
        if (s <= 0.0f) continue;
        const float3 gap = w + dir * t - ax * s;
        const float r = 1.6f + 0.068f * s, off = dot3(gap, gap) / (r * r);
        if (off > 9.0f) continue;
        sum += g_exp(-off * 1.2f - s * 0.008f) * (1.25f / (1.0f + 0.008f * s));
    }
    return f3(1.0f, 0.80f, 0.44f) * (sum * o.lit * (o.scene == OP_BRIDGE ? 0.55f : 0.72f));
}

// ---- Pass 2: Find ----
FN uint2 opening_find(Land l, Frame f, float3 dir, float pixel)
{
    const OpenState o = op_state(l, f);
    const float far = (o.scene == OP_KIKO || o.scene == OP_DECK) ? 45.0f : 200.0f;
    const float sea_t = dir.y < -1e-4f ? -f.eye.y / dir.y : far;
    const float max_t = g_min(sea_t, far);
    float t = 0.05f;
    uint hit_m = OM_NONE;
    // Fixed max 64 steps keeps worst-case raymarch well under 11 ms at 1920 x 1080!
    for (int i = 0; i < 64 && t < max_t; i++) {
        COUNT(C_EXACT);
        const float3 p = f.eye + dir * t;
        const float2 w = op_world(p, o);
        if (w.x < pixel * t * 0.8f + 0.001f) { hit_m = (uint)w.y; break; }
        t += g_max(w.x * 0.92f, 0.02f + pixel * t * 0.4f);
    }
    float best_t = hit_m ? t : max_t;
    // Intersect opening movers (player, skipper, Kiko) using bounding spheres first!
    const uint nm = op_mover_count(o);
    for (uint i = 0; i < nm; i++) {
        const Mover m = op_mover(o, i);
        const float mid_y = m.height * 0.5f;
        const float rad = m.kind == M_PARROT ? 0.42f : 0.98f;
        const float3 v = f3(m.at.x, m.at.y + mid_y, m.at.z) - f.eye;
        const float along = dot3(v, dir), off2 = dot3(v, v) - along * along;
        if (off2 > rad * rad || along < -rad) continue;
        const float w = g_sqrt(g_max(rad * rad - off2, 0.0f));
        float mt = g_max(along - w, 0.08f);
        const float mend = g_min(along + w, best_t);
        for (int k = 0; k < 36 && mt < mend; k++) {
            COUNT(C_MOVER + m.kind);
            const float3 q = into(m.at, f.eye + dir * mt);
            const float d = m.kind == M_PARROT ? parrot_distance(q, pose_of(m)) : person_distance(q, m.who, pose_of(m));
            if (d < pixel * mt * 0.6f + 0.0008f) { best_t = mt; hit_m = OM_MOVER + i; break; }
            mt += g_max(d, 0.004f);
        }
    }
    if (hit_m == OM_NONE && sea_t < far) { best_t = sea_t; hit_m = THE_SEA; }
    uint2 v; v.x = g_bits(best_t); v.y = hit_m; return v;
}

// ---- Pass 3: Light ----
FN float3 opening_light(Land l, Frame f, float x, float y, Hit h, float *wet)
{
    const OpenState o = op_state(l, f);
    const float3 dir = view_ray(f, x, y);
    *wet = 0.0f;
    if (h.what == THE_SEA) return f3s(0.0f);
    if (h.what == OM_NONE) { COUNT(C_SKY); return op_sky(f, o, dir); }
    const float3 p = f.eye + dir * h.t;
    const bool is_mover = h.what >= OM_MOVER;
    float3 n = f3(0, 1, 0);
    const float e = is_mover ? 0.003f + 0.0005f * h.t : 0.012f + 0.001f * h.t;
    if (is_mover) {
        const Mover m = op_mover(o, h.what - OM_MOVER);
        const Pose qpose = pose_of(m);
        for (int i = 0; i < 4; i++) {
            const float3 w = i == 0 ? f3(1, -1, -1) : i == 1 ? f3(-1, -1, 1) : i == 2 ? f3(-1, 1, -1) : f3(1, 1, 1);
            const float3 q = into(m.at, p + w * e);
            const float d = m.kind == M_PARROT ? parrot_distance(q, qpose) : person_distance(q, m.who, qpose);
            n += w * d;
        }
        n = normal3(n);
        const float3 lq = into(m.at, p), ln = into(f4(0, 0, 0, m.at.w), n);
        COUNT(C_MOVER_LOOK + m.kind);
        Surface s = m.kind == M_PARROT ? parrot_surface(lq, ln, qpose) : person_surface(lq, ln, m.who, qpose);
        if (o.scene == OP_DECK || o.scene == OP_BOAT) s.rough *= 0.62f;
        return op_light_surface(o, p, n, dir, s);
    }
    for (int i = 0; i < 4; i++) {
        const float3 w = i == 0 ? f3(1, -1, -1) : i == 1 ? f3(-1, -1, 1) : i == 2 ? f3(-1, 1, -1) : f3(1, 1, 1);
        n += w * op_world(p + w * e, o).x;
    }
    n = normal3(n);
    Surface s = op_surface(h.what, p, n, o);
    *wet = h.t < 40.0f ? s.wet * 0.45f : 0.0f;
    return op_light_surface(o, p, n, dir, s);
}

// ---- Pass 4: Mirror (Sea and Wet Quay) ----
FN float3 opening_mirror(Land l, Frame f, float x, float y, Hit seen, float wet, float3 kept)
{
    const OpenState o = op_state(l, f);
    const float3 dir = view_ray(f, x, y);
    const float3 p = f.eye + dir * seen.t;
    const bool sea = seen.what == THE_SEA;
    if (sea) COUNT(C_SEA);
    const float3 n = sea ? op_sea_normal(f, o, p.xz, seen.t) : f3(0, 1, 0);
    float3 rdir = reflect3(dir, n);
    rdir.y = g_abs(rdir.y) + 0.01f;
    rdir = normal3(rdir);
    float3 refl = op_sky(f, o, rdir) + op_beam(o, p, rdir, 140.0f);
    if (!sea) return mix3(kept, refl, wet);
    const float fresnel = 0.04f + 0.96f * g_pow(1.0f - g_sat(-dot3(dir, n)), 5.0f);
    const float3 deep = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? f3(0.032f, 0.042f, 0.075f)
        : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? f3(0.008f, 0.022f, 0.048f)
        : f3(0.010f, 0.022f, 0.032f);
    float3 c = mix3(deep * (1.0f + 0.8f * o.flash), refl, fresnel);
    // Warm lamp/moon glitter paths on the water
    const float3 key = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? normal3(f3(0.55f, 0.12f, -0.82f))
        : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? normal3(f3(-0.38f, 0.25f, -0.87f))
        : normal3(f3(0.15f, 0.35f, -0.92f));
    const float3 kcol = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? f3(1.6f, 0.82f, 0.35f)
        : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? f3(0.55f, 0.72f, 0.95f)
        : f3(0.32f, 0.40f, 0.52f) * o.flash;
    c += kcol * g_pow(g_sat(dot3(n, normal3(key - dir))), 90.0f) * 2.2f;
    // Whitecaps & storm foam
    if (o.storm > 0.15f) {
        const float fn = 0.6f * noise2(p.xz * 0.42f + f2(-o.clock * 0.6f, o.clock * 0.2f)) + 0.4f * noise2(p.xz * 1.4f + f2(-o.clock * 0.9f, 0.0f));
        const float foam = g_smooth(0.68f, 0.88f, fn) * o.storm;
        c = mix3(c, f3(0.34f, 0.40f, 0.46f) * (1.0f + 1.2f * o.flash), foam * 0.78f);
    }
    return c;
}

// ---- Pass 5: Air, Fog, Beam, Rain ----
FN float3 opening_air(Land l, Frame f, float x, float y, Hit h, float3 c)
{
    const OpenState o = op_state(l, f);
    const float3 dir = view_ray(f, x, y);
    const float depth = h.what == OM_NONE ? 180.0f : h.t;
    const float mist_k = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? 0.0045f : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? 0.0038f : 0.0068f;
    const float t = g_exp(-g_min(mist_k * depth, 8.0f));
    const float3 fog_col = (o.scene == OP_QUAY || o.scene == OP_KIKO) ? f3(0.45f, 0.28f, 0.26f)
        : (o.scene == OP_NIGHT || o.scene == OP_BRIDGE) ? f3(0.032f, 0.055f, 0.105f)
        : f3(0.045f, 0.062f, 0.088f) + f3(0.18f, 0.22f, 0.30f) * o.flash;
    c = c * t + fog_col * (1.0f - t);
    // Volumetric lighthouse beam
    c += op_beam(o, f.eye, dir, depth);
    // Soft glow halos around visible practical lamps & crashing bow spray mist on OP_ROCK
    if (o.scene == OP_QUAY) {
        const float3 lv = f3(-3.52f, 3.45f, -6.8f) - f.eye;
        const float al = dot3(lv, dir), h2 = g_max(dot3(lv, lv) - al * al, 0.0f);
        if (al > 0.0f && al < depth + 0.5f && h2 < 3.5f) c += f3(1.0f, 0.58f, 0.22f) * (g_exp(-h2 * 3.0f) * 0.34f);
    } else if (o.scene == OP_ROCK) {
        const float3 sp = f3(6.4f, 1.8f, -26.2f) - f.eye;
        const float al = dot3(sp, dir), h2 = g_max(dot3(sp, sp) - al * al, 0.0f);
        if (al > 0.0f && al < depth + 3.0f && h2 < 18.0f) {
            const float n = 0.55f + 0.45f * noise2(f2(dir.x * 16.0f + o.clock * 1.8f, dir.y * 14.0f - o.clock * 2.4f));
            c += f3(0.55f, 0.68f, 0.78f) * (g_exp(-h2 * 0.28f) * n * (0.48f + 0.45f * o.flash));
        }
    } else if (o.scene == OP_BOAT) {
        const float bob = 0.09f * g_sin(o.clock * 1.4f);
        const float3 lv = f3(-0.56f, 0.90f + bob, -3.82f) - f.eye;
        const float al = dot3(lv, dir), h2 = g_max(dot3(lv, lv) - al * al, 0.0f);
        if (al > 0.0f && al < depth + 0.4f && h2 < 0.8f) c += f3(1.0f, 0.58f, 0.20f) * (g_exp(-h2 * 9.0f) * 0.28f);
    }
    Frame rf = f;
    if (rf.storm > 0.5f) rf.storm = 0.48f;
    return weather_over(rf, x, y, c, depth, dir);
}
