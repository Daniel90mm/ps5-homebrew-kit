// Island on the PS5: its picture, controller, sound, saves and way out. The loop is the game's platform.h, the pictures are
// drawn by the processor, and the controller is opened the normal way only (apps/dualsense/pad.h). Saves are in /data/island.
// Every call that is refused is said once in /data/island/log.txt, and the game goes on or ends. guides/island.md.
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "platform.h"
#include "feel.h"
#include "mind_voice.h"
#include "remote.h"
#include "speaker.h"
#include "video.h"
#ifdef LIGHT
#include "light_view.h"
#endif
#ifdef HEARING
#include "game_ears.h"
static GameEars gameEars;            // push to talk: hearing.bin beside the mind's files, guides/microphone.md
#endif

using namespace isle;

#ifndef SAVES
#define SAVES "/data/island"
#endif
#ifndef STUCK_SECONDS
#define STUCK_SECONDS 10            // without a picture: something hangs, so the program ends
#endif
#ifndef ALONE_SECONDS
#define ALONE_SECONDS 120           // without a controller nobody can end the game: it saves and ends
#endif
#ifndef RUN_SECONDS
#define RUN_SECONDS 0               // for a first run: ends by itself after this time. 0: the player ends it
#endif

static uint32_t pictures;            // that were shown; the watch looks at it
static void alive() { __atomic_add_fetch(&pictures, 1, __ATOMIC_RELAXED); }

// The mind behind the characters' words, or none.
#if defined MIND_STAND_IN && !defined CHECK
#include "../mind/mind_stand_in.h"
static mind::Mind *newMind() { static mind::StandIn m; return m.open("") ? &m : nullptr; }
#elif defined MIND_BONSAI && !defined CHECK
#include "../mind/machine_ps5.h"
#include "../mind/mind_model.h"
#define MODEL "/data/beak"           // guides/language-model.md says which files
#ifndef MOST_KEPT
#define MOST_KEPT 7                  // 0 for a careful first run
#endif
static mind::Mind *newMind()
{
    static Machine machine;
    const int people[] = {MOST_KEPT, std::min(MOST_KEPT, 3), 0};      // whose starts are kept: fewer when the PS5 refuses the memory
    size_t shared = 0, graphics[3];
    for (int i = 0; i < 3; i++) {
        size_t need[2];
        if (!engine::Engine::needs(MODEL, need, people[i])) { say("no mind.bundle in " MODEL ": the written lines"); return nullptr; }
        shared = std::max(shared, need[CACHED]);
        graphics[i] = need[GPU];
    }
    const int got = machine_open_any(&machine, shared, graphics, 3, 0, true, alive);  // 0: no alarm, the watch is there. Refused all: it ends the program.
    say("the mind has %zu MB, asked for %d people%s", graphics[got] >> 20, people[got], graphics[0] == graphics[2] ? ", but there is no mind.keep" : "");
#ifdef LIGHT
    chip_share(&machine);                // a picture waits for two short slices of its work at most
#endif
    static mind::Model m(machine);
    return m.open(MODEL) ? &m : nullptr;
}
#elif !defined CHECK
static mind::Mind *newMind() { return nullptr; }
#endif

static double clockNow()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
#ifdef CHECK
double fakeSeconds();                // the test's clock goes on with the pictures
#else
static double fakeSeconds() { return clockNow(); }
#endif

static Game &theGame() { static Game game(SAVES); return game; }
static Sound sound;
static PadSystem calls;

static void missing(const char *name, int found) { if (!found && strncmp(name, "sceAudioIn", 10)) say("%s is missing", name); }

struct Ps5 : Platform {
    Video video;
#ifdef LIGHT
    LightView light;
    bool atTitle = true;
    bool drawsIsland() override { return light.on && !light.cooling; }
    bool writesPages() override { return true; }
#endif
    GameFeel feel;
    MindVoice *voice = nullptr;
    int32_t user = 0, pad = -1;
    bool ours = false, told = false, connected = false, broken = false, wentAway = false;
    int touchWas = 0;
    uint32_t buttons = 0;
    double began = 0, retry = 0, seen = 0, workFrom = 0, workSum = 0, workMost = 0;
    int works = 0;

    double seconds() override { return fakeSeconds(); }

    void openPad()
    {
        int32_t error = calls.user_foreground && calls.pad_open ? calls.user_foreground(&user) : PAD_NO_CALL;
        if (error >= 0) error = pad = calls.pad_open(user, 0, 0, nullptr), ours = pad >= 0;
        if (error == PAD_ALREADY_OPEN && calls.pad_handle) error = pad = calls.pad_handle(user, 0, 0);  // not ours to close
        if (error < 0) pad = -1;
        if (error < 0 && !told) say("no controller: 0x%08x, trying again every 2 seconds", (unsigned)error), told = true;
        if (pad < 0) return;
        say("controller open%s", ours ? "" : ", it was before");
        const bool felt = feel.open(calls, user, pad);
        if (!felt) say("the port of the voice coils was refused: no rumble and no light");
        theGame().touch = felt ? touchWas : -1;
    }

    Remote remote;
    Controls read() override
    {
        const double now = seconds();
        workFrom = clockNow();
        if (voice) voice->tick(now);
        if (pad < 0 && now >= retry) retry = now + 2, openPad();
        static PadRoom room;
        memset(&room, 0, sizeof room);
        const int32_t error = pad >= 0 && calls.pad_read ? calls.pad_read(pad, &room) : PAD_NO_CALL;
        if (error < 0 && pad >= 0 && !broken) say("scePadReadState: 0x%08x", (unsigned)error);
        broken = error < 0;
        connected = !broken && room.state.connected;
        Controls c;
        buttons = connected ? room.state.buttons : 0;
        if (connected) {
            seen = now, wentAway = false;
            if (!(buttons & PAD_INTERCEPTED)) c.buttons = buttons, c.leftX = room.state.left[0], c.leftY = room.state.left[1], c.rightX = room.state.right[0], c.rightY = room.state.right[1];
        } else {
            // The controller went away while you walked: the game pauses, as if you had pressed Options once.
            const Screen at = theGame().screen;
            if (!wentAway && (at == PLAY || at == BELOW)) c.buttons = B_OPTIONS;
            wentAway = true;
        }
        if (remote.read(SAVES "/remote.txt", now, theGame(), c, say)) seen = now;
        return c;
    }

    void show(const uint32_t *low) override
    {
        Game &game = theGame();
        if (feel.on && game.touch != touchWas) {
            touchWas = game.touch;
            if (FILE *f = fopen(SAVES "/rumble.txt", "wb")) fprintf(f, "%d\n", touchWas), fclose(f);
        }
        feel.frame(game, sound, buttons, connected);
        remote.picture(SAVES "/shot.ppm", low);
#ifdef LIGHT
        // A game begins in this picture; R3 still changes to the 2D one.
        if (drawsIsland() && atTitle && game.screen != TITLE && !game.view3d) game.view3d = true, game.yaw = Game::faceYaw(game.face), game.view3dBlend = 1;
        atTitle = game.screen == TITLE;
        const float loud = sound.now.voice >= 0 ? std::min(1.0f, sound.mouths().speaker.voice) : -1;
        if (!light.draw(game, low, video.tiles[video.next], clockNow(), loud))
#endif
        video.draw(low);
        const double took = clockNow() - workFrom;
        workSum += took, workMost = std::max(workMost, took);
        if (++works == 3600) tell();
    }
    void flip() override
    {
        if (!video.flip()) theGame().quit = true, say("the TV refuses every picture: the game ends");
        alive();
    }
    void tell()                                  // once a minute, and at the end
    {
        if (works) say("%d pictures: %.2f ms of work each, %.2f ms at most", works, workSum / works * 1e3, workMost * 1e3);
        works = 0, workSum = workMost = 0;
    }

    bool ended() override
    {
        const double now = seconds();
        if (theGame().quit) return true;
        if (now - seen > ALONE_SECONDS) { say("no controller for %d seconds: the game ends", ALONE_SECONDS); return true; }
        if (RUN_SECONDS && now - began > RUN_SECONDS) { say("%d seconds are over: the game ends", RUN_SECONDS); return true; }
        return false;
    }
};

static Ps5 ps5;
static uint32_t quiet, silent, closing;          // the sound must end, and has; the program is at its end

// Where the sound goes: the controller's speaker, or the TV when /data/island/sound.txt says "tv" or the speaker is refused.
static bool soundOnTv()
{
    char word[3] = "";
    if (FILE *f = fopen(SAVES "/sound.txt", "rb")) {
        if (!fgets(word, sizeof word, f)) word[0] = 0;
        fclose(f);
    }
    return !strcmp(word, "tv");
}

static void *playSound(void *)
{
    enum { GRAIN = 1024 };                       // 21 ms
    static int16_t samples[2][2 * GRAIN];        // in turn: the port may still read the last one
    static int16_t mono[2][GRAIN];
    static Speaker speaker;
    int32_t error = calls.out_init ? calls.out_init() : PAD_NO_CALL, user = 0;  // says so when it was done before; the open decides
    const bool can = calls.out_open && calls.out_play && calls.out_close;
    bool tv = !can || soundOnTv() || !calls.user_foreground || calls.user_foreground(&user) < 0, told = false;
    while (!__atomic_load_n(&quiet, __ATOMIC_ACQUIRE)) {
        int32_t port = !can ? PAD_NO_CALL : tv ? calls.out_open(0xff, 0, 0, GRAIN, SOUND_RATE, SOUND_STEREO)
                                               : calls.out_open(user, SOUND_SPEAKER, 0, SOUND_GRAIN, SOUND_RATE, SOUND_MONO);
        if (port < 0 && !tv && !told) { say("the controller's speaker: 0x%08x, so the TV", (unsigned)port), tv = true; continue; }
        if (port < 0 && tv) { say("no sound: 0x%08x", (unsigned)port); break; }
        if (port >= 0 && !told) say("sound on the %s", tv ? "TV" : "controller"), told = true;
        int refused = 0;
        for (int turn = 0; port >= 0 && refused < 40 && !__atomic_load_n(&quiet, __ATOMIC_ACQUIRE); turn ^= 1) {
            sound.fill(samples[turn], GRAIN);
            if (tv) error = calls.out_play(port, samples[turn]);  // waits until there is room
            else {
                speaker.mix(samples[turn], mono[turn], GRAIN);
                error = 0;
                for (int at = 0; at < GRAIN && error >= 0; at += SOUND_GRAIN) error = pad_send_sound(&calls, port, SOUND_SPEAKER, mono[turn] + at);
            }
            if (error < 0 && !refused++) say("sceAudioOutOutput: 0x%08x", (unsigned)error);
            if (error < 0) sceKernelUsleep(21333);   // a refused grain does not wait by itself
            else refused = 0;
        }
        if (port >= 0) pad_close_sound(&calls, port);
        if (refused >= 40 && tv) { say("the sound was given up"); break; }
        for (int i = 0; i < 100 && !__atomic_load_n(&quiet, __ATOMIC_ACQUIRE); i++) sceKernelUsleep(20000);  // the controller is away: again in 2 s
    }
    __atomic_store_n(&silent, 1, __ATOMIC_RELEASE);
    return nullptr;
}

static bool start(void *(*work)(void *), const char *what)
{
    pthread_t thread;
    pthread_attr_t how;
    pthread_attr_init(&how);
    pthread_attr_setstacksize(&how, 512 << 10);
    const int error = pthread_create(&thread, &how, work, nullptr);
    pthread_attr_destroy(&how);
    if (error) say("no thread for the %s: %d", what, error);
    else pthread_detach(thread);
    return !error;
}

// Ends the program when no picture comes any more, also while it closes everything. Nothing is closed then: that could hang too.
static void *watch(void *)
{
    uint32_t last = 0;
    double since = clockNow();
    for (;;) {
        const timespec pause = {0, 100000000};
        nanosleep(&pause, nullptr);
        const uint32_t now = __atomic_load_n(&pictures, __ATOMIC_RELAXED) + __atomic_load_n(&closing, __ATOMIC_RELAXED);
        if (now != last) last = now, since = clockNow();
        if (clockNow() - since < STUCK_SECONDS) continue;
        say("nothing moves for %d seconds: leaving", STUCK_SECONDS);
        leave(5);
    }
}

// The program failed, or somebody ends it. The graphics chip is idle already (leave_on_signals).
static void failed(int number)
{
    say("signal %d: leaving", number);
    if (ps5.feel.on) pad_quiet(&calls, ps5.pad);
}

int main(int count, char **words)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    const bool slot = in_app_slot(count, words);
    mkdir(SAVES, 0755);                          // it may be there
    const bool folder = log_open(SAVES "/log.txt");
    say("started, app slot %d", slot);
    if (!slot) say("not started in the app slot: the screen and the controller are not ours to use"), leave(1);
    if (!folder) say("cannot write in " SAVES ": nothing will be saved");
    signal(SIGPIPE, SIG_IGN);
    leave_on_signals(6, failed);
    if (!start(watch, "watch")) leave(2);        // without it a call that hangs would hang the app
#ifdef LIGHT
    if (!ps5.light.open(theGame(), clockNow())) say("light: the old picture instead");
#endif
    if (!ps5.video.open()) ps5.video.close(), leave(3);

    pad_load(&calls, missing);
    if (calls.user_init) calls.user_init(nullptr);  // says so when it was done before
    if (calls.pad_init) calls.pad_init();

    Game &game = theGame();
    game.canQuit = true;
    ps5.touchWas = 1;                            // a little, until the player says otherwise
    if (FILE *f = fopen(SAVES "/rumble.txt", "rb")) {
        const int c = fgetc(f);
        if (c >= '0' && c <= '2') ps5.touchWas = c - '0';
        fclose(f);
    }
    if (mind::Mind *mind = newMind()) {
        static MindVoice voice(*mind, folder ? SAVES "/memory" : "");
        ps5.voice = &voice, game.voice = &voice;
    }
#ifdef KEEP_TALKS
    if (folder) talkLog.path = SAVES "/talks.jsonl", say("TALKS=1: what players say and the answers are kept as text in %s", talkLog.path.c_str());
#endif
#ifdef HEARING
#ifdef KEEP_TALKS
    gameEars.ears.told = [](const char *how, const std::string &words, float speech, float sure, double seconds, double took) { talkLog.heard(how, words, speech, sure, seconds, took); };
#endif
    // small.bin is the better and slower model; without it hearing.bin.
    const char *const model = access("/data/beak/small.bin", R_OK) ? "/data/beak/hearing.bin" : "/data/beak/small.bin";
    if (gameEars.ears.open(model, calls, say)) game.ears = &gameEars, say("hearing with %s", model);
#endif
    const bool playing = start(playSound, "sound");
    ps5.began = ps5.seen = ps5.seconds();
    play(ps5, game, sound);

    ps5.tell();
    __atomic_store_n(&closing, 1, __ATOMIC_RELAXED);
    if (game.screen != TITLE && !game.save()) say("the game was not saved");
    if (ps5.voice) say("%d answers from the mind", ps5.voice->answers), ps5.voice->rest();
#ifdef HEARING
    game.ears = nullptr, gameEars.ears.close();
#endif
    ps5.feel.close();
    if (ps5.ours && calls.pad_close) {
        const int32_t error = calls.pad_close(ps5.pad);
        if (error < 0) say("scePadClose: 0x%08x", (unsigned)error);
    }
    __atomic_store_n(&quiet, 1, __ATOMIC_RELEASE);
    for (int i = 0; playing && i < 200 && !__atomic_load_n(&silent, __ATOMIC_ACQUIRE); i++) sceKernelUsleep(5000);
    ps5.video.close();
    leave(ps5.video.refused >= Video::MOST_REFUSED ? 4 : 0);
}
