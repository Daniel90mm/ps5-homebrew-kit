// The game, and nothing of the PS5: what happens in a step, what it looks like, and which sounds it asks for. Start your own game here.
// Lights fall into the sea; the boat catches them. Three missed: over. Cross begins again.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "canvas.h"

struct Input {
    float x, y;                                  // the left stick or the arrows: -1 left and up, 1 right and down
    float l2, r2;                                // the triggers: 0 to 1
    bool go;                                     // Cross went down in this step
};

struct Game {
    enum Event { NOTHING, CAUGHT, MISSED, OVER, BEGIN, EVENTS };     // EVENTS: how many. Each has its line in tones.h
    enum { LIGHTS = 4, LIVES = 3, SEA = 236, BOAT = 44 };
    struct Light { float x, y, speed; };

    Light light[LIGHTS];
    float boat = Canvas::W / 2, time = 0;
    int score = 0, best = 0, lives = LIVES;
    uint32_t dice = 1;                           // our own random numbers: the same start gives the same game, so tests can repeat it

    Game() { begin(); }
    float random() { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return (float)(dice >> 8) / (1 << 24); }
    void drop(Light &l, float above) { l.x = 20 + random() * (Canvas::W - 40), l.y = -above, l.speed = 40 + random() * 30 + (float)score * 2; }
    void begin() { score = 0, lives = LIVES; for (int i = 0; i < LIGHTS; i++) drop(light[i], 10 + (float)i * 70); }

    // One step of so many seconds. Never more than one event a step: the most important one.
    Event step(const Input &in, float seconds)
    {
        time += seconds;
        if (!lives) { if (!in.go) return NOTHING; begin(); return BEGIN; }
        boat = fminf(fmaxf(boat + in.x * 260 * seconds, BOAT / 2), Canvas::W - BOAT / 2);
        Event event = NOTHING;
        for (Light &l : light) {
            l.y += l.speed * seconds;
            if (l.y > SEA - 14 && l.y < SEA && fabsf(l.x - boat) < BOAT / 2 + 3) { score++, drop(l, 10); if (event == NOTHING) event = CAUGHT; }
            else if (l.y >= SEA) { drop(l, 10); if (lives) event = --lives ? MISSED : OVER; }
        }
        if (score > best) best = score;
        return event;
    }

    void draw(Canvas &c) const
    {
        for (int y = 0; y < Canvas::H; y++) c.box(0, y, Canvas::W, 1, y < SEA ? Canvas::mix(0x0b1026, 0x3a3358, (float)y / SEA) : 0x10243a);
        for (int i = 0; i < 40; i++) c.box(i * 197 % Canvas::W, i * 71 % 150, 1, 1, 0x8890b0);
        for (int x = 0; x < Canvas::W; x += 12) c.box(x, SEA + 4 + (int)(2 * sinf(time * 2 + (float)x * 0.05f)), 7, 1, 0x3c6a88);
        for (const Light &l : light) c.box((int)l.x - 4, (int)l.y - 4, 9, 9, 0x6a5a30), c.box((int)l.x - 2, (int)l.y - 2, 5, 5, 0xffe08a);
        const int x = (int)boat, y = SEA + (int)(2 * sinf(time * 2 + boat * 0.05f));
        c.picture(x - picture_boat.w / 2, y + 3 - picture_boat.h, picture_boat);          // assets/boat.png
        c.number(12, 10, 3, 0xffe08a, score);
        for (int i = 0; i < lives; i++) c.box(Canvas::W - 18 - i * 14, 12, 8, 8, 0xe07060);
        if (lives) return;
        c.text(-1, 90, 6, 0xf0e8d8, "THE SEA IS DARK");
        c.text(-1, 136, 3, 0xa8b0c8, "CROSS: AGAIN");
        c.text(-1, 160, 3, 0xa8b0c8, "HOLD OPTIONS: LEAVE");
    }
};
