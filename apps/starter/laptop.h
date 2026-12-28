// For scripts/try_laptop.py: the TV's stand-in writes a picture each second to FOLDER, and a player steers to the lowest light, lets three
// fall after a while, begins again and leaves. Change played() with your game. The controller and sound calls are ../dualsense/check.c.
#pragma once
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

static uint32_t played(const Game &game, Input &in)          // gives the buttons, and may set the stick
{
    static int frame, overs, dark;
    frame++;
    dark = game.lives ? 0 : dark + 1;
    if (dark == 1) overs++;
    if (frame > PLAY_SECONDS * 60) return PAD_OPTIONS;       // held until the program leaves
    if (!game.lives) return dark < 90 ? 0u : (uint32_t)PAD_CROSS;           // long enough for a picture of it
    const Game::Light *low = game.light;
    for (const Game::Light &l : game.light) if (l.y > low->y) low = &l;
    const float away = low->x - game.boat;
    in.x = !overs && frame > 360 ? (low->x < Canvas::W / 2 ? 1.0f : -1.0f) : away > 4 ? 1.0f : away < -4 ? -1.0f : 0.0f;
    return 0;
}
