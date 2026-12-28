// Speaks to a villager through the real loop of the game (platform.h), the real microphone thread and the real speech model, in
// real time. Only the controller, its microphone (a WAV, apps/dualsense/check.c) and the mind are played. tests/test_hearing.py.
// WAIT in the environment: the button goes down although the microphone is not ready.
//   test_hearing_game HEARING.BIN SECONDS_OF_SPEECH WHAT [PICTURE.ppm]     WHAT: send, now, cancel, stop, change, keys, below, wait (they still think),
//   walk (you are on your way, Mira is ahead), alone (the same, and nobody is near)
#include <stdarg.h>
#include <time.h>
#include "platform.h"
#include "feel.h"
#include "game_ears.h"
using namespace isle;

extern "C" {
void fake_microphone_starts(void);
void fake_all_back(void);
void say(const char *format, ...) { va_list v; va_start(v, format); vprintf(format, v); va_end(v); puts(""); }
}

struct Spy : Voice {
    int talk = 0, expected = 0;
    bool asked = false, thinks = false;
    std::string said;
    void send(const Request &r) override { talk = r.talk, asked = true; if (!r.said.empty()) said = r.said, printf("SAID TO %s: %s\n", r.who.c_str(), said.c_str()); }
    void take(std::vector<Piece> &out) override { if (!asked || thinks) return; Piece p; p.talk = talk, p.text = "I hear you.", p.end = p.model = true, out.push_back(p), asked = false; }
    void forget(const std::string &) override {}
    void drop() override { asked = false; }
    void expect(const Request &) override { expected++; }
};

struct Hand : Platform {
    Game &g;
    Sound &sound;
    Spy &spy;
    GameEars &ears;
    GameFeel feel;
    PadSystem &calls;
    std::string what;
    const char *picture;
    double speech, began = 0, press = 0, letGo = 0, shownAt = 0, worked = 0, from = 0;
    int frame = 0, step = 0, loudest = 0, lit = 0;
    Aloud::Stage last = Aloud::QUIET;

    Hand(Game &g_, Sound &s, Spy &v, GameEars &e, PadSystem &c, double len, const char *w, const char *p) : g(g_), sound(s), spy(v), ears(e), calls(c), what(w), picture(p), speech(len) {}
    double seconds() override { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
    Controls read() override
    {
        const double now = from = seconds();
        Controls c;
        frame++;
        if (frame == 1) began = now;
        if (frame == 5) {
            g.newGame(7), g.screen = PLAY, g.open(MIRA), spy.expected = 0;
            if (what == "wait" && !g.c.waiting) g.say("", "Hello.");   // first words to a stranger are written (no wait)
        }
        if (frame == 30 && what == "keys") g.openKeys(), spy.expected = 0;
        if (frame == 30 && what == "below") g.low.mode = M_CHOICE;
        if (frame == 59 && (what == "walk" || what == "alone")) {
            g.c = Conversation(), g.screen = PLAY, g.setView3d(true), g.yaw = 0, g.s.x = Game::centre(30), g.s.y = Game::centre(24), g.cards.clear();
            for (int i = 0; i < FOLK; i++) g.folk[i].x = Game::centre(8), g.folk[i].y = Game::centre(20 + i), g.folk[i].aim = {8, 20 + i};
            if (what == "walk") g.s.used[MIRA] |= 128, g.folk[MIRA].x = g.s.x + 60, g.folk[MIRA].y = g.s.y, g.folk[MIRA].aim = Game::tile(g.folk[MIRA].x, g.s.y);
        }
        if (frame == 1) spy.thinks = what == "wait";
        if (spy.thinks && !g.c.next.empty()) printf("WAITS: %s\n", g.c.next.c_str()), spy.thinks = false;
        if (frame < 60) return c;
        if (step == 0 && (ears.state() == Hearing::READY || getenv("WAIT")) && (!g.c.waiting || spy.thinks)) step = 1, press = now, fake_microphone_starts();
        if (step == 1) {
            c.buttons = B_L2;
            if (what == "stop" && now - press > speech / 2) c.buttons |= B_CIRCLE;
            if (now - press > speech + 0.1) step = 2, letGo = now;
        }
        if (step == 2 && g.aloud.stage == Aloud::SHOWN) {
            if (!shownAt) shownAt = now, printf("SHOWN after %.0f ms: %s\n", (now - letGo) * 1e3, g.aloud.words.c_str());
            if (now - shownAt > 0.3) c.buttons = what == "cancel" ? B_CIRCLE : what == "now" ? B_CROSS : what == "change" ? B_SQUARE : 0u;
        }
        return c;
    }
    void show(const uint32_t *low) override
    {
        int16_t s[1600];
        sound.fill(s, 800);
        if (g.aloud.stage == Aloud::LISTENS && g.aloud.time > 0.15f) for (const int16_t v : s) loudest = std::max(loudest, abs(v));
        lit += feel.on && feel.mood(g, sound) == DS_LIGHT_LISTEN;
        feel.frame(g, sound, 0, true);
        if (g.aloud.stage != last && picture && (g.aloud.stage == Aloud::SHOWN || g.aloud.stage == Aloud::SORRY)) save(low, ".words.ppm");
        if (picture && g.aloud.stage == Aloud::LISTENS && g.aloud.time > 0.8f && g.aloud.time < 0.82f) save(low, ".listens.ppm");
        if (g.aloud.stage == Aloud::QUIET && last == Aloud::WORKS && g.screen == PLAY) printf("NOTICE: %s\nHEARD: %s", g.notice.c_str(), g.mouth.c_str());
        if (g.aloud.stage == Aloud::SORRY && last != Aloud::SORRY) printf("SORRY: %s\n", g.aloud.words.c_str());
        last = g.aloud.stage;
        worked = std::max(worked, seconds() - from);
    }
    void save(const uint32_t *low, const char *end)
    {
        FILE *f = fopen((std::string(picture) + end).c_str(), "wb");
        fprintf(f, "P6 %d %d 255\n", LOW_W, LOW_H);
        for (int i = 0; i < LOW_W * LOW_H; i++) for (int k = 16; k >= 0; k -= 8) fputc(low[i] >> k, f);
        fclose(f);
    }
    void flip() override { const double left = began + frame / 60.0 - seconds(); if (left > 0) usleep((useconds_t)(left * 1e6)); }
    bool ended() override { return frame && (seconds() - began > speech + 12 || (step == 2 && (what != "wait" || !spy.said.empty()) && g.aloud.stage == Aloud::QUIET && seconds() - letGo > 2.5)); }
};

int main(int count, char **word)
{
    if (count < 4) return 2;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    static Game game("/nowhere/island");
    static Sound sound;
    static Spy spy;
    static GameEars ears;
    static PadSystem calls;
    pad_load(&calls, nullptr);
    calls.user_init(nullptr);
    if (!ears.ears.open(word[1], calls, say)) return 3;
    const int32_t pad = calls.pad_open(0x1234, 0, 0, nullptr);
    static Hand hand(game, sound, spy, ears, calls, atof(word[2]), word[3], count > 4 ? word[4] : nullptr);
    hand.feel.open(calls, 0x1234, pad);
    game.voice = &spy, game.ears = &ears, game.touch = 2;
    play(hand, game, sound);
    printf("END screen %d, typed: %s, heard: %s, read ahead %d, loudest while listening %d, light %d frames, follower %d, guide %d, longest frame %.1f ms\n", (int)game.screen, game.c.typed.c_str(),
           game.s.heard.c_str(), spy.expected, hand.loudest, hand.lit, game.s.follower, game.guide, hand.worked * 1e3);
    game.ears = nullptr;
    ears.ears.close();
    hand.feel.close();
    calls.pad_close(pad);
    fake_all_back();
}
