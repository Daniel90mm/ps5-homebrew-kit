// Island in light: the graphics chip draws the world (../light/scene.h), and the game's own 480 x 270 drawing, only its words and
// boxes, lies over it, and over that the page of ../light/pages.h: talks, choices and menus at 1920 x 1080. Built with LIGHT=1. When the chip is refused or too hot, the game's old picture comes back by itself.
#pragma once
#include <math.h>
#include "../light/chip.h"
#include "../light/kernel.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"   // a look need not use all that it is given
#include "../light/scene_tables.h"
#include "../light/scene_world.h"
#include "../light/pages.h"
#pragma clang diagnostic pop
#include "../mind/heat.h"
#include "scene_kernels.h"           // made by build.sh

static double clockNow();            // main.cpp: seconds

#ifndef LIGHT_NARROW
#define LIGHT_NARROW 960            // the laptop's check goes lower, for time
#endif

struct LightView {
    enum { PASSES = 6, NARROW = LIGHT_NARROW, WIDE = 1920, STEP = 128 };        // widths of the picture before it is stretched to the TV's
    static constexpr double MOST_MS = 11, ENOUGH_MS = 9;               // of the chip's time for one picture; 16.7 is all there is
    Island *island = nullptr;
    Between *between = nullptr;
    uint32_t *words = nullptr;       // the game's drawing: 0xAARRGGBB, UI_X x UI_Y, then the page, TV_X x TV_Y
    light::World world;
    light::Pages pages;
    bool on = false, cooling = false;
    int width = 1536, calm = 0, pictures = 0;
    double sum[PASSES] = {}, worst = 0, work = 0, last = 0, second = 0, writing = 0, longest = 0;     // writing, longest: the processor's time for the page
    Heat heat = {};

    // Before the TV and before the mind. Leaves the program when the chip does not answer at all (chip_open).
    bool open(const isle::Game &game, double now)
    {
        chip_open(0);                // 0: no alarm, main.cpp's watch is there
        island = (Island *)chip_memory(sizeof *island), between = (Between *)chip_memory(sizeof *between);
        words = (uint32_t *)chip_memory((UI_X * UI_Y + TV_X * TV_Y) * 4);
        if (!island || !between || !words) { say("light: no memory"); return false; }
        for (Kernel *k : {&near_kernel, &find_kernel, &light_kernel, &mirror_kernel, &air_kernel, &finish_kernel}) if (!chip_load(k)) return false;
        world.build(*island, game);
        chip_flush(island, sizeof *island);
        pages.open();
        last = second = now;
        // One picture that nobody sees. The laptop says the same brightness, to about 1 percent.
        double ms[PASSES] = {};
        world.update(game, 1 / 60.0f);
        if (!run(nullptr, ms)) return false;
        const uint n = island->scene.frame.width * island->scene.frame.height;
        double bright = 0;
        int count = 0, wrong = 0;
        chip_flush(between->light, n * 4);
        for (uint i = 0; i < n; i += 997, count++) { const float l = luma(unpack_light(between->light[i])); if (isfinite(l)) bright += l; else wrong++; }
        say("light: first picture %d wide, brightness %.5f, %d of %d wrong, near %.2f find %.2f light %.2f mirror %.2f air %.2f ms", width,
            bright / count, wrong, count, ms[0], ms[1], ms[2], ms[3], ms[4]);
        return on = !wrong && bright > 0;
    }

    // tv: where the picture goes; none: all but the last pass.
    bool run(uint32_t *tv, double *ms)
    {
        Frame &f = island->scene.frame;
        f.width = width, f.height = width * 9 / 16;
        chip_flush(island, offsetof(Island, cells));
        const Pass pass = {{(unsigned long)island, (unsigned long)between, (unsigned long)words, (unsigned long)tv}, f};
        const uint32_t across = (f.width + 7) / 8, down = (f.height + 7) / 8;
        const Step steps[PASSES] = {{&near_kernel, &pass, sizeof pass, (NEAR_X + 7) / 8, (NEAR_Y + 7) / 8}, {&find_kernel, &pass, sizeof pass, across, down},
            {&light_kernel, &pass, sizeof pass, across, down}, {&mirror_kernel, &pass, sizeof pass, across, down},
            {&air_kernel, &pass, sizeof pass, across, down}, {&finish_kernel, &pass, sizeof pass, TV_X / 8, TV_Y / 8}};
        // Behind a page that covers everything only the last pass is needed.
        return island->scene.classic && tv ? chip_run(steps + 5, 1, ms + 5) : chip_run(steps, tv ? PASSES : PASSES - 1, ms);
    }

    // False: nothing was drawn, show the game's own picture. loud: how loud the one who speaks is, under 0 when nobody knows.
    bool draw(const isle::Game &game, const uint32_t *drawing, uint32_t *tv, double now, float loud)
    {
        if (!on) return false;
        const float dt = (float)fmin(fmax(now - last, 0), 0.1);
        last = now;
        if (now - second >= 1 && !each_second(now)) return false;
        if (cooling) return false;
        const uint was = world.built;
        world.update(game, dt, loud);
        if (world.built != was) chip_flush(island, sizeof *island);      // a house has gone, or one more stands
        memcpy(words, drawing, UI_X * UI_Y * 4);
        chip_flush(words, UI_X * UI_Y * 4);
        const double before = clockNow();
        pages.draw(game, words + UI_X * UI_Y, chip_flush);
        const double wrote = (clockNow() - before) * 1000;
        writing += wrote, longest = fmax(longest, wrote);
        double ms[PASSES] = {}, all = 0;
        if (!run(tv, ms)) { on = false, say("light: the chip gave up, the old picture goes on"); return false; }
        for (int i = 0; i < PASSES; i++) sum[i] += ms[i], all += ms[i];
        worst = fmax(worst, all), work += all, pictures++;
        fit(all);
        return true;
    }

    // Fewer or more pixels, so that a picture is ready in time: less at once, more only after a second of room.
    void fit(double ms)
    {
        if (island->scene.classic) return;
        const double wide = width * sqrt(ENOUGH_MS / fmax(ms, 0.1));
        if (ms > MOST_MS) width = (int)fmax(NARROW, floor(wide / STEP) * STEP), calm = 0;
        else if (width < WIDE && wide > width + STEP) { if (++calm >= 60) width = std::min((int)WIDE, width + STEP), calm = 0; }
        else calm = 0;
    }

    bool each_second(double now)
    {
        heat.worked += now - second;
        const int celsius = chip_celsius(), rest = heat_rest(&heat, celsius);
        if (rest < 0) { on = false, say("light: no temperature for too long, the old picture goes on"); return false; }
        if (cooling != (rest > 0)) cooling = rest > 0, say("light: %s at %d C", cooling ? "rests" : "goes on", celsius);
        static int seconds;
        if (pictures && ++seconds % 10 == 1)
            say("light: %d wide, %.2f ms (%.2f at most): near %.2f find %.2f light %.2f mirror %.2f air %.2f finish %.2f; page %.2f (%.2f at most) of the processor's; %d pictures, %d C", width, work / pictures, worst,
                sum[0] / pictures, sum[1] / pictures, sum[2] / pictures, sum[3] / pictures, sum[4] / pictures, sum[5] / pictures, writing / pictures, longest, pictures, celsius);
        memset(sum, 0, sizeof sum), worst = work = writing = longest = 0, pictures = 0, second = now;
        return true;
    }
};
