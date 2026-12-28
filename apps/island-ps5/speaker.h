// The game's sound for the controller's small speaker: one channel, without the deep tones that it cannot play, and pressed
// softly under the ceiling of pad.h, so that quiet things are heard and loud ones do not crackle.
#pragma once
#include "../dualsense/pad.h"

struct Speaker {
    float low = 0;

    void mix(const int16_t *stereo, int16_t *mono, int count)
    {
        for (int i = 0; i < count; i++) {
            const float x = ((float)stereo[2 * i] + (float)stereo[2 * i + 1]) / 65536;
            low += 0.026f * (x - low);           // 200 Hz
            const float loud = 5 * (x - low);
            mono[i] = (int16_t)(MOST_SPEAKER * loud / (1 + (loud < 0 ? -loud : loud)));
        }
    }
};
