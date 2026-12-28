// The island: its ground, what stands on it, and the way from one tile to another.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace isle {

static const int TILE = 16, MAP_W = 64, MAP_H = 44;
enum Ground : uint8_t { SEA, SAND, MEADOW, BLOOM, ROAD, DOCK, TREETILE, ROCKTILE, HOUSE, WELLTILE, TOWER, STALLTILE, LAMPTILE };
struct Spot { int x, y; };

enum Who { MIRA, OTTO, BEA, STEN, PIP, FOLK };
struct House { int x, y; };  // the top left of 4 x 3 tiles; the door is in the bottom row, second from the left
static const House HOUSES[FOLK] = {{43, 25}, {17, 28}, {38, 13}, {15, 15}, {29, 30}};
static const Spot TOWER_AT = {30, 5}, TOWER_DOOR = {31, 8}, WELL_AT = {30, 21}, BIG_TREE = {49, 33}, SKERRY = {61, 22},
                  FISHING = {56, 24};
static const Spot WORK[FOLK] = {{52, 24}, {22, 31}, {42, 16}, {34, 10}, {34, 34}};
static const Spot MEET[FOLK] = {{28, 21}, {32, 21}, {28, 23}, {32, 23}, {30, 24}};
static const Spot LAMPS[] = {{27, 19}, {34, 19}, {27, 25}, {34, 25}, {20, 17}, {47, 27}, {22, 29}, {43, 15}, {34, 31}, {29, 9}, {51, 23}};
static const int LAMP_COUNT = sizeof LAMPS / sizeof LAMPS[0];

static Spot doorstep(int who) { return {HOUSES[who].x + 1, HOUSES[who].y + 3}; }

struct World {
    uint8_t ground[MAP_H][MAP_W];

    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < MAP_W && y < MAP_H; }
    bool walkable(int x, int y) const { return inside(x, y) && ground[y][x] >= SAND && ground[y][x] <= DOCK; }

    void road(Spot a, Spot b)
    {
        for (int x = a.x, y = a.y;;) {
            for (int i = 0; i < 2; i++)  // two wide
                if (inside(x + i, y) && (!i || ground[y][x + i] != SEA))
                    ground[y][x + i] = ground[y][x + i] == SEA || ground[y][x + i] == DOCK ? DOCK : ROAD;
            if (x != b.x) x += x < b.x ? 1 : -1;
            else if (y != b.y) y += y < b.y ? 1 : -1;
            else break;
        }
    }

    World()
    {
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++) {
                const double wave = 0.07 * sin(x * 0.7) + 0.06 * cos(y * 0.9 + x * 0.3);
                const double main = pow((x - 31) / 25.0, 2) + pow((y - 24) / 17.5, 2) + wave;
                const double cape = pow((x - 31.5) / 8.0, 2) + pow((y - 8) / 5.5, 2) + wave / 2;
                const double e = fmin(main, cape);
                uint8_t g = e < 0.76 ? MEADOW : e < 1.0 ? SAND : SEA;
                if (x >= 58) g = hypot(x - SKERRY.x, (y - SKERRY.y) * 1.1) < 1.7 ? SAND : SEA;
                if (g == MEADOW) {
                    const uint32_t h = (x * 73856093u) ^ (y * 19349663u);
                    g = h % 11 == 0 ? TREETILE : h % 13 == 1 ? BLOOM : h % 89 == 5 ? ROCKTILE : MEADOW;
                }
                ground[y][x] = g;
            }
        const Spot middle = {30, 23};
        for (int i = 0; i < FOLK; i++) {
            const Spot d = doorstep(i);
            road(middle, d), road(d, WORK[i]), road(middle, MEET[i]);
        }
        road(middle, {TOWER_DOOR.x, TOWER_DOOR.y + 1});
        road(middle, {31, 39});                              // the south beach
        for (int x = WORK[MIRA].x; x <= FISHING.x; x++)      // Mira's quay, out into the sea
            for (int y = 24; y <= 24; y++) ground[y][x] = DOCK;
        for (int y = 18; y <= 26; y++)                       // the village square
            for (int x = 26; x <= 35; x++) ground[y][x] = ROAD;
        for (int i = 0; i < FOLK; i++) {
            for (int y = 0; y < 3; y++)
                for (int x = 0; x < 4; x++) ground[HOUSES[i].y + y][HOUSES[i].x + x] = HOUSE;
            const Spot d = doorstep(i);
            for (int x = -1; x <= 1; x++) if (!walkable(d.x + x, d.y)) ground[d.y][d.x + x] = ROAD;
        }
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 4; x++) ground[TOWER_AT.y + y][TOWER_AT.x + x - 1] = TOWER;
        for (int y = 0; y < 2; y++)
            for (int x = 0; x < 2; x++) ground[WELL_AT.y + y][WELL_AT.x + x] = WELLTILE;
        for (const Spot &l : LAMPS) ground[l.y][l.x] = LAMPTILE;
        ground[BIG_TREE.y][BIG_TREE.x] = TREETILE;
        ground[BIG_TREE.y + 1][BIG_TREE.x] = MEADOW;
        for (const Spot &w : WORK)                          // nobody works behind a tree
            for (int x = w.x - 1; x <= w.x + 1; x++)
                if (ground[w.y + 1][x] == TREETILE) ground[w.y + 1][x] = MEADOW;
        ground[WORK[BEA].y - 1][WORK[BEA].x + 1] = STALLTILE;
        ground[WORK[OTTO].y - 1][WORK[OTTO].x + 1] = STALLTILE;
    }

    // The next tile on a shortest way from one tile to another, or the start itself when there is none.
    // Returns the number of steps, -1 when there is no way.
    int way(Spot from, Spot to, Spot &next) const
    {
        next = from;
        if (from.x == to.x && from.y == to.y) return 0;
        if (!inside(from.x, from.y) || !walkable(to.x, to.y)) return -1;
        static int16_t steps[MAP_H][MAP_W], queue[MAP_W * MAP_H];
        memset(steps, -1, sizeof steps);
        int head = 0, tail = 0;
        queue[tail++] = to.y * MAP_W + to.x;
        steps[to.y][to.x] = 0;
        while (head < tail) {
            const int x = queue[head] % MAP_W, y = queue[head++] / MAP_W;
            static const int D[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (const auto &d : D) {
                const int nx = x + d[0], ny = y + d[1];
                if (nx == from.x && ny == from.y) {
                    next = {x, y};
                    return steps[y][x] + 1;
                }
                if (walkable(nx, ny) && steps[ny][nx] < 0) {
                    steps[ny][nx] = steps[y][x] + 1;
                    queue[tail++] = ny * MAP_W + nx;
                }
            }
        }
        return -1;
    }

    // The sand tile furthest out on a line from the middle of the island, where the sea leaves things.
    Spot shore(double degrees) const
    {
        const double a = degrees * 3.14159265 / 180;
        Spot found = {31, 39}, unused;
        for (double r = 2; r < 40; r += 0.5) {
            const int x = (int)(31 + cos(a) * r * 1.4), y = (int)(24 + sin(a) * r);
            if (x < 58 && walkable(x, y) && ground[y][x] == SAND && way({30, 23}, {x, y}, unused) > 0) found = {x, y};
        }
        return found;
    }
};

}  // namespace isle
