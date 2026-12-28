// Short tones for the TV: play() from the game, fill() from the sound's thread.
#pragma once
#include <math.h>
#include <stdint.h>

struct Tones {
    struct Tone { float from, to, seconds; };    // Hz at its start and at its end
    static constexpr Tone TONES[] = {            // one line for each Game::Event, in the same order
        {0, 0, 0},                               // NOTHING
        {440, 880, 0.25f},                       // START
        {880, 1320, 0.08f},                      // COLLECT
        {300, 620, 0.12f},                       // DASH
        {180, 70, 0.3f},                         // HIT
        {520, 260, 0.15f},                       // PUSH
        {330, 55, 0.8f},                         // OVER_EVENT
    };
    enum { PEAK = 5000 };                        // of 32767
    uint32_t asked = 0;                          // the count in the high bits: the same tone twice is two tones
    uint32_t heard = 0;
    Tone now = {0, 0, 0};
    float at = 1, phase = 0;

    void play(uint32_t which)                    // a number of TONES, from 1
    {
        const uint32_t last = __atomic_load_n(&asked, __ATOMIC_RELAXED);
        __atomic_store_n(&asked, ((last >> 8) + 1) << 8 | which, __ATOMIC_RELEASE);
    }

    void fill(int16_t *stereo, int frames)
    {
        const uint32_t want = __atomic_load_n(&asked, __ATOMIC_ACQUIRE);
        if (want != heard) heard = want, now = TONES[(want & 255) % (sizeof TONES / sizeof TONES[0])], at = 0;
        for (int i = 0; i < frames; i++) {
            float loud = 0;
            if (at < now.seconds) {
                const float t = at / now.seconds;
                phase += (now.from + (now.to - now.from) * t) / 48000;
                phase -= floorf(phase);
                loud = sinf(6.2831853f * phase) * (1 - t) * fminf(1, at * 400);      // no click at either end
                at += 1.0f / 48000;
            }
            stereo[2 * i] = stereo[2 * i + 1] = (int16_t)(PEAK * loud);
        }
    }
};
