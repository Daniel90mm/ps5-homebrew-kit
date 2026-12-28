// The words you say into the controller's microphone while you hold a button. One thread reads the microphone and works out the
// words when you let go, so no frame ever waits. The sound stays in memory and is overwritten; nothing is written or sent.
//
//   static Ears ears;                                   // static storage: its thread uses it
//   ears.open("/data/beak/hearing.bin", calls, say);    // calls: of pad.h, loaded
//   each frame: ears.near(a talk goes on); ears.hold(the button is down);
//               switch (ears.heard(words)) ...          // once for each time the button came up; ears.drop() forgets the last one
//   ears.close();                                       // before the program ends
#pragma once
#include <pthread.h>
#include <time.h>
#include <atomic>
#include <string>
#include <vector>
#include "../dualsense/pad.h"
#include "whisper.h"

// Names as they are written, so that they are heard as names and not as other words.
#define EARS_NAMES "Mira, Otto, Bea, Sten, Pip, Kiko, Ida, the lighthouse, the lens."

class Ears {
public:
    enum State { OFF, READY, LISTENS, WORKS };           // OFF: no model, no microphone, muted, or no talk goes on
    enum Heard { NOT_YET, WORDS, SLIP, SILENCE, UNSURE };   // SLIP: too short to be words. SILENCE: the microphone gave nothing.
    enum { MOST_SECONDS = 15, THREADS = 5, TAIL = 8, LEAD = 16 };   // grains of 16 ms that still count after the button, and before it

    typedef void (*Say)(const char *format, ...);

#ifdef KEEP_TALKS
    // Told of every recording with what was heard, also when it was not sure; on the microphone's thread. Set it before open.
    void (*told)(const char *how, const std::string &words, float speech, float sure, double seconds, double took) = nullptr;
#endif

    bool open(const char *model, const PadSystem &system, Say tell)
    {
        if (started) close();
        leaving = false, gone = false, fresh = false, wasted = false, held = false, pressed = false, wanted = false;
        now = OFF, loud = 0, how = NOT_YET, found.clear(), port = -1;
        path = model, calls = system, say = tell;
        pthread_attr_t how_;
        pthread_attr_init(&how_);
        pthread_attr_setstacksize(&how_, 1 << 20);
        const int error = pthread_create(&thread, &how_, enter, this);
        pthread_attr_destroy(&how_);
        if (error) say("no thread for the microphone: %d", error);
        return started = !error;
    }
    void near(bool on) { wanted = on; }
    void hold(bool on) { if (on && !held) wasted = false, pressed = true; held = on; }
    void drop() { wasted = true, held = false, pressed = false; }         // until the button goes down again: nothing of it is told
    State state() const { return (State)now.load(); }
    float level() const { return loud; }                 // 0 to 1, of the last 16 ms

    Heard heard(std::string &words)
    {
        if (!fresh.load(std::memory_order_acquire)) return NOT_YET;
        const Heard as = wasted ? NOT_YET : how;
        words = found;
        fresh.store(false, std::memory_order_release);
        return as;
    }

    // Waits up to a second. The microphone's read can hang when the controller goes away; the thread is left alone then.
    void close()
    {
        leaving = true;
        for (int i = 0; started && !gone && i < 100; i++) pause(10);
        if (started && gone) pthread_join(thread, nullptr);
        else if (started) say("the microphone did not close in a second");
        started = false;
        now = OFF, loud = 0;
    }

    int silent() const { return quiet; }                 // the system's reason for silence: 1 no microphone, 2 something else goes first, 4 muted, 0 none

private:
    const char *path = "";
    PadSystem calls = {};
    Say say = nullptr;
    pthread_t thread = {};
    bool started = false;
    std::atomic<bool> wanted{false}, held{false}, pressed{false}, leaving{false}, gone{false}, fresh{false}, wasted{false};
    std::atomic<int> now{OFF}, quiet{0};
    std::atomic<float> loud{0};
    std::string found;                                   // the reader's while fresh, else the thread's; and how it went
    Heard how = NOT_YET;
    int32_t port = -1;
    // The kinds of microphone port. On our PS5 (26 December 2026) voice chat answered "2, something else goes first"; general gave the words.
    static constexpr uint32_t TYPES[] = {MIC_GENERAL, MIC_VOICE_CHAT, 5 /* voice recognition */};
    int kind = 0, changes = 0;
    double opened = 0;
    size_t lead = 0;                                     // so much of the sound is from before the button

    static void pause(int ms) { const timespec t = {0, ms * 1000000L}; nanosleep(&t, nullptr); }
    static double seconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
    static void *enter(void *self) { ((Ears *)self)->live(); ((Ears *)self)->gone = true; return nullptr; }

    void openPort(bool &told)
    {
        int32_t user = 0, error = calls.user_foreground ? calls.user_foreground(&user) : PAD_NO_CALL;
        if (error >= 0) error = port = calls.mic_open(user, TYPES[kind], 0, MIC_GRAIN, MIC_RATE, MIC_MONO);
        if (error < 0) port = -1;
        opened = seconds();
        if (!told) say(error < 0 ? "the microphone was refused: 0x%08x" : "microphone open: %d", (unsigned)error), told = true;
    }
    void closePort() { if (port >= 0) calls.mic_close(port); port = -1; }

    void live()
    {
        Whisper ears;
        const double start = seconds();
        if (!calls.mic_open || !calls.mic_read || !calls.mic_close) { say("a microphone call is missing: no talking"); return; }
        if (!ears.open(path, THREADS)) { say("no talking: %s", ears.error); return; }
        say("the ears are ready after %.0f ms", (seconds() - start) * 1e3);
        if (calls.mic_init) calls.mic_init();            // says so when it was done before; the open decides
        std::vector<float> sound;
        sound.reserve(MOST_SECONDS * MIC_RATE + MIC_GRAIN);
        std::vector<float> before;                       // the last quarter of a second: many begin to speak as they press
        bool told = false, broken = false;
        double retry = 0;
        for (int tail = 0; !leaving;) {
            if (!wanted && !tail) { closePort(), sound.clear(), before.clear(), pressed = false, now = OFF, loud = 0, retry = 0; pause(5); continue; }
            if (port < 0) {
                if (seconds() < retry) { now = OFF; pause(5); continue; }
                retry = seconds() + 2;
                openPort(told);
                if (port < 0) { tail = 0; continue; }
            }
            int16_t grain[2 * MIC_GRAIN] = {};           // twice the room: that it is one channel is not proven
            const int32_t error = calls.mic_read(port, grain);
            if (error < 0) {
                if (!broken) say("sceAudioInInput: 0x%08x", (unsigned)error), broken = true;
                closePort(), sound.clear(), tail = 0, now = OFF;
                continue;
            }
            int most = 0;
            for (int i = 0; i < MIC_GRAIN; i++) most = grain[i] > most ? grain[i] : -grain[i] > most ? -grain[i] : most;
            loud = (float)most / 32768;
            const bool room = sound.size() < MOST_SECONDS * MIC_RATE;
            const bool tapped = pressed.exchange(false);
            if ((held || (tapped && !wasted)) && room) tail = TAIL;
            else if (tail) tail--;
            if (tail) {
                now = LISTENS;
                if (sound.empty()) sound = before, lead = before.size(), before.clear();
                for (int i = 0; i < MIC_GRAIN; i++) sound.push_back((float)grain[i] / 32768);
                continue;
            }
            for (int i = 0; i < MIC_GRAIN; i++) before.push_back((float)grain[i] / 32768);
            if (before.size() > LEAD * MIC_GRAIN) before.erase(before.begin(), before.begin() + MIC_GRAIN);
            if (!sound.empty() && !fresh.load(std::memory_order_acquire)) {
                now = WORKS;
                hear(ears, sound);
                sound.clear();
                while (held && !leaving && !room) pause(5);     // too long: the button must come up first
            }
            const int state = calls.mic_silent ? calls.mic_silent(port) : 0;
            if (state != quiet) say("the microphone's silent state: %d (0 sound, 1 no microphone, 2 something else goes first, 4 muted), port type %u", state, TYPES[kind]), quiet = state;
            now = state ? OFF : READY;
            if (state == 2 && seconds() - opened > 1.5) {    // never around the player's mute, which is 4
                kind = (kind + 1) % 3;
                if (changes++ < 4) say("trying port type %u", TYPES[kind]);
                closePort(), retry = 0;
            }
        }
        closePort();
        now = OFF, loud = 0;
    }

    void hear(Whisper &ears, const std::vector<float> &sound)
    {
        const double start = seconds();
        found.clear();
        if (wasted) return;
        float most = 0;
        for (const float one : sound) most = std::max(most, one < 0 ? -one : one);
        how = sound.size() - lead <= MIC_RATE * 3 / 10 + TAIL * MIC_GRAIN ? SLIP : most <= 0.002f ? SILENCE : UNSURE;   // under 0.3 s: the finger slipped
        if (how == UNSURE) {
            ears.hear(sound.data(), sound.size(), Whisper::ENGLISH, found, EARS_NAMES, 8);
            if (ears.understood() && !found.empty()) how = WORDS;
        }
        static const char *const NAME[] = {"", "words", "too short", "silence", "not sure"};
#ifdef KEEP_TALKS
        if (told) told(NAME[how], found, ears.speech, ears.sure, (double)sound.size() / MIC_RATE, seconds() - start);
#endif
        if (how != WORDS) found.clear();
        say("heard %.1f s, loudest %.3f, in %.0f ms, speech %.2f, sure %.2f: %s", (double)sound.size() / MIC_RATE, most, (seconds() - start) * 1e3, ears.speech, ears.sure, NAME[how]);
        fresh.store(true, std::memory_order_release);
    }
};
