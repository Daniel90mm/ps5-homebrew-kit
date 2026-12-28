// The PS5's side of the file browser: opens the TV and the controller, gives the buttons to view.h 60 times a second, and leaves cleanly.
// The same shape as apps/starter/main.cpp, without sound and vibration, and with a sharp picture of 1920 x 1080.
#include <pthread.h>
#include <time.h>
#include "../dualsense/pad.h"
#include "../island-ps5/leave.h"
#include "view.h"
#ifdef CHECK
#include "laptop.h"                  // your computer: a small disk to look at, pictures in files, and a player that plays by itself
#else
#include "../island-ps5/video.h"
#define DISK ""
#endif

#ifndef FOLDER
#define FOLDER "/data/homebrew/" NAME
#endif
#ifndef RUN_SECONDS
#define RUN_SECONDS 0                // more than 0: the program ends by itself after so long, for a first run
#endif
enum { STUCK_SECONDS = 10, ALONE_SECONDS = 120, LEAVE_MS = 700 };

static PadSystem calls;
static Video video;
static Paper paper;
static View view;
static uint32_t pictures;                        // the watch looks at it
static int32_t pad = -1, user;

static double seconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static void rest(int ms) { const timespec t = {ms / 1000, ms % 1000 * 1000000L}; nanosleep(&t, nullptr); }
static void missing(const char *name, int found) { if (!found) say("%s is missing", name); }
static void failed(int number) { say("signal %d: leaving", number); }

// A program that hangs, on a disk that does not answer for example, would need somebody at the console: this ends it.
static void *watch(void *)
{
    uint32_t last = 0;
    for (double since = seconds();; rest(100)) {
        const uint32_t now = __atomic_load_n(&pictures, __ATOMIC_RELAXED);
        if (now != last) last = now, since = seconds();
        if (seconds() - since > STUCK_SECONDS) say("nothing moves for %d seconds: leaving", (int)STUCK_SECONDS), leave(5);
    }
}

static bool openPad()                            // true: ours to close
{
    static bool told;
    int32_t error = calls.user_foreground && calls.pad_open ? calls.user_foreground(&user) : PAD_NO_CALL;
    if (error >= 0) error = pad = calls.pad_open(user, 0, 0, nullptr);
    const bool ours = pad >= 0;
    if (error == PAD_ALREADY_OPEN && calls.pad_handle) error = pad = calls.pad_handle(user, 0, 0);
    if (error < 0) { if (!told) say("no controller: 0x%08x", (unsigned)error), told = true; pad = -1; return false; }
    say("controller open");
    return ours;
}

// A direction that is held: at once, again after a third of a second, and then quickly.
static int repeated(int way, double now)
{
    static int was;
    static double next;
    if (way != was) { was = way, next = now + 0.35; return way; }
    if (!way || now < next) return 0;
    next = now + 0.055;
    return way;
}

int main(int count, char **words)
{
    const bool slot = in_app_slot(count, words);
    log_open(FOLDER "/log.txt");
    say(NAME ", app slot %d", slot);
    if (!slot) say("not started in the app slot"), leave(1);
    leave_on_signals(6, failed);
    pthread_t thread;
    if (pthread_create(&thread, nullptr, watch, nullptr)) leave(2);
    if (!video.open()) video.close(), leave(3);
    pad_load(&calls, missing);
    if (calls.user_init) calls.user_init(nullptr);
    if (calls.pad_init) calls.pad_init();
    view.start(DISK);
    say("%s: %d things", view.files.path, view.files.count);

    bool ours = false;
    uint32_t was = ~0u;                          // the button that started us is still down
    const double begun = seconds();
    double last = begun, seen = begun, retry = 0, options = begun, slowest = 0;
    for (bool go = true; go;) {
        const double now = seconds();
        const float passed = (float)fmin(now - last, 0.05);
        last = now;

        // The controller
        if (pad < 0 && now >= retry) retry = now + 2, ours = openPad();
        static PadRoom room;
        memset(&room, 0, sizeof room);
        const bool held = pad >= 0 && calls.pad_read && calls.pad_read(pad, &room) >= 0 && room.state.connected;
        if (held) seen = now;
        if (RUN_SECONDS > 0 && now - begun > RUN_SECONDS) say("%d seconds are over", (int)RUN_SECONDS), go = false;
        if (now - seen > ALONE_SECONDS) say("no controller for %d seconds", (int)ALONE_SECONDS), go = false;
        uint32_t buttons = held ? room.state.buttons : 0;
        if (buttons & PAD_INTERCEPTED) buttons = 0;      // the system's menu is open: nothing of this is for us
        else if (held && room.state.left[1] < 64) buttons |= PAD_UP;
        else if (held && room.state.left[1] > 192) buttons |= PAD_DOWN;
        else if (held && room.state.left[0] < 64) buttons |= PAD_LEFT;
        else if (held && room.state.left[0] > 192) buttons |= PAD_RIGHT;
#ifdef CHECK
        buttons = played(view);                  // your computer's player takes the place of what is above
#endif
        const uint32_t down = buttons & ~was;
        Input in = {};
        in.move = repeated(buttons & PAD_UP ? -1 : buttons & PAD_DOWN ? 1 : 0, now);
        in.across = down & PAD_LEFT ? -1 : down & PAD_RIGHT ? 1 : 0;
        in.page = down & PAD_L1 ? -1 : down & PAD_R1 ? 1 : 0;
        in.open = down & PAD_CROSS, in.back = down & PAD_CIRCLE, in.menu = down & PAD_TRIANGLE, in.map = down & PAD_SQUARE;
        if (!(buttons & PAD_OPTIONS)) options = now;
        else if ((now - options) * 1e3 > LEAVE_MS) go = false;
        was = buttons;

        view.step(in, passed);
        const double before = seconds();
        view.draw(paper);
        if (pictures > 60) slowest = fmax(slowest, seconds() - before);     // the first ones also fetch their memory
        video.draw_sharp(paper.dot);
        if (!video.flip()) say("the TV refuses every picture"), go = false;     // it waits for the TV: 60 a second
        __atomic_add_fetch(&pictures, 1, __ATOMIC_RELAXED);
    }

    say("%u pictures, the slowest painted in %.1f ms", pictures, slowest * 1e3);
    view.map.stop();
    if (ours && calls.pad_close) calls.pad_close(pad);
    video.close();
    leave(0);                                    // never return from main, never exit(): guides/start-and-leave.md
}
