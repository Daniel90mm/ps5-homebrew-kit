// Every sound is made here, from sines and noise: no files. No PS4 calls. The game's thread describes the moment with
// listen(); whoever plays the sound asks fill() for the next samples, 48,000 a second, left and right.
//
// People speak with a throat (tongue.h says which sounds and notes a word has). The score composes itself: its
// melodies are names, the name of whoever is near and what you said last, over chords that follow the hour and the
// mood. From midnight to four there is no music: only what sings your words in the dark, and only while it walks.
#pragma once
#include <unistd.h>
#include "below_sound.h"
#include "weather.h"
#include "score.h"

namespace isle {

static const float RATE = 48000;
static const int TICK = 32;                       // samples between two looks at the slow things

static float wave(uint32_t phase)                 // a sine; the whole of the number is one turn
{
    static float table[2049];
    if (table[512] == 0) for (int i = 0; i <= 2048; i++) table[i] = sinf(i * 3.14159265f / 1024);
    const int i = phase >> 21;
    return table[i] + (table[i + 1] - table[i]) * ((phase & 0x1FFFFF) / 2097152.0f);
}
static uint32_t turn(float hz) { return (uint32_t)(int64_t)(hz * (4294967296.0 / RATE)); }

// A scale of five notes on D: friendly, or sad.
static float pitch(int degree, bool minor)
{
    static const int FIVE[2][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};
    const int octave = degree >= 0 ? degree / 5 : -((4 - degree) / 5);
    return 146.832f * powf(2, octave + FIVE[minor][degree - octave * 5] / 12.0f);
}

// ---- A throat: a buzz or a breath through three resonances ----
struct Phone { float f1, f2, f3, voice, hiss, hissHz; bool stop; };
static Phone phone(char c)
{
    switch (c) {
    case 'a': return {740, 1150, 2500, 1, 0, 0, false};
    case 'e': return {530, 1840, 2550, 0.95f, 0, 0, false};
    case 'i': return {320, 2250, 2950, 0.8f, 0, 0, false};
    case 'o': return {500, 880, 2450, 1, 0, 0, false};
    case 'u': return {330, 820, 2250, 0.85f, 0, 0, false};
    case 'y': case 'j': return {290, 2100, 2800, 0.6f, 0, 0, false};
    case 'w': return {300, 650, 2200, 0.6f, 0, 0, false};
    case 'm': return {250, 1000, 2200, 0.42f, 0, 0, false};
    case 'n': return {250, 1500, 2500, 0.42f, 0, 0, false};
    case 'l': return {370, 1250, 2750, 0.6f, 0, 0, false};
    case 'r': return {380, 1250, 1650, 0.6f, 0, 0, false};
    case 'b': return {300, 800, 2200, 0.5f, 0.12f, 700, true};
    case 'd': return {300, 1700, 2600, 0.5f, 0.2f, 3000, true};
    case 'g': return {300, 2000, 2400, 0.5f, 0.2f, 1900, true};
    case 'p': return {400, 800, 2200, 0, 0.35f, 900, true};
    case 't': return {400, 1700, 2600, 0, 0.45f, 4200, true};
    case 'k': case 'q': case 'c': case 'x': return {400, 1900, 2400, 0, 0.45f, 1900, true};
    case 's': case 'z': return {350, 1700, 2600, c == 'z' ? 0.3f : 0, 0.30f, 5600, false};
    case 'f': case 'v': return {350, 1200, 2300, c == 'v' ? 0.35f : 0, 0.16f, 3400, false};
    case 'h': return {500, 1500, 2500, 0.1f, 0.18f, 1500, false};
    }
    return {500, 1400, 2400, 0, 0, 0, false};     // a pause
}

struct Tuned {                                    // one resonance
    float a = 0, b = 0, g = 0, y1 = 0, y2 = 0;
    void set(float hz, float width)
    {
        const float r = expf(-3.14159f * width / RATE);
        const float w = 6.28318f * std::min(hz, 16000.0f) / RATE;
        b = -r * r, a = 2 * r * cosf(w), g = (1 - r) * sqrtf(1 - 2 * r * cosf(2 * w) + r * r);   // as loud at its top at any height
    }
    float operator()(float x)
    {
        const float y = x * g + a * y1 + b * y2 + 1e-20f;
        y2 = y1, y1 = y;
        return y;
    }
};

struct Throat {
    Tuned r1, r2, r3, air;
    Phone now = {500, 1400, 2400, 0, 0, 2000, false};
    float hz = 150, flow = 0, breath = 0, shake = 0;
    uint32_t phase = 0, slow = 0;

    // Every tick: move towards a letter. part: how far through the letter we are.
    void aim(char c, float part, float size, float hz_, float loud, float breath_, float speed = 0.09f)
    {
        const Phone to = phone(c);
        const float open = to.stop && part < 0.45f ? 0 : 1;
        now.f1 += (to.f1 * size - now.f1) * speed, now.f2 += (to.f2 * size - now.f2) * speed, now.f3 += (to.f3 * size - now.f3) * speed;
        now.voice += (to.voice * open * loud - now.voice) * speed * 1.3f;
        now.hiss += (to.hiss * open * loud * (to.stop ? 1.6f * (1 - part) : 1) - now.hiss) * 0.2f;
        if (to.hiss > 0) now.hissHz = to.hissHz;
        hz += (hz_ - hz) * 0.05f, breath = breath_;
        slow += turn(5.2f) * TICK;
        r1.set(now.f1, 70), r2.set(now.f2, 100), r3.set(now.f3, 160), air.set(now.hissHz, 1100);
        shake = 1 + 0.011f * wave(slow);
    }
    float operator()(float n)
    {
        if (now.voice < 0.0005f && now.hiss < 0.0005f) return 0;
        phase += turn(hz * shake);
        const float p = phase / 4294967296.0f;
        const float f = p < 0.42f ? 0.5f - 0.5f * wave((uint32_t)((p / 0.84f + 0.25f) * 4294967295.0f)) : p < 0.6f ? wave((uint32_t)((0.25f + (p - 0.42f) / 0.72f) * 4294967295.0f)) : 0;
        const float buzz = (f - flow) * 1400 / hz + n * breath * f * 0.35f;       // what the lips let out is the change of it
        flow = f;
        const float x = buzz * now.voice * 9;
        return r1(x) + r2(x) * 0.85f + r3(x) * 0.5f + air(n) * now.hiss * 3.4f;
    }
};

// True 3D head-relative stereo panning using yaw when view3d is active.
// rear: 0 directly ahead, 1 directly behind (drives gentle attenuation and lowpass darkening).
static void stereo3d(const Game &g, float wx, float wy, float falloff, float &pan, float &rear)
{
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(g.s.x) || !std::isfinite(g.s.y)) {
        pan = 0.0f;
        rear = 0.0f;
        return;
    }
    if (g.view3d) {
        const float a = atan2f(wy - g.s.y, wx - g.s.x) - g.yaw;
        pan = std::max(-0.92f, std::min(0.92f, sinf(a)));
        rear = std::max(0.0f, std::min(1.0f, (1.0f - cosf(a)) * 0.5f));
    } else {
        pan = std::max(-0.9f, std::min(0.9f, (wx - g.s.x) / falloff));
        rear = 0.0f;
    }
}

// Fast 1-pole LPF alpha and gain from occlusion [0..1] and rear head-shadow [0..1].
static inline float lpfAlpha(float fc)
{
    return 1.0f - expf(-6.2831853f * std::max(80.0f, std::min(18000.0f, fc)) / RATE);
}
static inline void occParams(float occ, float rear, float &alpha, float &gain)
{
    const float o = std::max(0.0f, std::min(1.0f, occ));
    const float r = std::max(0.0f, std::min(1.0f, rear));
    if (o <= 0.005f && r <= 0.005f) {
        alpha = 1.0f;
        gain = 1.0f;
        return;
    }
    const float baseFc = 12000.0f * powf(0.050f, o);   // 0 -> 12 kHz, 0.95 -> ~675 Hz, 1.0 -> 600 Hz
    const float fc = std::max(420.0f, baseFc * (1.0f - 0.78f * r));
    alpha = lpfAlpha(fc);
    gain = (1.0f - 0.30f * o) * (1.0f - 0.25f * r);
}

// Zero-alloc 1-ray 2D DDA acoustic occlusion against solid outdoor world tiles.
static float rayOccludeWorld(const World &w, float sx, float sy, float lx, float ly)
{
    if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(lx) || !std::isfinite(ly)) return 0.0f;
    const int x0 = (int)floorf(sx / TILE), y0 = (int)floorf(sy / TILE);
    const int x1 = (int)floorf(lx / TILE), y1 = (int)floorf(ly / TILE);
    if (x0 == x1 && y0 == y1) return 0.0f;
    const float dx = lx - sx, dy = ly - sy;
    const int stepX = dx > 0.0f ? 1 : (dx < 0.0f ? -1 : 0);
    const int stepY = dy > 0.0f ? 1 : (dy < 0.0f ? -1 : 0);
    const float tDeltaX = stepX != 0 ? (TILE / fabsf(dx)) : 1e30f;
    const float tDeltaY = stepY != 0 ? (TILE / fabsf(dy)) : 1e30f;
    float tMaxX = stepX > 0 ? (((x0 + 1) * TILE - sx) / dx) : (stepX < 0 ? ((x0 * TILE - sx) / dx) : 1e30f);
    float tMaxY = stepY > 0 ? (((y0 + 1) * TILE - sy) / dy) : (stepY < 0 ? ((y0 * TILE - sy) / dy) : 1e30f);
    int cx = x0, cy = y0;
    float occ = 0.0f;
    for (int iter = 0; iter < 64; iter++) {
        if (tMaxX < tMaxY) {
            if (tMaxX >= 1.0f) break;
            cx += stepX;
            tMaxX += tDeltaX;
        } else {
            if (tMaxY >= 1.0f) break;
            cy += stepY;
            tMaxY += tDeltaY;
        }
        if (cx == x1 && cy == y1) break;
        if (!w.inside(cx, cy)) break;
        const uint8_t t = w.ground[cy][cx];
        if (t == HOUSE || t == TOWER || t == ROCKTILE) {
            occ = std::max(occ + 0.15f, 0.95f);
            if (occ >= 1.0f) return 1.0f;
        } else if (t == STALLTILE) {
            occ += 0.42f;
            if (occ >= 1.0f) return 1.0f;
        }
    }
    return occ > 1.0f ? 1.0f : occ;
}

// Segment vs axis-aligned box slab test (zero heap allocations).
static inline bool segHitsBox(float sx, float sy, float lx, float ly, float x0, float y0, float x1, float y1)
{
    const float dx = lx - sx, dy = ly - sy;
    float tmin = 0.0f, tmax = 1.0f;
    if (fabsf(dx) < 1e-5f) {
        if (sx < x0 || sx > x1) return false;
    } else {
        float a = (x0 - sx) / dx, b = (x1 - sx) / dx;
        if (a > b) { const float tmp = a; a = b; b = tmp; }
        tmin = std::max(tmin, a), tmax = std::min(tmax, b);
        if (tmin > tmax) return false;
    }
    if (fabsf(dy) < 1e-5f) {
        if (sy < y0 || sy > y1) return false;
    } else {
        float a = (y0 - sy) / dy, b = (y1 - sy) / dy;
        if (a > b) { const float tmp = a; a = b; b = tmp; }
        tmin = std::max(tmin, a), tmax = std::min(tmax, b);
        if (tmin > tmax) return false;
    }
    return true;
}

// Zero-alloc acoustic occlusion against Below the Light room walls and solid fixtures.
static float rayOccludeBelow(const Below &b, const Kept &k, float sx, float sy, float lx, float ly)
{
    if (b.room < 0 || b.room >= ROOMS) return 0.0f;
    const Size sz = FLOOR[b.room];
    // Source beyond an outer room wall (e.g., behind the back door/cupboard/false door).
    if (sx < 0.0f || sy < 0.0f || sx > (float)sz.w || sy > (float)sz.h) return 0.95f;
    float occ = 0.0f;
    const auto box = [&](float fx, float fy, float fw, float fh, float amt) {
        if (segHitsBox(sx, sy, lx, ly, fx - fw * 0.5f, fy, fx + fw * 0.5f, fy + fh))
            occ = std::min(1.0f, std::max(occ, amt));
    };
    if (b.room == R_KITCHEN) {
        box(112, 34, 84, 34, 0.55f);
        box(30, 0, 36, 10, 0.85f);
    } else if (b.room == R_PARLOUR) {
        box(18, 0, 16, 8, 0.72f);
        box(k.voices ? 176.0f : 60.0f, k.voices ? 22.0f : 48.0f, 24, 14, 0.55f);
    } else if (b.room == R_PANTRY) {
        box(40, 0, 56, 8, 0.78f);
    } else if (b.room == R_NURSERY) {
        box(34, 0, 40, 30, 0.65f);
    }
    return occ;
}

static inline float rayOcclude(const Game &g, float sx, float sy, float lx, float ly)
{
    if (g.low.on) return rayOccludeBelow(g.low, g.s.below, sx, sy, lx, ly);
    return rayOccludeWorld(g.world, sx, sy, lx, ly);
}

enum ReverbZone : uint8_t { RZ_BEACH = 0, RZ_TOWER = 1, RZ_BELOW = 2 };

// ---- Notes, and short noises ----
enum Tone : uint8_t { PLUCK, PAD, BASS, WHISTLE, BELL, DUET };
struct Ring { float hz = 0, age = 0, last = 0, loud = 0, pan = 0, rear = 0, lp = 0, lpAlpha = 1.0f, occGain = 1.0f; uint8_t kind = 0; uint32_t p1 = 0, p2 = 0; };

enum Noise : uint8_t { N_SAND, N_GRASS, N_ROAD, N_STONE, N_PLANK, N_LATCH, N_SPLASH, N_PLOP, N_SQUAWK, N_PAPER, N_ANVIL, N_DROP, N_CLICK, N_BROOM, N_BIRD, N_WING, NOISES };
struct Burst { float hiss, width, loud, tone, sweep, sing, fade; };   // noise at a height; a note that slides; how fast it dies
static const Burst BURST[NOISES] = {
    {2300, 2400, 0.55f, 0, 0, 0, 34}, {3600, 2600, 0.34f, 0, 0, 0, 38}, {1300, 1300, 0.50f, 95, -200, 0.10f, 46}, {2100, 900, 0.40f, 410, -900, 0.05f, 85},
    {620, 420, 0.42f, 165, -220, 0.26f, 40}, {1500, 700, 0.8f, 230, -500, 0.22f, 48}, {1100, 1500, 0.9f, 0, 0, 0, 7}, {900, 900, 0.10f, 340, 1500, 0.22f, 16},
    {2600, 900, 0.30f, 1500, -2600, 0.16f, 11}, {4200, 3000, 0.34f, 0, 0, 0, 13}, {3000, 900, 0.10f, 2093, 0, 0.13f, 7}, {2800, 900, 0.05f, 1300, 3000, 0.03f, 70},
    {2600, 900, 0.10f, 740, 0, 0.05f, 60}, {2900, 1800, 0.30f, 0, 0, 0, 12}, {0, 900, 0, 3100, 5200, 0.035f, 17}, {900, 700, 0.5f, 0, 0, 0, 18},
};
struct Shot { uint8_t what = 0; float age = 9, loud = 0, pan = 0, rear = 0, lp = 0, lpAlpha = 1.0f, occGain = 1.0f; uint32_t phase = 0; Tuned air; };

struct Hall {                                     // dynamic 3-zone reverb: open beach, resonant tower, damp Below hall
    static const int N = 4;
    static const int EARLY = 2;
    float line[2][N][2600] = {}, soft[2][N] = {};
    float early[2][EARLY][640] = {};
    int lineAt[2][N] = {}, earlyAt[2][EARLY] = {};
    int at = 0;
    float keep_ = 0.56f, damp_ = 0.58f, early_ = 0.28f, late_ = 0.55f, wet_ = 0.22f;
    float dcX[2] = {}, dcY[2] = {};

    void operator()(float in, float keep, float &l, float &r)
    {
        (*this)(in, keep, 0.35f, 0.0f, 1.09f, 1.0f, l, r);
    }

    void operator()(float in, float keep, float damp, float earlyMix, float lateMix, float wetGain, float &l, float &r)
    {
        // Smooth crossfade (~80 ms) keeps zone changes click-free and NaN-free.
        keep_  += (keep     - keep_)  * 0.0003f;
        damp_  += (damp     - damp_)  * 0.0003f;
        early_ += (earlyMix - early_) * 0.0003f;
        late_  += (lateMix  - late_)  * 0.0003f;
        wet_   += (wetGain  - wet_)   * (wetGain < 0.001f ? 0.002f : 0.0005f);
        const float k = std::max(0.0f, std::min(0.90f, keep_));
        const float d = std::max(0.08f, std::min(0.85f, damp_));
        static const int LONG[2][N] = {{1557, 1867, 2131, 2467}, {1613, 1801, 2203, 2539}};
        static const int SHORT[2][EARLY] = {{347, 509}, {379, 541}};
        for (int side = 0; side < 2; side++) {
            float esum = 0.0f;
            for (int e = 0; e < EARLY; e++) {
                float &ec = early[side][e][earlyAt[side][e]];
                if (++earlyAt[side][e] >= SHORT[side][e]) earlyAt[side][e] = 0;
                esum += (e & 1) ? -ec : ec;
                ec = in + ec * (k * 0.32f) + 1e-20f;
            }
            float sum = 0.0f;
            for (int i = 0; i < N; i++) {
                float &cell = line[side][i][lineAt[side][i]];
                if (++lineAt[side][i] >= LONG[side][i]) lineAt[side][i] = 0;
                sum += (i & 1) ? -cell : cell;
                soft[side][i] += (cell - soft[side][i]) * d;
                cell = in + soft[side][i] * k + 1e-20f;
            }
            const float raw = (esum * early_ * 0.42f + sum * late_ * 0.32f) * wet_;
            const float y = raw - dcX[side] + 0.995f * dcY[side];
            dcX[side] = raw;
            dcY[side] = y;
            (side ? r : l) += y;
        }
        at = (at + 1) % (1 << 30);
    }
};

struct Sound {
    enum Music { NONE, DAY, DUSK, TRIUMPH, OPENING };
    struct Event { uint8_t what; float loud, pan, rear, occ; };
    struct Moment {                               // all that the game's thread says to the thread that plays
        float sea = 0, wind = 0, rain = 0, night = 0, dread = 0, near_ = 0, scream = 0;
        Read line; int voice = -1; float shown = 0; bool wrong = false; int said = 0;
        Tune hum; Read words; float humBeat = -1, humLoud = 0, humPan = 0, humRear = 0, humOcc = 0; int singer = V_IT, slips = 0;
        Tune yours, theme; float whistle = -1, whistlePan = 0, whistleRear = 0, whistleOcc = 0;
        float thingPan = 0, thingRear = 0, thingOcc = 0; bool thingWalks = false;
        float gossipLoud = 0, gossipPan = 0, gossipRear = 0, gossipOcc = 0;
        float voicePitch = 0.5f, voiceSlope = 0.0f, stareFrac = 0.0f;
        int music = NONE, mood = 0; bool minor = false; float lively = 0;
        bool mic = false;                          // you speak into the microphone: not a sound
        Event event[16]; uint32_t events = 0;
        Melody::NoteEvt noteEvt[MELODY_QUEUE] = {}; uint32_t noteEvts = 0;
        bool lowOn = false;
        float lowTuneOcc = 0;
        bool radioOn = false, radioNumbersLive = false, radioWon = false;
        uint8_t radioBand = 0;
        uint32_t radioTuneSeq = 0;
        float radioPan = 0, radioRear = 0, radioOcc = 0;
        uint8_t reverbZone = RZ_BEACH;
        float revKeep = 0.56f, revDamp = 0.58f, revEarly = 0.28f, revLate = 0.55f, revWet = 0.22f;
        float dirEcho = 0, dirFlicker = 0, dirRuffle = 0;
        float lampPan = 0, lampRear = 0, lampOcc = 0;
        uint32_t dirEchoSeq = 0, dirFlickerSeq = 0, dirRuffleSeq = 0;
        ScoreParams score;
    };

    // ---- The game's side ----
    Moment next, now;
    LowSound low;                                 // under the lighthouse
    char lock_ = 0;
    struct Mouths { Phone speaker, singer; float letterAt; };
    Mouths mouths_ = {};                          // behind the lock: what the inspector shows of the thread that plays
    float lastSinging = -1, lastWhistling = -1;
    int lastScreen = TITLE, lastStep = 0, lastParts = 0, lastShells = 0, lastFish = 0, lastCursor = 0, lastKiko = 0, lastFetch = 0;
    uint32_t lastResonance = 0, lastDecoyEnd = 0, lastChirp = 0, lastEcho = 0, lastSecret = 0;
    uint32_t lastDirEchoCnt = 0, lastDirFlickerCnt = 0, lastDirRuffleCnt = 0;
    float prevDirEcho = 0, prevDirFlicker = 0, prevDirRuffle = 0;
    bool lastLocked = false, lastCast = false, lastBite = false;
    float lastBeat = 0;
    std::string lastLine, lastHeard, lastTheme, lastHum, lastComing;
    int lastPlace = -1;                           // the journey: its scene, since when, and how far the line is read
    float placeAt = 0, comingAt = 0, comingShown = 0;
    uint32_t chance = 88172645;

    Mouths mouths()
    {
        while (__atomic_test_and_set(&lock_, __ATOMIC_ACQUIRE)) usleep(20);
        const Mouths got = mouths_;
        __atomic_clear(&lock_, __ATOMIC_RELEASE);
        return got;
    }

    void event(int what, float loud = 1, float pan = 0, float rear = 0, float occ = 0)
    {
        next.event[next.events++ % 16] = {(uint8_t)what, loud, std::max(-0.92f, std::min(0.92f, pan)), std::max(0.0f, std::min(1.0f, rear)), std::max(0.0f, std::min(1.0f, occ))};
    }

    void listen(const Game &g)
    {
        Moment &m = next;
        m.mic = g.aloud.open();
        const Weather w = weather(g);
        const bool dead = g.dead(), quiet = g.screen == CAUGHT || g.screen == PAGE, hush = g.screen == CAUGHT && g.caught < 0, title = g.screen == TITLE || g.screen == INTRO, end = g.screen == ENDING;
        const float coast = std::max(0.0f, std::min(1.0f, hypotf((g.s.x - 31 * TILE) / 25, (g.s.y - 24 * TILE) / 17.5f) / TILE));
        const Coming *coming = g.screen == INTRO ? &COMING[std::min(g.page, INTROS - 1)] : NULL;   // the journey: a harbour, a quiet night, a storm
        const bool stormy = coming && coming->scene >= AT_STORM, inside = coming && coming->scene == AT_BRIDGE;
        m.sea = (dead && !title) || quiet ? 0 : title ? (stormy ? 1.0f : inside ? 0.25f : coming && coming->scene < AT_NIGHT ? 0.22f : 0.6f) : end ? (g.page < 3 ? 0.5f : 0.12f) : (0.16f + 0.7f * coast * coast) * (1 + w.wind * 0.5f);
        m.wind = title ? (stormy ? 0.8f : inside || (coming && coming->scene < AT_NIGHT) ? 0.06f : 0.2f) : dead ? 0.16f : quiet ? 0 : 0.06f + 0.75f * w.wind;
        m.rain = stormy ? 0.9f : title || quiet ? 0 : w.rain;
        m.night = g.dark() && !dead && !g.sign.on && !title && !end ? 1 - w.wind * 0.7f : 0;
        m.dread = hush ? 0 : g.sign.on ? 0.22f : g.screen == CAUGHT ? (g.caught < 1 ? 1 : 0.15f) : g.screen == PAGE || (end && g.page >= 3) ? 0.7f
                  : title ? (g.s.won ? 0.4f : 0) : dead ? 0.42f : 0;
        m.near_ = dead && g.thing.on && g.screen != CAUGHT ? std::max(0.0f, 1 - Game::far(g.s.x, g.s.y, g.thing.x, g.thing.y) / 170) : 0;
        if (g.listens > 0) m.near_ *= 0.42f;
        if (dead && g.micNoise > 0.1f && g.screen != CAUGHT) m.near_ = std::min(1.0f, std::max(m.near_, g.micNoise * 0.65f));
        m.stareFrac = dead && g.thing.on && !g.thing.walks && g.nerve() > 0 ? std::max(0.0f, std::min(1.0f, g.stare / g.nerve())) : 0.0f;
        m.voicePitch = std::max(0.0f, std::min(1.0f, g.voicePitch));
        m.voiceSlope = std::max(-1.0f, std::min(1.0f, g.voiceSlope));
        m.scream = g.screen == CAUGHT && !hush && g.caught < 0.9f;

        // Whoever speaks: first your own words, then the answer.
        const bool talking = g.screen == TALK || g.screen == KEYS, you = talking && g.c.sung >= 0;
        const std::string &line = you ? g.c.you : g.c.line;
        if (talking && line != lastLine) read(line, m.line), m.said += !(line.size() > lastLine.size() && line.compare(0, lastLine.size(), lastLine) == 0), lastLine = line;
        if (!talking && !coming) lastLine.clear(), m.line = Read();
        m.voice = talking ? (you ? V_YOU : g.c.who) : -1;
        m.shown = you ? g.c.sung : g.c.shown;
        m.wrong = g.c.fake && !you;
        if (coming) {
            const float dt = std::max(0.0f, std::min(0.1f, g.time - comingAt));
            const std::string words = std::string(coming->one) + " " + coming->two;
            comingAt = g.time;
            if (words != lastComing) {
                lastComing = words, m.shown = comingShown = 0, read(words, m.line), m.said++;
                if (coming->voice == KIKO_SAYS) {                          // a parrot says a word as it is
                    for (int i = 0; i < m.line.n; i++) if (letter(words[i])) m.line.letter[i] = words[i] | 32;
                    event(N_SQUAWK, 0.7f, 0.2f);
                }
            }
            const int who = coming->voice == SKIPPER ? STEN : PARROT_ID;
            if (coming->voice != TELLS && comingShown < words.size()) m.voice = who, m.shown = comingShown = readOn(words, comingShown, who, dt);
            if (coming->scene != lastPlace) {
                if (coming->scene == AT_KIKO) event(N_WING, 0.7f, 0.2f);
                if (coming->scene == AT_ROCK) event(N_PLANK, 1, 0.1f), event(N_STONE, 1, 0.2f), event(N_SPLASH, 1, 0.3f);
                lastPlace = coming->scene, placeAt = g.time;
            }
        } else lastComing.clear(), lastPlace = -1;
        m.mood = talking && g.c.who < FOLK ? g.s.mood[g.c.who] : 0;

        // What sings your words in the dark, or at the end from all along the water.
        const std::string &heard = g.tuneWords();
        if (heard != lastHeard || !m.yours.n) m.yours = tune(heard), m.hum = m.yours, read(heard, m.words), lastHeard = heard;
        m.humBeat = g.singing.beat, m.humLoud = 0, m.humRear = 0, m.humOcc = 0, m.slips = g.slips(), m.singer = V_IT;
        m.thingWalks = dead && g.thing.on && g.thing.walks;
        if (dead && g.thing.on) {
            stereo3d(g, g.thing.x, g.thing.y, 130.0f, m.thingPan, m.thingRear);
            m.thingOcc = rayOcclude(g, g.thing.x, g.thing.y, g.s.x, g.s.y);
        } else {
            m.thingPan = 0, m.thingRear = 0, m.thingOcc = 0;
        }
        if (g.singing.beat >= 0 && dead) {
            const bool square = g.otherWho >= 0;
            const float x = square ? g.other.x : g.thing.x, y = square ? g.other.y : g.thing.y, d = Game::far(g.s.x, g.s.y, x, y);
            m.humLoud = std::max(0.10f, 1 - d / 300);
            stereo3d(g, x, y, 130.0f, m.humPan, m.humRear);
            m.humOcc = rayOcclude(g, x, y, g.s.x, g.s.y);
            if (square) m.singer = g.otherWho, m.humLoud *= 0.8f;
        } else if (g.singing.beat >= 0 && g.sign.on) {
            m.humLoud = 0.07f;
            stereo3d(g, g.sign.x, g.sign.y, 130.0f, m.humPan, m.humRear);
            m.humOcc = rayOcclude(g, g.sign.x, g.sign.y, g.s.x, g.s.y);
        } else if ((end && g.page >= 3) || (title && g.s.won)) {
            m.humBeat = fmodf(g.time * 1.5f, m.hum.beats + 6.0f), m.humLoud = end && g.page < 5 ? 0.9f : 0.3f, m.humPan = 0.7f * sinf(g.time * 0.3f), m.humRear = 0, m.humOcc = 0, m.slips = 0;
        } else if (g.screen == CAUGHT && g.caught > 2) m.humBeat = (g.caught - 2) * 2, m.humLoud = 0.8f, m.humPan = 0, m.humRear = 0, m.humOcc = 0, m.slips = 0;
        else m.humBeat = -1;
        // A tune that stands still, because you opened a talk or the menu, is silent: else it would hold one note.
        if (g.singing.beat == lastSinging && g.singing.beat >= 0 && m.humBeat == g.singing.beat) m.humBeat = -1;
        m.whistle = g.whistling.beat != lastWhistling ? g.whistling.beat : -1;
        lastSinging = g.singing.beat, lastWhistling = g.whistling.beat;
        stereo3d(g, g.kiko.x, g.kiko.y, 130.0f, m.whistlePan, m.whistleRear);
        m.whistleOcc = rayOcclude(g, g.kiko.x, g.kiko.y, g.s.x, g.s.y);
        for (int i = 0; i < MELODY_QUEUE; i++) m.noteEvt[i] = g.melody.evts[i];
        m.noteEvts = g.melody.evtCount;

        // Subtle occluded village gossip murmur bed when two villagers actively chat nearby.
        m.gossipLoud = 0.0f, m.gossipPan = 0.0f, m.gossipRear = 0.0f, m.gossipOcc = 0.0f;
        if (!dead && !quiet && !title && !end && !g.low.on && g.drama.active && g.drama.a >= 0 && g.drama.a < FOLK && g.drama.b >= 0 && g.drama.b < FOLK) {
            const float gx = 0.5f * (g.folk[g.drama.a].x + g.folk[g.drama.b].x);
            const float gy = 0.5f * (g.folk[g.drama.a].y + g.folk[g.drama.b].y);
            const float gd = Game::far(g.s.x, g.s.y, gx, gy);
            if (gd < 190.0f) {
                m.gossipLoud = (1.0f - gd / 190.0f) * 0.28f;
                stereo3d(g, gx, gy, 130.0f, m.gossipPan, m.gossipRear);
                m.gossipOcc = rayOccludeWorld(g.world, gx, gy, g.s.x, g.s.y);
            }
        }

        // The score. Names are its melodies.
        int near_ = -1;
        float least = 130;
        for (int i = 0; i < FOLK; i++) if (const float d = Game::far(g.s.x, g.s.y, g.folk[i].x, g.folk[i].y); d < least && !g.inside(i)) least = d, near_ = i;
        if (talking && !g.c.fake) near_ = g.c.who;
        const std::string theme = near_ >= 0 && !title && !end ? std::string(NAME[near_]) + " " + TRADE[near_] : "The light on the island";
        if (theme != lastTheme) m.theme = tune(theme), lastTheme = theme;
        m.music = NONE;  // generative Score replaces the legacy sequencer bed
        m.minor = m.mood < 0 || (m.mood < 3 && (g.hour() > 17.5 || g.hour() < 6.5 || w.rain > 0.5f));
        m.lively = end ? 1 : g.hour() <= 17.5 && g.hour() >= 6.5 ? 0.55f - 0.3f * w.rain - 0.3f * w.fog : 0.2f;

        low.listen(g);
        m.lowOn = g.low.on && !title;
        m.lowTuneOcc = (m.lowOn && (g.low.room == R_HALL || g.low.room == R_LONG))
            ? rayOccludeBelow(g.low, g.s.below, g.low.room == R_HALL ? 280.0f : 940.0f, -8.0f, g.low.x, g.low.y) : 0.0f;
        m.radioOn = g.secrets.radioOpen && !title && !m.lowOn;
        m.radioBand = (uint8_t)g.secrets.band;
        m.radioNumbersLive = secretsNumbersActive(g);
        m.radioWon = g.s.won != 0;
        m.radioTuneSeq = g.secrets.tuneSeq;
        if (m.radioOn) {
            const float rx = RADIO_SPOT.x * TILE + 8.0f, ry = RADIO_SPOT.y * TILE + 8.0f;
            stereo3d(g, rx, ry, 120.0f, m.radioPan, m.radioRear);
            m.radioOcc = rayOccludeWorld(g.world, rx, ry, g.s.x, g.s.y);
        } else {
            m.radioPan = 0.0f, m.radioRear = 0.0f, m.radioOcc = 0.0f;
        }

        // Dynamic space reverb zone: dark damp Below hall vs resonant tower/square vs airy open beach.
        if (hush) {
            m.reverbZone = RZ_BEACH;
            m.revKeep = 0.14f, m.revDamp = 0.55f, m.revEarly = 0.0f, m.revLate = 0.2f, m.revWet = 0.0f;
        } else if (m.lowOn) {
            m.reverbZone = RZ_BELOW;
            const bool tight = g.low.room == R_NURSERY;
            const bool corridor = g.low.room == R_LONG || g.low.room == R_STAIR;
            m.revKeep = tight ? 0.78f : (corridor ? 0.90f : 0.88f);
            m.revDamp = tight ? 0.26f : 0.15f;
            m.revEarly = 0.48f, m.revLate = 0.96f, m.revWet = g.low.ear ? 0.0f : 0.48f;
        } else {
            const float dTower = Game::far(g.s.x, g.s.y, Game::centre(TOWER_DOOR.x), Game::centre(TOWER_DOOR.y));
            const bool inSquare = g.s.x >= 25.5f * TILE && g.s.x <= 35.5f * TILE && g.s.y >= 17.5f * TILE && g.s.y <= 26.5f * TILE;
            bool nearCottage = false;
            for (int i = 0; i < FOLK; i++) {
                const Spot ds = doorstep(i);
                if (Game::far(g.s.x, g.s.y, Game::centre(ds.x), Game::centre(ds.y)) < 56.0f) { nearCottage = true; break; }
            }
            if (dTower < 105.0f || inSquare || nearCottage || m.radioOn) {
                m.reverbZone = RZ_TOWER;
                m.revKeep = m.humLoud > 0 ? 0.84f : 0.79f;
                m.revDamp = 0.36f;
                m.revEarly = 0.78f, m.revLate = 0.62f, m.revWet = 0.34f;
            } else {
                m.reverbZone = RZ_BEACH;
                m.revKeep = m.humLoud > 0 ? 0.76f : 0.56f;
                m.revDamp = 0.58f;
                m.revEarly = 0.28f, m.revLate = 0.55f, m.revWet = 0.22f;
            }
        }

        // Nearest streetlamp position for Director lampFlicker filament audio cue.
        {
            float bestD = 1e9f, lx = g.s.x, ly = g.s.y;
            for (int i = 0; i < LAMP_COUNT; i++) {
                const float x = Game::centre(LAMPS[i].x), y = Game::centre(LAMPS[i].y);
                const float d = Game::far(g.s.x, g.s.y, x, y);
                if (d < bestD) bestD = d, lx = x, ly = y;
            }
            stereo3d(g, lx, ly, 130.0f, m.lampPan, m.lampRear);
            m.lampOcc = rayOcclude(g, lx, ly, g.s.x, g.s.y);
        }

        // Director uncanny audio cue pulses (strictly gated silent during hush / quiet / Below).
        if (!hush && !quiet && !m.lowOn && !title && !end) {
            const float curE = std::max(0.0f, std::min(1.0f, g.director.stepEcho));
            const float curF = std::max(0.0f, std::min(1.0f, g.director.lampFlicker));
            const float curR = std::max(0.0f, std::min(1.0f, g.director.kikoRuffle));
            if (g.director.echoCount != lastDirEchoCnt || (curE > 0.2f && prevDirEcho <= 0.2f)) m.dirEchoSeq++;
            if (g.director.flickerCount != lastDirFlickerCnt || (curF > 0.2f && prevDirFlicker <= 0.2f)) m.dirFlickerSeq++;
            if (g.director.ruffleCount != lastDirRuffleCnt || (curR > 0.2f && prevDirRuffle <= 0.2f)) m.dirRuffleSeq++;
            m.dirEcho = curE;
            m.dirFlicker = curF;
            m.dirRuffle = curR;
            lastDirEchoCnt = g.director.echoCount;
            lastDirFlickerCnt = g.director.flickerCount;
            lastDirRuffleCnt = g.director.ruffleCount;
            prevDirEcho = curE;
            prevDirFlicker = curF;
            prevDirRuffle = curR;
        } else {
            m.dirEcho = 0.0f, m.dirFlicker = 0.0f, m.dirRuffle = 0.0f;
            prevDirEcho = g.director.stepEcho;
            prevDirFlicker = g.director.lampFlicker;
            prevDirRuffle = g.director.kikoRuffle;
            lastDirEchoCnt = g.director.echoCount;
            lastDirFlickerCnt = g.director.flickerCount;
            lastDirRuffleCnt = g.director.ruffleCount;
        }

        // Drive generative coastal soundtrack & psychoacoustic horror engine.
        ScoreParams sp;
        sp.hush = hush;
        sp.master = (hush || quiet || m.lowOn || m.radioOn || (end && g.page >= 3)) ? 0.0f : 1.0f;
        sp.duck = (m.voice >= 0) ? 0.45f : 1.0f;
        sp.villager = (near_ >= 0 && !title && !end) ? near_ : -1;
        sp.stormAmt = std::max(0.0f, std::min(1.0f, w.rain * 0.7f + w.wind * 0.85f));
        const bool consDread = (g.s.t.blamed >= 0 || g.s.t.gone >= 0);
        sp.dreadAmt = consDread ? (g.s.t.gone >= 0 ? 1.0f : 0.72f) : 0.0f;
        sp.stalkerMove = m.thingWalks ? 1.0f : 0.0f;
        sp.stalkerNear = m.near_;
        if (g.s.won || end) {
            sp.target[SCORE_LIGHT] = 1.0f;
        } else if (dead) {
            sp.target[SCORE_STALKER] = 1.0f;
            if (g.thing.on && !g.thing.walks) sp.master *= 0.18f;
        } else if (title) {
            // The weights only colour the sound here; the notes are the written tune of score.h.
            static const uint8_t PART[] = {O_HARBOUR, O_HARBOUR, O_NIGHT, O_NIGHT, O_STORM, O_DARK, O_DARK, O_BOAT};
            sp.opening = coming ? PART[coming->scene] : O_NIGHT;
            if (coming && coming->scene == AT_STORM && g.time - placeAt > LIGHT_DIES) sp.opening = O_DARK;
            sp.target[sp.opening == O_HARBOUR ? SCORE_WARMTH : sp.opening == O_STORM ? SCORE_STORM : SCORE_MIST] = 1;
            if (sp.opening == O_DARK) sp.target[SCORE_DREAD] = 0.5f;
        } else {
            const float stormW = std::max(0.0f, std::min(0.85f, w.rain * 0.9f + std::max(0.0f, w.wind - 0.35f) * 1.1f));
            const float dreadW = consDread ? (g.s.t.gone >= 0 ? 0.55f : 0.35f) : 0.0f;
            const float warmW = near_ >= 0 ? std::max(0.15f, (1.0f - least / 130.0f) * 0.85f) : 0.0f;
            const float mistW = (g.hour() < 11.0 || w.fog > 0.2f) ? 0.75f : 0.42f;
            sp.target[SCORE_STORM] = stormW;
            sp.target[SCORE_DREAD] = dreadW;
            sp.target[SCORE_WARMTH] = warmW;
            sp.target[SCORE_MIST] = mistW;
        }
        m.score = sp;
        if (m.lowOn) {
            m.sea = m.wind = m.rain = m.night = m.near_ = 0;
            m.music = NONE;
            m.humBeat = -1;
            m.scream = g.low.jolt >= 0 && g.low.jolt < 0.8f;
            m.dread = g.low.ear || g.low.jolt < 2 ? 0 : g.low.mode == M_THING || g.low.mode == M_TRIAL ? 0.5f : g.low.room == R_NURSERY ? 0 : 0.18f;
            if (g.low.mode && !you) {
                const int lm = g.low.mode;
                m.voice = lm == M_VOICE ? g.low.who : lm == M_THING || lm == M_CHOICE ? V_IT : lm == M_TRIAL && g.low.step == 1 ? V_YOU : lm == M_LOOK || lm == M_END ? -1 : MIRA;
                m.wrong = lm == M_THING || lm == M_CHOICE || (lm == M_TRIAL && g.low.step == 0);
            }
        }

        events_(g, w, dead);
        while (__atomic_test_and_set(&lock_, __ATOMIC_ACQUIRE)) usleep(20);
        now = next;
        __atomic_clear(&lock_, __ATOMIC_RELEASE);
    }

    void events_(const Game &g, const Weather &w, bool dead)
    {
        const auto roll = [&](int n) { chance ^= chance << 13, chance ^= chance >> 17, chance ^= chance << 5; return (int)(chance % n); };
        if (g.screen == PLAY) {
            const int step = (int)(g.stride / 2);
            if (g.walking && step != lastStep) {
                const Spot t = Game::tile(g.s.x, g.s.y);
                const uint8_t on = g.world.inside(t.x, t.y) ? g.world.ground[t.y][t.x] : (uint8_t)MEADOW;
                const bool stone = t.x >= 26 && t.x <= 35 && t.y >= 18 && t.y <= 26;
                event(stone ? N_STONE : on == SAND ? N_SAND : on == DOCK ? N_PLANK : on == ROAD ? N_ROAD : N_GRASS, (dead ? 0.55f : 0.38f) * (0.8f + roll(40) / 100.0f), step % 2 ? 0.08f : -0.08f);
            }
            lastStep = step;
            for (int i = 0; i < FOLK; i++) {                                  // people at work
                const Actor &a = g.folk[i];
                const float d = Game::far(g.s.x, g.s.y, a.x, a.y);
                if (a.act != B_WORK || a.moving || d > 150) continue;
                const int now_ = (int)(g.time / WORK_BEAT[i]), was = (int)((g.time - 1 / 60.0f) / WORK_BEAT[i]);
                if (now_ == was || now_ == lastBeat_[i]) continue;
                lastBeat_[i] = now_;
                float pan = 0, rear = 0;
                stereo3d(g, a.x, a.y, 130.0f, pan, rear);
                const float occ = rayOcclude(g, a.x, a.y, g.s.x, g.s.y);
                if (i == OTTO && now_ % 5 < 3) event(N_ANVIL, 0.8f * (1 - d / 150), pan, rear, occ);
                if (i == BEA && now_ % 6 < 4) event(N_BROOM, 0.5f * (1 - d / 150), pan, rear, occ);
            }
            if (!g.dark() && w.rain < 0.3f && roll(150) == 0) for (int i = roll(3); i >= 0; i--) event(N_BIRD, 0.3f + roll(60) / 100.0f, roll(160) / 100.0f - 0.8f);
            if (w.fog > 0.4f && (int)(g.time / 7) != (int)lastBeat) event(NOISES, 0.5f * w.fog, 0.6f), lastBeat = (int)(g.time / 7);  // a buoy, out there
        }
        if (g.locked && !lastLocked) for (int i = 0; i < FOLK; i++) latch[i] = 0.4f + i * 0.9f;
        for (int i = 0; i < FOLK; i++)                                      // door after door, from where it stands
            if (latch[i] > 0 && (latch[i] -= 1 / 60.0f) <= 0) {
                const Spot ds = doorstep(i);
                const float dx = Game::centre(ds.x), dy = Game::centre(ds.y);
                float pan = 0, rear = 0;
                stereo3d(g, dx, dy, 200.0f, pan, rear);
                const float occ = rayOcclude(g, dx, dy, g.s.x, g.s.y);
                event(N_LATCH, std::max(0.25f, 1 - Game::far(g.s.x, g.s.y, dx, dy) / 420), pan, rear, occ);
            }
        if (g.screen != lastScreen) {
            if (g.screen == PAGE || lastScreen == PAGE || g.screen == JOURNAL) event(N_PAPER);
            else if (g.screen == PAUSE || g.screen == KEYS) event(N_CLICK);
            if (g.screen == TALK && lastScreen == PLAY && g.c.who == PARROT_ID && !dead) event(N_SQUAWK, 0.8f, 0.2f);
        }
        const int cursor = g.screen == KEYS ? g.c.kx + g.c.ky * 10 : g.screen == TALK ? g.c.cursor : g.cursor;
        if (cursor != lastCursor && g.screen != PLAY && g.screen == lastScreen) event(N_CLICK, 0.7f);
        lastCursor = cursor;
        const bool cast = g.fishing > 0, bite = cast && g.fishing >= g.biteAt;
        if (cast && !lastCast) event(N_PLOP, 1, 0.3f);
        if ((bite && !lastBite) || (g.s.fish && !lastFish)) event(N_SPLASH, bite ? 0.35f : 0.8f, 0.3f);
        lastCast = cast, lastBite = bite, lastFish = g.s.fish;
        if (g.kiko.mode && !lastFetch) {
            const float occ = rayOcclude(g, g.kiko.x, g.kiko.y, g.s.x, g.s.y);
            event(N_SQUAWK, 0.7f, next.whistlePan, next.whistleRear, occ);
            event(N_WING, 0.6f, next.whistlePan, next.whistleRear, occ);
        }
        lastFetch = g.kiko.mode;
        if (g.s.parts != lastParts && g.s.parts) event(NOISES + 1);         // you got something: a small run of notes
        if (g.s.shells > lastShells) event(NOISES + 2);
        if (g.resonanceSeq != lastResonance) event(NOISES + 3, 1.0f, 0.0f), lastResonance = g.resonanceSeq;
        if (g.decoyEndSeq != lastDecoyEnd) {
            float pan = 0, rear = 0;
            stereo3d(g, g.kiko.x, g.kiko.y, 130.0f, pan, rear);
            event(NOISES + 4, 0.7f, pan, rear, rayOcclude(g, g.kiko.x, g.kiko.y, g.s.x, g.s.y)), lastDecoyEnd = g.decoyEndSeq;
        }
        if (g.chirpSeq != lastChirp) {
            float pan = 0, rear = 0;
            stereo3d(g, g.kiko.x, g.kiko.y, 130.0f, pan, rear);
            event(NOISES + 5, 0.65f, pan, rear, rayOcclude(g, g.kiko.x, g.kiko.y, g.s.x, g.s.y)), lastChirp = g.chirpSeq;
        }
        if (g.melody.echoSeq != lastEcho) {
            const float dSixth = Game::far(g.s.x, g.s.y, Game::centre(SIXTH.x + 1), Game::centre(SIXTH.y + 3));
            const float dTower = Game::far(g.s.x, g.s.y, Game::centre(TOWER_DOOR.x), Game::centre(TOWER_DOOR.y));
            const float ex = dSixth <= dTower ? Game::centre(SIXTH.x + 1) : Game::centre(TOWER_DOOR.x);
            const float ey = dSixth <= dTower ? Game::centre(SIXTH.y + 3) : Game::centre(TOWER_DOOR.y);
            float pan = 0, rear = 0;
            stereo3d(g, ex, ey, 130.0f, pan, rear);
            event(NOISES + 6, 1.0f, pan, rear, rayOcclude(g, ex, ey, g.s.x, g.s.y)), lastEcho = g.melody.echoSeq;
        }
        if (g.melody.secretSeq != lastSecret) {
            float pan = 0, rear = 0, occ = 0;
            if (g.lastSecretWho >= 0 && g.lastSecretWho < FOLK) {
                stereo3d(g, g.folk[g.lastSecretWho].x, g.folk[g.lastSecretWho].y, 130.0f, pan, rear);
                occ = rayOcclude(g, g.folk[g.lastSecretWho].x, g.folk[g.lastSecretWho].y, g.s.x, g.s.y);
            }
            event(NOISES + 7, 0.85f, pan, rear, occ), lastSecret = g.melody.secretSeq;
        }
        lastParts = g.s.parts, lastShells = g.s.shells, lastLocked = g.locked, lastScreen = g.screen;
    }
    float latch[FOLK] = {};
    int lastBeat_[FOLK] = {};

    // ---- The side that plays ----
    static const int ITD_N = 32;                  // ~0.67 ms max binaural ITD at 48 kHz
    Moment m;
    float sea_ = 0, wind_ = 0, rain_ = 0, night_ = 0, dread_ = 0, beat_ = 0, scream_ = 0, heart = 0, duck = 1;
    float low1 = 0, low2 = 0, low3 = 0, low4 = 0, low5 = 0, low6 = 0, low7 = 0, gust = 0;
    float humLp = 0, whistleLp = 0, breathLp = 0, radioOccLp = 0, gossipLp = 0, gossipVoiceLp = 0, dirBuzzLp = 0, dirRuffleLp = 0;
    float humOcc_ = 0, thingOcc_ = 0, whistleOcc_ = 0, radioOcc_ = 0, gossipOcc_ = 0, lampOcc_ = 0;
    float humAlpha_ = 1, humGain_ = 1, thingAlpha_ = 1, thingGain_ = 1, whistleAlpha_ = 1, whistleGain_ = 1;
    float radioAlpha_ = 1, radioGain_ = 1, gossipAlpha_ = 1, gossipGain_ = 1, lampAlpha_ = 1, lampGain_ = 1;
    float humPan_ = 0, thingPan_ = 0, whistlePan_ = 0, gossipPan_ = 0, lampPan_ = 0, radioPan_ = 0;
    float dirBuzz_ = 0, dirRuffle_ = 0, dirEchoDelay = 0, dirWingDelay = 0, dirEchoPan = 0.28f;
    float gossip_ = 0;
    uint32_t dirEchoSeen = 0, dirFlickerSeen = 0, dirRuffleSeen = 0;
    uint32_t dirBuzzP1 = 0, dirBuzzP2 = 0, dirRuffleLfo = 0, gossipLfo = 0;
    float itdL[ITD_N] = {}, itdR[ITD_N] = {};
    int itdAt = 0;
    uint32_t dice = 362436069, slow[6] = {}, drone[6] = {}, cricket = 0, breathLfo = 0;
    double t = 0;
    float swell = 0, chirp = 0, purr = 0;
    Tuned howl;
    Throat speaker, second, singer, under;
    Hall hall;
    Score score;
    Ring ring[28];
    Shot shot[14];
    int nextRing = 0, nextShot = 0, tick = 0;
    uint32_t heardEvents = 0, heardNotes = 0;
    int said = 0, melodyAt = 0, melodyWait = 0, shift = 0, step = -1;
    float letterAt = 0, beat = 0;
    Tune melody;
    bool fresh = true;

    float noise() { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return (int32_t)dice / 2147483648.0f; }
    int roll(int n) { noise(); return dice % n; }

    void play(uint8_t kind, float hz, float loud, float last, float pan, float rear = 0, float occ = 0)
    {
        Ring &r = ring[nextRing++ % 28];
        r = Ring(), r.kind = kind, r.hz = hz, r.loud = loud, r.last = last, r.pan = pan, r.rear = rear;
        occParams(occ, rear, r.lpAlpha, r.occGain);
    }

    // Eight steps a bar. Eight bars of music, then as many of nothing but the island.
    void compose()
    {
        step++;
        const int bar = step / 8 % (m.music == TRIUMPH ? 8 : 16), at = step % 8;
        static const int CHORDS[2][4][3] = {{{0, 7, 16}, {-3, 4, 12}, {5, 9, 12}, {-5, 2, 11}}, {{0, 7, 15}, {-4, 3, 12}, {5, 8, 12}, {-2, 5, 14}}};
        const int turn_ = (bar / 2 + (step / 128) % 3) % 4;
        const int *chord = CHORDS[m.minor][bar == 0 || bar == 1 ? 0 : turn_];
        const float beatLast = 60 / tempo() * 0.5f;
        const auto half = [](int n) { return 146.832f * powf(2, n / 12.0f); };
        if (bar >= 8) {
            if (at == 0 && roll(3) == 0 && m.music != OPENING) play(PLUCK, pitch(5 + roll(6), m.minor), 0.05f, 3, roll(100) / 70.0f - 0.7f);
            return;
        }
        if (at == 0 && bar % 2 == 0) {
            for (int i = 0; i < 3; i++) play(PAD, half(chord[i]), 0.030f, beatLast * 16, i * 0.5f - 0.5f);
            play(BASS, half(chord[0] - 12), 0.13f, 3, 0);
        }
        if (m.music == TRIUMPH && at == 4) play(BASS, half(chord[0] - 5), 0.09f, 2, 0);
        if (at == 0) {                                                         // the name, the name a step higher, then your words
            if (bar == 0 || bar == 4) melody = m.music == TRIUMPH ? m.yours : m.theme, melodyAt = melodyWait = 0, shift = bar == 4 ? 1 : 0;
            if (bar == 2 && m.music == TRIUMPH) melody = m.theme, melodyAt = melodyWait = 0, shift = 2;
            if (bar == 6 && m.music != OPENING) melody = m.yours, melodyAt = melodyWait = 0, shift = 5;
        }
        if (melodyAt < melody.n && melodyWait-- <= 0) {
            const Note &n = melody.note[melodyAt++];
            melodyWait = n.beats * (m.music == TRIUMPH || m.music == DAY ? 1 : 2) - 1;
            const float loud = shift == 5 ? 0.07f : 0.13f;
            play(PLUCK, pitch(n.degree + shift + (shift == 5 ? 0 : 5), m.minor), loud, 3, shift == 5 ? 0.4f : -0.15f);
            if (m.mood >= 2 || m.music == TRIUMPH) play(PLUCK, pitch(n.degree + shift + 2, m.minor), loud * 0.45f, 3, 0.3f);
        }
        if (at % 2 && roll(100) < m.lively * 100) play(PLUCK, half(chord[roll(3)] + 12), 0.035f, 2, roll(100) / 80.0f - 0.6f);
    }
    float tempo() const { return m.music == TRIUMPH ? 104 : m.music == DAY ? 88 - 14 * m.rain : 66; }

    void slowThings()                             // every TICK samples
    {
        const float dt = TICK / RATE;
        const auto ease = [&](float &v, float to, float s) { v += (to - v) * std::min(1.0f, dt / s); };
        const float hMul = m.score.hush ? 0.06f : 1.0f;
        ease(sea_, m.sea, 0.9f * hMul), ease(wind_, m.wind, 1.2f * hMul), ease(rain_, m.rain, 1.0f * hMul), ease(night_, m.night, 1.0f * hMul), ease(dread_, m.dread, 0.9f * hMul), ease(beat_, m.near_, 0.4f * hMul);
        ease(scream_, m.scream, m.scream > 0 ? 0.004f : 0.05f);
        ease(duck, m.voice >= 0 ? 0.5f : 1, 0.25f);
        ease(gossip_, m.score.hush ? 0.0f : m.gossipLoud, 0.22f * hMul);
        ease(dirBuzz_, m.score.hush ? 0.0f : m.dirFlicker, 0.04f);
        ease(dirRuffle_, m.score.hush ? 0.0f : m.dirRuffle, 0.05f);

        // Smooth acoustic occlusion and 3D panning per stream (click-free head turns & wall crossings).
        ease(humOcc_, m.humOcc, 0.07f), ease(thingOcc_, m.thingOcc, 0.07f), ease(whistleOcc_, m.whistleOcc, 0.07f);
        ease(radioOcc_, m.radioOcc, 0.07f), ease(gossipOcc_, m.gossipOcc, 0.07f), ease(lampOcc_, m.lampOcc, 0.07f);
        occParams(humOcc_, m.humRear, humAlpha_, humGain_);
        occParams(thingOcc_, m.thingRear, thingAlpha_, thingGain_);
        occParams(whistleOcc_, m.whistleRear, whistleAlpha_, whistleGain_);
        occParams(radioOcc_, m.radioRear, radioAlpha_, radioGain_);
        occParams(gossipOcc_, m.gossipRear, gossipAlpha_, gossipGain_);
        occParams(lampOcc_, m.lampRear, lampAlpha_, lampGain_);
        ease(humPan_, m.humPan, 0.025f), ease(thingPan_, m.thingPan, 0.025f), ease(whistlePan_, m.whistlePan, 0.025f);
        ease(gossipPan_, m.gossipPan, 0.03f), ease(lampPan_, m.lampPan, 0.03f), ease(radioPan_, m.radioPan, 0.03f);

        // Director uncanny cue rising edges and delayed double-taps (cancelled instantly during hush).
        if (m.score.hush) {
            dirEchoDelay = 0.0f, dirWingDelay = 0.0f;
            dirEchoSeen = m.dirEchoSeq, dirFlickerSeen = m.dirFlickerSeq, dirRuffleSeen = m.dirRuffleSeq;
        } else {
            if (m.dirEchoSeq != dirEchoSeen) {
                dirEchoSeen = m.dirEchoSeq;
                dirEchoPan = (dice & 1u) ? 0.30f : -0.30f;
                fire(N_STONE, 0.42f, dirEchoPan, 0.92f, 0.25f);
                dirEchoDelay = 0.19f;
            }
            if (dirEchoDelay > 0.0f && (dirEchoDelay -= dt) <= 0.0f) {
                fire(N_STONE, 0.26f, -dirEchoPan * 0.65f, 0.95f, 0.38f);
            }
            if (m.dirFlickerSeq != dirFlickerSeen) {
                dirFlickerSeen = m.dirFlickerSeq;
                fire(N_CLICK, 0.52f, m.lampPan, m.lampRear, m.lampOcc);
            }
            if (m.dirRuffleSeq != dirRuffleSeen) {
                dirRuffleSeen = m.dirRuffleSeq;
                fire(N_WING, 0.56f, m.whistlePan, m.whistleRear, m.whistleOcc);
                dirWingDelay = 0.14f;
            }
            if (dirWingDelay > 0.0f && (dirWingDelay -= dt) <= 0.0f) {
                fire(N_WING, 0.34f, m.whistlePan, m.whistleRear, m.whistleOcc);
            }
        }

        const auto lfo = [&](int i, float hz) { slow[i] += turn(hz) * TICK; return wave(slow[i]); };
        const float w1 = 0.5f + 0.5f * lfo(0, 0.11f), w2 = 0.5f + 0.5f * lfo(1, 0.073f);
        swell = 0.25f + w1 * w1 * 0.9f + w2 * 0.3f, gust = 0.6f + 0.4f * lfo(2, 0.13f) * (0.5f + 0.5f * lfo(3, 0.037f));
        chirp = lfo(4, 1.3f) > 0.55f && lfo(5, 17) > 0 ? 1 : 0;
        howl.set(330 + 260 * gust, 60);
        if (rain_ > 0.05f && roll(1000) < 60 * rain_) fire(N_DROP, 0.3f + roll(70) / 100.0f, roll(180) / 100.0f - 0.9f);

        if (fresh) heardEvents = m.events, fresh = false;
        if (m.events - heardEvents > 16) heardEvents = m.events - 16;
        for (; heardEvents != m.events; heardEvents++) {
            const Event &e = m.event[heardEvents % 16];
            if (e.what < NOISES) fire(e.what, e.loud, e.pan, e.rear, e.occ);
            else if (e.what == NOISES) play(BELL, 392, 0.10f * e.loud, 5, e.pan, e.rear, e.occ), play(BELL, 587, 0.04f * e.loud, 5, e.pan, e.rear, e.occ);
            else if (e.what == NOISES + 3) {      // stereo polyphonic bell resonance chord
                static const int CHORD[2][3] = {{0, 4, 7}, {0, 3, 7}};
                const int *c = CHORD[m.minor ? 1 : 0];
                for (int i = 0; i < 3; i++) {
                    const float hz = 293.664f * powf(2.0f, c[i] / 12.0f);
                    play(BELL, hz, 0.09f * e.loud, 3.6f, (i - 1) * 0.65f, e.rear, e.occ);
                    ring[(nextRing - 1) % 28].age = -i * 0.045f;
                }
            } else if (e.what == NOISES + 4) {    // soft wood-crack/slip when decoy ends
                fire(N_PLANK, 0.55f * e.loud, e.pan, e.rear, e.occ);
                play(PLUCK, 110.0f, 0.08f * e.loud, 0.25f, e.pan, e.rear, e.occ);
            } else if (e.what == NOISES + 5) {    // gentle happy Kiko chirp
                fire(N_BIRD, 0.55f * e.loud, e.pan, e.rear, e.occ);
                play(PLUCK, pitch(10, false), 0.07f * e.loud, 0.35f, e.pan, e.rear, e.occ);
            } else if (e.what == NOISES + 6) {    // Ida's deep answering bell echo from ninety-one steps below
                play(BELL, 73.416f, 0.22f * e.loud, 6.5f, e.pan, e.rear, e.occ);
                play(BELL, 110.0f, 0.12f * e.loud, 5.5f, e.pan * 0.7f, e.rear, e.occ);
                ring[(nextRing - 1) % 28].age = -0.10f;
                play(BELL, 174.614f, 0.08f * e.loud, 4.8f, -e.pan * 0.6f, e.rear, e.occ);
                ring[(nextRing - 1) % 28].age = -0.22f;
            } else if (e.what == NOISES + 7) {    // warm villager motif answer
                play(PLUCK, pitch(7, false), 0.11f * e.loud, 1.4f, e.pan, e.rear, e.occ);
                play(PLUCK, pitch(9, false), 0.10f * e.loud, 1.6f, e.pan, e.rear, e.occ);
                ring[(nextRing - 1) % 28].age = -0.11f;
            }
            else for (int i = 0; i < (e.what == NOISES + 1 ? 5 : 2); i++) play(PLUCK, pitch(5 + i * (e.what == NOISES + 1 ? 1 : 3), false), 0.14f, 3 + i * 0.09f, i * 0.2f - 0.4f), ring[(nextRing - 1) % 28].age = -i * 0.09f;
        }
        if (m.noteEvts - heardNotes > MELODY_QUEUE) heardNotes = m.noteEvts - MELODY_QUEUE;
        for (; heardNotes != m.noteEvts; heardNotes++) {
            const Melody::NoteEvt &ne = m.noteEvt[heardNotes % MELODY_QUEUE];
            if (ne.note < 1 || ne.note > WHISTLE_NOTES) continue;
            const int degree = (ne.note - 1) + 10;
            if (ne.kiko) play(DUET, pitch(degree + 2, m.minor), 0.085f, 0.30f, m.whistlePan, m.whistleRear, m.whistleOcc);
            else play(WHISTLE, pitch(degree, m.minor), 0.105f, 0.32f, 0.0f, 0.0f, 0.0f);
        }

        // The one who speaks. The letters on the screen lead; the voice never runs ahead of them.
        if (m.said != said) said = m.said, letterAt = 0;
        const bool speaks = m.voice >= 0 && letterAt < m.line.n && m.shown < m.line.n + 1.0f;
        if (speaks) {
            const Voice_ &v = VOICE[m.voice];
            if (m.shown - letterAt > 7) letterAt = m.shown - 3;
            letterAt = std::min(letterAt + v.rate * 1.25f * dt, std::min<float>(m.shown, m.line.n - 0.01f));
            const int i = std::max(0, (int)letterAt);
            const float left = (float)i / std::max(1, m.line.n);
            int degree = (int)lroundf(m.line.degree[i] * v.span * (m.mood > 2 ? 1.2f : m.mood < 0 ? 0.7f : 1));
            if (left > 0.85f) degree = m.line.asks ? degree + 2 : std::max(0, degree - 1);
            const float key = pitch(degree, m.minor) * powf(2, v.key / 12.0f);
            const char c = letterAt >= m.shown - 0.001f && m.shown < m.line.n && !letter(m.line.letter[i]) ? ' ' : m.line.letter[i];
            if (m.wrong) {                        // every word right, and nothing else: one note, no breath, somebody underneath
                speaker.aim(c, letterAt - i, v.size * 0.86f, 146.8f * powf(2, (v.key - 3.6f - 2 * left) / 12), 0.9f, 0.02f, 0.05f);
                const int late = std::max(0, i - 2);
                second.aim(m.line.letter[late], letterAt - i, 0.7f, 69, 0.8f, 0.8f, 0.05f);
            } else {
                speaker.aim(c, letterAt - i, v.size, key, m.voice == PARROT_ID ? 0.75f : 1, v.breath);
                second.aim(' ', 1, 1, 80, 0, 0);
            }
        } else speaker.aim(' ', 1, 1, speaker.hz, 0, 0), second.aim(' ', 1, 1, 80, 0, 0);

        // The one who sings.
        float part = 0;
        const int n = m.hum.at(m.humBeat, &part);
        if (n >= 0) {
            const Note &note = m.hum.note[n];
            const int at = note.from + (int)(part * std::max(1, note.to - note.from) * 0.999f);
            const bool slip = m.slips > 0 && (n * 5 + 2) % m.hum.n < m.slips;       // it has not got all of it yet
            const Voice_ &v = VOICE[m.singer];
            float hz = pitch(note.degree, true) * powf(2, (v.key + (slip ? 1 : 0) - (m.singer == V_IT ? 0 : 0.3f)) / 12.0f);
            if (m.singer == V_IT) hz = voiceMod(hz, m.voicePitch, m.voiceSlope, part);
            singer.aim(m.words.letter[std::min(at, m.words.n - 1)], part * 3 - (int)(part * 3), v.size, hz, m.humLoud, v.breath, 0.03f);
            under.aim(m.words.letter[std::min(at, m.words.n - 1)], 1, v.size * 0.92f, hz * 0.4985f, m.humLoud * 0.6f, 0.5f, 0.02f);
        } else singer.aim(' ', 1, 1, singer.hz, 0, 0, 0.012f), under.aim(' ', 1, 1, under.hz, 0, 0, 0.012f);

        const int w = m.whistle >= 0 ? m.yours.at(m.whistle, &part) : -1;
        const bool blows = w >= 0 && part < 0.85f;
        ease(whistle, blows ? 1 : 0, 0.02f);
        if (w >= 0) ease(whistleHz, pitch(m.yours.note[w].degree + 15, m.minor), whistle < 0.05f ? 0.001f : 0.03f);

        if (m.music == NONE) step = -1, beat = 0;
        else if ((beat += dt * tempo() / 60 * 2) >= 1) beat -= 1, compose();
    }
    float whistle = 0, whistleHz = 1200;
    uint32_t whistlePhase = 0;
    float radioLp = 0, radioHp = 0, radioBurst = 0, radioEnv = 0;
    uint32_t radioP1 = 0, radioP2 = 0, radioP3 = 0, radioTuneSeen = 0;
    double radioT = 0;

    float radioSample(float n)
    {
        if (m.radioTuneSeq != radioTuneSeen) radioTuneSeen = m.radioTuneSeq, radioBurst = 1.0f;
        const float target = m.radioOn ? 1.0f : 0.0f;
        radioEnv += (target - radioEnv) * (target > radioEnv ? 0.004f : (m.score.hush ? 0.02f : 0.002f));
        if (radioEnv < 0.0005f) return 0.0f;
        radioBurst = std::max(0.0f, radioBurst - 1.0f / (RATE * 0.14f));
        radioT += 1.0 / RATE;
        // Band-limited gentle crystal radio static
        radioLp += (n - radioLp) * 0.22f;
        radioHp += (radioLp - radioHp) * 0.04f;
        const float hiss = (radioLp - radioHp);
        const float crackle = (n > 0.94f || n < -0.94f) ? n * 0.035f : 0.0f;
        float out = hiss * (0.045f + 0.10f * radioBurst) + crackle;
        float tone = 0.0f;
        const double cyc = fmod(radioT, 4.6);

        if (m.radioBand == RB_WEATHER) {
            // Marine WX Morse pips: .-. . (dit dah dit, pause, dit)
            const bool on = (cyc >= 0.2 && cyc < 0.30) || (cyc >= 0.42 && cyc < 0.68) || (cyc >= 0.80 && cyc < 0.90) || (cyc >= 1.2 && cyc < 1.30);
            radioP1 += turn(660.0f);
            if (on) tone = wave(radioP1) * 0.06f;
        } else if (m.radioBand == RB_DISTRESS) {
            if (!m.radioWon) {
                // Authentic SOS: ... --- ...
                const bool s1 = (cyc >= 0.15 && cyc < 0.25) || (cyc >= 0.35 && cyc < 0.45) || (cyc >= 0.55 && cyc < 0.65);
                const bool oo = (cyc >= 0.90 && cyc < 1.18) || (cyc >= 1.30 && cyc < 1.58) || (cyc >= 1.70 && cyc < 1.98);
                const bool s2 = (cyc >= 2.24 && cyc < 2.34) || (cyc >= 2.44 && cyc < 2.54) || (cyc >= 2.64 && cyc < 2.74);
                radioP1 += turn(820.0f);
                if (s1 || oo || s2) tone = wave(radioP1) * 0.068f;
            } else {
                // Calm all-clear two-tone beacon
                const double c2 = fmod(radioT, 4.0);
                if (c2 < 0.55) { radioP1 += turn(440.0f); tone = wave(radioP1) * 0.045f * fade((float)c2 * 3.0f); }
                else if (c2 >= 0.65 && c2 < 1.35) { radioP2 += turn(587.33f); tone = wave(radioP2) * 0.048f * fade((float)(c2 - 0.65) * 2.5f); }
            }
        } else if (m.radioBand == RB_NUMBERS) {
            radioP2 += turn(110.0f);
            if (m.radioNumbersLive) {
                static const float FREQS[4] = {523.25f, 415.30f, 622.25f, 369.99f};
                const double c2 = fmod(radioT, 4.8);
                const int slot = (int)(c2 / 0.85);
                const double local = c2 - slot * 0.85;
                tone = wave(radioP2) * 0.025f;
                if (slot < 4 && local < 0.28) {
                    radioP1 += turn(FREQS[slot]);
                    tone += wave(radioP1) * 0.055f * std::min(1.0f, (float)local * 60.0f) * fade((float)local * 6.0f);
                }
            } else {
                tone = wave(radioP2) * 0.010f;
            }
        } else if (m.radioBand == RB_IDA) {
            // Faint mournful detuned carrier + Ida motif notes (2, 4, 3 in D minor pentatonic)
            radioP1 += turn(220.0f);
            radioP2 += turn(221.3f);
            tone = (wave(radioP1) + wave(radioP2)) * 0.018f;
            const double c2 = fmod(radioT, 5.2);
            const int slot = (int)(c2 / 0.9);
            const double local = c2 - slot * 0.9;
            if (slot < 3 && local < 0.65) {
                const float hz = pitch(10 + IDA_MOTIF[slot] - 1, true);
                radioP3 += turn(hz);
                tone += wave(radioP3) * 0.048f * std::min(1.0f, (float)local * 30.0f) * fade((float)local * 2.4f);
            }
        } else if (m.radioBand == RB_KIKO) {
            // Playful squawk bursts arguing with the static
            const double c2 = fmod(radioT, 2.8);
            const bool chirp1 = c2 >= 0.25 && c2 < 0.42;
            const bool chirp2 = c2 >= 0.56 && c2 < 0.72;
            const bool hissArgue = c2 >= 0.95 && c2 < 1.35;
            if (chirp1 || chirp2) {
                const double local = chirp1 ? c2 - 0.25 : c2 - 0.56;
                const float sweep = chirp1 ? (1450.0f - (float)local * 2800.0f) : (980.0f + (float)local * 3200.0f);
                radioP1 += turn(std::max(300.0f, sweep));
                tone = wave(radioP1) * 0.046f * (0.65f + 0.35f * wave((uint32_t)(int64_t)(local * 65.0 * 4294967296.0)));
            } else if (hissArgue) {
                out += hiss * 0.045f;
            }
        }
        if (radioBurst > 0.01f) {
            radioP2 += turn(480.0f + 1600.0f * radioBurst);
            tone += wave(radioP2) * 0.025f * radioBurst;
        }
        return (out + tone) * radioEnv;
    }

    void fire(int what, float loud, float pan, float rear = 0, float occ = 0)
    {
        Shot &s = shot[nextShot++ % 14];
        s = Shot(), s.what = what, s.age = 0, s.loud = loud, s.pan = pan, s.rear = rear;
        occParams(occ, rear, s.lpAlpha, s.occGain);
        s.air.set(std::max(100.0f, BURST[what].hiss), BURST[what].width);
    }

    // Scatter-add a spatial mono source with ILD + micro-ITD delay (~0.67 ms max at 48 kHz).
    void putItd(float v, float pan, float send, float &wet)
    {
        const float p = std::max(-0.95f, std::min(0.95f, pan));
        const float gl = v * (1.0f - std::max(0.0f, p));
        const float gr = v * (1.0f + std::min(0.0f, p));
        const float maxD = (float)(ITD_N - 2);
        const float dL = p > 0.0f ? p * maxD : 0.0f;
        const float dR = p < 0.0f ? -p * maxD : 0.0f;
        const int iL = (int)dL, iR = (int)dR;
        const float fL = dL - iL, fR = dR - iR;
        itdL[(itdAt + iL) & (ITD_N - 1)] += gl * (1.0f - fL);
        itdL[(itdAt + iL + 1) & (ITD_N - 1)] += gl * fL;
        itdR[(itdAt + iR) & (ITD_N - 1)] += gr * (1.0f - fR);
        itdR[(itdAt + iR + 1) & (ITD_N - 1)] += gr * fR;
        wet += v * send;
    }

    void fill(int16_t *out, int count)            // left, right, left, right
    {
        // Never waits for the game: while it holds the lock, what was heard last goes on for these samples.
        if (!__atomic_test_and_set(&lock_, __ATOMIC_ACQUIRE)) {
            m = now;
            mouths_ = {speaker.now, singer.now, letterAt};
            __atomic_clear(&lock_, __ATOMIC_RELEASE);
        }
        for (int i = 0; i < count; i++, t += 1 / RATE) {
            if (tick++ % TICK == 0) slowThings();
            const float n = noise(), n2 = noise();
            float l = 0, r = 0, wet = 0;
            const auto put = [&](float v, float pan, float send) { l += v * (1 - std::max(0.0f, pan)), r += v * (1 + std::min(0.0f, pan)), wet += v * send; };
            // The island: surf, wind, rain, crickets.
            low1 += (n - low1) * 0.045f, low2 += (low1 - low2) * 0.045f, low6 += (n2 - low6) * 0.045f, low7 += (low6 - low7) * 0.045f;
            low3 += (n - low3) * 0.012f, low4 += (low3 - low4) * 0.012f, low5 += (n2 - low5) * 0.25f;
            l += sea_ * low2 * swell * 0.95f, r += sea_ * low7 * (1.45f - swell * 0.6f) * 0.95f;
            const float air = low4 * gust * 2.4f + howl(n) * 0.35f * wind_ * wind_;
            l += wind_ * air, r += wind_ * air * (1.3f - 0.5f * gust);
            if (rain_ > 0.01f) l += rain_ * (n - low5) * 0.030f + rain_ * low1 * 0.22f, r += rain_ * (n2 - low5) * 0.030f + rain_ * low6 * 0.22f;
            cricket += turn(4300);
            purr += (chirp - purr) * 0.01f;
            r += night_ * purr * wave(cricket) * 0.011f, l += night_ * purr * wave(cricket) * 0.004f;
            // Two low notes that do not quite agree, and one that should not be there.
            if (dread_ > 0.002f) {
                static const float LOW[4] = {41, 43.7f, 87.1f, 311};
                static const float MUCH[4] = {0.11f, 0.11f, 0.045f, 0.006f};
                const float bend = 1.0f + m.stareFrac * m.stareFrac * 0.14f;
                for (int k = 0; k < 4; k++) drone[k] += turn(LOW[k] * bend), put(dread_ * wave(drone[k]) * MUCH[k], k % 2 ? 0.4f : -0.4f, 0);
            }
            if (beat_ > 0.02f) {                                             // your heart
                heart += (0.9f + beat_ * 1.7f) / RATE;
                if (heart >= 1) heart -= 1;
                const float a = heart / 0.12f, b = (heart - 0.2f) / 0.12f;
                drone[4] += turn(52), drone[5] += turn(46);
                if (a < 1) put(beat_ * wave((uint32_t)(a * 2147483647.0f)) * wave(drone[4]) * 0.5f, 0, 0);
                if (b > 0 && b < 1) put(beat_ * wave((uint32_t)(b * 2147483647.0f)) * wave(drone[5]) * 0.35f, 0, 0);
            }
            put(speaker(n) * 0.42f, m.voice == V_YOU ? -0.25f : 0.05f, 0.16f);
            put(second(n2) * 0.3f, -0.5f, 0.5f);
            {
                float hs = (singer(n) + under(n2) * 0.7f) * 0.40f;
                if (humAlpha_ < 0.999f) {
                    humLp += (hs - humLp) * humAlpha_;
                    hs = humLp * humGain_;
                } else humLp = hs;
                putItd(hs, humPan_, 0.55f, wet);
            }
            if (m.thingWalks && beat_ > 0.04f) {
                breathLfo += turn(0.35f);
                const float puff = std::max(0.0f, wave(breathLfo));
                const float bsRaw = (n - low5) * 0.08f * puff * beat_;
                breathLp += (bsRaw - breathLp) * std::min(0.28f, thingAlpha_);
                putItd(breathLp * thingGain_, thingPan_, 0.45f, wet);
            }
            if (whistle > 0.001f) {
                whistlePhase += turn(whistleHz * (1 + 0.012f * wave(slow[5] / 3)));
                float ws = whistle * (wave(whistlePhase) + 0.08f * n) * 0.055f;
                if (whistleAlpha_ < 0.999f) {
                    whistleLp += (ws - whistleLp) * whistleAlpha_;
                    ws = whistleLp * whistleGain_;
                } else whistleLp = ws;
                putItd(ws, whistlePan_, 0.5f, wet);
            }
            if (gossip_ > 0.002f) {
                gossipLfo += turn(4.1f);
                const float cad = 0.45f + 0.55f * std::max(0.0f, wave(gossipLfo));
                gossipVoiceLp += (n2 - gossipVoiceLp) * 0.09f;
                float gv = gossipVoiceLp * gossip_ * cad * 0.16f;
                if (gossipAlpha_ < 0.999f) {
                    gossipLp += (gv - gossipLp) * gossipAlpha_;
                    gv = gossipLp * gossipGain_;
                } else gossipLp = gv;
                putItd(gv, gossipPan_, 0.28f, wet);
            }
            if (dirBuzz_ > 0.003f) {
                dirBuzzP1 += turn(100.0f), dirBuzzP2 += turn(200.0f);
                const float sputter = ((dice & 0x3FFu) < 42u) ? 0.25f : 1.0f;
                const float crack = ((dice & 0x1FFu) == 0u) ? n * 0.14f : 0.0f;
                float bv = (wave(dirBuzzP1) * 0.65f + wave(dirBuzzP2) * 0.35f + crack) * dirBuzz_ * sputter * 0.045f;
                if (lampAlpha_ < 0.999f) {
                    dirBuzzLp += (bv - dirBuzzLp) * lampAlpha_;
                    bv = dirBuzzLp * lampGain_;
                } else dirBuzzLp = bv;
                putItd(bv, lampPan_, 0.22f, wet);
            }
            if (dirRuffle_ > 0.003f) {
                dirRuffleLfo += turn(9.0f);
                const float flutter = 0.35f + 0.65f * std::max(0.0f, wave(dirRuffleLfo));
                float rv = (n2 - low5) * flutter * dirRuffle_ * 0.036f;
                if (whistleAlpha_ < 0.999f) {
                    dirRuffleLp += (rv - dirRuffleLp) * whistleAlpha_;
                    rv = dirRuffleLp * whistleGain_;
                } else dirRuffleLp = rv;
                putItd(rv, whistlePan_, 0.28f, wet);
            }
            for (Ring &g : ring) {
                if (g.loud <= 0) continue;
                g.age += 1 / RATE;
                if (g.age < 0) continue;
                if (g.age > g.last) { g.loud = 0; continue; }
                float v = 0, send = g.kind == BASS ? 0.05f : 0.4f;
                if (g.kind == WHISTLE || g.kind == DUET) {
                    g.p2 += turn(g.kind == DUET ? 6.2f : 5.5f);
                    const float glide = g.kind == DUET ? (1.0f - 0.07f * fade(g.age * 35.0f)) : 1.0f;
                    g.p1 += turn(g.hz * glide * (1.0f + 0.008f * wave(g.p2)));
                    const float breath = g.kind == DUET ? 0.055f : 0.045f;
                    v = (wave(g.p1) + breath * n) * fade(g.age * 2.2f);
                    send = 0.35f;
                } else {
                    g.p1 += turn(g.hz), g.p2 += turn(g.hz * (g.kind == PAD ? 1.004f : g.kind == BELL ? 2.76f : 3.01f));
                    if (g.kind == PAD) v = wave(g.p1) + wave(g.p2) + 0.25f * wave(g.p1 * 2) + 0.12f * wave(g.p2 * 3);
                    else if (g.kind == BASS) v = (wave(g.p1) + 0.18f * wave(g.p1 * 2)) * fade(g.age * 1.3f);
                    else if (g.kind == BELL) {
                        const float decay = g.hz < 150.0f ? 0.45f : 1.1f;
                        v = (wave(g.p1) + 0.5f * wave(g.p2)) * fade(g.age * decay);
                        if (g.hz < 150.0f) send = 0.85f;
                    } else v = wave(g.p1) * fade(g.age * 2.4f) + 0.35f * wave(g.p2) * fade(g.age * 11) + 0.12f * wave(g.p1 * 2) * fade(g.age * 4);
                }
                const float in = std::min(1.0f, g.age * (g.kind == PAD ? 1.1f : (g.kind == WHISTLE || g.kind == DUET) ? 75.0f : 260)),
                            off = std::min(1.0f, (g.last - g.age) * (g.kind == PAD ? 0.8f : (g.kind == WHISTLE || g.kind == DUET) ? 6.0f : 4));
                float outv = v * g.loud * in * off * ((g.kind == WHISTLE || g.kind == DUET) ? 1.0f : duck);
                if (g.lpAlpha < 0.999f) {
                    g.lp += (outv - g.lp) * g.lpAlpha;
                    outv = g.lp * g.occGain;
                }
                putItd(outv, g.pan, send, wet);
            }
            for (Shot &s : shot) {
                if (s.loud <= 0) continue;
                const Burst &b = BURST[s.what];
                const float a = fade(s.age * b.fade);
                if (a < 0.002f) { s.loud = 0; continue; }
                s.age += 1 / RATE;
                float v = s.air(n) * b.loud * 2.2f * std::min(1.0f, s.age * 700);
                if (b.sing > 0) {
                    s.phase += turn(std::max(40.0f, b.tone + b.sweep * s.age));
                    v += wave(s.phase) * b.sing * (s.what == N_SQUAWK ? 0.6f + 0.4f * wave((uint32_t)(int64_t)(s.age * 70 * 4294967296.0)) : 1);
                }
                float outv = v * a * s.loud * 0.6f;
                if (s.lpAlpha < 0.999f) {
                    s.lp += (outv - s.lp) * s.lpAlpha;
                    outv = s.lp * s.occGain;
                }
                putItd(outv, s.pan, s.what == N_LATCH || s.what == N_ANVIL ? 0.8f : 0.12f, wet);
            }
            if (m.radioOn || radioEnv > 0.0005f) {
                float rv = radioSample(n);
                if (radioAlpha_ < 0.999f) {
                    radioOccLp += (rv - radioOccLp) * radioAlpha_;
                    rv = radioOccLp * radioGain_;
                } else radioOccLp = rv;
                putItd(rv, radioPan_, 0.18f, wet);
            }
            // Flush current sample of the 32-sample binaural ITD delay line into stereo bus.
            l += itdL[itdAt];
            r += itdR[itdAt];
            itdL[itdAt] = 0.0f;
            itdR[itdAt] = 0.0f;
            itdAt = (itdAt + 1) & (ITD_N - 1);
            score.render(m.score, l, r, wet);
            if (m.lowOn) {
                const float lv = low.next(t, n, dice);
                l += lv, r += lv;
                if (!m.score.hush) wet += lv * 0.28f;
            }
            hall(wet * 0.3f, m.revKeep, m.revDamp, m.revEarly, m.revLate, m.revWet, l, r);
            if (scream_ > 0.001f) {
                const float s = scream_ * (n * 0.22f + sinf((float)(t * 6.28318 * 733 + 5 * sin(t * 6.28318 * 31))) * 0.26f + sinf((float)(t * 6.28318 * 1187 + 9 * sin(t * 6.28318 * 23))) * 0.22f + sinf((float)fmod(t * 6.28318 * 49, 6.28318)) * 0.34f);
                l += s, r += s;
            }
            open_ += ((m.mic ? WHILE_YOU_SPEAK : 1) - open_) * 0.003f;      // 7 ms
            *out++ = soft(l * open_), *out++ = soft(r * open_);
        }
    }
    static constexpr float WHILE_YOU_SPEAK = 0.3f;                          // the music goes on, below your voice
    float open_ = 1;
    static float fade(float x)                    // about exp(-x), cheap
    {
        if (x > 9) return 0;
        const float y = 1 + x * (0.125f + x * (0.0078125f + x * 0.00032552f)), y2 = y * y, y4 = y2 * y2;
        return 1 / (y4 * y4);
    }
    static int16_t soft(float v)                  // loud things lean against the top instead of breaking on it
    {
        v = std::max(-3.0f, std::min(3.0f, v * 1.35f));
        return (int16_t)(v * (27 + v * v) / (27 + 9 * v * v) * 31000);
    }
};

}  // namespace isle
