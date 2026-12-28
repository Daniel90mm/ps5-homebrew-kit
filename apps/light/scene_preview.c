// Laptop only: pictures of the island as the PS5 would show it, from the real game, and what each pixel costs.
// scene_preview OUT_FOLDER [SCENE or all] [WIDTH] [SECONDS before the picture]. Build and run: scene_preview.sh. It is C++ in spite of its name.
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <vector>
#define COUNT_STEPS
#define restrict __restrict
#include "scene.cl"
#undef restrict
#include "view.h"
#include "scene_world.h"
#include "pages.h"

using namespace isle;
static light::World world;
static Island *chip_side;
static Between *between_;
static std::vector<uint> ui(UI_X * UI_Y + TV_X * TV_Y), tv(0xa00000 / 4);
static double parts[COUNTERS];                       // the same for each counter
static double waves[2];                              // chip instructions of all groups so far: as they run, and if every pixel stopped when it is done
// Vector instructions of each part as clang makes them for gfx1013 (guides/renderer.md says how to count them again).
static const int COST[COUNTERS] = {60, 150, 375, 345, 100, 95, 85, 75, 230, 145, 300, 80, 90, 55, 70, 85, 300, 370, 120, 60, 60,
    3000, 2800, 260, 210, 190, 55, 950, 950, 950, 180, 210, 205, 190, 200, 1250, 600, 60, 40, 40, 710, 1140, 260, 650, 1730, 0, 260, 60, 60, 220, 80};
static const int BASE_COST[6] = {20, 400, 350, 30, 330, 520};  // what every pixel of a pass does
// How much of the chip's 36 units of 64 lanes at 2.23 GHz each pass gets out, measured on the PS5: the title at 1920 x 1080,
// 26 December 2026, near 0.04, find 1.25, light 0.77, mirror 1.98, air 0.24, finish 0.27 ms. Over 1: COST counts too much there.
static const double SHARE[6] = {0.20, 0.81, 0.93, 0.57, 1.97, 0.77};
static int next_row, step_now;
static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
static const struct { const char *name; void (*run)(const Pass *, uint, uint); } KERNELS[] = {
    {"near", near_host}, {"find", find_host}, {"light", light_host}, {"mirror", mirror_host}, {"air", air_host}, {"finish", finish_host}};

static void *work(void *)
{
    double sum[2] = {}, mine[COUNTERS] = {};
    Pass pass = {{(unsigned long)chip_side, (unsigned long)between_, (unsigned long)ui.data(), (unsigned long)tv.data()}, chip_side->scene.frame};
    const uint wide = step_now == 0 ? NEAR_X : step_now == 5 ? TV_X : pass.frame.width, rows = step_now == 0 ? NEAR_Y : step_now == 5 ? TV_Y : pass.frame.height;
    // Groups of 8 x 8, as on the chip: 64 pixels go through the code together, so each part costs what the slowest pixel needs.
    for (uint y; (y = __atomic_fetch_add(&next_row, 8, __ATOMIC_RELAXED)) < rows;)
        for (uint x = 0; x < wide; x += 8) {
            uint most[COUNTERS] = {};
            for (uint i = 0; i < 64; i++) {
                memset(count, 0, sizeof count);
                KERNELS[step_now].run(&pass, x + i % 8, y + i / 8);
                for (int c = 0; c < COUNTERS; c++) most[c] = std::max(most[c], count[c]), sum[1] += count[c] * (double)COST[c];
            }
            for (int c = 0; c < COUNTERS; c++) sum[0] += 64.0 * most[c] * COST[c], mine[c] += 64.0 * most[c] * COST[c];
            for (double &s : sum) s += 64.0 * BASE_COST[step_now];
        }
    pthread_mutex_lock(&one);
    for (int i = 0; i < 2; i++) waves[i] += sum[i];
    for (int i = 0; i < COUNTERS; i++) parts[i] += mine[i];
    pthread_mutex_unlock(&one);
    return nullptr;
}
static void picture(const char *file, const light::World &world)
{
    const Frame &f = chip_side->scene.frame;
    const double pixels = f.width * (double)f.height;
    double all = 0;
    for (step_now = 0; step_now < 6; step_now++) {
        next_row = 0, memset(waves, 0, sizeof waves), memset(parts, 0, sizeof parts);
        pthread_t t[8];
        for (pthread_t &x : t) pthread_create(&x, nullptr, work, nullptr);
        for (pthread_t &x : t) pthread_join(x, nullptr);
        const double ms = waves[0] / (36 * 64 * 2.23e9 * SHARE[step_now]) * 1e3;
        all += ms;
        if (getenv("PARTS")) for (int i = 0; i < COUNTERS; i++) if (parts[i] > pixels * 100) printf("         part %d: %.0f\n", i, parts[i] / pixels);
        printf("  %-6s %6.0f instructions a pixel (%.0f without waiting for neighbours), about %.2f ms\n", KERNELS[step_now].name, waves[0] / pixels, waves[1] / pixels, ms);
    }
    long wet = 0;
    for (uint i = 0; i < f.width * f.height; i++) wet += (between_->found[i].y & 4095) == THE_SEA || between_->found[i].y >> 24 > 4;
    FILE *out = fopen(file, "wb");
    if (!out) { perror(file); exit(1); }
    fprintf(out, "P6\n%d %d\n255\n", TV_X, TV_Y);
    double sum = 0;
    for (uint y = 0; y < TV_Y; y++) for (uint x = 0; x < TV_X; x++) { const uint v = tv[tv_place(x, y)]; for (int i = 0; i < 24; i += 8) fputc(v >> i & 255, out), sum += v >> i & 255; }
    fclose(out);
    printf("  together about %.1f ms at %u x %u; mirrors %.0f%%, mean brightness %.3f, things %u, crowded %d, people %u\n", all, f.width, f.height, 100 * wet / pixels, sum / (765.0 * TV_X * TV_Y), world.things, world.crowded, chip_side->scene.movers);
}

template <class G> static auto tilt_to(G &g, float a, int) -> decltype((void)(g.pitch = a)) { g.pitch = a; }
template <class G> static void tilt_to(G &, float a, long) { world.tilt = a; }
// Two minutes of a player who walks, runs, turns and looks up and down at random: the camera may not enter anything or jump.
static int motion(const std::string &folder)
{
    Game g(folder + "/save");
    g.newGame(7), g.view3d = true, g.screen = PLAY, g.cards.clear(), g.s.day = 10.0 / 24, g.s.x = 31.5f * TILE, g.s.y = 26 * TILE;
    world.build(*chip_side, g);
    chip_side->scene.frame.width = 960, chip_side->scene.frame.height = 540;
    float least = 9, step_ = 0, turn_ = 0, walked = 0;
    int shut = 0, jumps = 0, frames = 0; uint cuts = 0;
    uint dice = 1;
    Pad p = {};
    float3 eye = {}, ahead = {};
    for (int k = 0; k < 7200; k++) {
        if (k % 40 == 0) dice = dice * 1664525u + 1013904223u, p.x = (int)(dice >> 8 & 3) / 1.5f - 1, p.y = dice >> 12 & 3 ? -1 : 0.7f, p.lookX = (int)(dice >> 16 & 7) / 3.5f - 1, p.run = dice >> 24 & 1;
        const float x = g.s.x, y = g.s.y;
        g.screen = PLAY, g.s.day = 10.0 / 24, g.step(p, 1 / 60.0f), tilt_to(g, 0.87f * sinf(k * 0.023f), 0), g.screen = PLAY, g.cards.clear();
        world.update(g, 1 / 60.0f);
        const Frame &f = chip_side->scene.frame;
        const float3 way = normal3(f.forward);
        const float3 off = f.eye - f3(g.s.x * light::PIXEL_M, 0, g.s.y * light::PIXEL_M);
        const float room = world.clear(f.eye), step = length3(off - eye), angle = acosf(g_clamp(dot3(way, ahead), -1, 1));
        walked += hypotf(g.s.x - x, g.s.y - y) * light::PIXEL_M;
        if (k > 60) {
            frames++, least = std::min(least, room), step_ = std::max(step_, step), turn_ = std::max(turn_, angle), shut += room < 0.05f;
            if (room < 0.05f && shut < 8) printf("  picture %d: eye %.2f m from a wall, neck %.2f, boom %.2f, shoulder %.2f, over the ground %.2f\n", k, room, world.clear(f3(g.s.x * light::PIXEL_M, world.bodies[0].y + 1.62f, g.s.y * light::PIXEL_M)), world.boom, world.shoulder, f.eye.y - height_at(land_of(chip_side), f2(f.eye.x, f.eye.z)));
            if (world.cuts == cuts && (step > 0.50f || angle > 0.09f)) if (jumps++ < 8) printf("  picture %d: %.2f m and %.1f degrees at once, at tile %.1f %.1f, boom %.2f\n", k, step, angle * 57.3f, g.s.x / TILE, g.s.y / TILE, world.boom);
        }
        eye = off, ahead = way, cuts = world.cuts;
    }
    printf("motion: %u clean cuts, %.0f m walked, nearest wall %.2f m, %d of %d pictures under 5 cm, most in one picture %.2f m and %.1f degrees, %d jumps that are no cut\n", cuts, walked, least, shut, frames, step_, turn_ * 57.3f, jumps);
    return shut > 0;
}
// Does the drawn water line agree with where the game lets one walk? Nine points on each tile, the middle and out to its edges.
static int shore(const std::string &folder)
{
    Game g(folder + "/save");
    g.newGame(7), world.build(*chip_side, g);
    int wet = 0, dry = 0, tiles = 0; float deepest = 9, highest = -9;
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++) {
            const bool walks = g.world.walkable(x, y), sea = g.world.ground[y][x] == SEA;
            float low = 9, high = -9;
            for (int i = 0; i < 9; i++) { const float h = world.walk_height((x + 0.02f + 0.48f * (i % 3)) * TILE_M, (y + 0.02f + 0.48f * (i / 3)) * TILE_M); low = std::min(low, h), high = std::max(high, h); }
            tiles += walks;
            if (walks) { deepest = std::min(deepest, low); if (low < -0.12f) if (wet++ < 12) printf("  tile %d %d: one walks there, %.2f m deep\n", x, y, -low); }
            if (sea) { highest = std::max(highest, low); if (low > 0.10f) if (dry++ < 12) printf("  tile %d %d: sea in the game, drawn %.2f m high\n", x, y, low); }
        }
    printf("shore: %d tiles to walk on, %d deeper than 0.12 m at an edge (deepest %.2f), %d tiles of sea drawn dry (highest %.2f)\n", tiles, wet, -deepest, dry, highest);
    return wet || dry;
}
static int opening_preview(const std::string &folder, uint width)
{
    Game g(folder + "/save");
    g.newGame(7), g.view3d = true, g.screen = INTRO, g.intro = true;
    world.to = chip_side, world.game = &g;
    memset((void *)&chip_side->scene, 0, sizeof chip_side->scene);
    chip_side->scene.frame.width = width, chip_side->scene.frame.height = width * 9 / 16;
    const char *only = getenv("PAGE");
    for (int page = 0; page < INTROS; page++) {
        if (only && atoi(only) != page) continue;
        g.page = page;
        const int sc = COMING[page].scene;
        const float wait = sc == AT_QUAY ? 4.8f : sc == AT_STORM ? 5.6f : 1.5f;
        g.time = 100.0f;
        world.intro_scene = -1, world.intro_page = -1;
        world.update(g, 1 / 60.0f);
        g.time += wait;
        if (sc == AT_STORM && getenv("STORM_LIT")) g.time -= 3.6f;
        world.update(g, 1 / 60.0f);
        printf("opening page %2d (scene %d): %s\n", page, sc, COMING[page].one);
        char name[512];
        snprintf(name, sizeof name, "%s/open-%02d-s%d.ppm", folder.c_str(), page, sc);
        picture(name, world);
    }
    return 0;
}
// What lies over the island: SCREEN chooses it, the words are the game's own (Bea's longest, and what the mind may say).
static void dress(Game &g, const std::string &what)
{
    Conversation &c = g.c;
    const auto is = [&](const char *name) { return what == name; };
    g.s.facts |= ALL_FACTS, g.s.known = ~0, g.s.parts = LENS | OIL, g.s.shells = 2, g.s.twine = 1, g.touch = 1;
    for (int i = 0; i < FOLK; i++) g.s.mood[i] = 3, g.s.used[i] |= 128;
    c.shown = 1e6f;
    if (c.line.empty()) c.line = "Hello again! Mind the step, I've got her in pieces all over the floor.";
    if (is("long")) c.you = "Did you hear anything on the night of the storm?", c.line = "I heard the bell, and then I didn't hear it, and that's the part I keep thinking about. Gudrun says bells don't stop by themselves. I went out with the big lamp, but the rain was coming in sideways, and I couldn't see my own hands. In the morning the lighthouse was dark, and nobody would say who'd been up there last.";
    if (is("typing")) c.you = "Is the engine nearly done?", c.sung = 14, c.shown = 44;
    if (is("wait")) c.you = "Who mends the light when the keeper is gone?", c.waiting = true, c.line.clear();
    if (is("last")) c.cursor = (int)g.choices().size() - 1;
    if (is("keys")) g.screen = KEYS, c.typed = "Can I help you with the engine", c.ky = 1, c.kx = 4;
    if (is("listen")) g.aloud.to(Aloud::LISTENS), g.aloud.level = 0.35f;
    if (is("works")) g.aloud.to(Aloud::WORKS);
    if (is("heard")) g.aloud.to(Aloud::SHOWN, "Can I help you with the engine before it gets dark?"), g.aloud.time = 0.5f;
    if (is("sorry")) g.aloud.to(Aloud::SORRY, "I couldn't hear any words. Hold L2 a little longer.");
    if (is("pause")) g.screen = PAUSE;
    if (is("ending")) g.screen = ENDING, g.page = 1;
    if (is("intro")) g.screen = INTRO, g.page = 0;
    if (is("replace")) g.confirmNew = true;
    if (is("hint")) g.cards.clear(), g.notice.clear();
    if (is("speak")) g.cards.clear(), g.aloud.to(Aloud::LISTENS), g.aloud.level = 0.35f;
    if (is("onway")) g.cards.clear(), g.aloud.to(Aloud::LISTENS), g.aloud.level = 0.35f, g.addressed = MIRA;
    if (is("called")) c.called = true, c.line.clear(), g.aloud.to(Aloud::SHOWN, "Good morning! Is the sea cold today?"), g.aloud.time = 0.5f;
    const char *const much = "I wanted to ask you about the night of the storm, because Gudrun says she heard the bell twice, and Otto says it never rang at all, "
                             "so who was up in the lighthouse, and why did nobody go to look?";
    if (is("wordy")) c.you = "Did you see anything?", g.aloud.to(Aloud::SHOWN, much), g.aloud.time = 0.5f;
    if (is("asked")) c.you = much, c.line = "Sit down. That is not a short answer, and the kettle is nearly there.";
    if (is("accents")) c.you = "Is the café open? I'd like a crème brûlée.", c.line = "Señor Núñez sold us jalapeños, and Zoë made a soufflé. How naïve we were!";
    if (is("later")) c.you = "Hello?", c.waiting = true, c.line.clear(), c.next = much;
    if (is("kept")) g.screen = KEYS, c.typed.clear(), c.next = much;
    if (is("keeper")) g.screen = KEEPER_, g.cursor = 1;
    if (is("card")) g.cards.push_back("Bea has told Sten that you found the lens. He doesn't believe it yet, but he put his cap on and went to look.");
    if (is("notice")) g.notice = "You found a shell.", g.noticeTime = 3, g.noticeX = g.s.x, g.noticeY = g.s.y;
}

// The page over it, and what the processor pays for it on this laptop: all of it, then the same while the last answer appears.
static void write(Game &g)
{
    static light::Pages pages;
    double ms[4] = {};                               // the letters made, the first picture, one more letter on average, the same again
    int tiles[2] = {}, turns = 0;
    const auto timed = [](double &sum, auto what) {
        timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a), what(), clock_gettime(CLOCK_MONOTONIC, &b);
        sum += (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) * 1e-6;
    };
    const auto draw = [&] { pages.draw(g, ui.data() + UI_X * UI_Y, [](const void *, size_t) {}); };
    if (!pages.to.count[0] && !pages.to.count[1]) timed(ms[0], [&] { pages.open(); });
    timed(ms[1], draw), tiles[0] = pages.to.painted;
    const float shown = g.c.shown;
    if (g.screen == TALK) for (g.c.shown = 0; g.c.shown < g.c.line.size(); g.c.shown += 0.5f, turns++) timed(ms[2], draw), tiles[1] += pages.to.painted;
    g.c.shown = shown, draw(), timed(ms[3], draw);
    printf("  page: letters made in %.0f ms; first picture %.2f ms, %d tiles of %d; while a line appears %.3f ms, %.1f tiles; the same again %.3f ms\n",
           ms[0], ms[1], tiles[0], light::Letters::ACROSS * light::Letters::DOWN_, ms[2] / std::max(1, turns), tiles[1] / (double)std::max(1, turns), ms[3]);
}

static void stand(Actor &a, float x, float y, int face) { a.x = x * TILE, a.y = y * TILE, a.face = face, a.moving = false; }
int main(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) { puts("scene_preview OUT_FOLDER [title|square|quay|talk|storm|walk|well0 to well3|up|down|road|house0 to house5|tower|foot|big|wood|all|motion|shore|opening] [WIDTH] [SECONDS]: PPM pictures of the island, and counts; in the environment HOUR=21 changes the time of day, CAM=TURN:METRES:HEIGHT looks at the player from there (radians, 0 is his face), FLY=1 has Kiko in the air, WHO=0 to 4 and FEEL=0 to 5 choose who talks and how he feels, PAGE=0..12 picks one opening page, SCREEN=talk, long, typing, wait, last, keys, listen, works, heard, sorry, pause, keeper, card, notice, hint, speak, onway, called, wordy, asked, later, kept, danish, ending, intro, replace or play draws the game's words over it, OLD=1 with them as the 2D game draws them; motion only tests the camera, shore only the water line, opening draws the 3D opening pages"); return argc < 2; }
    const char *which = argc > 2 ? argv[2] : "all";
    const uint width = argc > 3 ? atoi(argv[3]) : 960;
    const float seconds = argc > 4 ? atof(argv[4]) : 3;
    const std::string folder = argv[1];
    chip_side = new Island, between_ = new Between;
    if (!strcmp(which, "motion")) return motion(folder);
    if (!strcmp(which, "shore")) return shore(folder);
    if (!strcmp(which, "opening")) return opening_preview(folder, width);
    static const char *const NAMES[] = {"title", "square", "quay", "talk", "storm", "walk", "well0", "well1", "well2", "well3", "up", "down", "road", "house0", "house1", "house2", "house3", "house4", "house5", "tower", "foot", "big", "wood"};
    bool any = false;
    for (int i = 0; i < 23; i++) {
        if ((strcmp(which, "all") || i > 5) && strcmp(which, NAMES[i])) continue;
        any = true;
        Game g(folder + "/save");
        g.newGame(7), g.view3d = true, g.screen = i ? PLAY : TITLE, g.cards.clear();
        const auto you = [&](float x, float y, float way) { g.s.x = x * TILE, g.s.y = y * TILE, g.yaw = way; };
        const float north = -PI / 2; float look = 0;
        if (i == 1) g.s.day = 21.1 / 24, you(31.5f, 26.8f, north - 0.15f), stand(g.folk[0], 28.5f, 23.5f, 3), stand(g.folk[1], 30.2f, 23.6f, 2), stand(g.folk[2], 33.4f, 22.3f, 0), stand(g.folk[3], 34.0f, 20.0f, 2);
        if (i == 2) g.s.day = 18.6 / 24, you(52.0f, 25.0f, 0.12f), stand(g.folk[0], 55.0f, 24.6f, 3);
        if (i == 3) g.s.day = 19.4 / 24, you(31.4f, 23.8f, north), stand(g.folk[1], 32.4f, 22.7f, 0), stand(g.folk[2], 28.4f, 20.6f, 3); 
        if (i == 3 && getenv("WHO")) stand(g.folk[1], 20, 20, 0), stand(g.folk[atoi(getenv("WHO"))], 32.4f, 22.7f, 0);
        if (i == 3) g.open(getenv("WHO") ? atoi(getenv("WHO")) : 1), g.c.feel = getenv("FEEL") ? atoi(getenv("FEEL")) : HAPPY;
        if (i == 4) g.s.day = 22.0 / 24, g.s.won = true, you(32.0f, 15.0f, north - 0.12f);
        if (i == 5) g.s.day = 10.0 / 24, you(33.0f, 29.5f, north - 0.3f), stand(g.folk[2], 31.6f, 26.0f, 0);
        if (i > 5) g.s.day = 15.0 / 24;
        if (i > 5 && i < 10) { const float a = (i - 6) * PI / 2 + 0.25f; you(WELL_AT.x + 1 - 1.3f * cosf(a), WELL_AT.y + 1 - 1.3f * sinf(a), a), look = -0.35f; }  // around the well, a metre from its wall
        if (i == 10) you(31.0f, 14.5f, north), look = 0.8f;
        if (i == 11) you(31.0f, 25.0f, north), look = -0.9f;
        if (i == 12) you(33.0f, 28.8f, -north), look = -0.2f;
        if (i > 12 && i < 19) {                      // each house from the front, a little from the side; 5 is the one that was not there
            const Spot at = i < 18 ? Spot{HOUSES[i - 13].x, HOUSES[i - 13].y} : Spot{SIXTH.x, SIXTH.y};
            you(at.x + 0.6f, at.y + 5.6f, north + 0.28f);
            if (i == 18) g.s.t.sixth = true, g.s.day = 0.5 / 24;
        }
        if (i == 19) you(31.8f, 18.2f, north - 0.05f), look = 0.35f;
        if (i == 20) you(31.0f, 10.3f, north + 0.12f), look = 0.05f;
        if (i == 21) you(BIG_TREE.x - 1.5f, BIG_TREE.y + 3.0f, north + 0.45f), look = 0.15f;
        if (i == 22) you(27.0f, 18.0f, north + 0.4f), look = 0.05f;
        if (!g.world.walkable((int)(g.s.x / TILE), (int)(g.s.y / TILE))) printf("%s: the player stands where the game lets nobody walk\n", NAMES[i]);
        if (getenv("HOUR")) g.s.day = atof(getenv("HOUR")) / 24;
        g.kiko.x = g.s.x + 15, g.kiko.y = g.s.y - 26;
        if (getenv("FLY")) g.kiko.x = g.s.x + 6, g.kiko.y = g.s.y - 22, g.kiko.mode = 3;
        world.~World(), new (&world) light::World;
        timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
        world.build(*chip_side, g);
        clock_gettime(CLOCK_MONOTONIC, &b);
        printf("%s: tables made in %.2f s\n", NAMES[i], b.tv_sec - a.tv_sec + (b.tv_nsec - a.tv_nsec) * 1e-9);
        chip_side->scene.frame.width = width, chip_side->scene.frame.height = width * 9 / 16;
        double each = 0; const int turns = (int)(seconds * 60);
        for (int k = 0; k < turns; k++) {
            g.time += 1 / 60.0f, tilt_to(g, look, 0);
            clock_gettime(CLOCK_MONOTONIC, &a), world.update(g, 1 / 60.0f, i == 3 ? 0.7f : -1), clock_gettime(CLOCK_MONOTONIC, &b);
            each += b.tv_sec - a.tv_sec + (b.tv_nsec - a.tv_nsec) * 1e-9;
        }
        if (i == 4) chip_side->scene.frame.storm = 0.9f, chip_side->scene.frame.fog = 0.35f, chip_side->scene.frame.wind = 13;
        float turn_, far_, high_;                    // a look at the player from any side
        if (const char *cam = getenv("CAM")) if (sscanf(cam, "%f:%f:%f", &turn_, &far_, &high_) == 3) {
            Frame &f = chip_side->scene.frame; const Mover &m = chip_side->scene.mover[0]; const float a = m.at.w + turn_;
            const float3 at = f3(m.at.x, m.at.y + high_, m.at.z);
            f.eye = at + f3(sinf(a) * far_, 0.12f * far_, cosf(a) * far_);
            const float3 ahead = normal3(at - f.eye); f.right = normal3(cross3(ahead, f3(0, 1, 0))), f.up = cross3(f.right, ahead), f.forward = ahead * 1.9f;
        }
        printf("  processor %.3f ms a picture\n", each / turns * 1000);
        std::string name = NAMES[i];
        if (const char *what = getenv("SCREEN")) {
            static View view;
            view.over = view.safeZone = true, view.pages = !getenv("OLD"), name += std::string("-") + what;
            dress(g, what), view.draw(g, ui.data());
            if (view.pages) write(g);
        }
        picture((folder + "/" + name + ".ppm").c_str(), world);
    }
    if (!any) { fprintf(stderr, "no scene %s\n", which); return 1; }
}
