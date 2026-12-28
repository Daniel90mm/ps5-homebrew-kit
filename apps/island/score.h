// Zero-asset real-time generative coastal soundtrack and psychoacoustic horror engine.
// Pure float synthesis, no files, no heap allocations, no PS4 calls, no game.h dependency.
//
// Voices:
//   - 4 Karplus-Strong plucked acoustic strings (1024-sample delay lines)
//   - 4 dual-oscillator warm detuned maritime reed voices (Chebyshev harmonics)
//   - 3 celesta / bell harmonic voices (struck tine + overtone shimmer)
//   - 2 low bowed tension drones (slow rosin bow swell + warm lowpass)
//   - 2 eerie waterphone scrape voices (inharmonic gliding modal partials)
//   - 1 sub-bass heartbeat pulse (Midnight Stalker)
//   - Gentle internal surf swell used only in standalone OST storm render
//
// States smoothly crossfaded via ScoreParams::target[SCORE_COUNT]:
//   SCORE_MIST    Morning Mist (sparse open-fifth harmonic haze)
//   SCORE_WARMTH  Village Warmth (timbre/key shift toward nearest villager)
//   SCORE_STORM   Storm / Wind (minor reed drone and low surf swell)
//   SCORE_DREAD   Consensus Dread (microtonal detune when blamed or gone)
//   SCORE_STALKER Midnight Stalker (sub-bass pulse + waterphone; dead silent on hush)
//   SCORE_LIGHT   Lighthouse Restored (warm Lydian resolution)
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>

namespace isle {

enum ScoreState : uint8_t {
    SCORE_MIST = 0,
    SCORE_WARMTH = 1,
    SCORE_STORM = 2,
    SCORE_DREAD = 3,
    SCORE_STALKER = 4,
    SCORE_LIGHT = 5,
    SCORE_COUNT = 6,
};

struct ScoreParams {
    float target[SCORE_COUNT] = {}; // desired weight per state (0..1)
    float master = 1.0f;            // overall gate (0 on hush, radio, below, quiet)
    float duck = 1.0f;              // dialogue ducking (0.5 while talking)
    float stormAmt = 0.0f;          // 0..1 wind/rain intensity
    float dreadAmt = 0.0f;          // 0..1 microtonal detune depth (blamed/gone)
    float stalkerMove = 0.0f;       // 0..1 entity moving / pursuit intensity
    float stalkerNear = 0.0f;       // 0..1 proximity (0 far, 1 close)
    int villager = -1;              // -1 none, 0..4 Mira/Otto/Bea/Sten/Pip
    bool hush = false;              // true during 1.8s pre-caught silence drop
    bool ostMode = false;           // standalone OST mode (full level + storm surf bed)
    uint8_t opening = 0;            // which part of the written tune plays instead (Opening), 0 none
};

// The title and the journey have a tune of their own, written out: a waltz for the harbour, the same tune slow and high at
// sea, low and in minor in the storm, hardly anything when the light is out, and Ida's three notes in the boat.
enum Opening : uint8_t { O_NONE, O_HARBOUR, O_NIGHT, O_STORM, O_DARK, O_BOAT };

struct Score {
    static constexpr float SR = 48000.0f;
    static constexpr int CTRL_TICK = 32;
    static constexpr int KS_VOICES = 4;
    static constexpr int KS_MAX = 1024;
    static constexpr int REED_VOICES = 4;
    static constexpr int BELL_VOICES = 3;
    static constexpr int BOW_VOICES = 2;
    static constexpr int WP_VOICES = 2;
    static constexpr int CHORUS_LEN = 1024;

    // ---- Fast math helpers ----
    static const float *sinTable()
    {
        static float tab[2049];
        if (tab[512] == 0.0f) {
            for (int i = 0; i <= 2048; i++)
                tab[i] = sinf(i * 3.14159265f / 1024.0f);
        }
        return tab;
    }
    static float fastSin(uint32_t ph)
    {
        const float *tab = sinTable();
        const int i = ph >> 21;
        return tab[i] + (tab[i + 1] - tab[i]) * ((ph & 0x1FFFFFu) * (1.0f / 2097152.0f));
    }
    static float fastCos(uint32_t ph) { return fastSin(ph + 0x40000000u); }
    static uint32_t phInc(float hz) { return (uint32_t)(int64_t)(hz * (4294967296.0 / SR)); }
    static float fastExp(float x)
    {
        if (x > 10.0f) return 0.0f;
        if (x <= 0.0f) return 1.0f;
        const float y = 1.0f + x * (0.125f + x * (0.0078125f + x * 0.00032552f));
        const float y2 = y * y, y4 = y2 * y2;
        return 1.0f / (y4 * y4);
    }
    static float midiHz(float midi) { return 440.0f * powf(2.0f, (midi - 69.0f) / 12.0f); }
    static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

    // Warm bandlimited reed tone using Chebyshev polynomials (1 sin + 1 cos lookup).
    static float reedWave(uint32_t ph, float h2, float h3, float h4)
    {
        const float s = fastSin(ph);
        const float c = fastCos(ph);
        const float s2 = 2.0f * s * c;
        const float s3 = s * (3.0f - 4.0f * s * s);
        const float s4 = s2 * (2.0f - 4.0f * s * s);
        return s + h2 * s2 + h3 * s3 + h4 * s4;
    }

    // ---- Voices ----
    struct KSString {
        float buf[KS_MAX] = {};
        int len = 256, idx = 0;
        float prev = 0.0f, lp = 0.0f, dcX = 0.0f, dcY = 0.0f;
        float damp = 0.992f, gain = 0.0f, pan = 0.0f, age = 99.0f, attack = 0.0f;
        bool active = false;

        void pluck(float hz, float vel, float bright, float damp_, float pan_, uint32_t &rng)
        {
            const float f = clampf(hz, 52.0f, 1600.0f);
            len = std::max(16, std::min(KS_MAX - 2, (int)(SR / f + 0.5f)));
            idx = 0;
            prev = 0.0f;
            lp = 0.0f;
            dcX = 0.0f;
            dcY = 0.0f;
            damp = clampf(damp_, 0.960f, 0.9975f);
            gain = clampf(vel, 0.0f, 1.0f);
            pan = clampf(pan_, -0.9f, 0.9f);
            age = 0.0f;
            attack = 0.0f;
            active = true;

            // Zero-mean pluck excitation shaped by brightness.
            float excLp = 0.0f;
            float mean = 0.0f;
            const float alpha = 0.14f + 0.65f * clampf(bright, 0.0f, 1.0f);
            for (int i = 0; i < len; i++) {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const float n = (int32_t)rng / 2147483648.0f;
                excLp += (n - excLp) * alpha;
                const float shape = sinf(3.14159265f * (float)i / (float)len);
                const float v = excLp * (0.45f + 0.55f * shape);
                buf[i] = v;
                mean += v;
            }
            mean /= (float)len;
            for (int i = 0; i < len; i++) buf[i] -= mean;
        }

        float next()
        {
            if (!active) return 0.0f;
            age += 1.0f / SR;
            if (age > 6.0f) { active = false; return 0.0f; }
            attack = std::min(1.0f, attack + 1.0f / 24.0f); // 0.5ms click-free onset

            const float cur = buf[idx];
            const float avg = 0.5f * (cur + prev);
            prev = cur;
            lp += (avg - lp) * 0.72f;
            buf[idx] = lp * damp;
            if (++idx >= len) idx = 0;

            // Tiny DC blocker keeps string centered.
            const float out = cur - dcX + 0.996f * dcY;
            dcX = cur;
            dcY = out;
            const float env = attack * (age > 4.5f ? clampf((6.0f - age) / 1.5f, 0.0f, 1.0f) : 1.0f);
            const float sample = out * gain * env;
            if (age > 0.5f && fabsf(sample) < 0.00015f && fabsf(lp) < 0.00015f) active = false;
            return sample;
        }
    };

    struct ReedVoice {
        uint32_t p1 = 0, p2 = 0;
        float hz = 146.83f, targetHz = 146.83f;
        float amp = 0.0f, targetAmp = 0.0f;
        float lp = 0.0f, pan = 0.0f;
        void set(float hz_, float amp_, float pan_)
        {
            targetHz = clampf(hz_, 45.0f, 1200.0f);
            targetAmp = clampf(amp_, 0.0f, 0.4f);
            pan = clampf(pan_, -0.9f, 0.9f);
        }
        float next(float detuneRatio, float cutoffCoeff, float h2, float h3, float h4)
        {
            hz += (targetHz - hz) * 0.00045f;
            amp += (targetAmp - amp) * 0.00018f;
            if (amp < 0.0002f) return 0.0f;
            p1 += phInc(hz);
            p2 += phInc(hz * detuneRatio);
            const float raw = 0.5f * (reedWave(p1, h2, h3, h4) + reedWave(p2, h2, h3, h4));
            lp += (raw - lp) * cutoffCoeff;
            return lp * amp;
        }
    };

    struct BellVoice {
        uint32_t p1 = 0, p2 = 0, p3 = 0;
        float hz = 587.33f, age = 99.0f, dur = 4.0f, gain = 0.0f, pan = 0.0f, decay = 0.9f;
        bool active = false;
        void strike(float hz_, float vel, float dur_, float decay_, float pan_)
        {
            hz = clampf(hz_, 120.0f, 3600.0f);
            age = 0.0f;
            dur = clampf(dur_, 0.5f, 8.0f);
            decay = clampf(decay_, 0.35f, 4.0f);
            gain = clampf(vel, 0.0f, 0.5f);
            pan = clampf(pan_, -0.9f, 0.9f);
            active = true;
            // Reset phases only when quiet to avoid clicks.
            if (gain < 0.001f) p1 = p2 = p3 = 0;
        }
        float next()
        {
            if (!active) return 0.0f;
            age += 1.0f / SR;
            if (age >= dur) { active = false; return 0.0f; }
            p1 += phInc(hz);
            p2 += phInc(hz * 2.756f);
            p3 += phInc(hz * 4.01f);
            const float atk = std::min(1.0f, age * 180.0f); // 5.5ms attack
            const float rel = clampf((dur - age) * 2.0f, 0.0f, 1.0f);
            const float body = fastSin(p1) * fastExp(age * decay);
            const float chime = 0.34f * fastSin(p2) * fastExp(age * decay * 3.1f);
            const float glint = 0.14f * fastSin(p3) * fastExp(age * decay * 5.2f);
            return (body + chime + glint) * gain * atk * rel;
        }
    };

    struct BowVoice {
        uint32_t p1 = 0, p2 = 0, lfo = 0;
        float hz = 73.416f, targetHz = 73.416f, amp = 0.0f, targetAmp = 0.0f;
        float lp = 0.0f, pan = 0.0f, lfoHz = 0.11f;
        void set(float hz_, float amp_, float pan_, float lfoHz_)
        {
            targetHz = clampf(hz_, 36.0f, 400.0f);
            targetAmp = clampf(amp_, 0.0f, 0.45f);
            pan = clampf(pan_, -0.9f, 0.9f);
            lfoHz = lfoHz_;
        }
        float next(float detuneRatio, float cutCoeff)
        {
            hz += (targetHz - hz) * 0.0003f;
            amp += (targetAmp - amp) * 0.00014f;
            if (amp < 0.0002f) return 0.0f;
            lfo += phInc(lfoHz);
            const float bow = 0.62f + 0.38f * fastSin(lfo);
            p1 += phInc(hz * (1.0f + 0.0025f * fastSin(lfo)));
            p2 += phInc(hz * detuneRatio);
            const float raw = 0.58f * reedWave(p1, 0.52f, 0.28f, 0.14f) + 0.42f * reedWave(p2, 0.48f, 0.24f, 0.10f);
            lp += (raw - lp) * clampf(cutCoeff * (0.75f + 0.35f * bow), 0.005f, 0.25f);
            return lp * amp * bow;
        }
    };

    struct WaterphoneVoice {
        uint32_t p[4] = {};
        float baseHz = 280.0f, age = 99.0f, dur = 4.0f, gain = 0.0f, pan = 0.0f, bend = 0.0f;
        bool active = false;
        void scrape(float hz_, float vel, float dur_, float bend_, float pan_)
        {
            baseHz = clampf(hz_, 140.0f, 920.0f);
            age = 0.0f;
            dur = clampf(dur_, 1.5f, 7.0f);
            gain = clampf(vel, 0.0f, 0.3f);
            bend = clampf(bend_, -0.22f, 0.22f);
            pan = clampf(pan_, -0.9f, 0.9f);
            active = true;
        }
        float next()
        {
            if (!active) return 0.0f;
            age += 1.0f / SR;
            if (age >= dur) { active = false; return 0.0f; }
            static const float RATIOS[4] = {1.0f, 2.31f, 3.68f, 5.17f};
            static const float AMPS[4] = {0.42f, 0.30f, 0.18f, 0.10f};
            const float u = age / dur;
            // Slow rosin bow swell with eerie gliding pitch bend.
            const float env = sinf(3.14159265f * clampf(u, 0.0f, 1.0f));
            const float swell = env * env;
            const float glide = 1.0f + bend * (0.5f - 0.5f * cosf(3.14159265f * u));
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) {
                p[k] += phInc(baseHz * RATIOS[k] * glide);
                sum += fastSin(p[k]) * AMPS[k];
            }
            return sum * gain * swell;
        }
    };

    // ---- State ----
    KSString ks[KS_VOICES];
    ReedVoice reed[REED_VOICES];
    BellVoice bell[BELL_VOICES];
    BowVoice bow[BOW_VOICES];
    WaterphoneVoice wp[WP_VOICES];

    float w[SCORE_COUNT] = {};
    float master_ = 0.0f, duck_ = 1.0f, storm_ = 0.0f, dread_ = 0.0f;
    float stalkerMove_ = 0.0f, stalkerNear_ = 0.0f;
    float chorusL[CHORUS_LEN] = {}, chorusR[CHORUS_LEN] = {};
    int chorusAt = 0;
    uint32_t chorusLfo = 0, surfLfo1 = 0, surfLfo2 = 0, subPh = 0;
    float surfLp1 = 0.0f, surfLp2 = 0.0f, surfLp3 = 0.0f, surfLp4 = 0.0f;
    float subEnv = 0.0f, subTimer = 0.0f, subHz = 42.0f;
    float barClock = 0.0f;
    int stepIdx = 0, ksTurn = 0, bellTurn = 0, wpTurn = 0;
    int activeVillager = -1;
    uint8_t part_ = O_NONE;
    bool ostMode = false;
    bool hush_ = false;
    uint32_t rng = 0x51A7C0DEu;
    int ctrlCount = 0;

    void reset(uint32_t seed = 0x51A7C0DEu)
    {
        *this = Score();
        rng = seed ? seed : 0x51A7C0DEu;
    }

    float randF()
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (int32_t)rng / 2147483648.0f;
    }
    int randI(int n)
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (int)(rng % (uint32_t)n);
    }

    int pickKS()
    {
        int best = ksTurn++ % KS_VOICES;
        for (int i = 0; i < KS_VOICES; i++) {
            if (!ks[i].active) return i;
        }
        return best;
    }

    void triggerKS(float midi, float vel, float bright, float damp, float pan)
    {
        ks[pickKS()].pluck(midiHz(midi), vel, bright, damp, pan, rng);
    }

    void triggerBell(float midi, float vel, float dur, float decay, float pan)
    {
        int idx = bellTurn++ % BELL_VOICES;
        for (int i = 0; i < BELL_VOICES; i++) {
            if (!bell[i].active) { idx = i; break; }
        }
        bell[idx].strike(midiHz(midi), vel, dur, decay, pan);
    }

    void triggerWaterphone(float hz, float vel, float dur, float bend, float pan)
    {
        int idx = wpTurn++ % WP_VOICES;
        for (int i = 0; i < WP_VOICES; i++) {
            if (!wp[i].active) { idx = i; break; }
        }
        wp[idx].scrape(hz, vel, dur, bend, pan);
    }

    // Dominant state index for selecting phrase scheduler character.
    int dominantState() const
    {
        int best = SCORE_MIST;
        float top = w[0];
        for (int i = 1; i < SCORE_COUNT; i++) {
            if (w[i] > top) top = w[i], best = i;
        }
        return best;
    }

    // Root MIDI shift per villager (Mira=D, Otto=G, Bea=F, Sten=A, Pip=C).
    static float villagerRoot(int v)
    {
        static const float SHIFTS[5] = {0.0f, 5.0f, 3.0f, -5.0f, -2.0f};
        if (v < 0 || v >= 5) return 0.0f;
        return SHIFTS[v];
    }

    void scheduleOpening()                        // a quarter note
    {
        static const uint8_t TUNE[48] = {69, 0, 74, 76, 78, 76, 74, 0, 71, 69, 0, 0, 71, 0, 74, 78, 76, 74, 76, 0, 71, 73, 0, 0,
                                         69, 0, 74, 76, 78, 81, 79, 0, 78, 76, 0, 74, 78, 0, 74, 76, 74, 71, 69, 71, 73, 74, 0, 0};
        static const uint8_t CHORD[16][3] = {{50, 57, 66}, {50, 57, 66}, {47, 59, 62}, {45, 57, 61}, {43, 59, 62}, {50, 57, 66}, {52, 59, 67}, {45, 57, 64},
                                             {50, 57, 66}, {50, 57, 66}, {43, 59, 62}, {43, 59, 67}, {47, 59, 62}, {43, 59, 62}, {45, 57, 61}, {50, 57, 66}};
        static const uint8_t IDA[3] = {77, 81, 79};                        // IDA_MOTIF of melody.h, as the sixth house hums it
        const int step = stepIdx++ % 48, beat = step % 3;
        const uint8_t *c = CHORD[step / 3];
        const bool minor = part_ == O_STORM;
        const auto note = [&](int n) { return (float)(minor && (n % 12 == 6 || n % 12 == 11 || n % 12 == 1) ? n - 1 : n); };   // F sharp, B and C sharp fall
        const int tune = TUNE[step];
        if (part_ == O_HARBOUR) {
            if (beat == 0) reed[0].set(midiHz(c[1]), 0.040f, -0.4f), reed[1].set(midiHz(c[2]), 0.034f, 0.4f), reed[3].set(midiHz(c[0]), 0.026f, 0), triggerKS(c[0], 0.34f, 0.35f, 0.993f, -0.1f);
            else triggerKS(c[beat], 0.17f, 0.50f, 0.984f, beat == 1 ? -0.35f : 0.35f);
            if (tune) reed[2].set(midiHz(tune), 0.085f, 0.10f), triggerKS(tune, 0.20f, 0.60f, 0.990f, 0.15f);
            else if (beat == 2) reed[2].set(reed[2].targetHz, 0.045f, 0.10f);
        } else if (part_ == O_NIGHT) {
            if (beat == 0) reed[0].set(midiHz(c[0]), 0.046f, -0.4f), reed[1].set(midiHz(c[1]), 0.036f, 0.4f), reed[2].set(midiHz(c[2]), 0.022f, 0), reed[3].set(midiHz(c[0] - 12.0f), 0.024f, 0), triggerKS(c[0], 0.22f, 0.25f, 0.995f, -0.2f);
            if (tune) triggerBell(tune + (step < 24 ? 0 : 12), 0.115f, 4.2f, 0.85f, 0.25f);
            if (beat == 1 && !tune) triggerKS(c[2], 0.12f, 0.35f, 0.992f, 0.35f);
        } else if (part_ == O_STORM) {
            if (beat == 0) reed[0].set(midiHz(note(c[0])), 0.080f, -0.45f), reed[1].set(midiHz(note(c[1])), 0.060f, 0.45f), reed[3].set(midiHz(note(c[0]) - 12), 0.050f, 0);
            triggerKS(note(c[0]) - (beat ? 0 : 12), beat ? 0.20f : 0.42f, 0.42f, 0.984f, beat == 1 ? -0.3f : 0.3f);
            if (tune) reed[2].set(midiHz(note(tune) - 12), 0.095f, 0.05f), triggerKS(note(tune) - 12, 0.26f, 0.7f, 0.988f, 0.1f);
            if (step % 12 == 9) triggerWaterphone(midiHz(note(c[2])), 0.10f, 3.6f, randF() > 0 ? 0.12f : -0.12f, randF() * 0.6f);
        } else if (part_ == O_DARK) {                                      // the tune is gone; one low note, and something scrapes
            for (int i = 0; i < 4; i++) reed[i].set(midiHz(i == 1 ? 51 : 38), i > 1 ? 0 : 0.030f, i ? 0.4f : -0.4f);
            if (step % 6 == 0) triggerKS(38, 0.30f, 0.15f, 0.995f, 0);
            if (step % 9 == 4) triggerWaterphone(330 + 40 * randF(), 0.07f, 4.5f, -0.10f, randF() * 0.6f);
        } else {
            for (int i = 0; i < 4; i++) reed[i].set(midiHz(i == 0 ? 50 : i == 1 ? 57 : 38), i > 2 || i == 2 ? 0.016f : 0.034f, i ? 0.35f : -0.35f);
            const int at = step % 8;
            if (at < 3) triggerBell(IDA[at], 0.15f, 5.0f, 0.70f, 0.15f);
            if (at == 4) triggerKS(50, 0.24f, 0.25f, 0.995f, -0.2f);
            if (at == 5) triggerBell(IDA[2] - 12.0f, 0.05f, 4.0f, 0.8f, -0.5f);
        }
    }

    // Step the generative composer on musical 8th/quarter beats.
    void scheduleNote()
    {
        const int dom = dominantState();
        const int step = stepIdx++;
        const int bar = (step / 4) % 8;
        const int beat = step % 4;
        const float vShift = villagerRoot(activeVillager);

        if (dom == SCORE_MIST) {
            // Sparse open-fifth harmonic haze on D (D, A, E, B).
            static const float MIST_CHORDS[4][3] = {
                {50, 57, 62}, {50, 57, 64}, {55, 62, 69}, {52, 59, 64}
            };
            const int ci = (bar / 2) % 4;
            if (beat == 0) {
                reed[0].set(midiHz(MIST_CHORDS[ci][0]), 0.048f, -0.45f);
                reed[1].set(midiHz(MIST_CHORDS[ci][1]), 0.042f, 0.45f);
                reed[2].set(midiHz(MIST_CHORDS[ci][2]), 0.030f, 0.0f);
                reed[3].set(midiHz(MIST_CHORDS[ci][0] - 12), 0.022f, -0.15f);
            }
            if (beat == 0 && (bar % 2 == 0)) {
                static const float BELLS[4] = {74, 81, 76, 79};
                triggerBell(BELLS[ci], 0.085f, 4.8f, 0.72f, randF() * 0.65f);
            }
            if ((beat == 2 && randI(3) == 0) || (beat == 3 && bar % 4 == 3)) {
                static const float PLUCKS[5] = {62, 69, 74, 64, 71};
                triggerKS(PLUCKS[randI(5)], 0.16f, 0.28f, 0.992f, randF() * 0.55f);
            }
        } else if (dom == SCORE_WARMTH) {
            // Gentle coastal major/mixolydian sway shifted toward nearest villager.
            static const float WARM_CHORDS[4][4] = {
                {50, 54, 57, 62}, // I
                {55, 59, 62, 67}, // IV
                {57, 61, 64, 69}, // V
                {50, 57, 62, 66}, // I add9/maj
            };
            const int ci = (bar / 2) % 4;
            if (beat == 0) {
                reed[0].set(midiHz(WARM_CHORDS[ci][0] + vShift), 0.056f, -0.40f);
                reed[1].set(midiHz(WARM_CHORDS[ci][1] + vShift), 0.044f, 0.40f);
                reed[2].set(midiHz(WARM_CHORDS[ci][2] + vShift), 0.036f, 0.15f);
                reed[3].set(midiHz(WARM_CHORDS[ci][3] + vShift), 0.028f, -0.15f);
            }
            // Plucked acoustic guitar/mandolin pattern.
            static const int ARP[8] = {0, 2, 1, 3, 2, 1, 3, 0};
            const int deg = ARP[(step) % 8];
            const float bright = 0.52f + 0.16f * (activeVillager >= 0 ? (activeVillager % 3) * 0.5f : 0.5f);
            triggerKS(WARM_CHORDS[ci][deg] + vShift + (beat == 2 ? 12.0f : 0.0f),
                      beat == 0 ? 0.28f : 0.21f, bright, 0.990f, (deg - 1.5f) * 0.28f);
            if (beat == 1 && (bar % 2 == 0)) {
                triggerBell(WARM_CHORDS[ci][2] + vShift + 12.0f, 0.095f, 2.8f, 1.3f, 0.35f);
            }
            if (beat == 3 && randI(2) == 0) {
                triggerKS(WARM_CHORDS[ci][1] + vShift + 12.0f, 0.17f, 0.62f, 0.988f, -0.35f);
            }
        } else if (dom == SCORE_STORM) {
            // Minor reed drone + low bowed fifth + sparse low bass plucks.
            static const float STORM_CHORDS[4][3] = {
                {45, 50, 53}, // Dm over A
                {43, 50, 55}, // Gm/D
                {46, 53, 58}, // Bb
                {45, 52, 57}, // A sus/m
            };
            const int ci = (bar / 2) % 4;
            if (beat == 0) {
                reed[0].set(midiHz(STORM_CHORDS[ci][0]), 0.072f, -0.5f);
                reed[1].set(midiHz(STORM_CHORDS[ci][1]), 0.062f, 0.5f);
                reed[2].set(midiHz(STORM_CHORDS[ci][2]), 0.044f, 0.0f);
                reed[3].set(midiHz(STORM_CHORDS[ci][0] - 12), 0.036f, 0.0f);
            }
            if (beat == 0 && (bar % 2 == 0)) {
                triggerKS(STORM_CHORDS[ci][0] - 12.0f, 0.30f, 0.20f, 0.994f, -0.25f);
            }
            if (beat == 2 && randI(3) < 2) {
                triggerKS(STORM_CHORDS[ci][2], 0.17f, 0.24f, 0.991f, 0.32f);
            }
            if (beat == 3 && bar == 7) {
                triggerBell(69, 0.065f, 5.2f, 0.65f, -0.4f);
            }
        } else if (dom == SCORE_DREAD) {
            // Consensus Dread: unsettled minor-2nd & tritone clusters with microtonal beating.
            static const float DREAD_CHORDS[4][3] = {
                {50, 51, 56}, // D, Eb, Ab
                {50, 53, 56}, // D, F, Ab
                {49, 50, 57}, // C#, D, A
                {47, 50, 56}, // B, D, Ab
            };
            const int ci = (bar / 2) % 4;
            if (beat == 0) {
                reed[0].set(midiHz(DREAD_CHORDS[ci][0]), 0.064f, -0.55f);
                reed[1].set(midiHz(DREAD_CHORDS[ci][1]), 0.056f, 0.55f);
                reed[2].set(midiHz(DREAD_CHORDS[ci][2]), 0.046f, 0.1f);
                reed[3].set(midiHz(38), 0.048f, -0.1f);
            }
            if (beat == 1 && randI(2) == 0) {
                triggerKS(DREAD_CHORDS[ci][1] + 12.0f, 0.18f, 0.38f, 0.986f, randF() * 0.6f);
            }
            if (beat == 2 && (bar % 2 == 1)) {
                triggerBell(DREAD_CHORDS[ci][2] + 12.0f, 0.075f, 4.4f, 0.78f, randF() * 0.75f);
            }
            if (beat == 0 && bar % 2 == 0) {
                triggerWaterphone(midiHz(DREAD_CHORDS[ci][2] + 12.0f), 0.075f, 4.5f, randF() > 0.0f ? 0.09f : -0.09f, randF() * 0.6f);
            }
        } else if (dom == SCORE_STALKER) {
            // Midnight Stalker: eerie sparse waterphone scrapes over sub-bass pulse.
            if (beat == 0) {
                reed[0].set(midiHz(38), 0.025f, -0.4f);
                reed[1].set(midiHz(39), 0.020f, 0.4f);
                reed[2].set(midiHz(44), 0.018f, 0.0f);
                reed[3].set(midiHz(38), 0.0f, 0.0f);
            }
            const float move = ostMode ? 1.0f : stalkerMove_;
            if (move > 0.12f && (beat == 0 || (beat == 2 && randI(3) == 0))) {
                const float hz = 240.0f + randI(6) * 65.0f;
                const float bend = (randI(2) ? 1.0f : -1.0f) * (0.08f + 0.10f * move);
                triggerWaterphone(hz, 0.12f + 0.08f * move, 3.8f + randF() * 1.4f, bend, randF() * 0.75f);
            }
            if (move > 0.25f && beat == 3 && randI(2) == 0) {
                triggerKS(50.0f + randI(2) * 1.0f, 0.14f, 0.78f, 0.978f, randF() * 0.7f);
            }
        } else {
            // SCORE_LIGHT: Warm D Lydian resolution (D, E, F#, G#, A, B, C#).
            static const float LYD_CHORDS[4][4] = {
                {50, 57, 62, 66}, // Dmaj
                {52, 56, 59, 64}, // E (II major Lydian glow)
                {50, 56, 62, 69}, // D lydian #11
                {57, 61, 64, 68}, // Amaj7
            };
            const int ci = (bar / 2) % 4;
            if (beat == 0) {
                reed[0].set(midiHz(LYD_CHORDS[ci][0]), 0.058f, -0.45f);
                reed[1].set(midiHz(LYD_CHORDS[ci][1]), 0.048f, 0.45f);
                reed[2].set(midiHz(LYD_CHORDS[ci][2]), 0.042f, -0.15f);
                reed[3].set(midiHz(LYD_CHORDS[ci][3]), 0.036f, 0.15f);
            }
            static const float MEL[8] = {74, 78, 80, 81, 83, 81, 78, 76};
            const float mNote = MEL[(step) % 8];
            triggerBell(mNote, 0.105f, 3.8f, 0.95f, (beat % 2 ? 0.35f : -0.35f));
            triggerKS(LYD_CHORDS[ci][beat % 4] + 12.0f, 0.25f, 0.58f, 0.993f, (beat - 1.5f) * 0.28f);
            if (beat == 0) triggerKS(LYD_CHORDS[ci][0], 0.24f, 0.42f, 0.995f, 0.0f);
        }
    }

    float stateTempo() const
    {
        return 58.0f * w[SCORE_MIST]
             + 92.0f * w[SCORE_WARMTH]
             + 64.0f * w[SCORE_STORM]
             + 54.0f * w[SCORE_DREAD]
             + 66.0f * w[SCORE_STALKER]
             + 84.0f * w[SCORE_LIGHT]
             + 1e-4f;
    }

    void control(const ScoreParams &p, float dt)
    {
        if (p.opening != part_) {                                          // a new part begins its tune from the start, on its first beat
            if (p.opening == O_NONE || part_ == O_NONE || p.opening >= O_STORM) stepIdx = 0;
            part_ = p.opening, barClock = 0.8f;
        }
        hush_ = p.hush;
        ostMode = p.ostMode;
        if (p.villager >= 0 && p.villager < 5) activeVillager = p.villager;

        // Normalize target weights gracefully if any sum > 1.
        float tgtSum = 0.0f;
        for (int i = 0; i < SCORE_COUNT; i++) tgtSum += clampf(p.target[i], 0.0f, 1.0f);
        const float norm = tgtSum > 1.0f ? 1.0f / tgtSum : 1.0f;

        const float wRate = clampf(dt / 0.85f, 0.0f, 1.0f);
        for (int i = 0; i < SCORE_COUNT; i++) {
            const float tgt = clampf(p.target[i], 0.0f, 1.0f) * norm;
            w[i] += (tgt - w[i]) * wRate;
        }

        // Master gate: fast clickless fade down on hush (1.8s pre-caught dead silence).
        const float mTarget = p.hush ? 0.0f : clampf(p.master, 0.0f, 1.0f);
        const float mTime = p.hush ? 0.008f : (mTarget < master_ ? 0.14f : 0.65f);
        master_ += (mTarget - master_) * clampf(dt / mTime, 0.0f, 1.0f);
        if (p.hush && master_ < 0.0002f) master_ = 0.0f;

        duck_ += (clampf(p.duck, 0.0f, 1.0f) - duck_) * clampf(dt / 0.22f, 0.0f, 1.0f);
        storm_ += (clampf(p.stormAmt, 0.0f, 1.0f) - storm_) * clampf(dt / 0.9f, 0.0f, 1.0f);
        dread_ += (clampf(p.dreadAmt, 0.0f, 1.0f) - dread_) * clampf(dt / 0.9f, 0.0f, 1.0f);
        stalkerMove_ += (clampf(p.stalkerMove, 0.0f, 1.0f) - stalkerMove_) * clampf(dt / 0.25f, 0.0f, 1.0f);
        stalkerNear_ += (clampf(p.stalkerNear, 0.0f, 1.0f) - stalkerNear_) * clampf(dt / 0.35f, 0.0f, 1.0f);

        // Bowed tension drone follows Storm, Dread, Stalker, and faintly Light.
        const float bowLowAmp = 0.095f * w[SCORE_STORM] * (0.75f + 0.45f * storm_)
                              + 0.105f * w[SCORE_DREAD]
                              + 0.135f * w[SCORE_STALKER] * (p.ostMode ? 1.0f : (0.18f + 0.82f * stalkerMove_))
                              + 0.048f * w[SCORE_LIGHT]
                              + 0.025f * w[SCORE_MIST];
        const float bowRoot = w[SCORE_STALKER] > 0.4f ? 36.71f  // D1 deep sub-contrabass
                            : w[SCORE_DREAD] > 0.4f   ? 55.00f  // A1 uneasy low drone
                            : 73.42f;                           // D2
        const float bowTop = w[SCORE_DREAD] > 0.4f    ? 77.78f  // Eb2 minor second tension
                           : w[SCORE_STALKER] > 0.4f  ? 51.91f  // Ab1 tritone dark bow
                           : 110.00f;                           // A2 open fifth
        bow[0].set(bowRoot, bowLowAmp, -0.35f, 0.09f);
        bow[1].set(bowTop, bowLowAmp * (0.55f + 0.35f * w[SCORE_DREAD] + 0.25f * w[SCORE_LIGHT]), 0.35f, 0.13f);

        // Beat scheduler (quarter note pulse).
        float wSum = 0.0f;
        for (int i = 0; i < SCORE_COUNT; i++) wSum += w[i];
        if (wSum > 0.01f && !p.hush && master_ > 0.005f) {
            static const float PACE[6] = {0, 112, 84, 138, 60, 66};
            const float bpm = part_ ? PACE[part_] : stateTempo() / std::max(0.1f, wSum);
            barClock += dt * (bpm / 60.0f);
            if (barClock >= 1.0f) {
                barClock -= 1.0f;
                part_ ? scheduleOpening() : scheduleNote();
            }
        }
    }

    // Add stereo score contribution into l, r, and reverb send wet.
    void render(const ScoreParams &p, float &l, float &r, float &wet)
    {
        if (ctrlCount++ % CTRL_TICK == 0) control(p, CTRL_TICK / SR);
        if (master_ <= 0.0001f) return;

        // Microtonal detune for Consensus Dread (up to ~32 cents beating).
        const float detCents = 0.0022f + 0.0165f * clampf(w[SCORE_DREAD] * (0.5f + 0.5f * dread_) + 0.45f * w[SCORE_STALKER], 0.0f, 1.0f);
        const float reedDetune = 1.0f + detCents;
        const float bowDetune = 1.0f - detCents * 0.65f;

        // Reed timbre and brightness shift smoothly across states and villagers.
        const float vBright = activeVillager >= 0 ? (activeVillager * 0.012f) : 0.0f;
        const float cutCoeff = clampf(
            0.032f * w[SCORE_MIST] + 0.088f * w[SCORE_WARMTH] + 0.028f * w[SCORE_STORM]
            + 0.044f * w[SCORE_DREAD] + 0.024f * w[SCORE_STALKER] + 0.095f * w[SCORE_LIGHT] + vBright,
            0.018f, 0.16f);
        const float h2 = 0.30f + 0.18f * w[SCORE_WARMTH] + 0.14f * w[SCORE_LIGHT];
        const float h3 = 0.14f + 0.14f * w[SCORE_STORM] + 0.16f * w[SCORE_DREAD];
        const float h4 = 0.05f + 0.08f * w[SCORE_LIGHT] + 0.06f * w[SCORE_DREAD];

        float sl = 0.0f, sr = 0.0f, sw = 0.0f;
        const auto panPut = [&](float v, float pan, float send) {
            sl += v * (1.0f - std::max(0.0f, pan));
            sr += v * (1.0f + std::min(0.0f, pan));
            sw += v * send;
        };

        for (int i = 0; i < KS_VOICES; i++) {
            const float v = ks[i].next();
            if (v != 0.0f) panPut(v * 0.56f, ks[i].pan, 0.38f);
        }
        for (int i = 0; i < REED_VOICES; i++) {
            const float v = reed[i].next(reedDetune, cutCoeff, h2, h3, h4);
            if (v != 0.0f) panPut(v * 0.62f, reed[i].pan, 0.32f);
        }
        for (int i = 0; i < BELL_VOICES; i++) {
            const float v = bell[i].next();
            if (v != 0.0f) panPut(v * 0.68f, bell[i].pan, 0.52f);
        }
        const float bowCut = clampf(0.016f + 0.025f * w[SCORE_STORM] + 0.030f * w[SCORE_DREAD] + 0.020f * w[SCORE_LIGHT], 0.012f, 0.085f);
        for (int i = 0; i < BOW_VOICES; i++) {
            const float v = bow[i].next(bowDetune, bowCut);
            if (v != 0.0f) panPut(v * 0.68f, bow[i].pan, 0.25f);
        }
        for (int i = 0; i < WP_VOICES; i++) {
            const float v = wp[i].next();
            if (v != 0.0f) panPut(v * 0.72f, wp[i].pan, 0.58f);
        }

        // Midnight Stalker sub-bass double-thump heartbeat pulse.
        if (w[SCORE_STALKER] > 0.02f) {
            const float move = p.ostMode ? 1.0f : stalkerMove_;
            const float nearAmt = p.ostMode ? 0.85f : stalkerNear_;
            const float rate = 0.72f + 0.58f * nearAmt + 0.30f * move;
            subTimer += rate / SR;
            if (subTimer >= 1.0f) subTimer -= 1.0f;
            float pulse = 0.0f;
            if (subTimer < 0.16f) {
                const float u = subTimer / 0.16f;
                pulse = sinf(3.14159265f * u) * (1.0f - 0.3f * u);
                subHz = 46.0f - 10.0f * u;
            } else if (subTimer >= 0.22f && subTimer < 0.36f) {
                const float u = (subTimer - 0.22f) / 0.14f;
                pulse = 0.68f * sinf(3.14159265f * u);
                subHz = 40.0f - 9.0f * u;
            }
            subPh += phInc(subHz);
            const float gain = w[SCORE_STALKER] * (p.ostMode ? 0.26f : (0.04f + 0.20f * move)) * (0.6f + 0.4f * nearAmt);
            const float sv = fastSin(subPh) * pulse * gain;
            sl += sv;
            sr += sv;
        }

        // Standalone OST storm surf swell (in-game sound.h already renders ocean surf).
        if (p.ostMode && w[SCORE_STORM] > 0.02f) {
            const float n1 = randF(), n2 = randF();
            surfLp1 += (n1 - surfLp1) * 0.028f;
            surfLp2 += (surfLp1 - surfLp2) * 0.028f;
            surfLp3 += (n2 - surfLp3) * 0.028f;
            surfLp4 += (surfLp3 - surfLp4) * 0.028f;
            surfLfo1 += phInc(0.14f);
            surfLfo2 += phInc(0.09f);
            const float sw1 = 0.35f + 0.65f * (0.5f + 0.5f * fastSin(surfLfo1));
            const float sw2 = 0.35f + 0.65f * (0.5f + 0.5f * fastSin(surfLfo2));
            sl += surfLp2 * sw1 * w[SCORE_STORM] * 0.58f;
            sr += surfLp4 * sw2 * w[SCORE_STORM] * 0.58f;
        }

        // Gentle stereo chorus diffuser for coastal width.
        chorusLfo += phInc(0.27f);
        const float mod = 180.0f + 95.0f * fastSin(chorusLfo);
        const int dL = std::max(8, std::min(CHORUS_LEN - 2, (int)mod));
        const int dR = std::max(8, std::min(CHORUS_LEN - 2, (int)(390.0f - mod * 0.7f)));
        const float cl = chorusL[(chorusAt + CHORUS_LEN - dL) % CHORUS_LEN];
        const float cr = chorusR[(chorusAt + CHORUS_LEN - dR) % CHORUS_LEN];
        chorusL[chorusAt] = sl * 0.65f + cr * 0.16f + 1e-20f;
        chorusR[chorusAt] = sr * 0.65f + cl * 0.16f + 1e-20f;
        if (++chorusAt >= CHORUS_LEN) chorusAt = 0;

        // Mix subtle dry + diffused chorus, scaled by master gate & dialogue duck.
        const float outGain = master_ * duck_ * (p.ostMode ? 0.92f : 0.42f);
        l += (sl * 0.78f + cl * 0.28f) * outGain;
        r += (sr * 0.78f + cr * 0.28f) * outGain;
        wet += sw * outGain * (p.hush ? 0.0f : 1.0f);
    }
};

}  // namespace isle
