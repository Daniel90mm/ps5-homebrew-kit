// Short tones, and your own sounds from assets/, for the TV: play() from the game, fill() from the sound's thread.
#pragma once
#include <math.h>
#include <stdint.h>
#include "assets.h"

struct Tone { float from, to, seconds; const Sound *sound = nullptr; };      // Hz at its start and at its end; or a sound of yours

struct Tones {
    static constexpr Tone TONES[] = {            // one line for each Game::Event, in the same order
        {0, 0, 0},                               // NOTHING
        {0, 0, 0, &sound_catch},                 // CAUGHT: assets/catch.wav
        {220, 140, 0.25f},                       // MISSED
        {330, 70, 0.9f},                         // OVER
        {440, 880, 0.3f},                        // BEGIN
    };
    enum { PEAK = 5000 };                        // of 32767
    uint32_t asked = 0;                          // the count in the high bits: the same tone twice is two tones
    uint32_t heard = 0;
    Tone now = {0, 0, 0};
    float at = 1, phase = 0;
    int frame = 0, turn = 0;                     // how far the sound and the music are
    const Sound *music = nullptr;                // goes round at half its loudness. Set it before the sound's thread starts

    void play(uint32_t which)                    // a number of TONES, from 1
    {
        const uint32_t last = __atomic_load_n(&asked, __ATOMIC_RELAXED);
        __atomic_store_n(&asked, ((last >> 8) + 1) << 8 | which, __ATOMIC_RELEASE);
    }

    void fill(int16_t *stereo, int frames)
    {
        const uint32_t want = __atomic_load_n(&asked, __ATOMIC_ACQUIRE);
        if (want != heard) heard = want, now = TONES[(want & 255) % (sizeof TONES / sizeof TONES[0])], at = 0, frame = 0;
        for (int i = 0; i < frames; i++) {
            float loud = 0;
            if (at < now.seconds) {
                const float t = at / now.seconds;
                phase += (now.from + (now.to - now.from) * t) / 48000;
                phase -= floorf(phase);
                loud = sinf(6.2831853f * phase) * (1 - t) * fminf(1, at * 400);      // no click at either end
                at += 1.0f / 48000;
            }
            for (int side = 0; side < 2; side++) {
                int sum = (int)(PEAK * loud);
                if (now.sound && frame < now.sound->frames) sum += now.sound->stereo[2 * frame + side];
                if (music && music->frames) sum += music->stereo[2 * turn + side] / 2;
                stereo[2 * i + side] = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
            }
            if (now.sound && frame < now.sound->frames) frame++;
            if (music && ++turn >= music->frames) turn = 0;
        }
    }
};
