// The PS5's side of Spark Tug, from apps/starter: opens the TV, the controller and the sound, calls the game 60 times a second, and leaves cleanly.
// The game is in game.h and knows nothing of this file. For a new game change the block "The game, and what it asks for". guides/your-game.md.
#include <pthread.h>
#include <time.h>
#include "../dualsense/dualsense.h"
#include "../island-ps5/leave.h"
#include "game.h"
#include "save.h"
#include "tones.h"
#ifdef CHECK
#include "laptop.h"                  // your computer: the pictures go to files, and a player that plays by itself
#else
#include "../island-ps5/video.h"
#endif

#ifndef FOLDER
#define FOLDER "/data/homebrew/" NAME
#endif
#ifndef RUN_SECONDS
#define RUN_SECONDS 0                // more than 0: the program ends by itself after so long, for a first run
#endif
#define BEST FOLDER "/best.txt"
static_assert(sizeof Tones::TONES / sizeof Tones::TONES[0] == Game::EVENTS, "tones.h needs one line for each Game::Event, NOTHING too");
enum { STUCK_SECONDS = 10, ALONE_SECONDS = 120, LEAVE_MS = 700, SOUND_FRAMES = 1024 };

static PadSystem calls;
static DualSense feel;
static Video video;
static Canvas canvas;
static Game game;
static Tones tones;
static uint32_t pictures, quiet, silent;         // the watch looks at pictures; quiet: the sound must end; silent: it has
static int32_t pad = -1, user;

static double seconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static void rest(int ms) { const timespec t = {ms / 1000, ms % 1000 * 1000000L}; nanosleep(&t, nullptr); }
static void missing(const char *name, int found) { if (!found) say("%s is missing", name); }
static void failed(int number) { say("signal %d: leaving", number); if (pad >= 0) pad_quiet(&calls, pad); }

// A program that hangs would need somebody at the console: this ends it.
static void *watch(void *)
{
    uint32_t last = 0;
    for (double since = seconds();; rest(100)) {
        const uint32_t now = __atomic_load_n(&pictures, __ATOMIC_RELAXED);
        if (now != last) last = now, since = seconds();
        if (seconds() - since > STUCK_SECONDS) say("nothing moves for %d seconds: leaving", (int)STUCK_SECONDS), leave(5);
    }
}

// Each call waits until the TV takes the piece, so the sound has a thread of its own. Two pieces in turn: the last one may still be read.
static void *playSound(void *)
{
    static int16_t piece[2][2 * SOUND_FRAMES];
    if (calls.out_init) calls.out_init();        // an error here only says that it was done before
    const int32_t port = calls.out_open && calls.out_play && calls.out_close ? calls.out_open(0xff, 0, 0, SOUND_FRAMES, SOUND_RATE, SOUND_STEREO) : PAD_NO_CALL;
    if (port < 0) say("no sound: 0x%08x", (unsigned)port);
    for (int turn = 0, refused = 0; port >= 0 && refused < 40 && !__atomic_load_n(&quiet, __ATOMIC_ACQUIRE); turn ^= 1) {
        tones.fill(piece[turn], SOUND_FRAMES);
        if (calls.out_play(port, piece[turn]) < 0) refused++, rest(21);
        else refused = 0;
    }
    if (port >= 0) pad_close_sound(&calls, port);
    __atomic_store_n(&silent, 1, __ATOMIC_RELEASE);
    return nullptr;
}

static bool openPad()                            // true: ours to close
{
    static bool told;
    int32_t error = calls.user_foreground && calls.pad_open ? calls.user_foreground(&user) : PAD_NO_CALL;
    if (error >= 0) error = pad = calls.pad_open(user, 0, 0, nullptr);
    const bool ours = pad >= 0;
    if (error == PAD_ALREADY_OPEN && calls.pad_handle) error = pad = calls.pad_handle(user, 0, 0);
    if (error < 0) { if (!told) say("no controller: 0x%08x", (unsigned)error), told = true; pad = -1; return false; }
    say("controller open; voice coils: %d", ds_open(&feel, &calls, user, pad));
    ds_settings(&feel, 100, 100, 100, 0);
    return ours;
}

static float stick(uint8_t x) { const float s = ((float)x - 128) / 127; return fabsf(s) < 0.15f ? 0 : fminf(fmaxf(s, -1), 1); }

static void keepBest()
{
    static int kept = load_best(BEST);
    if (game.best <= kept) return;
    kept = game.best;                            // also when it fails: say it once for each new best, not in every picture
    if (!save_best(BEST, kept)) say("cannot save %s", BEST);
}

int main(int count, char **words)
{
    const bool slot = in_app_slot(count, words);
    log_open(FOLDER "/log.txt");
    say(NAME ", app slot %d", slot);
    if (!slot) say("not started in the app slot"), leave(1);
    leave_on_signals(6, failed);
    game.best = load_best(BEST);
    say("best so far: %d", game.best);
    keepBest();
    pthread_t thread;
    if (pthread_create(&thread, nullptr, watch, nullptr)) leave(2);
    if (!video.open()) video.close(), leave(3);
    pad_load(&calls, missing);
    if (calls.user_init) calls.user_init(nullptr);
    if (calls.pad_init) calls.pad_init();
    const bool sounds = !pthread_create(&thread, nullptr, playSound, nullptr);

    bool ours = false;
    uint32_t was = 0;
    const double begun = seconds();
    double last = begun, seen = begun, retry = 0, options = begun;
    for (bool go = true; go;) {
        const double now = seconds();
        const float passed = (float)fmin(now - last, 0.05);     // a long wait must not become a long jump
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
        if (pad >= 0) ds_frame(&feel, buttons, held);           // each frame, or all vibration ends after half a second
        const bool menu = buttons & PAD_INTERCEPTED;            // the system's menu is open: nothing of this is for the game
        if (menu) buttons = 0;
        Input in = {};
        if (held && !menu) {
            in.x = stick(room.state.left[0]), in.y = stick(room.state.left[1]);
            in.l2 = (float)room.state.l2 / 255, in.r2 = (float)room.state.r2 / 255;
        }
        if (buttons & (PAD_LEFT | PAD_RIGHT)) in.x = buttons & PAD_LEFT ? -1 : 1;
        if (buttons & (PAD_UP | PAD_DOWN)) in.y = buttons & PAD_UP ? -1 : 1;
#ifdef CHECK
        buttons = played(game, in);              // your computer's player takes the place of what is above
#endif
        in.go = buttons & ~was & PAD_CROSS;      // more buttons: here, below played()
        if (!(buttons & PAD_OPTIONS)) options = now;
        else if ((now - options) * 1e3 > LEAVE_MS) go = false;
        was = buttons;

        // The game, and what it asks for
        const Game::Event event = game.step(in, passed);
        if (event != Game::NOTHING) tones.play(event);
        if (event == Game::START) ds_play(&feel, DS_CLICK, 0.5f, 0);
        if (event == Game::COLLECT) ds_play(&feel, DS_CLICK, 0.7f, game.pan);
        if (event == Game::DASH) ds_play(&feel, DS_STEP, 0.7f, 0);
        if (event == Game::PUSH) ds_play(&feel, DS_CREAK, 0.4f, 0);
        if (event == Game::HIT || event == Game::OVER_EVENT) ds_play(&feel, DS_THUD, 1, game.pan);
        if (event == Game::OVER_EVENT) say("over: %d", game.score), keepBest();

        // What goes on for longer is set in every picture, also to nothing: a trigger or a level stays until it is told otherwise.
        const bool playing = game.state == Game::PLAY, last_hull = playing && game.hull <= 1;
        const float pull = playing ? game.pullShown : 0, push = playing ? game.pushShown : 0;
        if (last_hull) ds_trigger(&feel, DS_RIGHT, DS_TREMBLE, 0.9f), ds_trigger(&feel, DS_LEFT, DS_TREMBLE, 0.9f);
        else {
            ds_trigger(&feel, DS_RIGHT, pull > 0.05f ? DS_OAR : DS_FREE, pull > 0.05f ? 0.3f + 0.6f * pull : 0);
            ds_trigger(&feel, DS_LEFT, push > 0.05f ? DS_DOOR : DS_FREE, push > 0.05f ? 0.35f + 0.55f * push : 0);
        }
        ds_level(&feel, DS_RAIN, 0.45f * pull);
        ds_level(&feel, DS_HEARTBEAT, last_hull ? 0.7f : 0);
        ds_light(&feel, last_hull || game.state == Game::OVER ? DS_LIGHT_DANGER : !playing ? DS_LIGHT_NIGHT : push > 0.05f ? DS_LIGHT_STORM
                 : game.combo >= 3 ? DS_LIGHT_JOY : DS_LIGHT_WONDER, 0.7f);

        game.draw(canvas);
        video.draw(canvas.dot);
        if (!video.flip()) say("the TV refuses every picture"), go = false;     // it waits for the TV: 60 a second
        __atomic_add_fetch(&pictures, 1, __ATOMIC_RELAXED);
    }

    keepBest();
    say("best: %d, %u pictures", game.best, pictures);
    __atomic_store_n(&quiet, 1, __ATOMIC_RELEASE);
    for (int i = 0; sounds && i < 100 && !__atomic_load_n(&silent, __ATOMIC_ACQUIRE); i++) rest(10);
    if (ds_close(&feel) < 0) say("the controller's outputs did not close in a second");
    else if (ours && calls.pad_close) calls.pad_close(pad);
    video.close();
    leave(0);                                    // never return from main, never exit(): guides/start-and-leave.md
}
