// What the player feels of the game through the DualSense: rain, own steps, a door that locks, and a light bar for the mood.
// dualsense.h does the work and keeps the ceilings. The pause menu's "Rumble" sets how much; 0 is off.
#pragma once
#include "../dualsense/dualsense.h"
#include "leave.h"
#include "sound.h"

struct GameFeel {
    DualSense out;                               // static storage: its thread uses it
    bool on = false;
    uint32_t heard = 0;                          // events of the sound that were felt already
    int touch = -1;
    float breath = 0, shown = 0;                 // of the light bar

    // False: the port of the voice coils was refused, so nothing is felt and the menu does not offer it.
    bool open(const PadSystem &calls, int32_t user, int32_t pad)
    {
        on = ds_open(&out, &calls, user, pad) == 1;
        if (!on) ds_close(&out);
        return on;
    }
    void close() { if (on && ds_close(&out) < 0) say("the controller's outputs did not close in a second"); on = false; }

    // The light bar: white while the microphone listens; the feeling of whoever you talk to, else the weather and the hour.
    static DsLight mood(const isle::Game &g, const isle::Sound &sound)
    {
        static const DsLight FACE[isle::FEELS] = {DS_LIGHT_LAMP, DS_LIGHT_JOY, DS_LIGHT_DANGER, DS_LIGHT_NIGHT, DS_LIGHT_FEAR, DS_LIGHT_WONDER};
        if (g.aloud.stage == isle::Aloud::LISTENS) return DS_LIGHT_LISTEN;
        if (g.screen == isle::TALK && g.c.feel >= 0 && g.c.feel < isle::FEELS) return FACE[g.c.feel];
        if (sound.next.near_ > 0.2f) return DS_LIGHT_DANGER;
        if (sound.next.rain > 0.5f) return DS_LIGHT_STORM;
        return g.screen != isle::TITLE && g.dark() ? DS_LIGHT_NIGHT : DS_LIGHT_LAMP;
    }

    // How bright: it breathes while somebody thinks of an answer, and swells slowly with the letters that are spoken.
    // In 16 steps, so that the controller does not get a new color with every picture.
    float bright(const isle::Game &g, const isle::Sound &sound)
    {
        float level = 0.6f;
        if (g.aloud.stage == isle::Aloud::LISTENS) return 1;
        if (g.screen == isle::TALK) {
            const bool speaks = sound.next.shown != shown;
            shown = sound.next.shown;
            breath = g.c.waiting ? breath + 1.0f / 60 : 0;
            if (g.c.waiting) level = 0.55f - 0.4f * cosf(breath * 4);
            else if (speaks) level = 0.75f + 0.2f * sinf(shown * 0.2f);  // about once a second
        }
        return (float)(int)(level * 16 + 0.5f) / 16;
    }

    // Once a frame, after the sound has listened to the game.
    void frame(const isle::Game &g, const isle::Sound &sound, uint32_t buttons, bool connected)
    {
        if (!on) return;
        if (touch != g.touch) {
            touch = g.touch;
            const int percent = touch == 2 ? 80 : touch == 1 ? 40 : 0;
            ds_settings(&out, percent, 0, 100, percent == 0);
        }
        const isle::Sound::Moment &now = sound.next;
        if (now.events - heard > 16) heard = now.events - 16;  // the ring keeps 16
        for (; heard != now.events; heard++) {
            const isle::Sound::Event &e = now.event[heard % 16];
            static const float GROUND[] = {0.6f, 0.5f, 0.9f, 1.1f, 1.3f};  // sand, grass, road, stone, planks
            if (e.what <= isle::N_PLANK) ds_play(&out, DS_STEP, GROUND[e.what] * e.loud, e.pan * 6);
            else if (e.what == isle::N_LATCH) ds_play(&out, DS_THUD, 0.6f * e.loud, e.pan);
        }
        ds_level(&out, DS_RAIN, g.screen == isle::TITLE || now.mic ? 0 : 0.7f * now.rain);  // the microphone sits beside the coils
        ds_level(&out, DS_HEARTBEAT, now.mic ? 0 : now.near_);
        ds_light(&out, mood(g, sound), bright(g, sound));
        ds_frame(&out, buttons, connected);
    }
};
