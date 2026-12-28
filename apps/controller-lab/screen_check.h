// The laptop's stand-in for the TV, and a player: speaks for 3 s, tries every effect, marks them, and leaves. For tests/test_controller_lab.py.
#pragma once
#include <stdio.h>
#include <unistd.h>
extern "C" void fake_microphone_starts(void);

struct Video {
    int shown = 0;
    bool open() { return true; }
    void close() {}
    void draw(const uint32_t *low)
    {
        if (++shown % 60) return;                // a picture a second
        char name[300];
        snprintf(name, sizeof name, FOLDER "/lab-%02d.ppm", shown / 60);
        FILE *f = fopen(name, "wb");
        if (!f) return;
        fprintf(f, "P6 480 270 255\n");
        for (int i = 0; i < 480 * 270; i++) fputc((int)(low[i] >> 16 & 255), f), fputc((int)(low[i] >> 8 & 255), f), fputc((int)(low[i] & 255), f);
        fclose(f);
    }
    bool flip() { usleep(16667); return true; }
};

// Two fingers draw while the words are worked out, and one click.
static void swiped(double now, PadState &s)
{
    static double began;
    if (!began) began = now;
    const double t = now - began - 4.5;
    s.touches = 0;
    if (t < 0 || t > 2) return;
    s.touches = 2;
    s.touch[0].x = (uint16_t)(1919 * t / 2), s.touch[0].y = (uint16_t)(1079 * t / 2);
    s.touch[1].x = (uint16_t)(1919 - 1919 * t / 2), s.touch[1].y = 540;
    if (t > 1 && t < 1.7) s.buttons |= PAD_TOUCHPAD;
}

static uint32_t played(double now)
{
    static double began;
    static bool spoke;
    if (!began) began = now;
    const double t = now - began;
    if (t < 1) return 0;
    if (t < 4) { if (!spoke) spoke = true, fake_microphone_starts(); return PAD_L2; }
    if (t < 7) return 0;                         // the words are worked out
    const int n = (int)((t - 7) * 10);           // 0.1 s each: try, nothing, mark, nothing
    if (n < 14 * 4) return n % 4 == 0 ? PAD_CROSS : n % 4 == 2 ? n / 4 % 3 == 2 ? PAD_TRIANGLE : PAD_SQUARE : 0;
    return PAD_OPTIONS;
}
