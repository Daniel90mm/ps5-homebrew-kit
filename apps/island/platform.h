// What the game needs from a machine, and the one loop that all of them share. The PS5's side is
// apps/island-ps5/main.cpp. Everything else in this folder is the game itself.
#pragma once
#include <stdio.h>
#include "sound.h"
#include "view.h"

namespace isle {

// The buttons of a DualShock 4, with the numbers that the PS4 and the PS5 both use.
enum Button : uint32_t {
    B_L3 = 0x2, B_R3 = 0x4, B_OPTIONS = 0x8, B_UP = 0x10, B_RIGHT = 0x20, B_DOWN = 0x40, B_LEFT = 0x80,
    B_L2 = 0x100, B_R2 = 0x200, B_L1 = 0x400, B_R1 = 0x800,
    B_TRIANGLE = 0x1000, B_CIRCLE = 0x2000, B_CROSS = 0x4000, B_SQUARE = 0x8000, B_TOUCH = 0x100000,
};

struct Controls {           // all at rest when there is no controller
    uint32_t buttons = 0;
    uint8_t leftX = 128, leftY = 128, rightX = 128, rightY = 128;
};

inline float stickAxis(uint8_t raw)
{
    const float v = ((int)raw - 128) / 128.0f;
    return v > -0.08f && v < 0.08f ? 0.0f : v;
}

inline Pad padFrom(const Controls &now, const Game &game)
{
    const auto on = [&](uint32_t button) { return (now.buttons & button) != 0; };
    Pad p = {};
    p.up = on(B_UP), p.down = on(B_DOWN), p.left = on(B_LEFT), p.right = on(B_RIGHT);
    p.cross = on(B_CROSS), p.circle = on(B_CIRCLE), p.square = on(B_SQUARE), p.triangle = on(B_TRIANGLE), p.options = on(B_OPTIONS);
    p.x = stickAxis(now.leftX), p.y = stickAxis(now.leftY), p.lookX = stickAxis(now.rightX), p.lookY = stickAxis(now.rightY);
    p.run = on(B_R2);
    p.kiko = on(B_L3) || (!game.secrets.radioOpen && on(B_L1));   // at the radio L1 and R1 turn the dial
    p.toggle3d = on(B_R3);
    p.strafeL = game.secrets.radioOpen && on(B_L1), p.strafeR = game.secrets.radioOpen && on(B_R1);
    p.note = on(B_L2) ? 6 : 0;
    return p;
}

// What the Glass Box shows: the Stalker's net and the mouth that speaks. Another thread may be playing the sound.
inline void inspectFrom(InspectData &d, const Game &game, Sound &sound, float frameMs)
{
    d.frameMs = frameMs;
    d.view3d = game.view3d;
    d.hasBrain = game.brain.neural;
    for (int i = 0; i < 8; i++) d.brainIn[i] = game.brain.inputs[i], d.brainHid[i] = game.brain.hidden[i];
    static char stalkBuf[32];
    if (game.brain.stalkerActive) {
        snprintf(stalkBuf, sizeof stalkBuf, "NET S:%.2f F:%+.2f D:%.2f", game.brain.stalker[T_SPEED], game.brain.stalker[T_FLANK], game.brain.stalker[T_SKEPTIC]);
        d.stalkerNote = stalkBuf;
    } else {
        d.stalkerNote = game.decoyActive ? "STALK: LURED BY KIKO" : "";
    }
    d.tuneNotes = sound.now.hum.n > 0 ? sound.now.hum.n : sound.now.yours.n;
    static char phBuf[2] = {'-', 0};
    const Sound::Mouths mouth = sound.mouths();
    const auto from = [&](const auto &m) { d.f1 = m.f1, d.f2 = m.f2, d.f3 = m.f3, d.voiceLevel = m.voice, d.hissLevel = m.hiss; };
    if (sound.now.voice >= 0 && mouth.speaker.voice + mouth.speaker.hiss > 0.005f) {
        from(mouth.speaker);
        d.speaker = sound.now.voice < SPEAKERS ? NAME[sound.now.voice] : sound.now.voice == V_YOU ? "you" : "it";
        const int li = std::max(0, std::min(std::max(0, sound.now.line.n - 1), (int)mouth.letterAt));
        phBuf[0] = (sound.now.line.n > 0 && sound.now.line.letter[li] >= 32) ? sound.now.line.letter[li] : '-';
        d.phoneme = phBuf;
    } else if (sound.now.humLoud > 0.01f && sound.now.humBeat >= 0) {
        from(mouth.singer);
        d.speaker = sound.now.singer < SPEAKERS ? NAME[sound.now.singer] : "it";
        phBuf[0] = 'h';
        d.phoneme = phBuf;
    } else {
        d.speaker = "idle";
        d.phoneme = "-";
    }
}

struct Platform {
    virtual ~Platform() {}
    virtual double seconds() = 0;                   // a clock that only goes forward
    virtual Controls read() = 0;                    // the controller now
    virtual void show(const uint32_t *low) = 0;     // LOW_W x LOW_H, 0xRRGGBB, into the buffer that the TV does not show
    virtual void flip() = 0;                        // shows it, and waits until the other buffer is free
    virtual bool drawsIsland() { return false; }    // true: show() draws the world, and gets only what lies over it (View::over)
    virtual bool writesPages() { return false; }    // true: with drawsIsland(), show() also writes the words, choices and menus (View::pages)
    virtual bool ended() { return false; }          // true: leave the loop
};

// The game until the platform ends it. For a TV: the picture keeps 5% from the edges.
inline void play(Platform &on, Game &game, Sound &sound)
{
    static View view;
    view.safeZone = true;
    game.intro = true;
    static uint32_t low[LOW_W * LOW_H];
    InspectData inspect;
    bool touchWas = false;
    float lastFrameMs = 0.0f;
    double last = on.seconds();
    while (!on.ended()) {
        const double now = on.seconds();
        const float dt = now - last > 0.1 ? 0.1f : (float)(now - last);
        last = now;
        const Controls controls = on.read();
        const bool touchNow = (controls.buttons & B_TOUCH) != 0;
        if (touchNow && !touchWas) inspectCycleMode(inspect);
        touchWas = touchNow;
        game.step(padFrom(controls, game), dt);
        if (inspect.on) inspectFrom(inspect, game, sound, lastFrameMs);
        view.over = on.drawsIsland(), view.pages = on.writesPages();
        view.draw(game, low, inspect.on ? &inspect : nullptr);
        sound.listen(game);
        on.show(low);
        lastFrameMs = (float)((on.seconds() - now) * 1000.0);
        on.flip();
    }
}

}
