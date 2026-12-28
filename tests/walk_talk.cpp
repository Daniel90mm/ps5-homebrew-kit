// Speaking to somebody while you walk, and the wishes that plain code grants (wish.h). test_walk_talk.py.
//   walk_talk FOLDER [PICTURES]     a folder for the save; and one PPM file for each screen, with names that begin like this
#include <stdio.h>
#include <stdlib.h>
#include "view.h"
using namespace isle;
#define CHECK(what) do { if (!(what)) { printf("line %d: not true: %s\n", __LINE__, #what); exit(1); } } while (0)

struct Mind : Voice {                            // says yes to all, and always wants to come along
    Request last;
    int talk = 0, sent = 0, expected = 0;
    bool waits = false;
    void send(const Request &r) override { last = r, talk = r.talk, waits = true, sent++; }
    void expect(const Request &r) override { expected += !r.said.empty(); }
    void take(std::vector<Piece> &out) override
    {
        if (!waits) return;
        Piece p;
        p.talk = talk, p.text = "Yes.", p.act = "come", p.end = p.model = true, out.push_back(p), waits = false;
    }
    void forget(const std::string &) override {}
    void drop() override { waits = false; }
};

struct Ear : Hearing {
    std::string words;
    Heard how = WORDS;
    bool open = false, down = false, ready = false;
    void near(bool on) override { open = on; }
    void hold(bool d) override { if (down && !d) ready = true; down = d; }
    void drop() override { down = ready = false; }
    State state() override { return !open ? OFF : down ? LISTENS : READY; }
    float level() override { return 0.1f; }
    Heard heard(std::string &w) override { if (!ready) return NOT_YET; ready = false, w = how == WORDS ? words : ""; return how; }
};

static Mind mind;
static Ear ear;
static Game *game;
static View view;
static const char *pictures;

static void pass(double seconds, void (*press)(Pad &) = nullptr, bool hold = false)
{
    for (int i = 0; i < seconds * 60; i++) {
        Pad p = Pad();
        if (press && (hold || !i)) press(p);
        game->step(p, 1 / 60.0f);
    }
}
static void picture(const char *name)
{
    if (!pictures) return;
    static uint32_t low[LOW_W * LOW_H];
    view.draw(*game, low);
    FILE *f = fopen((std::string(pictures) + name + ".ppm").c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", LOW_W, LOW_H);
    for (const uint32_t p : low) for (int k = 16; k >= 0; k -= 8) fputc(p >> k, f);
    fclose(f);
}
static void l2(Pad &p) { p.note = 6; }
static void circle(Pad &p) { p.circle = true; }

// On the island at ten, with nobody near but the one who is asked for, ahead of you by so much.
static void stand(Game &g, int who, float ahead)
{
    g.c = Conversation(), g.screen = PLAY, g.s.day = 10.0 / 24, g.notice.clear(), g.aloud = Aloud(), g.guide = g.addressed = -1;
    g.s.x = Game::centre(30), g.s.y = Game::centre(24);
    g.setView3d(true), g.yaw = 0;
    for (int i = 0; i < FOLK; i++) g.folk[i] = Actor(), g.folk[i].x = Game::centre(8), g.folk[i].y = Game::centre(20 + i), g.folk[i].aim = {8, 20 + i};
    if (who >= 0) g.folk[who].x = g.s.x + ahead, g.folk[who].y = g.s.y, g.folk[who].aim = Game::tile(g.folk[who].x, g.s.y);
    g.cards.clear();
    pass(0.1);
}
static void speak(const char *words, Hearing::Heard how = Hearing::WORDS)
{
    ear.words = words, ear.how = how;
    pass(0.6, l2, true);
}

int main(int count, char **word)
{
    if (count < 2) return 2;
    pictures = count > 2 ? word[2] : nullptr;
    static Game g(word[1]);
    game = &g;
    g.voice = &mind, g.ears = &ear;
    g.newGame(7);

    // A stranger knows who lives here too: without the list the mind made Sten a boat builder.
    const std::vector<std::string> known = g.knows(PIP);
    CHECK(g.stranger(PIP) && std::any_of(known.begin(), known.end(), [](const std::string &k) { return k.find("Sten, the old keeper") != std::string::npos && k.find("Pip,") == std::string::npos; }));

    // Somebody in front of you: she turns to you while you speak, and gets your words without a button and without a greeting.
    stand(g, MIRA, 60);
    speak("Good morning! Is the sea cold today?");
    CHECK(g.screen == PLAY && g.aloud.stage == Aloud::LISTENS && g.addressed == MIRA && g.folk[MIRA].act == B_GREET && g.folk[MIRA].face == 2);
    CHECK(mind.expected == 1 && !mind.sent);
    picture("listens");
    pass(0.3);
    CHECK(g.screen == TALK && g.c.who == MIRA && g.aloud.stage == Aloud::SHOWN && !mind.sent);
    picture("shown");
    pass(2);
    CHECK(mind.sent == 1 && mind.last.who == ID[MIRA] && mind.last.said == "Good morning! Is the sea cold today?" && mind.last.aloud && g.c.line == "Yes.");
    CHECK(g.s.follower == -1);                   // the model wanted to come, but nobody asked it to
    for (const std::string &one : mind.last.may) CHECK(one.compare(0, 5, "come "));
    pass(8);
    CHECK(g.screen == TALK);                     // it goes on until you leave
    picture("answer");
    // The answer begins at once: your spoken words are not spelled out a second time first.
    const char *const LONG = "I walked all the way around the island this morning, and I saw no boats at all. Did you see one?";
    speak(LONG), pass(0.3);
    CHECK(g.aloud.stage == Aloud::SHOWN && mind.sent == 1);
    for (int i = 0; i < 120 && mind.sent == 1; i++) pass(1 / 60.0);
    pass(0.2);
    CHECK(mind.sent == 2 && g.c.you == LONG && g.c.sung < 0 && g.c.shown > 0);
    mind.sent = 1;                               // the checks below count from here
    pass(3);
    pass(0.1, circle);
    CHECK(g.screen == PLAY);

    // Taken back: no word is said, and you are on your way again.
    stand(g, MIRA, 60), speak("Oh, never mind."), pass(0.3), pass(0.1, circle);
    CHECK(g.screen == PLAY && mind.sent == 1);

    // Behind your back, or too far: a friendly word. Right beside you: heard.
    for (const float where : {-60.0f, 120.0f}) {
        stand(g, MIRA, where), speak("Good morning.");
        CHECK(g.addressed == -1);
        if (where > 0) picture("alone");
        pass(0.3);
        CHECK(g.screen == PLAY && g.aloud.stage == Aloud::QUIET && mind.sent == 1 && g.notice.find("close enough to hear") != std::string::npos);
        if (where > 0) picture("nobody");
    }
    stand(g, MIRA, -15), speak("Good morning."), pass(3);
    CHECK(g.screen == TALK && mind.sent == 2);

    // Not understood: nothing happens. A tap of the button is still the pipe.
    for (const auto how : {Hearing::SILENCE, Hearing::UNSURE}) {
        stand(g, MIRA, 60), speak("Follow me.", how), pass(0.3);
        CHECK(g.screen == PLAY && g.aloud.stage == Aloud::SORRY && g.s.follower == -1);
        pass(4);
        CHECK(g.screen == PLAY && g.aloud.stage == Aloud::QUIET && mind.sent == 2);
    }
    stand(g, -1, 0), g.everWhistled = false, speak("", Hearing::SLIP), pass(0.1);
    CHECK(g.screen == PLAY && g.everWhistled && g.aloud.stage == Aloud::QUIET);

    // "Follow me": not a stranger; then she comes, and the talk ends by itself. Who walks with you hears you behind your back.
    stand(g, OTTO, 60), speak("Otto, follow me."), pass(3);
    CHECK(g.s.follower == -1 && mind.last.knows.back().find("do not know them yet") != std::string::npos);
    stand(g, MIRA, 60), speak("Hello Mira. Can you come with me, please?"), pass(3);
    CHECK(g.s.follower == MIRA && mind.last.knows.back().find("coming now") != std::string::npos);
    pass(5);
    CHECK(g.screen == PLAY);
    stand(g, MIRA, -60), speak("Wait here."), pass(3);
    CHECK(g.s.follower == -1);
    stand(g, MIRA, 60), speak("Don't come with me."), pass(3);
    CHECK(g.s.follower == -1);
    stand(g, MIRA, 60), speak("Otto, come with me."), pass(3);
    CHECK(g.s.follower == -1);                   // she is not Otto

    // The way: Kiko flies ahead until you are there, also when nobody else is near. By name he always hears you.
    stand(g, -1, 0), speak("Where is the lighthouse?"), pass(3);
    CHECK(g.c.who == PARROT_ID && g.guide >= TO_PLACE);
    pass(5);
    CHECK(g.screen == PLAY && g.guide >= TO_PLACE);
    pass(2);
    Spot next;
    const Spot light = PLACES[g.guide - TO_PLACE].at;
    CHECK(g.world.way(Game::tile(g.kiko.x, g.kiko.y + 18), light, next) == g.world.way(Game::tile(g.s.x, g.s.y), light, next) - 3);
    picture("way");
    g.s.x = Game::centre(31), g.s.y = Game::centre(10), pass(0.2);
    CHECK(g.guide == -1 && g.notice.find("lighthouse") != std::string::npos);
    stand(g, MIRA, 60), speak("Take me to Otto, please."), pass(3);
    CHECK(g.c.who == MIRA && g.guide == OTTO && !g.guideHome);
    stand(g, MIRA, 60), speak("Kiko, how are you?"), pass(3);
    CHECK(g.c.who == PARROT_ID && g.guide == -1);
    stand(g, -1, 0), g.s.x = Game::centre(g.finds[0].x) + 60, g.s.y = Game::centre(g.finds[0].y), speak("Kiko, fetch!"), pass(3);
    CHECK(g.c.who == PARROT_ID && g.kiko.mode == 1);
    pass(12);
    CHECK(g.screen == PLAY && g.s.shells == 1);

    // In the hours when the light is missed Kiko says nothing, and the game says so.
    stand(g, -1, 0), g.s.day = 1.0 / 24, mind.sent = 0, speak("Kiko, where are you?"), pass(0.3);
    CHECK(g.dead() && g.screen == PLAY && !mind.sent && g.notice.find("Nobody answers") != std::string::npos);

    // Without a model the written lines answer.
    g.voice = nullptr;
    stand(g, MIRA, 60), speak("Follow me."), pass(2);
    CHECK(g.s.follower == MIRA && g.c.line == DEAL[COME].line);
    g.voice = &mind;

    // What came through the microphone stands in no file. What was typed does.
    g.s.heard = "typed words", Below::overhear(g.s.below, "typed words");
    g.save();
    CHECK(g.text().find("typed words") != std::string::npos);
    stand(g, MIRA, 60), speak("My name is Rumpelstiltskin."), pass(3);
    CHECK(g.s.heard == "My name is Rumpelstiltskin." && g.s.below.said.back() == g.s.heard);
    g.s.lastNightHeard = g.s.heard;
    CHECK(g.save() && g.text().find("umpel") == std::string::npos && g.text().find("said typed words") != std::string::npos);
    g.openKeys(), g.aloud = Aloud(), pass(0.1), speak("Rumpel two"), pass(0.3);
    CHECK(g.screen == KEYS && g.c.typed == "Rumpel two");
    g.c.typed += " typed", pass(0.1, [](Pad &p) { p.options = true; }), pass(1);
    CHECK(g.s.heard == "Rumpel two typed" && mind.last.aloud && g.save());
    Saved read;
    CHECK(g.load(read) && read.heard.empty() && read.below.said.size() == 1);
    g.s.days = 3, g.newGame(8);
    CHECK(g.echo.heard.empty());
    puts("ALL WELL");
}
