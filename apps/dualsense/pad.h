// The PS5's controller and sound calls that our programs use, with a hard ceiling on everything that moves, shines or sounds.
// C11 and C++. dualsense.h has named effects on top of it. Where each fact comes from, and which are guesses: guides/controller.md.
//
// NEVER add a call that takes the controller from the system: no virtual device (it locked the real controller out on
// 26 December 2026), no disconnect, no port switch, no bond, no forced intercept, no process privilege. scripts/check_elf.py
// refuses the names of such pad, Bluetooth, Mbus and HID calls; it cannot see a change of privilege.
#pragma once
#include <assert.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The ceilings. Raise one only after a run on the PS5 with somebody holding the controller, and write down which run.
enum PadMost {
    MOST_TRIGGER = 8,       // of 8, strength and amplitude of a trigger effect. Controller Lab, 26 December 2026: at 5 the door, oar and winch felt the same
    MOST_TRIGGER_HZ = 60,   // of 255
    MOST_MOTOR = 96,        // of 255, classic rumble
    MOST_HAPTIC = 26000,    // of 32767, the voice coils. Controller Lab, 26 December 2026: at 8192 nothing was felt, at 26000 all but the rain
    MOST_SPEAKER = 3277,    // of 32767, -20 dB, the controller's speaker
    MOST_LIGHT = 160,       // of 255
};

enum PadButton {
    PAD_CREATE = 1, PAD_L3 = 2, PAD_R3 = 4, PAD_OPTIONS = 8, PAD_UP = 0x10, PAD_RIGHT = 0x20, PAD_DOWN = 0x40, PAD_LEFT = 0x80,
    PAD_L2 = 0x100, PAD_R2 = 0x200, PAD_L1 = 0x400, PAD_R1 = 0x800, PAD_TRIANGLE = 0x1000, PAD_CIRCLE = 0x2000,
    PAD_CROSS = 0x4000, PAD_SQUARE = 0x8000, PAD_TOUCHPAD = 0x100000,
};
#define PAD_INTERCEPTED 0x80000000u  // the system has the controller, for example while its menu is open
#define PAD_ALREADY_OPEN ((int32_t)0x80920004)
#define PAD_NO_CALL (-1)             // the PS5's library does not have this call

struct PadTouch { uint16_t x, y; uint8_t id, unused[3]; };
struct PadState {
    uint32_t buttons;
    uint8_t left[2], right[2], l2, r2, unused[2];
    float turn[4];
    float motion[2][3];  // acceleration and turning speed; the public headers disagree on which comes first
    uint8_t touches, unused2[7];
    struct PadTouch touch[2];
    uint8_t connected, unused3[3];
    uint64_t time;       // microseconds
    uint8_t more[32];
};
static_assert(sizeof(struct PadState) == 120 && offsetof(struct PadState, touch) == 60 && offsetof(struct PadState, time) == 80, "PadState");
// The PS5 writes into this, so that a longer state than we know cannot overwrite anything.
union PadRoom { struct PadState state; uint8_t bytes[512]; };

enum PadTriggerMode { TRIGGER_OFF, TRIGGER_FEEDBACK, TRIGGER_WEAPON, TRIGGER_VIBRATION, TRIGGER_POINTS, TRIGGER_SLOPE, TRIGGER_VIBRATION_POINTS };
// number[]: FEEDBACK position, strength. WEAPON start, end, strength. VIBRATION position, amplitude, Hz. POINTS 10 strengths.
// SLOPE start, end, first strength, last strength. VIBRATION_POINTS Hz, 10 amplitudes.
struct PadTrigger { uint32_t mode; uint8_t unused[4], number[48]; };
struct PadTriggers { uint8_t mask, unused[7]; struct PadTrigger side[2]; };  // mask 1: L2, 2: R2
static_assert(sizeof(struct PadTriggers) == 120, "PadTriggers");
struct PadMotors { uint8_t large, small; };
struct PadColor { uint8_t r, g, b, a; };

enum { SOUND_RATE = 48000, SOUND_GRAIN = 256, SOUND_SPEAKER = 4, SOUND_HAPTIC = 10, SOUND_MONO = 0, SOUND_STEREO = 1 };
enum { VIBRATE_WIDEBAND = 1, VIBRATE_MOTORS = 2 };
enum { MIC_RATE = 16000, MIC_GRAIN = 256, MIC_VOICE_CHAT = 0, MIC_GENERAL = 1, MIC_MONO = 0 };

struct PadSystem {
    int32_t (*user_init)(const void *);
    int32_t (*user_foreground)(int32_t *user);
    int32_t (*pad_init)(void);
    int32_t (*pad_open)(int32_t user, int32_t type, int32_t index, const void *);
    int32_t (*pad_handle)(int32_t user, int32_t type, int32_t index);
    int32_t (*pad_close)(int32_t pad);
    int32_t (*pad_read)(int32_t pad, void *state);
    int32_t (*pad_info)(int32_t pad, void *info);
    int32_t (*pad_motion)(int32_t pad, bool on);
    int32_t (*pad_light)(int32_t pad, const struct PadColor *);
    int32_t (*pad_light_reset)(int32_t pad);
    int32_t (*pad_motors)(int32_t pad, const struct PadMotors *);
    int32_t (*pad_vibration_mode)(int32_t pad, int32_t mode);
    int32_t (*pad_triggers)(int32_t pad, const struct PadTriggers *);
    int32_t (*pad_trigger_state)(int32_t pad, void *state);
    int32_t (*out_init)(void);
    int32_t (*out_open)(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
    int32_t (*out_play)(int32_t port, const void *samples);
    int32_t (*out_close)(int32_t port);
    int32_t (*mic_init)(void);
    int32_t (*mic_open)(int32_t user, uint32_t type, uint32_t index, uint32_t grain, uint32_t rate, uint32_t format);
    int32_t (*mic_read)(int32_t port, void *samples);
    int32_t (*mic_silent)(int32_t port);
    int32_t (*mic_close)(int32_t port);
};

// Finds the calls. One that is missing stays NULL and is reported, never called. Returns how many are missing.
static inline int pad_load(struct PadSystem *system, void (*tell)(const char *name, int found))
{
    static const struct { const char *library, *name; size_t at; } calls[] = {
        {"libSceUserService.sprx", "sceUserServiceInitialize", offsetof(struct PadSystem, user_init)},
        {"libSceUserService.sprx", "sceUserServiceGetForegroundUser", offsetof(struct PadSystem, user_foreground)},
        {"libScePad.sprx", "scePadInit", offsetof(struct PadSystem, pad_init)},
        {"libScePad.sprx", "scePadOpen", offsetof(struct PadSystem, pad_open)},
        {"libScePad.sprx", "scePadGetHandle", offsetof(struct PadSystem, pad_handle)},
        {"libScePad.sprx", "scePadClose", offsetof(struct PadSystem, pad_close)},
        {"libScePad.sprx", "scePadReadState", offsetof(struct PadSystem, pad_read)},
        {"libScePad.sprx", "scePadGetControllerInformation", offsetof(struct PadSystem, pad_info)},
        {"libScePad.sprx", "scePadSetMotionSensorState", offsetof(struct PadSystem, pad_motion)},
        {"libScePad.sprx", "scePadSetLightBar", offsetof(struct PadSystem, pad_light)},
        {"libScePad.sprx", "scePadResetLightBar", offsetof(struct PadSystem, pad_light_reset)},
        {"libScePad.sprx", "scePadSetVibration", offsetof(struct PadSystem, pad_motors)},
        {"libScePad.sprx", "scePadSetVibrationMode", offsetof(struct PadSystem, pad_vibration_mode)},
        {"libScePad.sprx", "scePadSetTriggerEffect", offsetof(struct PadSystem, pad_triggers)},
        {"libScePad.sprx", "scePadGetTriggerEffectState", offsetof(struct PadSystem, pad_trigger_state)},
        {"libSceAudioOut.sprx", "sceAudioOutInit", offsetof(struct PadSystem, out_init)},
        {"libSceAudioOut.sprx", "sceAudioOutOpen", offsetof(struct PadSystem, out_open)},
        {"libSceAudioOut.sprx", "sceAudioOutOutput", offsetof(struct PadSystem, out_play)},
        {"libSceAudioOut.sprx", "sceAudioOutClose", offsetof(struct PadSystem, out_close)},
        {"libSceAudioIn.sprx", "sceAudioInInit", offsetof(struct PadSystem, mic_init)},
        {"libSceAudioIn.sprx", "sceAudioInOpen", offsetof(struct PadSystem, mic_open)},
        {"libSceAudioIn.sprx", "sceAudioInInput", offsetof(struct PadSystem, mic_read)},
        {"libSceAudioIn.sprx", "sceAudioInGetSilentState", offsetof(struct PadSystem, mic_silent)},
        {"libSceAudioIn.sprx", "sceAudioInClose", offsetof(struct PadSystem, mic_close)},
    };
    static_assert(sizeof calls / sizeof calls[0] * sizeof(void *) == sizeof(struct PadSystem), "one line for each call");
    const char *open = "";
    void *library = NULL;
    int missing = 0;
    for (size_t i = 0; i < sizeof calls / sizeof calls[0]; i++) {
        if (strcmp(open, calls[i].library)) library = dlopen(open = calls[i].library, RTLD_LAZY);
        void *const found = library ? dlsym(library, calls[i].name) : NULL;
        memcpy((char *)system + calls[i].at, &found, sizeof found);
        if (tell) tell(calls[i].name, found != NULL);
        missing += !found;
    }
    return missing;
}

static inline uint8_t pad_between(int value, int least, int most)
{
    return (uint8_t)(value < least ? least : value > most ? most : value);
}

// Brings an effect inside the published ranges and under our ceilings. An unknown mode becomes OFF.
static inline void pad_limit_trigger(struct PadTrigger *t)
{
    struct PadTrigger out;
    memset(&out, 0, sizeof out);
    out.mode = t->mode;
    const uint8_t *n = t->number;
    uint8_t *o = out.number;
    switch (t->mode) {
    case TRIGGER_FEEDBACK:
        o[0] = pad_between(n[0], 0, 9); o[1] = pad_between(n[1], 0, MOST_TRIGGER);
        break;
    case TRIGGER_WEAPON:
        o[0] = pad_between(n[0], 2, 7); o[1] = pad_between(n[1], o[0] + 1, 8); o[2] = pad_between(n[2], 0, MOST_TRIGGER);
        break;
    case TRIGGER_VIBRATION:
        o[0] = pad_between(n[0], 0, 9); o[1] = pad_between(n[1], 0, MOST_TRIGGER); o[2] = pad_between(n[2], 0, MOST_TRIGGER_HZ);
        break;
    case TRIGGER_POINTS:
        for (int i = 0; i < 10; i++) o[i] = pad_between(n[i], 0, MOST_TRIGGER);
        break;
    case TRIGGER_SLOPE:
        o[0] = pad_between(n[0], 0, 8); o[1] = pad_between(n[1], o[0] + 1, 9);
        o[2] = pad_between(n[2], 1, MOST_TRIGGER); o[3] = pad_between(n[3], 1, MOST_TRIGGER);
        break;
    case TRIGGER_VIBRATION_POINTS:
        o[0] = pad_between(n[0], 0, MOST_TRIGGER_HZ);
        for (int i = 1; i < 11; i++) o[i] = pad_between(n[i], 0, MOST_TRIGGER);
        break;
    default: out.mode = TRIGGER_OFF;
    }
    *t = out;
}

// The only ways to the controller's outputs. Each goes through the ceilings above.
static inline int32_t pad_send_triggers(const struct PadSystem *system, int32_t pad, struct PadTriggers t)
{
    for (int side = 0; side < 2; side++) pad_limit_trigger(&t.side[side]);
    return system->pad_triggers ? system->pad_triggers(pad, &t) : PAD_NO_CALL;
}

static inline int32_t pad_send_motors(const struct PadSystem *system, int32_t pad, int large, int small)
{
    const struct PadMotors motors = {pad_between(large, 0, MOST_MOTOR), pad_between(small, 0, MOST_MOTOR)};
    return system->pad_motors ? system->pad_motors(pad, &motors) : PAD_NO_CALL;
}

static inline int32_t pad_send_light(const struct PadSystem *system, int32_t pad, int r, int g, int b)
{
    const struct PadColor color = {pad_between(r, 0, MOST_LIGHT), pad_between(g, 0, MOST_LIGHT), pad_between(b, 0, MOST_LIGHT), 0};
    return system->pad_light ? system->pad_light(pad, &color) : PAD_NO_CALL;
}

// Plays one grain; waits until the port takes it. The port may still read the grain after this returns: use two buffers in turn. type is SOUND_SPEAKER (mono) or SOUND_HAPTIC (left and right).
static inline int32_t pad_send_sound(const struct PadSystem *system, int32_t port, int type, int16_t *samples)
{
    const int most = type == SOUND_HAPTIC ? MOST_HAPTIC : MOST_SPEAKER, count = type == SOUND_HAPTIC ? 2 * SOUND_GRAIN : SOUND_GRAIN;
    for (int i = 0; i < count; i++) samples[i] = (int16_t)(samples[i] > most ? most : samples[i] < -most ? -most : samples[i]);
    return system->out_play ? system->out_play(port, samples) : PAD_NO_CALL;
}

// Lets the last grain finish, then closes.
static inline int32_t pad_close_sound(const struct PadSystem *system, int32_t port)
{
    if (system->out_play) (void)system->out_play(port, NULL);
    return system->out_close ? system->out_close(port) : PAD_NO_CALL;
}

// Everything off and back to the system: triggers, rumble, light bar. Returns how many calls were refused.
static inline int pad_quiet(const struct PadSystem *system, int32_t pad)
{
    struct PadTriggers off;
    memset(&off, 0, sizeof off);
    off.mask = 3;
    int refused = pad_send_triggers(system, pad, off) < 0;
    refused += pad_send_motors(system, pad, 0, 0) < 0;
    refused += !system->pad_vibration_mode || system->pad_vibration_mode(pad, VIBRATE_MOTORS) < 0;
    refused += !system->pad_light_reset || system->pad_light_reset(pad) < 0;
    return refused;
}
