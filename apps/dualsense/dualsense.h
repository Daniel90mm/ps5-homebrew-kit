// What a game does with the DualSense: named effects for the triggers, the light bar and the voice coils. C11 and C++, no heap.
// The game keeps reading its own controller and hands its handle over; this file never opens, closes or claims one.
//
//   static struct PadSystem calls;  static struct DualSense feel;       // static: a thread uses them
//   pad_load(&calls, NULL);
//   ds_open(&feel, &calls, user, pad);
//   ds_settings(&feel, 80, 100, 50, 0);                                 // the player's menu, percent, and mute
//   each frame:  ds_frame(&feel, state.buttons, state.connected);       // without it everything goes quiet after 0.5 s
//   ds_level(&feel, DS_RAIN, 0.4f);  ds_play(&feel, DS_STEP, 0.7f, -1); // a step on the left
//   ds_trigger(&feel, DS_RIGHT, DS_DOOR, 1);  ds_light(&feel, DS_LIGHT_LAMP, 0.8f);
//   ds_close(&feel);                                                    // everything off, light bar back to the system
//
// One thread owns the controller's outputs, so no call here waits. Without the voice coils' port it uses classic rumble.
#pragma once
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "pad.h"

enum DsLevel { DS_RAIN, DS_HEARTBEAT, DS_LEVELS };           // go on until set to 0; the heart beats faster with the level
enum DsEffect { DS_STEP, DS_CLICK, DS_CREAK, DS_THUD, DS_EFFECTS };  // once
enum DsSide { DS_LEFT, DS_RIGHT };
enum DsTrigger { DS_FREE, DS_DOOR, DS_OAR, DS_WINCH, DS_BOW, DS_TREMBLE, DS_TRIGGERS };
enum DsLight { DS_LIGHT_SYSTEM, DS_LIGHT_LAMP, DS_LIGHT_NIGHT, DS_LIGHT_STORM, DS_LIGHT_DANGER, DS_LIGHT_JOY, DS_LIGHT_FEAR, DS_LIGHT_WONDER, DS_LIGHT_LISTEN, DS_LIGHTS };
static const float DS_RATE = (float)SOUND_RATE;
enum { DS_VOICES = 24, DS_QUIET_BLOCKS = 94, DS_MOST_FAILURES = 40 };  // 94 blocks are 0.5 s

// A voice is one struck tone that dies away, partly tone and partly noise. Every effect is made of them.
struct DsVoice { float phase, step, level, fade, side[2], noise; int wait, low; };

struct DualSense {
    const struct PadSystem *system;
    int32_t user, pad, port;
    pthread_t thread;
    int running;
    // Written by the game, read by the thread, each in one piece.
    uint32_t want_settings, want_level[DS_LEVELS], want_play[DS_EFFECTS], want_trigger[2], want_light, frame, stop;
    // Written by the thread: refused calls, blocks played, and whether it has ended.
    uint32_t refused, blocks, ended;
    // The thread's own.
    struct DsVoice voice[DS_VOICES];
    struct PadTriggers triggers;
    struct PadColor light;
    float gain, hiss, motor[2];
    uint32_t random, seen_frame, still, heart_wait, failures, light_is_ours;
    int sent[2], was_connected;
    int16_t samples[2][2 * SOUND_GRAIN];  // in turn: the port may still read the last one
};

static inline float ds_unit(float x) { return x > 0 ? x < 1 ? x : 1 : 0; }  // NaN becomes 0
static inline uint32_t ds_byte(float x) { return (uint32_t)(ds_unit(x) * 255 + 0.5f); }
static inline float ds_random(struct DualSense *d)  // 0 to 1
{
    d->random ^= d->random << 13; d->random ^= d->random >> 17; d->random ^= d->random << 5;
    return (float)(d->random >> 8) / 16777216.0f;
}

// The sine of a phase from 0 to 1, right to 0.1 %. No mathematics library needed.
static inline float ds_sine(float phase)
{
    const float x = 2 * phase - 1, y = -4 * x * (1 - (x < 0 ? -x : x));
    return y * (0.775f + 0.225f * (y < 0 ? -y : y));
}

static inline void ds_strike(struct DualSense *d, float hz, float ms, float level, float noise, float wait_ms, float left, float right)
{
    struct DsVoice *to = &d->voice[0];
    for (int i = 0; i < DS_VOICES; i++) if (d->voice[i].level < to->level) to = &d->voice[i];
    if (to->level > level) return;  // the quietest one gives way, but never to a quieter one
    to->phase = 0;
    to->step = hz / DS_RATE;
    to->level = level;
    to->fade = 1 - 1000 / (ms * DS_RATE);
    to->side[0] = left; to->side[1] = right;
    to->noise = noise;
    to->wait = (int)(wait_ms * DS_RATE / 1000);
    to->low = hz < 100;
}

// pan: -1 left, 0 both, 1 right.
static inline void ds_start(struct DualSense *d, int effect, float loud, float pan)
{
    const float left = pan > 0 ? 1 - 0.8f * pan : 1, right = pan < 0 ? 1 + 0.8f * pan : 1;
    switch (effect) {
    case DS_STEP:
        ds_strike(d, 65, 28, loud, 0.1f, 0, left, right);
        ds_strike(d, 190, 6, 0.4f * loud, 0.7f, 9, left, right);
        break;
    case DS_CLICK: ds_strike(d, 210, 5, loud, 0, 0, left, right); break;
    case DS_CREAK:
        for (int i = 0; i < 9; i++)
            ds_strike(d, 105 + 5 * (float)i, 12, loud * (0.3f + 0.5f * ds_random(d)), 0.3f, (float)i * 45 + 25 * ds_random(d), left, right);
        break;
    case DS_THUD: ds_strike(d, 42, 90, 1.5f * loud, 0.05f, 0, left, right); break;
    }
}

// One grain, left and right in turn, never above MOST_HAPTIC. Also sets motor[] for the classic rumble. hush fades it all out.
static inline void ds_render(struct DualSense *d, int16_t *out, int hush)
{
    const uint32_t settings = __atomic_load_n(&d->want_settings, __ATOMIC_RELAXED);
    const float goal = hush || settings >> 24 ? 0 : (float)(settings & 255) / 100;
    const float rain = (float)__atomic_load_n(&d->want_level[DS_RAIN], __ATOMIC_RELAXED) / 255;
    const float heart = (float)__atomic_load_n(&d->want_level[DS_HEARTBEAT], __ATOMIC_RELAXED) / 255;
    float drops = rain > 0 ? (15 + 105 * rain) * (float)SOUND_GRAIN / DS_RATE : 0, envelope[2] = {0, 0};

    for (int i = 0; i < DS_EFFECTS; i++) {
        const uint32_t play = __atomic_exchange_n(&d->want_play[i], 0, __ATOMIC_RELAXED);
        if (play) ds_start(d, i, (float)(play >> 8 & 255) / 255, (float)(play & 255) / 100 - 1);
    }
    for (; drops > 0 && ds_random(d) < drops; drops -= 1) {
        const float side = ds_random(d), loud = rain * (0.5f + 0.9f * ds_random(d) * ds_random(d));
        ds_strike(d, 100 + 130 * ds_random(d), 14, loud, 0.5f, 5 * ds_random(d), side, 1 - side);
    }
    if (heart <= 0) d->heart_wait = 0;
    else if (d->heart_wait > SOUND_GRAIN) d->heart_wait -= SOUND_GRAIN;
    else {
        d->heart_wait = (uint32_t)(DS_RATE * 60 / (55 + 65 * heart));  // 55 to 120 beats a minute
        const float loud = 0.3f + 0.6f * heart;
        ds_strike(d, 48, 45, loud, 0, 0, 1, 0.8f);
        ds_strike(d, 58, 32, 0.65f * loud, 0, 190, 0.8f, 1);
    }

    for (int i = 0; i < SOUND_GRAIN; i++) {
        float sum[2] = {0, 0};
        d->hiss += 0.25f * (2 * ds_random(d) - 1 - d->hiss);
        d->gain += 0.003f * (goal - d->gain);
        for (int v = 0; v < DS_VOICES; v++) {
            struct DsVoice *const s = &d->voice[v];
            if (s->level <= 0) continue;
            if (s->wait > 0) { s->wait--; continue; }
            const float value = s->level * ((1 - s->noise) * ds_sine(s->phase) + 2 * s->noise * d->hiss);
            sum[0] += value * s->side[0]; sum[1] += value * s->side[1];
            s->phase += s->step; if (s->phase >= 1) s->phase -= 1;
            s->level *= s->fade; if (s->level < 0.001f) s->level = 0;
        }
        for (int side = 0; side < 2; side++) {
            const float x = sum[side];
            out[2 * i + side] = (int16_t)((float)MOST_HAPTIC * d->gain * x / (1 + (x < 0 ? -x : x)));  // bends, never cuts
        }
    }
    for (int v = 0; v < DS_VOICES; v++) if (!d->voice[v].wait) envelope[!d->voice[v].low] += d->voice[v].level;
    for (int m = 0; m < 2; m++) d->motor[m] = d->gain * envelope[m] / (1 + envelope[m]);
}

// amount and percent scale the strength; an effect that rounds to nothing is OFF.
static inline struct PadTrigger ds_make_trigger(int effect, float amount, int percent)
{
    struct PadTrigger t;
    memset(&t, 0, sizeof t);
    const float full = (float)MOST_TRIGGER * ds_unit(amount) * ds_unit((float)percent / 100);
    const uint8_t strong = (uint8_t)(full + 0.5f), weak = (uint8_t)(full * 0.5f + 0.5f);
    if (!strong) return t;
    uint8_t *const n = t.number;
    switch (effect) {
    case DS_DOOR: t.mode = TRIGGER_FEEDBACK; n[0] = 4; n[1] = strong; break;                        // loose, then a wall
    case DS_OAR: t.mode = TRIGGER_SLOPE; n[0] = 0; n[1] = 9; n[2] = 1; n[3] = strong; break;      // light, then heavier all the way
    case DS_WINCH: t.mode = TRIGGER_POINTS; n[2] = n[3] = n[6] = n[7] = strong; break;            // two teeth, free before and after each
    case DS_BOW: t.mode = TRIGGER_WEAPON; n[0] = 4; n[1] = 7; n[2] = strong; break;                 // tight, then it lets go
    case DS_TREMBLE: t.mode = TRIGGER_VIBRATION; n[0] = 1; n[1] = weak ? weak : 1; n[2] = 12; break;  // a shaking hand
    }
    return t;
}

static inline struct PadColor ds_make_light(int light, float amount, int percent)
{
    static const uint8_t colors[DS_LIGHTS][3] = {{0, 0, 0}, {255, 80, 0}, {20, 50, 160}, {90, 110, 140}, {255, 20, 10}, {90, 230, 60}, {140, 20, 220}, {30, 210, 230}, {255, 255, 255}};
    struct PadColor c = {0, 0, 0, 0};
    if (light <= DS_LIGHT_SYSTEM || light >= DS_LIGHTS) return c;
    const float scale = (float)MOST_LIGHT / 255.0f * ds_unit(amount) * ds_unit((float)percent / 100);
    c.r = (uint8_t)(colors[light][0] * scale); c.g = (uint8_t)(colors[light][1] * scale); c.b = (uint8_t)(colors[light][2] * scale);
    return c;
}

static inline void ds_count(struct DualSense *d, int32_t result) { if (result < 0) __atomic_add_fetch(&d->refused, 1, __ATOMIC_RELAXED); }

// Sends the triggers and the light when they changed. A refused call is not repeated until the wish changes.
static inline void ds_apply(struct DualSense *d, int hush)
{
    const uint32_t settings = __atomic_load_n(&d->want_settings, __ATOMIC_RELAXED), light = __atomic_load_n(&d->want_light, __ATOMIC_RELAXED);
    const int mute = settings >> 24 != 0;
    struct PadTriggers next;
    memset(&next, 0, sizeof next);
    next.mask = 3;
    for (int side = 0; side < 2 && !hush && !mute; side++) {
        const uint32_t t = __atomic_load_n(&d->want_trigger[side], __ATOMIC_RELAXED);
        next.side[side] = ds_make_trigger((int)(t >> 8), (float)(t & 255) / 255, (int)(settings >> 8 & 255));
    }
    if (memcmp(&next, &d->triggers, sizeof next)) {
        d->triggers = next;
        ds_count(d, pad_send_triggers(d->system, d->pad, next));
    }
    const int percent = mute ? 0 : (int)(settings >> 16 & 255);
    const struct PadColor color = ds_make_light((int)(light >> 8), (float)(light & 255) / 255, percent);
    const uint32_t ours = light >> 8 != DS_LIGHT_SYSTEM && percent;
    if (ours && (!d->light_is_ours || memcmp(&color, &d->light, sizeof color)))
        ds_count(d, pad_send_light(d->system, d->pad, color.r, color.g, color.b));
    if (!ours && d->light_is_ours) ds_count(d, d->system->pad_light_reset ? d->system->pad_light_reset(d->pad) : PAD_NO_CALL);
    d->light = color;
    d->light_is_ours = ours;
}

static inline void ds_give_up_port(struct DualSense *d)
{
    if (d->port < 0) return;
    ds_count(d, pad_close_sound(d->system, d->port));
    d->port = -1;
    ds_count(d, d->system->pad_vibration_mode ? d->system->pad_vibration_mode(d->pad, VIBRATE_MOTORS) : PAD_NO_CALL);
}

// One grain of the thread's work, 5.3 ms.
static inline void ds_block(struct DualSense *d)
{
    static const struct timespec grain = {0, 5333333};
    int16_t *const samples = d->samples[d->blocks & 1];
    const uint32_t frame = __atomic_load_n(&d->frame, __ATOMIC_RELAXED);
    const int connected = frame >> 1 & 1;
    d->still = frame >> 2 == d->seen_frame >> 2 ? d->still + 1 : 0;
    d->seen_frame = frame;
    const int hush = d->still > DS_QUIET_BLOCKS || (frame & 1) || !connected;
    if (connected && !d->was_connected) { memset(&d->triggers, 0xff, sizeof d->triggers); d->light_is_ours = 0; d->sent[0] = d->sent[1] = 0; }  // a new controller knows nothing
    d->was_connected = connected;
    if (connected) ds_apply(d, hush);
    ds_render(d, samples, hush);
    if (d->port >= 0) {
        const int32_t result = pad_send_sound(d->system, d->port, SOUND_HAPTIC, samples);
        ds_count(d, result);
        d->failures = result < 0 ? d->failures + 1 : 0;
        if (result < 0) nanosleep(&grain, NULL);  // a refused grain does not wait by itself
        if (d->failures >= DS_MOST_FAILURES) ds_give_up_port(d);
    } else {
        const int level[2] = {(int)(d->motor[0] * (float)MOST_MOTOR), (int)(d->motor[1] * (float)MOST_MOTOR)};
        const int a = level[0] - d->sent[0], b = level[1] - d->sent[1];
        const int stopped = !level[0] && !level[1] && (d->sent[0] || d->sent[1]);
        if (connected && d->blocks % 4 == 0 && (stopped || a * a + b * b > 36)) {
            ds_count(d, pad_send_motors(d->system, d->pad, level[0], level[1]));
            d->sent[0] = level[0]; d->sent[1] = level[1];
        }
        nanosleep(&grain, NULL);
    }
    __atomic_add_fetch(&d->blocks, 1, __ATOMIC_RELAXED);
}

static inline void *ds_work(void *whole)
{
    struct DualSense *const d = (struct DualSense *)whole;
    while (!__atomic_load_n(&d->stop, __ATOMIC_RELAXED)) ds_block(d);
    if (d->port >= 0) {
        int16_t *const silence = d->samples[d->blocks & 1];
        memset(silence, 0, sizeof d->samples[0]);
        ds_count(d, pad_send_sound(d->system, d->port, SOUND_HAPTIC, silence));
        ds_give_up_port(d);
    }
    __atomic_add_fetch(&d->refused, (uint32_t)pad_quiet(d->system, d->pad), __ATOMIC_RELAXED);
    __atomic_store_n(&d->ended, 1, __ATOMIC_RELEASE);
    return NULL;
}

// percent 0 to 100, where 0 is off. mute turns all of it off and keeps the numbers.
static inline void ds_settings(struct DualSense *d, int haptics, int triggers, int light, int mute)
{
    __atomic_store_n(&d->want_settings, (uint32_t)pad_between(haptics, 0, 100) | (uint32_t)pad_between(triggers, 0, 100) << 8
        | (uint32_t)pad_between(light, 0, 100) << 16 | (uint32_t)(mute != 0) << 24, __ATOMIC_RELAXED);
}
static inline void ds_level(struct DualSense *d, enum DsLevel which, float level) { __atomic_store_n(&d->want_level[which], ds_byte(level), __ATOMIC_RELAXED); }
static inline void ds_play(struct DualSense *d, enum DsEffect effect, float loud, float pan)
{
    const uint32_t side = (uint32_t)(ds_unit(pan / 2 + 0.5f) * 200 + 0.5f);
    __atomic_store_n(&d->want_play[effect], 1u << 16 | ds_byte(loud) << 8 | side, __ATOMIC_RELAXED);
}
static inline void ds_trigger(struct DualSense *d, enum DsSide side, enum DsTrigger effect, float amount)
{
    __atomic_store_n(&d->want_trigger[side], (uint32_t)effect << 8 | ds_byte(amount), __ATOMIC_RELAXED);
}
static inline void ds_light(struct DualSense *d, enum DsLight light, float amount) { __atomic_store_n(&d->want_light, (uint32_t)light << 8 | ds_byte(amount), __ATOMIC_RELAXED); }
// Once a frame, with what the game just read. The system's menu, a lost controller or a game that hangs make it quiet.
static inline void ds_frame(struct DualSense *d, uint32_t buttons, int connected)
{
    __atomic_store_n(&d->frame, ((d->frame >> 2) + 1) << 2 | (uint32_t)(connected != 0) << 1 | (buttons & PAD_INTERCEPTED ? 1u : 0u), __ATOMIC_RELAXED);
}

// Sets everything to nothing, without a console. ds_open does it too.
static inline void ds_clear(struct DualSense *d, const struct PadSystem *system, int32_t user, int32_t pad)
{
    memset(d, 0, sizeof *d);
    d->system = system; d->user = user; d->pad = pad; d->port = -1;
    d->random = 2463534242u;
    d->triggers.mask = 3;
    ds_settings(d, 50, 50, 50, 0);
}

// Returns 1 with the voice coils, 0 with classic rumble, below 0 when nothing was started.
static inline int ds_open(struct DualSense *d, const struct PadSystem *system, int32_t user, int32_t pad)
{
    ds_clear(d, system, user, pad);
    if (pad < 0) return pad;
    if (system->out_init) (void)system->out_init();  // says so when it was done before; the open decides
    if (system->out_open && system->out_play && system->out_close && system->pad_vibration_mode)
        d->port = system->out_open(user, SOUND_HAPTIC, 0, SOUND_GRAIN, SOUND_RATE, SOUND_STEREO);
    if (d->port >= 0 && system->pad_vibration_mode(pad, VIBRATE_WIDEBAND) < 0) ds_give_up_port(d);
    const int wideband = d->port >= 0;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 256 << 10);
    d->running = !pthread_create(&d->thread, &attributes, ds_work, d);
    pthread_attr_destroy(&attributes);
    if (!d->running) { ds_give_up_port(d); return -1; }
    return wideband;
}

// Returns 0 when everything was put back. Waits 1 s at most: below 0 the thread still hangs in the system, so keep *d.
static inline int ds_close(struct DualSense *d)
{
    static const struct timespec pause = {0, 5000000};
    if (!d->running) return 0;
    __atomic_store_n(&d->stop, 1, __ATOMIC_RELAXED);
    for (int i = 0; i < 200 && !__atomic_load_n(&d->ended, __ATOMIC_ACQUIRE); i++) nanosleep(&pause, NULL);
    if (!__atomic_load_n(&d->ended, __ATOMIC_ACQUIRE)) return -1;
    pthread_join(d->thread, NULL);
    d->running = 0;
    return 0;
}
