// What the house under the lighthouse sounds like (below.h): steps that go on after yours, breathing that stops
// when it listens, a tune through a door. No files. Part of Sound in sound.h.
#pragma once
#include "game.h"

namespace isle {

struct LowSound {
    volatile float room = 0, breath = 0, tune = 0, wrong = 0;       // 0 to 1
    volatile int steps = 0, others = 0, doors = 0, knocks = 0;
    float room_ = 0, breath_ = 0, tune_ = 0, soft = 0, dull = 0, dark = 0;
    float step = 9, other = 9, door = 9, knock = 9, drip = 0, dripHz = 900;  // seconds since each began
    int steps_ = 0, others_ = 0, doors_ = 0, knocks_ = 0;

    void listen(const Game &g)
    {
        const Below &b = g.low;
        const bool on = b.on && g.screen != TITLE;
        steps = b.steps, others = b.others, doors = b.doors, knocks = b.knocks;
        const bool girl = b.room == R_NURSERY || b.mode == M_GIRL || b.mode == M_PAPER;
        room = !on || b.ear == 2 || b.jolt < 2 ? 0 : 1;                           // when it listens there is nothing to hear at all
        breath = !on || b.ear || b.jolt < 2 || girl || b.mode == M_END ? 0 : b.mode == M_THING || b.mode == M_TRIAL || b.mode == M_CHOICE ? 1 : b.room == R_LONG ? 0.8f
                 : g.s.below.stage >= L_VOICES ? 0.35f : 0;
        const float far_ = b.room == R_HALL ? std::max(0.0f, 1 - fabsf(b.x - 280) / 230) : b.room == R_LONG ? std::max(0.0f, 1 - fabsf(b.x - 940) / 500) : b.room == R_NURSERY ? 1 : 0;
        tune = !on || b.ear || b.jolt < 2 || b.mode == M_THING || b.mode == M_TRIAL ? 0 : far_;
        wrong = b.room != R_NURSERY && g.s.below.stage >= L_TABLE;  // then it is not her that hums
    }

    static float tone(double t, float hz) { return sinf((float)(t * hz - floor(t * hz)) * 6.2831853f); }

    float next(double t, float noise, uint32_t dice)
    {
        const float dt = 1 / 48000.0f;
        const auto started = [](int now, int &was, float &since) { if (now > was) since = 0; was = now; };
        started(steps, steps_, step), started(others, others_, other), started(doors, doors_, door), started(knocks, knocks_, knock);
        room_ += (room - room_) * 0.0004f, breath_ += (breath - breath_) * 0.00025f, tune_ += (tune - tune_) * 0.0001f;
        step += dt, other += dt, door += dt, knock += dt, drip += dt;
        if (room_ < 0.001f && breath_ < 0.001f && tune_ < 0.001f && door > 2 && step > 1 && other > 1 && knock > 2) return 0;
        soft += (noise - soft) * 0.09f, dull += (soft - dull) * 0.05f, dark += (noise - dark) * 0.004f;
        float v = room_ * (dark * 0.55f + tone(t, 36.5f) * 0.05f + tone(t, 55.3f) * 0.035f * (0.5f + 0.5f * tone(t, 0.09f)));
        if (drip > 5.5f + (dice >> 5 & 1023) / 180.0f) drip = 0, dripHz = 700 + (dice & 511);
        if (drip < 0.5f) v += room_ * tone(t, dripHz * (1 + drip * 0.4f)) * expf(-drip * 16) * 0.10f;
        const float pull = tone(t, 0.23f), air = pull > 0 ? pull : -pull * 0.55f;                  // in, and longer out
        v += breath_ * (soft - dull) * air * air * 0.50f;
        const auto foot = [&](float s, float body, float hard) { return s < 0.16f ? 0.24f * expf(-s * 34) * (dull * 5.0f * body + tone(t, 68 * body) * 0.22f * hard) : 0; };
        v += foot(step, 1, 1) + foot(other, 0.72f, 0.75f);          // the second one is heavier
        if (door < 0.9f) v += (door < 0.75f ? sinf(door * 4.2f) * tone(t, 190 + 130 * door + 30 * tone(t, 23)) * 0.035f * (0.5f + 0.5f * tone(t, 41 - door * 20)) : 0) + foot(door - 0.74f < 0 ? 9 : door - 0.74f, 0.8f, 1.4f);
        for (int i = 0; i < 3; i++) if (knock > i * 0.34f) v += foot(knock - i * 0.34f, 1.7f, 0.8f);
        if (tune_ > 0.002f) {                                        // eight notes; the last but one is a little off when it hums them
            static const float NOTES[8] = {392, 440, 494, 392, 330, 392, 294, 0};
            const float beat = (float)fmod(t * 1.35, 11.0);
            const int i = (int)beat;
            if (i < 8 && NOTES[i] > 0) {
                const float into = beat - i, hz = NOTES[i] * (wrong > 0.5f ? (i == 6 ? 1.045f : 0.5f) : 1);
                v += tune_ * sinf(into * 3.14159f) * (tone(t, hz) + 0.25f * tone(t, hz * 2.003f) + soft * 0.4f) * (wrong > 0.5f ? 0.07f : 0.035f);
            }
        }
        return v;
    }
};

}  // namespace isle
