// What the Controller Lab shows and does, without a call of the PS5: the list of things to feel, the marks, and the picture.
// The picture is drawn with Island's own canvas, letters and colours (view.h). main.cpp has the console's side.
#pragma once
#include <math.h>
#include <string>
#include "platform.h"
#include "../dualsense/dualsense.h"

struct Lab {
    enum Kind { MOTOR, ROLL, PLAY, LEVEL, PULL, COLOR };
    enum Mark { UNKNOWN, FELT, NOTHING };
    struct Thing { const char *name; Kind kind; int what; float side; };
    static const int THINGS = 14;
    static const Thing &thing(int i)
    {
        static const Thing ALL[THINGS] = {
            {"Plain motor rumble", MOTOR, 0, 0},       {"Strong rumble", ROLL, 0, 0},
            {"Step, left hand", PLAY, DS_STEP, -1},     {"Step, right hand", PLAY, DS_STEP, 1},
            {"Creaking door", PLAY, DS_CREAK, 0},       {"Heavy thud", PLAY, DS_THUD, 0},
            {"Rain", LEVEL, DS_RAIN, 0},                {"Heartbeat", LEVEL, DS_HEARTBEAT, 0},
            {"Pull R2: stiff door", PULL, DS_DOOR, 0},  {"Pull R2: oar", PULL, DS_OAR, 0},
            {"Pull R2: winch teeth", PULL, DS_WINCH, 0}, {"Pull R2: bow", PULL, DS_BOW, 0},
            {"Pull R2: shaking", PULL, DS_TREMBLE, 0},  {"Light bar colour", COLOR, 0, 0}};
        return ALL[i];
    }

    int at = 0, pull = DS_FREE, color = DS_LIGHT_LAMP;
    bool on[THINGS] = {};                        // of LEVEL and PULL: it goes on
    Mark mark[THINGS] = {};
    bool motors = false;                         // wanted: the plain motors in place of the voice coils. main.cpp does it
    // Of the microphone, set by main.cpp.
    int silent = 0;
    // Of the touchpad: where the fingers are and were. SIDE x DOWN is its size in the controller's numbers.
    static const int SIDE = 1920, DOWN = 1080, TRAIL = 160;
    struct Spot { int x, y, finger; } trail[TRAIL] = {};
    int spots = 0, fingers = 0, clicks = 0, far_x = 0, far_y = 0, most = 0;
    bool pressed = false;
    void touch(const PadState &s)
    {
        fingers = s.touches > 2 ? 2 : s.touches;
        most = fingers > most ? fingers : most;
        for (int i = 0; i < fingers; i++) {
            trail[spots++ % TRAIL] = {s.touch[i].x, s.touch[i].y, i};
            far_x = s.touch[i].x > far_x ? s.touch[i].x : far_x, far_y = s.touch[i].y > far_y ? s.touch[i].y : far_y;
        }
        const bool now = s.buttons & PAD_TOUCHPAD;
        clicks += now && !pressed, pressed = now;
        if (!fingers && !now) spots = 0;         // lifted: a clean pad
    }
    bool listens = false, works = false, ready = false, coils = false, pad = false;
    float level = 0;
    std::string words = "Nothing yet.";
    double took = 0;

    // down: the buttons that went down in this picture.
    void press(uint32_t down, DualSense &feel)
    {
        if (down & PAD_UP) at = (at + THINGS - 1) % THINGS;
        if (down & PAD_DOWN) at = (at + 1) % THINGS;
        if (down & PAD_CROSS) go(feel);
        if (down & (PAD_SQUARE | PAD_TRIANGLE)) {
            mark[at] = down & PAD_SQUARE ? FELT : NOTHING;
            if (on[at]) go(feel);                // off again
            at = (at + 1) % THINGS;
        }
    }
    void go(DualSense &feel)
    {
        const Thing &t = thing(at);
        switch (t.kind) {
        case MOTOR: motors = on[at] = !on[at]; break;
        case ROLL: on[at] = !on[at]; break;      // main.cpp strikes again and again
        case PLAY: ds_play(&feel, (DsEffect)t.what, 1, t.side); break;
        case LEVEL: on[at] = !on[at]; ds_level(&feel, (DsLevel)t.what, on[at] ? 0.8f : 0); break;
        case PULL:
            for (int i = 0; i < THINGS; i++) if (i != at && thing(i).kind == PULL) on[i] = false;
            on[at] = !on[at], pull = on[at] ? t.what : DS_FREE;
            ds_trigger(&feel, DS_RIGHT, (DsTrigger)pull, 1);
            break;
        case COLOR: color = color + 1 >= DS_LIGHT_LISTEN ? DS_LIGHT_LAMP : color + 1; break;
        }
    }
    void hear(const std::string &now, double seconds) { words = now, took = seconds; }

    void draw(isle::View &v) const
    {
        const int L = 24, R = 250, TOP = 44, HIGH = 180;
        v.box(0, 0, isle::LOW_W, isle::LOW_H, 'L');
        v.text(std::string("Controller Lab"), L, 18, 'Y', 2);
        v.panel(L, TOP, 214, HIGH), v.panel(R, TOP, 206, HIGH);

        v.text("Hold L2, speak, let go", L + 10, TOP + 10, 'C');
        v.text(!pad ? "No controller" : listens ? "Listening" : works ? "Working out the words" : ready ? "Microphone ready" : silent & 1 ? "The PS5 finds no microphone"
               : silent & 4 ? "MUTED: press the mute button" : silent ? "Something else has it" : "Microphone loading",
               L + 10, TOP + 26, listens ? 'B' : ready || works ? 'P' : silent ? 'K' : 'M');
        const int lit = (int)(sqrtf(level) * 24 + 0.5f);
        for (int i = 0; i < 24; i++) v.box(L + 10 + i * 8, TOP + 40, 6, 9, i < lit ? i > 20 ? 'B' : 'P' : 'E');
        char line[60];
        snprintf(line, sizeof line, took > 0 ? "You said (%.1f s)" : "You said", took);
        v.text(line, L + 10, TOP + 58, 'M');
        v.wrap(words, L + 10, TOP + 70, 32, 'C', 1 << 30, 5);

        const int px = L + 10, py = TOP + 129, wide = 80, high = 45;
        v.box(px - 1, py - 1, wide + 2, high + 2, pressed ? 'B' : 'M'), v.box(px, py, wide, high, 'E');
        for (int i = spots > TRAIL ? spots - TRAIL : 0; i < spots; i++) {
            const Spot &s = trail[i % TRAIL];
            const int x = std::min(s.x, SIDE - 1) * wide / SIDE, y = std::min(s.y, DOWN - 1) * high / DOWN, big = i >= spots - fingers ? 2 : 0;
            v.box(std::max(px, px + x - big), std::max(py, py + y - big), 1 + 2 * big, 1 + 2 * big, s.finger ? 'Y' : 'C');
        }
        v.text(std::string("Touchpad"), px + wide + 10, py + 2, 'C');
        snprintf(line, sizeof line, "Fingers: %d", fingers), v.text(line, px + wide + 10, py + 16, fingers ? 'P' : 'M');
        snprintf(line, sizeof line, "Clicks: %d", clicks), v.text(line, px + wide + 10, py + 30, clicks ? 'P' : 'M');

        for (int i = 0; i < THINGS; i++) {
            const int y = TOP + 7 + i * 12;
            if (i == at) v.box(R + 6, y - 2, 194, 12, 'E'), v.text(">", R + 9, y, 'B');
            v.text(thing(i).name, R + 18, y, i == at ? 'C' : 'M');
            if (mark[i]) v.text(mark[i] == FELT ? "felt" : "none", R + 170, y, mark[i] == FELT ? 'P' : 'K');
            else if (on[i]) v.text("on", R + 170, y, 'Y');
        }
        v.text("Cross: try it    Square: I felt it    Triangle: I felt nothing", L, 232, 'C');
        v.text("Up and Down: choose    Hold Options: leave", L, 245, 'M');
        if (pad && !coils) v.text("Simple rumble only", R + 98, 26, 'K');
    }
};
