// Tests dualsense.h on the laptop, against check.c. Compiled as C and as C++. Prints one line for each part. With a file name it
// also writes 8 s of the effects as raw 16-bit stereo, 48 kHz: "scripts/dualsense.py wav" turns that into something to listen to.
#include <stdio.h>
#include <stdlib.h>
#include "dualsense.h"

#ifdef __cplusplus
extern "C" {
#endif
extern int fake_grains, fake_trigger_calls, fake_light_calls, fake_motor_calls, fake_haptic_peak;
void fake_all_back(void);
#ifdef __cplusplus
}
#endif

#define NEED(ok) do { if (!(ok)) { fprintf(stderr, "line %d: %s\n", __LINE__, #ok); exit(1); } } while (0)

static struct PadSystem calls;
static struct DualSense feel;
static void wait_ms(int ms) { usleep((useconds_t)ms * 1000); }

struct Loud { int peak, left, right; double sum[2]; int last_end; };
static struct Loud render(int blocks, int hush)
{
    struct Loud l = {0, 0, 0, {0, 0}, 0};
    int16_t s[2 * SOUND_GRAIN];
    for (int b = 0; b < blocks; b++) {
        ds_render(&feel, s, hush);
        l.last_end = 0;
        for (int i = 0; i < 2 * SOUND_GRAIN; i++) {
            const int a = abs(s[i]);
            if (a > l.peak) l.peak = a;
            if (a > l.last_end) l.last_end = a;
            l.sum[i & 1] += (double)a;
        }
    }
    return l;
}
static void fresh(int percent) { ds_clear(&feel, &calls, 0x1234, 7); ds_settings(&feel, percent, percent, percent, 0); render(20, 0); }

static void ranges(void)
{
    for (unsigned mode = 0; mode < 9; mode++) for (int value = 0; value < 256; value++) {
        struct PadTrigger t;
        memset(&t, value, sizeof t);
        t.mode = mode;
        pad_limit_trigger(&t);
        const uint8_t *n = t.number;
        if (mode == TRIGGER_FEEDBACK) NEED(n[0] <= 9 && n[1] <= MOST_TRIGGER);
        if (mode == TRIGGER_WEAPON) NEED(n[0] >= 2 && n[0] <= 7 && n[1] > n[0] && n[1] <= 8 && n[2] <= MOST_TRIGGER);
        if (mode == TRIGGER_SLOPE) NEED(n[0] < n[1] && n[1] <= 9 && n[2] && n[3] && n[2] <= MOST_TRIGGER && n[3] <= MOST_TRIGGER);
        if (mode == TRIGGER_VIBRATION) NEED(n[1] <= MOST_TRIGGER && n[2] <= MOST_TRIGGER_HZ);
        if (mode == 0 || mode > 6) NEED(t.mode == TRIGGER_OFF && !n[0] && !n[47]);
        NEED(!n[11] && !n[47]);
    }
    for (int effect = -1; effect <= DS_TRIGGERS; effect++) for (int percent = 0; percent <= 100; percent += 5) for (int a = 0; a <= 20; a++) {
        struct PadTrigger made = ds_make_trigger(effect, (float)a / 20, percent), limited = made;
        pad_limit_trigger(&limited);
        NEED(!memcmp(&made, &limited, sizeof made));
        if (!a || !percent || effect <= DS_FREE || effect >= DS_TRIGGERS) NEED(made.mode == TRIGGER_OFF);
    }
    NEED(ds_make_trigger(DS_DOOR, 1, 100).number[1] == MOST_TRIGGER && ds_make_trigger(DS_DOOR, 1, 40).number[1] == 3);
    NEED(ds_make_trigger(DS_DOOR, 0.0f / (0.0f * (float)MOST_TRIGGER), 100).mode == TRIGGER_OFF);  // not a number
    puts("ranges: every trigger effect stays inside its range and ceiling, 0 % is off");
}

static void sound(const char *path)
{
    for (int effect = 0; effect < DS_EFFECTS; effect++) {
        fresh(100);
        NEED(render(10, 0).peak == 0);
        ds_play(&feel, (enum DsEffect)effect, 1, 0);
        const struct Loud on = render(150, 0);  // 0.8 s
        NEED(on.peak > MOST_HAPTIC / 8 && on.peak <= MOST_HAPTIC && on.last_end <= MOST_HAPTIC / 100);
    }
    fresh(100);
    ds_play(&feel, DS_STEP, 1, -1);
    struct Loud l = render(60, 0);
    NEED(l.sum[0] > 3 * l.sum[1]);
    ds_play(&feel, DS_STEP, 1, 1);
    l = render(60, 0);
    NEED(l.sum[1] > 3 * l.sum[0]);
    double before = 0;
    for (int level = 1; level <= 4; level++) {  // more rain, more to feel
        fresh(100);
        ds_level(&feel, DS_RAIN, (float)level / 4);
        l = render(400, 0);
        NEED(l.sum[0] + l.sum[1] > 1.3 * before && l.peak <= MOST_HAPTIC);
        before = l.sum[0] + l.sum[1];
    }
    ds_settings(&feel, 50, 100, 100, 0);
    render(20, 0);
    l = render(400, 0);
    NEED(l.sum[0] + l.sum[1] < 0.65 * before && l.sum[0] + l.sum[1] > 0.35 * before);
    ds_settings(&feel, 100, 100, 100, 1);
    render(20, 0);
    NEED(render(100, 0).peak <= 1);  // muted
    ds_settings(&feel, 100, 100, 100, 0);
    render(20, 0);
    NEED(render(100, 0).peak > 100);
    render(20, 1);
    NEED(render(100, 1).peak <= 1);  // hushed
    for (int i = 0; i < DS_EFFECTS; i++) ds_play(&feel, (enum DsEffect)i, 1, 0);
    ds_level(&feel, DS_HEARTBEAT, 1);
    ds_level(&feel, DS_RAIN, 1);
    NEED(render(2000, 0).peak <= MOST_HAPTIC);
    puts("sound: every effect can be felt, ends, stays under the ceiling; left and right, percent and mute work");

    FILE *out = path ? fopen(path, "wb") : NULL;
    if (!out) return;
    fresh(100);
    for (int b = 0; b < 1500; b++) {
        int16_t s[2 * SOUND_GRAIN];
        if (b < 400 && b % 90 == 0) ds_play(&feel, DS_STEP, 1, b % 180 ? 1 : -1);
        if (b == 420) ds_play(&feel, DS_CREAK, 1, 0);
        if (b == 560) ds_play(&feel, DS_THUD, 1, 0);
        ds_level(&feel, DS_HEARTBEAT, b > 650 && b < 1050 ? 0.6f : 0);
        ds_level(&feel, DS_RAIN, b > 1100 ? 0.8f : 0);
        ds_render(&feel, s, 0);
        fwrite(s, 1, sizeof s, out);
    }
    fclose(out);
}

static void thread(int expected)
{
    uint32_t t = 0;
    NEED(ds_open(&feel, &calls, 0x1234, 7) == expected);
    ds_settings(&feel, 100, 100, 100, 0);
    ds_trigger(&feel, DS_RIGHT, DS_DOOR, 1);
    ds_light(&feel, DS_LIGHT_LAMP, 1);
    ds_level(&feel, DS_RAIN, 1);
    wait_ms(50);
    NEED(feel.triggers.side[1].mode == TRIGGER_OFF);  // nothing before the game says there is a controller
    for (t = 0; t < 40; t++) { ds_frame(&feel, 0, 1); wait_ms(5); }
    NEED(feel.triggers.side[1].mode == TRIGGER_FEEDBACK && feel.light_is_ours);
    const int sent = fake_trigger_calls;
    for (t = 0; t < 40; t++) { ds_frame(&feel, 0, 1); wait_ms(5); }
    NEED(fake_trigger_calls == sent);  // the same wish is sent once
    NEED(expected ? fake_haptic_peak > 100 : fake_motor_calls > 1);
    for (t = 0; t < 20; t++) { ds_frame(&feel, PAD_INTERCEPTED, 1); wait_ms(5); }
    NEED(feel.triggers.side[1].mode == TRIGGER_OFF);  // the system's menu gets a quiet controller
    for (t = 0; t < 20; t++) { ds_frame(&feel, 0, 1); wait_ms(5); }
    NEED(feel.triggers.side[1].mode == TRIGGER_FEEDBACK);
    wait_ms(900);  // a game that hangs
    NEED(feel.triggers.side[1].mode == TRIGGER_OFF);
    NEED(!ds_close(&feel) && !feel.running && !ds_close(&feel));
    fake_all_back();
    printf("thread: %s, one send for each change, quiet in the menu and when the game hangs, all put back\n", expected ? "voice coils" : "classic rumble");
}

static void refusals(void)
{
    setenv("FAULT", "refuse", 1);  // triggers refused, and the sound port after 60 grains
    fake_grains = 0;
    NEED(ds_open(&feel, &calls, 0x1234, 7) == 1);
    ds_trigger(&feel, DS_LEFT, DS_WINCH, 1);
    ds_level(&feel, DS_RAIN, 1);
    for (int t = 0; t < 200; t++) { ds_frame(&feel, 0, 1); wait_ms(5); }
    NEED(feel.port == -1 && feel.refused >= DS_MOST_FAILURES && feel.refused < 60 && fake_motor_calls > 1);
    NEED(!ds_close(&feel));
    fake_all_back();
    setenv("FAULT", "hang", 1);
    fake_grains = 0;
    NEED(ds_open(&feel, &calls, 0x1234, 7) == 1);
    wait_ms(300);
    NEED(ds_close(&feel) == -1);  // comes back although the system does not
    puts("refusals: falls back to classic rumble, and closing never waits longer than 1 s");
}

int main(int argc, char **argv)
{
    NEED(pad_load(&calls, NULL) == 0);
    ranges();
    sound(argc > 1 ? argv[1] : NULL);
    thread(1);
    setenv("FAULT", "nosound", 1);
    thread(0);
    refusals();
    return 0;
}
