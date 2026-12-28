// For scripts/try_laptop.py: the TV's stand-in writes a picture each second to FOLDER, and a player reaches every screen and action.
#pragma once
#include <math.h>
#include <stdio.h>
#include <unistd.h>

struct Video {
    int shown = 0;
    bool open() { return true; }
    void close() {}
    void draw(const uint32_t *low)
    {
        if (++shown % 60) return;
        char name[400];
        snprintf(name, sizeof name, FOLDER "/%02d.ppm", shown / 60);
        FILE *f = fopen(name, "wb");
        if (!f) return;
        fprintf(f, "P6 480 270 255\n");
        for (int i = 0; i < 480 * 270; i++) for (int k = 16; k >= 0; k -= 8) fputc((int)(low[i] >> k & 255), f);
        fclose(f);
    }
    bool flip() { usleep(16667); return true; }
};

static uint32_t played(const Game &game, Input &in)
{
    static int frame = 0, lastState = -1, ticks = 0, visits[3] = {0, 0, 0};
    frame++;
    if (frame > PLAY_SECONDS * 60) return PAD_OPTIONS;       // held until the program leaves
    if ((int)game.state != lastState) {
        lastState = (int)game.state;
        ticks = 0;
        visits[lastState]++;
    }
    ticks++;
    in.x = in.y = in.r2 = in.l2 = 0.0f;

    if (game.state == Game::TITLE) {
        if (visits[Game::TITLE] == 1 && ticks == 120) return PAD_CROSS;
        if (visits[Game::TITLE] >= 2 && ticks == 60) return PAD_CROSS;
        return 0;
    }
    if (game.state == Game::PLAY) {
        const bool careless = visits[Game::PLAY] == 1 && ticks > 480;
        if (!careless) {
            const Game::Spark *near = &game.spark[0];
            float closest = 1e9f;
            for (int i = 0; i < Game::SPARKS; i++) {
                const float dx = game.spark[i].x - game.px, dy = game.spark[i].y - game.py;
                const float d = dx * dx + dy * dy;
                if (d < closest) closest = d, near = &game.spark[i];
            }
            const float dx = near->x - game.px, dy = near->y - game.py;
            const float len = sqrtf(dx * dx + dy * dy);
            if (len > 6.0f) in.x = dx / len, in.y = dy / len;
            in.r2 = 1.0f;
            if (visits[Game::PLAY] == 1 && ticks >= 200 && ticks < 260) in.l2 = 1.0f;
            if (ticks == 140 || ticks == 360) return PAD_CROSS;
        } else {
            const Game::Comet *near = &game.comet[0];
            float closest = 1e9f;
            for (int i = 0; i < Game::COMETS; i++) {
                const float dx = game.comet[i].x - game.px, dy = game.comet[i].y - game.py;
                const float d = dx * dx + dy * dy;
                if (d < closest) closest = d, near = &game.comet[i];
            }
            const float dx = near->x - game.px, dy = near->y - game.py;
            const float len = sqrtf(dx * dx + dy * dy);
            if (len > 1.0f) in.x = dx / len, in.y = dy / len;
        }
        return 0;
    }
    if (game.state == Game::OVER) {
        if (ticks == 210) return PAD_CROSS;
        return 0;
    }
    return 0;
}
