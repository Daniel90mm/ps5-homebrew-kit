// Laptop stand-in for the PS5's controller, sound and microphone calls, linked with a program of ours by
// tests/test_dualsense.py. It checks what our program may rely on: every value under its ceiling, ports and controller used in the
// right order, and everything put back at the end. It repeats what guides/controller.md assumes, so it proves nothing about the PS5.
// The environment variable FAULT acts out one fault: nopad, taken, nolibrary, nomic, nosound, refuse, lost, ps, hang, crash, silent,
// hangmic. MICROPHONE names a WAV file (16 kHz, 16 bits, one channel, 44 bytes before the sound): the microphone gives it over and
// over in real time, from the moment fake_microphone_starts is called, or from its opening.
#define _GNU_SOURCE
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "pad.h"

enum { USER = 0x1234, PAD = 7, SPEAKER_PORT = 0x20, HAPTIC_PORT = 0x21, MIC_PORT = 0x30000007, TV_PORT = 0x22, TV_USER = 0xff };
static struct PadTriggers triggers;
static struct PadMotors motors;
static int pad_open, light_changed, mode = VIBRATE_MOTORS, speaker_open, haptic_open, mic_open, tv_open, reads;
static float haptic_level;
int fake_grains, fake_trigger_calls, fake_light_calls, fake_motor_calls, fake_haptic_peak;

static void need(int ok, const char *what) { if (!ok) { fprintf(stderr, "CHECK FAILED: %s\n", what); _exit(99); } }
static int fault(const char *name) { const char *set = getenv("FAULT"); return set && !strcmp(set, name); }
static double seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static float noise(void) { return (float)rand() / (float)RAND_MAX - 0.5f; }

static void need_quiet(void)
{
    need(!triggers.side[0].mode && !triggers.side[1].mode, "a trigger effect is still on");
    need(!motors.large && !motors.small, "rumble is still on");
    need(mode == VIBRATE_MOTORS, "the wideband mode is still on");
    need(!light_changed, "the light bar was not given back");
}

void fake_all_back(void)
{
    need_quiet();
    need(!speaker_open && !haptic_open && !mic_open && !tv_open, "a port is still open");
    fprintf(stderr, "fake: all put back\n");
}

static int32_t user_init(const void *p) { need(!p, "user_init"); return (int32_t)0x80960003; }  // as when done before
static int32_t user_foreground(int32_t *user) { *user = USER; return 0; }
static int32_t pad_init(void) { return 0; }
static int32_t open_pad(int32_t user, int32_t type, int32_t index, const void *p)
{
    need(user == USER && !type && !index && !p, "scePadOpen");
    if (fault("nopad")) return (int32_t)0x80920003;
    if (fault("taken")) return PAD_ALREADY_OPEN;
    pad_open = 1;
    return PAD;
}
static int32_t handle(int32_t user, int32_t type, int32_t index) { need(user == USER && !type && !index, "scePadGetHandle"); return PAD; }
static int32_t close_pad(int32_t pad) { need(pad == PAD && pad_open, "closed a controller that is not ours"); pad_open = 0; return 0; }

static int32_t read_pad(int32_t pad, void *to)
{
    static double begun;
    struct PadState s;
    need(pad == PAD, "scePadReadState");
    if (!begun) begun = seconds();
    const double t = floor((seconds() - begun) * 1000) / 1000;  // a new state every millisecond
    if (fault("silent") && ++reads > 100) return (int32_t)0x80920007;
    memset(&s, 0, sizeof s);
    const float pull = (float)(0.5 - 0.5 * cos(t * 12)), turn = (float)t * 9;
    s.buttons = fault("ps") && t > 0.4 ? PAD_INTERCEPTED : 1u << (int)fmod(t * 10, 16);
    s.left[0] = (uint8_t)(128 + 120 * cosf(turn)); s.left[1] = (uint8_t)(128 + 120 * sinf(turn));
    s.right[0] = s.right[1] = 129;
    s.l2 = s.r2 = (uint8_t)(255 * pull);
    const float shake = haptic_level + (float)(motors.large + motors.small) / 255;
    for (int axis = 0; axis < 3; axis++) { s.motion[0][axis] = (axis == 1) + noise() * (0.004f + shake); s.motion[1][axis] = noise() * 0.002f; }
    s.touches = 1; s.touch[0].x = (uint16_t)(960 + 900 * cosf(turn)); s.touch[0].y = (uint16_t)(540 + 500 * sinf(turn));
    s.connected = !(fault("lost") && t > 0.4);
    s.time = (uint64_t)(t * 1e6) + 1000000;
    memcpy(to, &s, sizeof s);
    return 0;
}

static int32_t info(int32_t pad, void *to)
{
    const struct { float density; uint16_t x, y; uint8_t dead[2], connection, count; int32_t connected, device; uint8_t rest[8]; } i = {44.86f, 1920, 1080, {13, 13}, 0, 1, 1, 0, {0}};
    need(pad == PAD, "info");
    memcpy(to, &i, sizeof i);
    return 0;
}
static int32_t motion(int32_t pad, bool on) { need(pad == PAD && on, "motion"); return 0; }
static int32_t light(int32_t pad, const struct PadColor *c)
{
    need(pad == PAD && c->r <= MOST_LIGHT && c->g <= MOST_LIGHT && c->b <= MOST_LIGHT, "light above the ceiling");
    light_changed = 1; fake_light_calls++;
    return 0;
}
static int32_t light_reset(int32_t pad) { need(pad == PAD, "light reset"); light_changed = 0; return 0; }
static int32_t set_motors(int32_t pad, const struct PadMotors *m)
{
    need(pad == PAD && m->large <= MOST_MOTOR && m->small <= MOST_MOTOR, "rumble above the ceiling");
    need(mode == VIBRATE_MOTORS || (!m->large && !m->small), "rumble in the wideband mode");
    motors = *m; fake_motor_calls++;
    return 0;
}
static int32_t set_mode(int32_t pad, int32_t to) { need(pad == PAD && (to == 1 || to == 2), "vibration mode"); mode = to; return 0; }
static int32_t set_triggers(int32_t pad, const struct PadTriggers *t)
{
    need(pad == PAD && t->mask && t->mask <= 3, "trigger mask");
    if (fault("crash") && (t->side[0].mode || t->side[1].mode)) { triggers = *t; raise(SIGSEGV); }
    if (fault("refuse") && (t->side[0].mode || t->side[1].mode)) return (int32_t)0x80920001;
    for (int side = 0; side < 2; side++) {
        struct PadTrigger limited = t->side[side];
        pad_limit_trigger(&limited);
        need(!memcmp(&limited, &t->side[side], sizeof limited), "a trigger effect outside its range or ceiling");
        if (t->mask >> side & 1) triggers.side[side] = t->side[side];
    }
    fake_trigger_calls++;
    return 0;
}
static int32_t trigger_state(int32_t pad, void *to) { need(pad == PAD, "trigger state"); const uint8_t s[2] = {(uint8_t)triggers.side[0].mode, (uint8_t)triggers.side[1].mode}; memcpy(to, s, 2); return 0; }

static int32_t out_init(void) { return 0; }
static int32_t out_open(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format)
{
    if (user == TV_USER) {                       // the TV: stereo, any grain that is a multiple of 256 up to 2048
        need(!type && !index && !tv_open && grain && grain <= 2048 && grain % 256 == 0 && rate == 48000 && format == SOUND_STEREO, "sceAudioOutOpen for the TV");
        return fault("nosound") ? (int32_t)0x80260005 : (tv_open = (int)grain, TV_PORT);
    }
    need(user == USER && !index && grain == 256 && rate == 48000, "sceAudioOutOpen");
    need((type == SOUND_SPEAKER && format == SOUND_MONO && !speaker_open) || (type == SOUND_HAPTIC && format == SOUND_STEREO && !haptic_open), "sound port type");
    if (fault("nosound")) return (int32_t)0x80260005;
    if (type == SOUND_SPEAKER) { speaker_open = 1; return SPEAKER_PORT; }
    haptic_open = 1;
    return HAPTIC_PORT;
}
static int32_t out_play(int32_t port, const void *samples)
{
    if (port == TV_PORT) {
        static const void *before;
        static int16_t kept[2 * 2048];
        const size_t bytes = (size_t)tv_open * 4;
        need(tv_open, "the TV's sound port is not open");
        need(!before || !memcmp(before, kept, bytes), "a piece was changed while it played");
        before = samples;
        if (samples) memcpy(kept, samples, bytes), usleep((unsigned)(tv_open * 1000000ll / 48000));
        return 0;
    }
    static const void *last[2];
    static int16_t copy[2][512];
    const int16_t *s = (const int16_t *)samples;
    const int wide = port == HAPTIC_PORT;
    need(wide ? haptic_open : port == SPEAKER_PORT && speaker_open, "a sound port that is not open");
    // Until the next grain is taken, the last one may still be read: it must be as it was.
    need(!last[wide] || !memcmp(last[wide], copy[wide], wide ? 1024 : 512), "a grain was changed while it played");
    last[wide] = samples;
    if (!samples) return 0;
    memcpy(copy[wide], samples, wide ? 1024 : 512);
    int peak = 0;
    for (int i = 0; i < (wide ? 512 : 256); i++) if (abs(s[i]) > peak) peak = abs(s[i]);
    need(peak <= (wide ? MOST_HAPTIC : MOST_SPEAKER), "sound above the ceiling");
    if (wide) haptic_level = (float)peak / 32767;
    if (wide && peak > fake_haptic_peak) fake_haptic_peak = peak;
    fake_grains++;
    if (fault("hang") && fake_grains > 60) for (;;) pause();
    if (fault("refuse") && fake_grains > 60) return (int32_t)0x80260006;
    usleep(1000);  // the PS5 takes 5333
    return 0;
}
static int32_t out_close(int32_t port)
{
    if (port == TV_PORT) { need(tv_open, "closed the TV's port twice"); tv_open = 0; return 0; }
    need(port == HAPTIC_PORT ? haptic_open : port == SPEAKER_PORT && speaker_open, "closed a port that is not open");
    if (port == HAPTIC_PORT) { haptic_open = 0; haptic_level = 0; } else speaker_open = 0;
    return 0;
}

static FILE *recording;
void fake_microphone_starts(void) { if (recording) fseek(recording, 44, SEEK_SET); }
static int32_t mic_init(void) { return 0; }
static int32_t open_mic(int32_t user, uint32_t type, uint32_t index, uint32_t grain, uint32_t rate, uint32_t format)
{
    need(user == USER && type == MIC_GENERAL && !index && grain == 256 && rate == 16000 && !format && !mic_open, "sceAudioInOpen");
    if (fault("nomic")) return (int32_t)0x809b0081;
    if (getenv("MICROPHONE") && !recording) need((recording = fopen(getenv("MICROPHONE"), "rb")) != NULL, "MICROPHONE");
    fake_microphone_starts();
    mic_open = 1;
    return MIC_PORT;
}
static int32_t mic_read(int32_t port, void *to)
{
    int16_t *s = to;
    need(port == MIC_PORT && mic_open, "sceAudioInInput");
    if (fault("hangmic")) for (;;) pause();
    for (int i = 0; i < 256; i++) s[i] = (int16_t)(noise() * 40);
    if (recording && !fread(s, 1, 512, recording)) fake_microphone_starts();
    usleep(recording ? 15900 : 1600);
    return 256;
}
static int32_t mic_silent(int32_t port) { need(port == MIC_PORT && mic_open, "silent state"); return 0; }
static int32_t mic_close(int32_t port) { need(port == MIC_PORT && mic_open, "mic close"); mic_open = 0; return 0; }

int64_t sceKernelGetDirectMemorySize(void) { return getenv("NO_APP_SLOT") ? 0 : 0x300000000; }
int32_t sceKernelUsleep(unsigned microseconds_) { return usleep(microseconds_); }
int32_t sceSystemServiceLoadExec(const char *path, const char *argv[])
{
    need(path && !strcmp(path, "exit") && !argv, "LoadExec exit");
    need_quiet();
    // After a hang or a fault the program leaves its ports to the system: closing one could hang again.
    if (pad_open || speaker_open || haptic_open || mic_open || tv_open) fprintf(stderr, "fake: quiet, but ports are open\n");
    else fake_all_back();
    _exit(0);
}
int klog_printf(const char *format, ...)
{
    va_list list;
    va_start(list, format);
    const int count = vfprintf(stderr, format, list);
    va_end(list);
    return count;
}

void *fake_dlopen(const char *name, int how)
{
    (void)how;
    if (fault("nolibrary") && !strcmp(name, "libSceAudioIn.sprx")) return NULL;
    return (void *)name;
}
void *fake_dlsym(void *library, const char *name)
{
    static const struct { const char *name; void *call; } known[] = {
        {"sceUserServiceInitialize", (void *)user_init}, {"sceUserServiceGetForegroundUser", (void *)user_foreground}, {"scePadInit", (void *)pad_init},
        {"scePadOpen", (void *)open_pad}, {"scePadGetHandle", (void *)handle}, {"scePadClose", (void *)close_pad}, {"scePadReadState", (void *)read_pad},
        {"scePadGetControllerInformation", (void *)info}, {"scePadSetMotionSensorState", (void *)motion}, {"scePadSetLightBar", (void *)light},
        {"scePadResetLightBar", (void *)light_reset}, {"scePadSetVibration", (void *)set_motors}, {"scePadSetVibrationMode", (void *)set_mode},
        {"scePadSetTriggerEffect", (void *)set_triggers}, {"scePadGetTriggerEffectState", (void *)trigger_state}, {"sceAudioOutInit", (void *)out_init},
        {"sceAudioOutOpen", (void *)out_open}, {"sceAudioOutOutput", (void *)out_play}, {"sceAudioOutClose", (void *)out_close}, {"sceAudioInInit", (void *)mic_init},
        {"sceAudioInOpen", (void *)open_mic}, {"sceAudioInInput", (void *)mic_read}, {"sceAudioInGetSilentState", (void *)mic_silent}, {"sceAudioInClose", (void *)mic_close}};
    need(library != NULL, "dlsym without a library");
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (!strcmp(name, known[i].name)) return known[i].call;
    fprintf(stderr, "CHECK FAILED: %s is not a call our programs may use\n", name);
    _exit(99);
}
