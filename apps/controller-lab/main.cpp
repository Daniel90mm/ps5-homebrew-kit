// Controller Lab on the PS5: speak into the controller and see the words, and feel each effect of dualsense.h one by one.
// No language model and no graphics chip. What you say is shown on the TV and nowhere else; the marks (felt, none), the times and
// every refused call go to /data/beak/lab.txt. The controller is opened the normal way only (apps/dualsense/pad.h). README.md beside this file.
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include "lab.h"
#include "../island-ps5/leave.h"
#include "../voice/ears.h"
#ifdef CHECK
#include "screen_check.h"            // the laptop: a player that presses, and pictures in files. tests/test_controller_lab.py
#else
#include "../island-ps5/video.h"
#endif

#ifndef FOLDER
#define FOLDER "/data/beak"
#endif
enum { STUCK_SECONDS = 10, ALONE_SECONDS = 120, LEAVE_MS = 700 };

static PadSystem calls;
static DualSense feel;
static Ears ears;
static Lab lab;
static isle::View view;
static Video video;
static uint32_t pictures;            // the watch looks at it
static int32_t pad = -1;

static double seconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static void missing(const char *name, int found) { if (!found) say("%s is missing", name); }
static void failed(int number) { say("signal %d: leaving", number); if (pad >= 0) pad_quiet(&calls, pad); }

static void *watch(void *)
{
    uint32_t last = 0;
    for (double since = seconds();;) {
        const timespec pause = {0, 100000000};
        nanosleep(&pause, nullptr);
        const uint32_t now = __atomic_load_n(&pictures, __ATOMIC_RELAXED);
        if (now != last) last = now, since = seconds();
        if (seconds() - since < STUCK_SECONDS) continue;
        say("nothing moves for %d seconds: leaving", (int)STUCK_SECONDS);
        leave(5);
    }
}

// The plain motors and the voice coils take turns: dualsense.h owns the controller's outputs while it is open.
static void motors(int32_t user)
{
    static bool are;
    if (pad < 0 || lab.motors == are) return;
    if (lab.motors) {
        say("voice coils: %u blocks, %u calls refused", feel.blocks, feel.refused);
        if (ds_close(&feel) < 0) { say("the voice coils did not close"); lab.motors = false; return; }
        say("motors: mode 0x%08x, rumble 0x%08x", (unsigned)(calls.pad_vibration_mode ? calls.pad_vibration_mode(pad, VIBRATE_MOTORS) : PAD_NO_CALL),
            (unsigned)pad_send_motors(&calls, pad, MOST_MOTOR, MOST_MOTOR));
    } else {
        pad_send_motors(&calls, pad, 0, 0);
        say("voice coils again: %d", ds_open(&feel, &calls, user, pad));
        ds_settings(&feel, 100, 100, 60, 0);
    }
    are = lab.motors;
}

static int32_t user;
static bool openPad()
{
    static bool told;
    int32_t error = calls.user_foreground && calls.pad_open ? calls.user_foreground(&user) : PAD_NO_CALL;
    if (error >= 0) error = pad = calls.pad_open(user, 0, 0, nullptr);
    const bool ours = pad >= 0;
    if (error == PAD_ALREADY_OPEN && calls.pad_handle) error = pad = calls.pad_handle(user, 0, 0);
    if (error < 0) { if (!told) say("no controller: 0x%08x", (unsigned)error), told = true; pad = -1; return false; }
    const int coils = ds_open(&feel, &calls, user, pad);
    lab.coils = coils == 1;
    ds_settings(&feel, 100, 100, 60, 0);
    say("controller open; voice coils: %s", coils == 1 ? "yes" : coils == 0 ? "no, simple rumble" : "nothing started");
    return ours;
}

int main(int count, char **words)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    const bool slot = in_app_slot(count, words);
    log_open(FOLDER "/lab.txt");
    say("controller lab, app slot %d", slot);
    if (!slot) say("not started in the app slot"), leave(1);
    leave_on_signals(6, failed);
    pthread_t thread;
    if (pthread_create(&thread, nullptr, watch, nullptr)) leave(2);
    if (!video.open()) video.close(), leave(3);
    pad_load(&calls, missing);
    if (calls.user_init) calls.user_init(nullptr);
    if (calls.pad_init) calls.pad_init();
    ears.open(FOLDER "/hearing.bin", calls, say);
    ears.near(true);

    bool ours = false;
    uint32_t was = 0;
    double seen = seconds(), retry = 0, options = 0;
    static uint32_t low[isle::LOW_H * isle::LOW_W];
    for (bool go = true; go;) {
        const double now = seconds();
        if (pad < 0 && now >= retry) retry = now + 2, ours = openPad();
        static PadRoom room;
        memset(&room, 0, sizeof room);
        lab.pad = pad >= 0 && calls.pad_read && calls.pad_read(pad, &room) >= 0 && room.state.connected;
        uint32_t buttons = lab.pad ? room.state.buttons : 0;
#ifdef CHECK
        buttons = played(now);
#endif
        if (lab.pad) seen = now;
        if (now - seen > ALONE_SECONDS) say("no controller for %d seconds", (int)ALONE_SECONDS), go = false;
        if (pad >= 0) ds_frame(&feel, buttons, lab.pad);
        if (buttons & PAD_INTERCEPTED) buttons = 0;
#ifdef CHECK
        swiped(now, room.state);
#endif
        lab.touch(room.state);
        lab.press(buttons & ~was, feel);
        motors(user);
        static double strike;
        if (lab.on[1] && now >= strike) strike = now + 0.08, ds_play(&feel, DS_THUD, 1, 0);
        ears.hold(buttons & PAD_L2);
        ds_light(&feel, buttons & PAD_L2 ? DS_LIGHT_LISTEN : (DsLight)lab.color, 1);
        if (!(buttons & PAD_OPTIONS)) options = now;
        else if ((now - options) * 1e3 > LEAVE_MS) go = false;
        was = buttons;

        const Ears::State state = ears.state();
        lab.silent = ears.silent();
        lab.listens = state == Ears::LISTENS, lab.works = state == Ears::WORKS, lab.ready = state == Ears::READY, lab.level = ears.level();
        static double letGo;
        static bool held;
        if (held && !(buttons & PAD_L2)) letGo = now;
        held = buttons & PAD_L2;
        std::string text;
        const Ears::Heard how = ears.heard(text);
        if (how != Ears::NOT_YET) {
            lab.hear(how == Ears::WORDS ? text : how == Ears::SLIP ? "(Too short. Hold L2 while you speak.)"
                     : how == Ears::SILENCE ? "(No sound at all. Is the microphone muted? The button is under the PS button.)" : "(I heard something, but no clear words.)", now - letGo);
            say("shown %.2f s after the button came up", now - letGo);
        }
        lab.draw(view);
        for (int y = 0; y < isle::LOW_H; y++) for (int x = 0; x < isle::LOW_W; x++) low[y * isle::LOW_W + x] = isle::INKS[view.px[y][x]].rgb;
        video.draw(low);
        if (!video.flip()) say("the TV refuses every picture"), go = false;
        __atomic_add_fetch(&pictures, 1, __ATOMIC_RELAXED);
    }

    static const char *const MARK[] = {"not tried", "FELT", "NOTHING"};
    lab.motors = false, motors(user);
    say("touchpad: %d fingers at once, %d clicks, farthest %d x %d", lab.most, lab.clicks, lab.far_x, lab.far_y);
    say("voice coils: %u blocks, %u calls refused", feel.blocks, feel.refused);
    for (int i = 0; i < Lab::THINGS; i++) say("%s: %s", Lab::thing(i).name, MARK[lab.mark[i]]);
    ears.close();
    if (ds_close(&feel) < 0) say("the controller's outputs did not close in a second");
    else if (ours && calls.pad_close) calls.pad_close(pad);
    video.close();
    leave(0);
}
