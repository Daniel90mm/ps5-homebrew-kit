// From the game to the light: builds the tables of scene.h once, and fills Scene for every picture. Runs on the processor,
// C++17, clang (gpuc.h needs its vectors), no heap. Include the game (weather.h or view.h) before this. guides/renderer.md.
#pragma once
#include <string.h>
#include <algorithm>
#include "scene_tables.h"

namespace light {
using namespace isle;


static const float PIXEL_M = TILE_M / TILE;          // a pixel of the game in metres
enum { LAMP_HOUSE = LAMP_COUNT, LAMP_YOURS = LAMP_HOUSE + FOLK, LAMP_RADIO, LAMPS_USED };
static_assert(LAMPS_USED <= MOST_LAMPS, "too many lamps");

// The moves of cameras and people: closer to 'to' by the same share each second, whatever the length of a frame.
static float ease(float from, float to, float rate, float dt) { return to + (from - to) * expf(-rate * dt); }
static float wrap(float a) { return a - 2 * PI * floorf(a / (2 * PI) + 0.5f); }
static float ease_angle(float from, float to, float rate, float dt) { return from + wrap(to - from) * (1 - expf(-rate * dt)); }
static float smooth(float a, float b, float x) { return g_smooth(a, b, x); }

struct World {
    Island *to = nullptr;                            // the chip reads it too: plain memory on the laptop, the chip's on the PS5
    uint things = 0, built = ~0u;                    // built: which houses stood when the tables were made
    uint8_t distances[VOXELS_X * VOXELS_Y * VOXELS_Z];

    // ---- The land. The game's tiles come from a formula (world.h); the coast follows the same one, without the steps. ----
    static float shore(float tx, float ty)           // under 0.76 meadow, under 1 sand, over 1 sea
    {
        const double wave = 0.07 * sin(tx * 0.7) + 0.06 * cos(ty * 0.9 + tx * 0.3);
        const double main = pow((tx - 31) / 25.0, 2) + pow((ty - 24) / 17.5, 2) + wave, cape = pow((tx - 31.5) / 8.0, 2) + pow((ty - 8) / 5.5, 2) + wave / 2;
        return (float)fmin(main, cape);
    }
    static float raw_height(float x, float z)
    {
        const float tx = x / TILE_M - 0.5f, ty = z / TILE_M - 0.5f, e = shore(tx, ty);
        float h = e > 1 ? 0.10f - (e - 1) * 6.0f : 0.10f + 0.75f * smooth(1.0f, 0.74f, e);
        h += smooth(0.80f, 0.35f, e) * (0.30f + 1.5f * noise2(f2(x * 0.045f, z * 0.045f)));
        const float d = hypotf(x - 62.0f, (z - 12.0f) * 1.1f);
        h += 3.6f * smooth(17.0f, 5.0f, d) * smooth(1.02f, 0.72f, e);
        const float rock = hypotf(tx - SKERRY.x, (ty - SKERRY.y) * 1.1f) / 1.9f;
        return std::max(-3.9f, std::max(h, 0.95f * (1 - rock * rock)));
    }
    // Flat where people build, and dry where the game lets one walk: the coast is smooth, the game's tiles are not.
    float land_height(float x, float z) const
    {
        float h = raw_height(x, z);
        const auto level = [&](float cx, float cz, float wide, float deep, float soft) {
            const float out = hypotf(std::max(0.0f, fabsf(x - cx) - wide), std::max(0.0f, fabsf(z - cz) - deep));
            if (out < soft) h = g_mix(raw_height(cx, cz), h, smooth(0, soft, out));
        };
        level(62, 45, 10, 9, 5);                     // the square
        level(62, 13, 3.2f, 5.0f, 3);
        for (const House &one : HOUSES) level(one.x * TILE_M + 4, one.y * TILE_M + 3, 4.0f, 4.0f, 3);
        level(SIXTH.x * TILE_M + 4, SIXTH.y * TILE_M + 3, 3.6f, 3.4f, 2.5f);
        const int tx = (int)floorf(x / TILE_M), ty = (int)floorf(z / TILE_M);
        for (int i = 0; i < 9 && h < 0.06f; i++) {
            const int ox = tx + i % 3 - 1, oy = ty + i / 3 - 1;
            if (!game->world.walkable(ox, oy) || game->world.ground[oy][ox] == DOCK) continue;
            const float cx = (ox + 0.5f) * TILE_M, cz = (oy + 0.5f) * TILE_M;
            h = std::max(h, 0.06f - 0.45f * hypotf(std::max(0.0f, fabsf(x - cx) - 1.0f), std::max(0.0f, fabsf(z - cz) - 1.0f)));
        }
        return h;
    }
    bool dock(int x, int y) const { return game->world.inside(x, y) && game->world.ground[y][x] == DOCK; }
    float dock_top(int x, int y) const { float top = 0.72f; for (int i = 0; i < 9; i++) top = std::max(top, land_height((x + 0.5f * (i % 3)) * TILE_M, (y + 0.5f * (i / 3)) * TILE_M) + 0.07f); return top; }
    float walk_height(float x, float z) const        // where feet are
    {
        const float h = height_at(land_of(to), f2(x, z));
        const int tx = (int)(x / TILE_M), ty = (int)(z / TILE_M);
        return dock(tx, ty) ? std::max(h, dock_top(tx, ty)) : std::max(h, -0.3f);
    }

    void make_ground()
    {
        static const uint8_t KINDS = 3;
        const auto kind = [&](int x, int y, int what) {
            const uint8_t g = game->world.inside(x, y) ? game->world.ground[y][x] : (uint8_t)SEA;
            const bool square = View::cobbled(x, y);
            if (what == 0) return g == ROAD || g == HOUSE || g == TOWER || g == STALLTILE ? 1.0f : 0.0f;
            if (what == 1) return square ? 1.0f : 0.0f;
            return g == SEA || g == SAND || g == DOCK ? 1.0f : 0.0f;
        };
        for (int z = 0; z < GROUND_Z; z++)
            for (int x = 0; x < GROUND_X; x++) {
                const float wx = x * GROUND_M, wz = z * GROUND_M;
                const float tx = wx / TILE_M - 0.5f + 0.5f * (noise2(f2(wx * 0.6f, wz * 0.6f)) - 0.5f), ty = wz / TILE_M - 0.5f + 0.5f * (noise2(f2(wx * 0.6f + 90, wz * 0.6f)) - 0.5f);
                const int ix = (int)floorf(tx), iy = (int)floorf(ty);
                const float u = smooth(0.1f, 0.9f, tx - ix), v = smooth(0.1f, 0.9f, ty - iy);
                float w[KINDS];
                for (int k = 0; k < KINDS; k++) w[k] = g_mix(g_mix(kind(ix, iy, k), kind(ix + 1, iy, k), u), g_mix(kind(ix, iy + 1, k), kind(ix + 1, iy + 1, k), u), v);
                const float well = hypotf(wx - (WELL_AT.x + 1) * TILE_M, wz - (WELL_AT.y + 1) * TILE_M);
                const float h = land_height(wx, wz) - 0.05f * w[0] - (well < 1.0f ? 1.6f : 0);  // its shaft
                to->ground[z * GROUND_X + x] = (uint)(g_clamp((h + 4) / 16, 0, 1) * 65535 + 0.5f) | (uint)(w[0] * 63) << 16 | (uint)(w[1] * 31) << 22 | (uint)(w[2] * 31) << 27;
            }
    }

    // ---- What stands on it ----
    void put(uint kind, uint style, float x, float y, float z, float turn, float radius, float height)
    {
        if (things == MOST_THINGS) return;
        Solid &t = to->things[things++];
        t.at = f4(x, y, z, turn), t.radius = radius, t.height = height, t.kind = kind, t.style = style;
    }
    void make_things()
    {
        things = 0;
        const Game &g = *game;
        const auto ground = [&](float x, float z) { return height_at(land_of(to), f2(x, z)); };
        const auto middle = [&](Spot s) { return f2((s.x + 0.5f) * TILE_M, (s.y + 0.5f) * TILE_M); };
        for (int i = 0; i < FOLK; i++)
            if (g.s.t.gone != i) { const float x = HOUSES[i].x * TILE_M + 4, z = HOUSES[i].y * TILE_M + 3; put(A_HOUSE, i, x, ground(x, z), z, 0, 5.5f, 7.6f); }
        if (g.s.t.sixth && g.dead()) { const float x = SIXTH.x * TILE_M + 4, z = SIXTH.y * TILE_M + 3; put(A_HOUSE, 5, x, ground(x, z), z, 0, 5.5f, 7.6f); }
        put(A_TOWER, 0, 62, ground(62, 13), 13, TOWER_TURN, 4.1f, 19.3f);
        put(A_WELL, 0, WELL_AT.x * TILE_M + 2, ground(WELL_AT.x * TILE_M + 5, WELL_AT.y * TILE_M + 2), WELL_AT.y * TILE_M + 2, 0.35f, 2.1f, 3.5f);
        for (int who : {BEA, OTTO}) { const float2 p = middle({WORK[who].x + 1, WORK[who].y - 1}); put(who == BEA ? A_STALL : A_ANVIL, 0, p.x, ground(p.x, p.y), p.y, who == BEA ? 0 : 0.5f, who == BEA ? 1.5f : 0.8f, 2.7f); }
        for (int i = 0; i < LAMP_COUNT; i++) { const float2 p = middle(LAMPS[i]); put(A_LAMP, i, p.x, ground(p.x, p.y), p.y, 0.3f * i, 0.45f, 3.2f); }
        { const float2 p = middle(HULL); put(A_HULL, 0, p.x, ground(p.x, p.y) - 0.12f, p.y, 0.25f, 2.4f, 1.0f); }
        put(::A_BOAT, 0, 55.6f * TILE_M, -0.18f, 26.2f * TILE_M, 0.12f, 2.4f, 1.0f);
        { const float2 p = middle(RADIO_SPOT); put(A_RADIO, 0, p.x, ground(p.x, p.y), p.y, 0.6f, 0.7f, 1.8f); }
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++) {
                const uint8_t what = g.world.ground[y][x];
                const uint r = hash2(x, y);
                const float2 p = middle({x, y});
                const float dx = 0.5f * (unit(r) - 0.5f), dz = 0.5f * (unit(r * 5) - 0.5f);
                if (what == TREETILE) {
                    const bool giant = x == BIG_TREE.x && y == BIG_TREE.y;
                    if (giant) put(A_GIANT, 1, p.x, ground(p.x, p.y), p.y, 0, 5.6f, 10.9f);
                    else put(r % 5 < 2 ? A_PINE : A_TREE, r % 1000, p.x + dx, ground(p.x + dx, p.y + dz), p.y + dz, unit(r * 3) * 6.28f, 2.2f, 5.9f);
                } else if (what == ROCKTILE) put(A_ROCK, r % 8, p.x, ground(p.x, p.y), p.y, unit(r) * 6.28f, 1.35f, 1.2f);
                else if (what == DOCK) {
                    const auto open = [&](int ox, int oy) { return g.world.inside(x + ox, y + oy) && g.world.ground[y + oy][x + ox] == SEA; };
                    put(A_DOCK, (open(0, -1) && x % 2 ? 1 : 0) | (open(0, 1) && x % 2 ? 2 : 0), p.x, dock_top(x, y) - 0.06f, p.y, 0, 1.6f, 0.8f);
                }
            }
    }

    // For each tile what may be nearest to a point on it that is less than 0.8 m from something.
    void make_cells()
    {
        memset((void *)to->cells, 0, sizeof to->cells);
        for (uint i = 0; i < things; i++) {
            const Solid &t = to->things[i];
            const float reach = t.radius + 0.85f;
            for (int z = std::max(0, (int)((t.at.z - reach) / TILE_M)); z <= std::min(TILES_Z - 1, (int)((t.at.z + reach) / TILE_M)); z++)
                for (int x = std::max(0, (int)((t.at.x - reach) / TILE_M)); x <= std::min(TILES_X - 1, (int)((t.at.x + reach) / TILE_M)); x++) {
                    const float ox = std::max(0.0f, fabsf(t.at.x - (x + 0.5f) * TILE_M) - 1), oz = std::max(0.0f, fabsf(t.at.z - (z + 0.5f) * TILE_M) - 1);
                    if (ox * ox + oz * oz > reach * reach) continue;
                    uint16_t *c = (uint16_t *)&to->cells[z * TILES_X + x];
                    int n = 0;
                    while (n < 8 && c[n]) n++;
                    if (n < 8) c[n] = (uint16_t)(i + 1); else crowded++;
                }
        }
    }
    int crowded = 0;                                 // things that found no room in a tile: must stay 0

    static uint8_t in_byte(float d) { return (uint8_t)g_clamp((d + 0.8f) * 25.0f + 0.5f, 0, 255); }
    // Every thing where it matters, then the ground too. Far from a thing its bounds are enough: never too far.
    void make_volume()
    {
        const Land l = land_of(to);
        const Frame still = {};
        memset(distances, 255, sizeof distances);
        const float most = 9.4f;
        for (uint i = 0; i < things; i++) {
            const Solid &t = to->things[i];
            const float reach = t.radius + most, low = t.at.y - (t.kind == A_DOCK ? 0.3f : 0.0f), high = t.at.y + t.height;
            const auto from = [&](float a) { return std::max(0, (int)ceilf(a / VOXEL_M)); };
            const auto until = [&](float a, int n) { return std::min(n - 1, (int)(a / VOXEL_M)); };
            for (int z = from(t.at.z - reach); z <= until(t.at.z + reach, VOXELS_Z); z++)
                for (int x = from(t.at.x - reach); x <= until(t.at.x + reach, VOXELS_X); x++) {
                    const float side = hypotf(x * VOXEL_M - t.at.x, z * VOXEL_M - t.at.z) - t.radius;
                    if (side > most) continue;
                    for (int y = from(low - most); y <= until(high + most, VOXELS_Y); y++) {
                        const float py = y * VOXEL_M, up = std::max(low - py, py - high);
                        float d = side > 0 && up > 0 ? hypotf(side, up) : std::max(side, up);
                        uint8_t &byte = distances[x + VOXELS_X * (y + VOXELS_Y * z)];
                        if (in_byte(d) >= byte) continue;
                        if (d < 1.5f) d = thing_distance(l, still, t, f3(x * VOXEL_M, py, z * VOXEL_M));
                        byte = std::min(byte, in_byte(d));
                    }
                }
        }
        pack(to->solid);
        for (int z = 0; z < VOXELS_Z; z++)
            for (int x = 0; x < VOXELS_X; x++) {
                const float h = std::max(0.0f, height_at(l, f2(x * VOXEL_M, z * VOXEL_M)));
                float steep = 0;
                for (int k = 0; k < 9; k++) steep = std::max(steep, fabsf(std::max(0.0f, height_at(l, f2((x + k % 3 - 1) * VOXEL_M, (z + k / 3 - 1) * VOXEL_M))) - h) / VOXEL_M);
                const float lean = 0.95f / sqrtf(1 + steep * steep);
                for (int y = 0; y < VOXELS_Y; y++) { uint8_t &byte = distances[x + VOXELS_X * (y + VOXELS_Y * z)]; byte = std::min(byte, in_byte((y * VOXEL_M - h) * lean)); }
            }
        // Height over the ground is not the distance to a cliff beside it: no voxel may be further off than a neighbour plus the way there.
        for (int turn = 0; turn < 2; turn++)
            for (int n = 0; n < VOXELS_X * VOXELS_Y * VOXELS_Z; n++) {
                const int i = turn ? VOXELS_X * VOXELS_Y * VOXELS_Z - 1 - n : n, way = turn ? 1 : -1;
                const int x = i % VOXELS_X, y = i / VOXELS_X % VOXELS_Y, z = i / (VOXELS_X * VOXELS_Y);
                int least = distances[i];
                for (int k = 0; k < 13; k++) {       // the 13 neighbours this sweep has already passed
                    const int a = k % 3 - 1, b = k / 3 % 3 - 1, c = k / 9 - 1, ox = x - way * a, oy = y - way * b, oz = z - way * c;
                    if (ox < 0 || oy < 0 || oz < 0 || ox >= VOXELS_X || oy >= VOXELS_Y || oz >= VOXELS_Z) continue;
                    const int far = abs(a) + abs(b) + abs(c);
                    least = std::min(least, distances[ox + VOXELS_X * (oy + VOXELS_Y * oz)] + (far == 1 ? 11 : far == 2 ? 16 : 20));
                }
                distances[i] = (uint8_t)least;
            }
        pack(to->volume);
    }
    void pack(uint2 *volume) const                   // the 8 corners of each voxel in one place, so that the chip reads once
    {
        for (int z = 0; z < VOXELS_Z; z++)
            for (int y = 0; y < VOXELS_Y; y++)
                for (int x = 0; x < VOXELS_X; x++) {
                    const auto at = [&](int i, int j, int k) { return (uint)distances[std::min(x + i, VOXELS_X - 1) + VOXELS_X * (std::min(y + j, VOXELS_Y - 1) + VOXELS_Y * std::min(z + k, VOXELS_Z - 1))]; };
                    uint2 &c = volume[x + VOXELS_X * (y + VOXELS_Y * z)];
                    c.x = at(0, 0, 0) | at(1, 0, 0) << 8 | at(0, 1, 0) << 16 | at(1, 1, 0) << 24;
                    c.y = at(0, 0, 1) | at(1, 0, 1) << 8 | at(0, 1, 1) << 16 | at(1, 1, 1) << 24;
                }
    }

    // ---- Each picture ----
    const Game *game = nullptr;
    struct Body { bool known = false; float x = 0, z = 0, y = 0, turn = 0, phase = 0, speed = 0, head = 0, nod = 0, arm = 0, mouth = 0; } bodies[MOST_MOVERS];
    float lamp_now[MOST_LAMPS] = {}, door[8] = {}, fog = 0, storm = 0, wind = 2, exposure = 1, letterbox = 0, talked = 0, lamp_up = 0, talk_gap = 1.5f;
    float3 eye = {}, target = {};
    float perch = 1, lean = 0;                       // Kiko: 0 in the air to 1 on your shoulder, and how far he leans forward
    float zoom = 1.7f, boom = 3.4f, turn = 0, tilt = 0;
    int intro_scene = -1, intro_page = -1;
    float intro_scene_at = 0, intro_page_at = 0;
    template <class G> auto pitch_of(const G &g, int) -> decltype((float)g.pitch) { return g.pitch; }
    template <class G> float pitch_of(const G &, long) const { return tilt; }   // a game from before it could look up
    enum Shot { NO_SHOT, WALK, SPEAK, FAR_OUT } shot = NO_SHOT;
    float blend_ = 1;                                // how far the camera is on its way from the last shot, 0 to 1
    float3 old_eye = {}, old_target = {}, you_was = {};
    float hidden = 0;                                // seconds that something has stood between the camera and the player
    uint cuts = 0;                                   // how often it jumped to the near side of that on purpose
    float shoulder = 0.42f;                          // the camera looks past the player on the right
    float old_zoom = 1.7f, side = 1;
    uint number = 0;

    // Makes everything that changes only when a house comes or goes: about half a second on the laptop.
    void build(Island &island, const Game &g)
    {
        to = &island, game = &g;
        memset((void *)&to->scene, 0, sizeof to->scene);
        make_ground(), crowded = 0, make_things(), make_cells(), make_volume();
        built = signature(g);
    }
    static uint signature(const Game &g) { return (uint)(g.s.t.gone + 2) | (g.s.t.sixth && g.dead() ? 64u : 0u); }

    float clear(float3 p) const { return volume_at(land_of(to), p); }
    // How far the camera may go from here before it is less than 'room' from a wall.
    float reach(float3 from, float3 way, float far, float room) const
    {
        room = std::min(room, clear(from) * 0.8f);   // it may start close to a wall
        for (float t = 0.05f; t < far;) { const float d = clear(from + way * t) - room; if (d < 0.02f) return t; t += std::max(0.05f, d * 0.8f); }
        return far;
    }

    Mover &mover(uint kind, uint who, float radius, float height)
    {
        Scene &s = to->scene;
        Mover &m = s.mover[s.movers < MOST_MOVERS ? s.movers++ : MOST_MOVERS - 1];
        memset((void *)&m, 0, sizeof m);
        m.kind = kind, m.who = who, m.radius = radius, m.height = height;
        return m;
    }
    // A body that walks: its feet follow its way, and it turns like something that has weight.
    void person(int slot, int who, float gx, float gy, float want, float3 look_at, bool looks, float loud, bool speaks, float dt)
    {
        Body &b = bodies[slot];
        const float x = gx * PIXEL_M, z = gy * PIXEL_M;
        if (!b.known || hypotf(x - b.x, z - b.z) > 2) b = Body(), b.known = true, b.x = x, b.z = z, b.turn = want, b.y = walk_height(x, z);
        const float dx = x - b.x, dz = z - b.z, gone = hypotf(dx, dz);
        b.speed = ease(b.speed, gone > 0.2f * dt ? 1 : 0, 9, dt);
        b.phase = fmodf(b.phase + std::min(gone * PI / 0.85f, 15.0f * dt), 2 * PI);
        b.x = x, b.z = z, b.y = ease(b.y, walk_height(x, z), 14, dt);
        b.turn = ease_angle(b.turn, want, 9, dt);
        const float3 head = f3(x, b.y + 1.5f, z), w = look_at - head;
        const float aim = looks ? wrap(atan2f(w.x, w.z) - b.turn) : 0;
        const bool can = looks && fabsf(aim) < 1.9f;
        const float t = game->time;
        b.head = ease(b.head, can ? g_clamp(aim, -0.95f, 0.95f) : 0.10f * sinf(t * 0.4f + who * 2), 5, dt);
        b.nod = ease(b.nod, can ? g_clamp(-atan2f(w.y, hypotf(w.x, w.z)), -0.4f, 0.4f) : 0, 5, dt);
        b.mouth = ease(b.mouth, loud, 26, dt);
        b.arm = ease(b.arm, speaks ? g_sat(0.45f + 0.55f * sinf(t * 1.1f + who)) : 0, 3.5f, dt);
        Mover &m = mover(M_PERSON, who, 0.62f, 2.0f);
        const float beat = fmodf(t * 0.31f + who * 0.37f, 1.0f), breath = 0.006f * sinf(t * 1.7f + who);
        m.at = f4(x, b.y + breath, z, b.turn);
        m.pose = f4(b.phase, b.speed, b.mouth, beat < 0.035f ? 1 : 0);
        const float nod = b.nod + 0.05f * b.mouth * sinf(t * 5.0f);
        m.mind = f4(0, b.arm, b.head + 0.05f * sinf(t * 0.9f + who) * (speaks ? 1 : 0.3f), nod);
    }

    // Fills Scene for one of the 8 opening scenes (13 pages, AT_QUAY to AT_BOAT) drawn in 3D by scene_opening.h.
    void update_opening(const Game &g)
    {
        Scene &s = to->scene;
        Frame &f = s.frame;
        const int page = std::max(0, std::min(g.page, INTROS - 1));
        const Coming &c = COMING[page];
        const int sc = c.scene;
        if (page != intro_page || g.time < intro_page_at) intro_page = page, intro_page_at = g.time;
        if (sc != intro_scene || g.time < intro_scene_at) intro_scene = sc, intro_scene_at = g.time;
        int part = 0;
        for (int i = page; i > 0 && COMING[i - 1].scene == sc; i--) part++;
        const float pt = g.time - intro_page_at, st = g.time - intro_scene_at;
        const float talk_len = (strlen(c.one) + strlen(c.two)) / 15.0f;
        const bool speaking = c.voice != TELLS && pt < talk_len;
        s.spare[0] = (uint)(sc + 1) | ((uint)part << 4) | (speaking ? 256u : 0u) | ((uint)page << 12);
        s.spare[1] = g_bits(st);
        s.movers = 0; s.lamps = 0; s.glow = 0; s.burning = 0; s.classic = 0;
        s.lit = (sc == AT_NIGHT || sc == AT_BRIDGE || (sc == AT_STORM && st < LIGHT_DIES)) ? 1u : 0u;
        s.focus = f4(pt, st, 0.0f, 0.12f);
        f.time = fmodf(g.time, 4096.0f);
        f.number = number++;
        f.seed = Game::sum(g.s.id) + g.s.days;
        f.storm = (sc == AT_STORM || sc == AT_ROCK || sc == AT_DECK || sc == AT_BOAT) ? 0.92f : 0.0f;
        f.fog = (sc == AT_QUAY || sc == AT_KIKO) ? 0.12f : f.storm > 0 ? 0.25f : 0.08f;
        f.wind = f.storm > 0 ? 12.0f : 2.0f;
        f.exposure = (sc == AT_QUAY || sc == AT_KIKO) ? 0.95f : (sc == AT_NIGHT || sc == AT_BRIDGE) ? 1.15f : 1.05f;
        // Camera per scene (camera near (0, y, 0) looking roughly along -z; +x is screen right, +y is up).
        float3 cam_eye = f3(0, 2.0f, 0), cam_to = f3(0, 2.0f, -10.0f);
        float cam_zoom = 1.65f;
        if (sc == AT_QUAY) cam_eye = f3(0.0f, 2.25f, 0.0f), cam_to = f3(0.5f, 2.0f, -14.0f), cam_zoom = 1.55f;
        else if (sc == AT_KIKO) cam_eye = f3(0.0f, 0.88f, 0.0f), cam_to = f3(0.0f, 0.92f, -1.55f), cam_zoom = 1.95f;
        else if (sc == AT_NIGHT) cam_eye = f3(0.0f, 4.4f, 0.0f), cam_to = f3(2.2f, 3.2f, -38.0f), cam_zoom = 1.62f;
        else if (sc == AT_BRIDGE) cam_eye = f3(0.0f, 1.56f, 0.0f), cam_to = f3(0.25f, 1.48f, -3.0f), cam_zoom = 1.52f;
        else if (sc == AT_STORM) cam_eye = f3(0.0f, 4.2f, 0.0f), cam_to = f3(2.0f, 3.0f, -35.0f), cam_zoom = 1.62f;
        else if (sc == AT_ROCK) cam_eye = f3(0.0f, 3.6f, 0.0f), cam_to = f3(2.6f, 2.2f, -28.0f), cam_zoom = 1.72f;
        else if (sc == AT_DECK) cam_eye = f3(0.0f, 1.38f, 0.0f), cam_to = f3(0.0f, 1.32f, -1.92f), cam_zoom = 2.05f;
        else if (sc == AT_BOAT) cam_eye = f3(0.0f, 1.98f, 0.0f), cam_to = f3(-0.15f, 1.08f, -5.2f), cam_zoom = 1.52f;
        const float3 ahead = normal3(cam_to - cam_eye);
        f.eye = cam_eye;
        f.right = normal3(cross3(ahead, f3(0, 1, 0)));
        f.up = cross3(f.right, ahead);
        f.forward = ahead * cam_zoom;
    }

    // loud: how loud the one who speaks is now, 0 to 1; under 0: nobody knows, so the mouth follows the letters.
    void update(const Game &g, float dt, float loud = -1)
    {
        game = &g;
        if (g.screen == INTRO) { update_opening(g); return; }
        to->scene.spare[0] = 0; to->scene.spare[1] = 0;
        intro_scene = -1; intro_page = -1;
        if (signature(g) != built) build(*to, g);     // while the picture is dark: a house has gone, or the sixth one stands
        Scene &s = to->scene;
        Frame &f = s.frame;
        const float now = g.time;
        const bool dead = g.dead(), title = g.screen == TITLE, over = g.screen == ENDING;
        const bool talk = (g.screen == TALK || g.screen == KEYS) && !g.low.on;
        const isle::Weather air = isle::weather(g);
        const bool first = number == 0;
        const float slow = first ? 1000.0f : 0.8f;

        // Time and air
        const float day = title ? 0.772f : (float)g.s.day;
        const float a = (day - 0.25f) * 2 * PI;
        f.day = day, f.time = fmodf(now, 4096.0f), f.number = number, f.seed = Game::sum(g.s.id) + g.s.days;
        f.sun = normal3(f3(cosf(a), sinf(a), 0.40f)), f.moon = normal3(f3(-cosf(a), std::max(0.35f, -sinf(a)), -0.25f));
        fog = ease(fog, title ? 0.12f : dead ? 0.55f : std::max(air.fog, g.dark() ? 0.16f : 0.05f), slow, dt);
        storm = ease(storm, title ? 0 : air.rain, slow, dt);
        wind = ease(wind, dead ? 0.3f : 1.5f + 13 * air.wind, slow, dt);
        f.fog = fog, f.storm = storm, f.wind = wind;
        const float up = f.sun.y;
        float open = g_mix(3.5f, 1.65f, smooth(-0.34f, -0.04f, up));
        open = g_mix(open, 0.72f, smooth(-0.04f, 0.45f, up)) * (1 + 0.5f * storm) * (dead ? 0.62f : 1);
        exposure = ease(exposure, open, slow, dt), f.exposure = exposure;

        // Lamps
        s.lamps = LAMPS_USED;
        const double hour = title ? 18.55 : g.hour();
        const bool evening = hour >= 18.5 || hour < 6.5;
        const auto lamp = [&](int i, float3 at, float reach_, float3 color, float want, float rate, uint shadeless) {
            lamp_now[i] = ease(lamp_now[i], want, first ? 1000.0f : rate, dt);
            const float flame = lamp_now[i] * (0.94f + 0.06f * sinf(now * 9 + i * 2.1f) * sinf(now * 5.3f + i));
            s.lamp[i].at = f4(at.x, at.y, at.z, reach_), s.lamp[i].color = f4(color.x * flame, color.y * flame, color.z * flame, (float)shadeless);
        };
        const float3 amber = f3(1.0f, 0.47f, 0.145f);
        int nearest = -1;
        for (int i = 0; i < LAMP_COUNT; i++) if (nearest < 0 || Game::far(g.s.x, g.s.y, Game::centre(LAMPS[i].x), Game::centre(LAMPS[i].y)) < Game::far(g.s.x, g.s.y, Game::centre(LAMPS[nearest].x), Game::centre(LAMPS[nearest].y))) nearest = i;
        for (int i = 0; i < LAMP_COUNT; i++) {
            const float x = (LAMPS[i].x + 0.5f) * TILE_M, z = (LAMPS[i].y + 0.5f) * TILE_M;
            float want = evening && !(dead && hour > 0.1 + View::mix(LAMPS[i].x * TILE, LAMPS[i].y) % 70 / 100.0) ? 1 : 0;
            if (i == nearest && g.director.lampFlicker > 0.02f && want > 0) want = sinf(now * 43) * 0.55f + sinf(now * 79) * 0.45f < -0.25f ? 0.1f : 0.8f;
            lamp(i, f3(x, height_at(land_of(to), f2(x, z)) + 2.62f, z), 14, amber * 3.1f, want, 14, 0);
        }
        for (int i = 0; i < 6; i++) {
            const bool there = i < FOLK ? g.s.t.gone != i : g.s.t.sixth && dead;
            const float lit = there && (i == 5 || ((g.s.won || hour < 23.2 + i * 0.16) && evening && !dead)) ? 1 : 0;
            if (i < FOLK) {
                const float x = HOUSES[i].x * TILE_M + 4, z = HOUSES[i].y * TILE_M + 3;
                lamp(LAMP_HOUSE + i, f3(x + 1.25f, height_at(land_of(to), f2(x, z)) + 1.55f, z + 3.35f), 9, f3(1.0f, 0.50f, 0.17f) * 1.05f, lit, 1.5f, 0);
                bool passing = g.screen == DOOR && g.near_(doorstep(i), 30);
                for (const Actor &who : g.folk) if (who.moving && Game::far(who.x, who.y, Game::centre(doorstep(i).x), Game::centre(doorstep(i).y)) < 13) passing = true;
                door[i] = ease(door[i], passing ? 1 : 0, 5, dt);
            }
            s.house[i] = f4(i < FOLK ? lamp_now[LAMP_HOUSE + i] : lit, door[i], 0, 0);
        }
        const bool caught = g.screen == CAUGHT && g.caught > -0.7f;
        const float px = g.s.x * PIXEL_M, pz = g.s.y * PIXEL_M, py = walk_height(px, pz);
        {
            // Your own small lamp, at your right hand. While you talk it is held up to the other face, as in a film.
            const float h = bodies[0].turn, ahead = lamp_up * std::max(0.42f, talk_gap - 1.0f) + (1 - lamp_up) * 0.42f, aside = 0.42f + 0.35f * lamp_up;
            lamp_up = ease(lamp_up, talk ? 1 : 0, 3, dt);
            lamp(LAMP_YOURS, f3(px + sinf(h) * ahead - cosf(h) * aside, py + 0.98f + 0.75f * lamp_up, pz + cosf(h) * ahead + sinf(h) * aside), 8, f3(1.0f, 0.60f, 0.30f) * (0.85f - 0.42f * lamp_up),
                 title || caught ? 0 : g.dark() || talk ? 1 : 0, 3, 1);
            const float x = (RADIO_SPOT.x + 0.5f) * TILE_M, z = (RADIO_SPOT.y + 0.5f) * TILE_M;
            lamp(LAMP_RADIO, f3(x + 0.1f, height_at(land_of(to), f2(x, z)) + 0.7f, z + 0.35f), 4, f3(1.0f, 0.5f, 0.15f) * 0.10f, evening ? 1 : 0, 3, 0);
        }

        // The lighthouse: its lamp goes round in seven seconds, as in view.h
        const Solid *tower = nullptr;
        for (uint i = 0; i < things && !tower; i++) if (to->things[i].kind == A_TOWER) tower = &to->things[i];
        s.lit = g.s.won ? 1 : 0;
        f.beam = s.lit ? fmodf(now * 0.9f, 2 * PI) : -1;
        const float3 b = normal3(f3(cosf(now * 0.9f), -0.055f, sinf(now * 0.9f)));
        s.beam_from = f4(tower->at.x, tower->at.y + TOWER_LAMP, tower->at.z, 0), s.beam_dir = f4(b.x, b.y, b.z, 1.15f);

        // Everybody. The player is mover 0: the lamp in your hand throws no shadow of you.
        s.movers = 0;
        const int who = g.c.who;
        const bool speaks = talk && !g.c.line.empty() && g.c.shown < g.c.line.size();
        if (loud < 0) loud = speaks ? g_sat(0.30f + 0.75f * sinf(now * 17) * sinf(now * 7.3f + 1) + 0.25f * sinf(now * 29)) : 0;
        // The game lets people stand toe to toe. Here they keep an arm's length, unless a wall is behind them.
        const auto apart = [&](const Actor &a) {
            const float dx = a.x * PIXEL_M - px, dz = a.y * PIXEL_M - pz, gap = hypotf(dx, dz), out = 1.05f / std::max(gap, 0.05f);
            const float2 far = f2(px + dx * out, pz + dz * out), is = f2(a.x * PIXEL_M, a.y * PIXEL_M);
            return gap < 1.05f && clear(f3(far.x, walk_height(far.x, far.y) + 1.0f, far.y)) > 0.30f ? far : is;
        };
        float sx = px, sz = pz - 1.5f;               // where the one you talk to stands
        if (talk) {
            const float2 there = apart(g.c.fake || who >= FOLK ? g.other : g.folk[who]);
            if (g.c.fake || who < FOLK) sx = there.x, sz = there.y;
            else sx = g.kiko.x * PIXEL_M, sz = (g.kiko.y + 19) * PIXEL_M;
        }
        const float3 your_head = f3(px, py + 1.45f, pz), their_head = f3(sx, walk_height(sx, sz) + (talk && who >= FOLK && !g.c.fake ? 1.7f : 1.5f), sz);
        static const float FACING[4] = {0, PI, -PI / 2, PI / 2};
        float want = g.view3d ? atan2f(cosf(g.yaw), sinf(g.yaw)) : FACING[g.face & 3];
        if (g.walking && hypotf(g.playerVx, g.playerVy) > 1) want = atan2f(g.playerVx, g.playerVy);
        if (talk) want = atan2f(sx - px, sz - pz);
        if (!title) person(0, FOLK, g.s.x, g.s.y, want, their_head, talk, 0, false, dt);
        for (int i = 0; i < FOLK && !title; i++) {
            if (g.inside(i) || g.s.t.gone == i) { bodies[1 + i].known = false; continue; }
            const Actor &one = g.folk[i];
            const bool mine = talk && who == i && !g.c.fake;
            float face = FACING[one.face & 3];
            if (mine) face = atan2f(px - sx, pz - sz);
            const bool close = Game::far(one.x, one.y, g.s.x, g.s.y) < 34;
            const uint slot = s.movers;
            const float2 there = apart(one);
            person(1 + i, i, there.x / PIXEL_M, there.y / PIXEL_M, face, your_head, mine || close, mine ? loud : 0, mine && speaks, dt);
            if (mine) {                              // the feeling is in the face, the mouth, the head and the shaking
                static const float LIPS[FEELS] = {0, 0.30f, 0.16f, 0, 0.14f, 0.60f}, NOD[FEELS] = {0, 0, 0.06f, 0.22f, -0.04f, -0.08f};
                Mover &m = s.mover[slot];
                m.mind.x = (float)g.c.feel, m.pose.z = std::max(m.pose.z, LIPS[g.c.feel]), m.mind.w += NOD[g.c.feel];
                if (g.c.feel == AFRAID || g.c.feel == ANGRY) m.mind.z += (g.c.feel == AFRAID ? 0.022f : 0.012f) * sinf(now * 28);
            }
        }
        if (g.otherWho >= 0 && !title) person(6, g.otherWho, g.other.x, g.other.y, atan2f(px - g.other.x * PIXEL_M, pz - g.other.y * PIXEL_M), your_head, true, talk && g.c.fake ? loud : 0, false, dt);
        const auto tall = [&](float gx, float gy, bool blinks) {
            const float x = gx * PIXEL_M, z = gy * PIXEL_M;
            Mover &m = mover(M_TALL, 0, 0.75f, 4.0f);
            m.at = f4(x, walk_height(x, z), z, atan2f(px - x, pz - z)), m.pose.w = blinks ? 1 : 0;
        };
        if (!title && g.thing.on && (g.stare < g.nerve() - 0.5f || (int)(now * 16) % 3)) tall(g.thing.x, g.thing.y, fmodf(now, 5.3f) < 0.15f);
        if (!title && g.sign.on) tall(g.sign.x, g.sign.y, false);
        if (!title && g.s.t.gone != PARROT_ID) {
            Body &k = bodies[7];
            const float x = g.kiko.x * PIXEL_M, z = (g.kiko.y + 19) * PIXEL_M, dx = x - k.x, dz = z - k.z, gone = hypotf(dx, dz);
            const bool sits = !g.kiko.mode && !g.kiko.pointing && !g.running && !(talk && who >= FOLK);
            if (!k.known) k.known = true, k.y = py + 1.5f, perch = sits, k.turn = bodies[0].turn;
            else if (perch > 0.6f) k.turn = ease_angle(k.turn, bodies[0].turn, 9, dt);
            else if (gone > 0.3f * dt) k.turn = ease_angle(k.turn, atan2f(dx, dz), 8, dt);
            else k.turn = ease_angle(k.turn, atan2f(px - x, pz - z), 3, dt);
            k.x = x, k.z = z, k.y = ease(k.y, walk_height(x, z) + 1.45f, 4, dt), k.phase = fmodf(k.phase + dt * (gone > 0.3f * dt ? 22 : 15), 2 * PI);
            perch = g_clamp(perch + dt * (sits ? 1.1f : -2.0f), 0, 1);
            lean = ease(lean, gone > 0.5f * dt ? 1.05f : 0.45f, 5, dt);
            const Body &you = bodies[0];
            const float on = smooth(0, 0.85f, perch), h = you.turn, fly = 1 - smooth(0.7f, 1.0f, perch), size = person_size(FOLK);
            const float3 seat = f3(you.x + 0.232f * size * cosf(h), you.y + (1.268f + 0.03f * fabsf(cosf(you.phase)) * you.speed) * size, you.z - 0.232f * size * sinf(h));
            Mover &m = mover(M_PARROT, 0, 0.40f, 0.52f);
            const float3 at = mix3(f3(x, k.y + 0.05f * sinf(now * 4), z), seat, on);
            const bool mine = talk && who >= FOLK;
            m.at = f4(at.x, at.y, at.z, k.turn), m.pose = f4(k.phase, fly, mine ? loud : 0, fmodf(now * 0.27f, 1.0f) < 0.03f);
            m.mind = f4(mine ? (float)g.c.feel : 0, 0, 0.5f * sinf(now * 0.7f) * (1 - fly), lean * fly);
            if (talk && who < FOLK && (perch < 0.9f || side < 0)) s.movers--;  // not in front of the face that speaks
        }
        for (int i = 0; i < FINDS && !title; i++) {
            if (g.s.found & 1 << i || s.movers >= MOST_MOVERS - 6) continue;
            const float x = (g.finds[i].x + 0.5f) * TILE_M, z = (g.finds[i].y + 0.65f) * TILE_M;
            Mover &m = mover(M_FIND, i, 0.22f, 0.3f);
            m.at = f4(x, walk_height(x, z) + (i == CRACKER ? 2.4f : 0.02f), z, i);
            if (g.kiko.mode == 2 && g.kiko.target == i) m.at = s.mover[s.movers - 1].at, m.at.x = g.kiko.x * PIXEL_M, m.at.z = (g.kiko.y + 19) * PIXEL_M, m.at.y = bodies[7].y - 0.35f;
        }
        for (int i = 0; i < PAGES && !title; i++) {
            if (g.s.seen & 1 << i || !g.late()) continue;
            const float x = (LOG[i].at.x + 0.5f) * TILE_M, z = (LOG[i].at.y + 0.5f) * TILE_M;
            mover(M_PAGE, i, 0.35f, 0.3f).at = f4(x, walk_height(x, z), z, i * 0.8f);
        }
        light_tiles();

        camera(g, dt, title, over, talk, f3(px, bodies[0].known ? bodies[0].y : py, pz), their_head);
        f.eye = eye;
        if (!title && shot == WALK && hypotf(eye.x - px, eye.z - pz) < 0.75f) { s.mover[0].at.y = -90; if (perch > 0.5f) for (uint i = 1; i < s.movers; i++) if (s.mover[i].kind == M_PARROT) s.mover[i].at.y = -90; }  // with its back to a wall the camera looks out of your own eyes
        // Whoever walks into the camera is not drawn: a coat over the whole picture tells nothing.
        for (uint i = 0; i < s.movers; i++) { Mover &m = s.mover[i]; if (m.kind == M_PERSON && !(i == 0 && shot == SPEAK) && hypotf(eye.x - m.at.x, eye.z - m.at.z) < 0.60f) m.at.y = -90; }
        const float3 ahead = normal3(target - eye);
        f.right = normal3(cross3(ahead, f3(0, 1, 0))), f.up = cross3(f.right, ahead), f.forward = ahead * zoom;
        // Which lamps shine on the air in the picture: the eye sees the ball of 9 m around them, or is in it.
        s.glow = s.burning = 0;
        for (uint i = 0; i < s.lamps; i++) {
            if (s.lamp[i].color.x < 0.002f) continue;
            s.burning |= 1u << i;
            const float3 v = f3(s.lamp[i].at.x, s.lamp[i].at.y, s.lamp[i].at.z) - eye;
            const float along = dot3(v, ahead), side_ = fabsf(dot3(v, f.right)), wide = 16.0f / 9 / zoom;
            if (length3(v) < 9 || (along > -9 && along < 130 && side_ < along * wide + 9 * sqrtf(1 + wide * wide))) s.glow |= 1u << i;
        }
        letterbox = ease(letterbox, talk ? 1 : 0, 4, dt);
        s.focus = f4(length3(their_head - eye), 0.0f, letterbox, dead ? 0.5f : 0.0f);
        // The game's rooms and papers fill the picture themselves.
        s.classic = isle::View::outdoors(g) ? 0 : 1;
        number++;
    }

    void light_tiles()                               // the four lamps that matter most on each tile, and who stands near
    {
        const Scene &s = to->scene;
        for (int z = 0; z < TILES_Z; z++)
            for (int x = 0; x < TILES_X; x++) {
                const float cx = (x + 0.5f) * TILE_M, cz = (z + 0.5f) * TILE_M;
                float most[4] = {}; uint ids = ~0u;
                for (uint i = 0; i < s.lamps; i++) {
                    const float dx = s.lamp[i].at.x - cx, dz = s.lamp[i].at.z - cz, d2 = std::max(0.0f, dx * dx + dz * dz), w = s.lamp[i].at.w + 1.5f;
                    if (d2 > w * w || s.lamp[i].color.x < 0.002f) continue;
                    float v = s.lamp[i].color.x / (d2 + 2); uint id = i;
                    for (int k = 0; k < 4; k++) if (v > most[k]) { std::swap(v, most[k]); const uint old = ids >> (8 * k) & 255; ids = (ids & ~(255u << (8 * k))) | id << (8 * k); id = old; }
                }
                uint near_ = 0;
                for (uint i = 0; i < s.movers; i++) { const float dx = s.mover[i].at.x - cx, dz = s.mover[i].at.z - cz; if (s.mover[i].kind <= M_TALL && dx * dx + dz * dz < 49) near_ |= 1u << i; }
                uint2 v; v.x = ids, v.y = near_;
                to->shade[z * TILES_X + x] = v;
            }
    }

    // ---- The camera ----
    void camera(const Game &g, float dt, bool title, bool over, bool talk, float3 you, float3 them)
    {
        const Shot next = title || over ? FAR_OUT : talk ? SPEAK : WALK;
        if (next != shot) {
            old_eye = eye, old_target = target, old_zoom = zoom, blend_ = shot == NO_SHOT || shot == FAR_OUT || next == FAR_OUT ? 1 : 0;
            if (next == SPEAK) {                     // over the shoulder with more room, and stay there
                talked = 0;
                const float3 w = normal3(f3(them.x - you.x, 0, them.z - you.z)), r = f3(-w.z, 0, w.x), from = you + f3(0, 1.6f, 0);
                side = reach(from, r, 2, 0.3f) >= reach(from, -r, 2, 0.3f) - 0.2f ? 1 : -1;
            }
            shot = next;
        }
        float3 e, t; float zo;
        if (shot == FAR_OUT) {
            const float now = g.time;
            if (title) {                             // low over the water, the tower against the last light
                e = f3(101.0f + 1.6f * sinf(now * 0.05f), 1.9f + 0.08f * sinf(now * 0.45f), 9.5f + 1.2f * cosf(now * 0.04f));
                t = f3(62.0f, 10.5f, 21.0f), zo = 1.75f;
            } else {
                const float a = 0.9f + 0.03f * now;
                e = f3(62 + 27 * sinf(a), 9.5f, 16 + 24 * cosf(a)), t = f3(62, 13.0f, 13), zo = 1.5f;
            }
        } else if (shot == SPEAK) {
            talked += dt;
            const float near_ = smooth(0, 14, talked) * 0.38f;  // slowly closer while they talk
            float3 w = f3(them.x - you.x, 0, them.z - you.z); const float gap = talk_gap = std::max(0.6f, length3(w)); w = w * (1 / gap);
            const float3 r = f3(-w.z, 0, w.x) * side;
            // Not further from the speaker than a face can be read, even when the two stand far apart.
            const float behind = 0.92f - near_;
            const float3 head = f3(them.x, them.y, them.z), pivot = f3(you.x, them.y + 0.10f, you.z);
            e = pivot - w * behind + r * 0.60f;
            const float3 way = e - head; const float far = length3(way);
            e = head + way * (reach(head + way * (0.6f / far), way * (1 / far), far - 0.6f, 0.22f) + 0.6f) * (1 / far);
            t = head + r * 0.16f + f3(0, -0.24f, 0), zo = std::min(4.4f, 1.62f * (gap + behind));
        } else {
            const float want = g.view3d ? atan2f(cosf(g.yaw), sinf(g.yaw)) : 0.0f;
            const float d = wrap(want - turn);
            turn = blend_ >= 1 && old_eye.x == 0 && number == 0 ? want : turn + wrap(d) * (1 - expf(-7 * dt));
            tilt = ease(tilt, g.view3d ? g_clamp(pitch_of(g, 0), -0.95f, 0.95f) : 0, 12, dt);
            const float3 ahead = f3(sinf(turn), 0, cosf(turn)), look = ahead * cosf(tilt) + f3(0, sinf(tilt), 0), r = f3(-ahead.z, 0, ahead.x);
            float3 neck = you + f3(0, 1.62f, 0);
            const float tight = 0.30f - clear(neck);
            if (tight > 0) {                         // the game lets you lean on a wall; the camera stays off it
                const float3 off = f3(clear(neck + f3(0.3f, 0, 0)) - clear(neck - f3(0.3f, 0, 0)), 0, clear(neck + f3(0, 0, 0.3f)) - clear(neck - f3(0, 0, 0.3f)));
                if (length3(off) > 0.02f) neck = neck + normal3(off) * tight;
            }
            shoulder = ease(shoulder, std::min(0.42f * std::min(1.0f, boom / 2), std::max(0.0f, reach(neck, r, 0.6f, 0.2f) - 0.05f)), 10, dt);
            const float3 pivot = neck + r * shoulder;
            const auto back = [&](float a) { return normal3(-(f3(sinf(turn + a), 0, cosf(turn + a)) * cosf(tilt) + f3(0, sinf(tilt), 0)) + f3(0, 0.23f, 0)); };
            const float3 way = back(0);
            // It feels the walls beside its way and where the player goes, and comes in before it is there: the further off, the less.
            const float free = reach(pivot, way, 3.9f, 0.32f);
            float room = free;
            const float3 goes = f3((you.x - you_was.x) / dt, 0, (you.z - you_was.z) / dt);
            const float fast = length3(goes);
            you_was = you;
            for (int i = 0; i <= 7; i++) {
                const float s = i * 0.25f;
                if (i && (fast < 0.3f || fast > 20 || reach(neck, goes * (1 / fast), s, 0.2f) < s)) break;
                for (int a = -10; a <= 10; a++) room = std::min(room, reach(i ? pivot + goes * (s / fast) : pivot, back(a * 0.12f), 3.9f, 0.32f) + s * 1.3f + abs(a) * 0.12f * 3.2f);
            }
            const float was = boom;
            boom = room < boom ? std::max(room, boom - 16 * dt) : ease(boom, room, 2.2f, dt);  // in soon, out slowly
            // A trunk or a corner in between: stay where you are for a moment, it often passes. Then cut to its near side.
            // A camera that would itself be in something glides in, or cuts if there is no way.
            if (free < boom) {
                const auto fits = [&](float b) { return clear(pivot + way * b) > 0.20f; };
                hidden += dt;
                float b = boom;
                while (b > free && b > was - 0.32f && !fits(b)) b -= 0.05f;
                if (hidden > 0.4f || !fits(b)) cuts += boom - free > 0.5f, boom = free, hidden = 0;
                else boom = std::max(b, free);
            } else hidden = 0;
            e = pivot + way * boom, t = pivot + look * 6 + f3(0, 0.42f, 0), zo = g.running ? 1.52f : 1.62f;
        }
        const float ground = height_at(land_of(to), f2(e.x, e.z));
        e.y = std::max(e.y, std::max(ground, 0.0f) + 0.35f);
        blend_ = std::min(1.0f, blend_ + dt / 0.9f);
        const float k = blend_ * blend_ * (3 - 2 * blend_);
        eye = mix3(old_eye, e, k), target = mix3(old_target, t, k), zoom = shot == WALK && blend_ >= 1 ? ease(zoom, zo, 3, dt) : g_mix(old_zoom, zo, k);
        if (number == 0) zoom = zo;
    }
};

}  // namespace light
