// A hostile or cut-off voice cannot break Island's talk: the game goes on, a face stays valid,
// and the villager always says a printable line of its own when the voice gave nothing usable.
// Built by tests/test_voice_fuzz.py. Reads a save folder and prints one line of results.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../apps/island/game.h"

using namespace isle;

#define CHECK(what) do { if (!(what)) { fprintf(stderr, "line %d: not true: %s\n", __LINE__, #what); return 1; } } while (0)

struct Feed : Voice {
    std::vector<Piece> out;
    int sent = 0, dropped = 0;
    void send(const Request &) override { sent++; }
    void forget(const std::string &) override {}
    void take(std::vector<Piece> &to) override { to.swap(out); }
    void drop() override { dropped++; }
};

static Piece piece(int talk, const std::string &text, bool end, bool model)
{
    Piece p;
    p.talk = talk, p.text = text, p.end = end, p.model = model;
    return p;
}

static bool clean(const std::string &s)
{
    if (s.size() > MOST_WORDS + 100) return false;
    for (unsigned char c : s) if (c < 32 || c >= 127) return false;
    return true;
}

static int one(Game &g, Feed &f, const std::string &fallback)
{
    g.say("hello", fallback);
    CHECK(f.sent > 0 && g.c.waiting && g.c.talk > 0);
    return g.c.talk;
}

int main(int, char **argv)
{
    const std::string dir = argv[1];
    Game g(dir);
    Feed f;
    g.voice = &f;
    g.open(OTTO);
    const std::string fallback = "Good day to you. The nets are drying.";

    // Mumbling text without tags: kept as speech, model flag stays true, no action, no crash.
    {
        const int talk = one(g, f, fallback);
        f.out = {piece(talk, "Mm, well, you know how it is.", true, true)};
        g.hear(1);
        CHECK(!g.c.waiting && g.c.model && g.c.line == "Mm, well, you know how it is.");
        CHECK(clean(g.c.line));
    }
    // Model end without text, or text that sanitises to nothing: the game's own line.
    for (const std::string &bad : {std::string(""), std::string(" \t\n\0\x01\x7f", 6), std::string("\xff\xfe\xc3", 3)}) {
        const int talk = one(g, f, fallback);
        f.out = {piece(talk, bad, true, true)};
        g.hear(1);
        CHECK(!g.c.waiting && !g.c.model && g.c.line == fallback && clean(g.c.line));
    }
    // Written end with text already streamed: the game's own line, not the cut sentence.
    {
        const int talk = one(g, f, fallback);
        f.out = {piece(talk, "Half a li", false, false), piece(talk, "ne", true, false)};
        g.hear(1);
        CHECK(!g.c.waiting && !g.c.model && g.c.line == fallback && clean(g.c.line));
    }
    // Endless stream: it times out and uses its written line.
    {
        const int talk = one(g, f, fallback);
        f.out = {piece(talk, "Half a li", false, false)};
        g.hear(1);
        CHECK(g.c.waiting);
        for (int i = 0; i < (int)(MOST_THOUGHT * 2) + 2; i++) g.hear(1);
        CHECK(!g.c.waiting && !g.c.model && g.c.line == fallback && f.dropped == 1);
    }
    // Hostile fields: huge text, controls, non-ASCII, many actions, wild mood and face, bad talk numbers.
    {
        const int talk = one(g, f, fallback);
        Piece many = piece(talk + 99, "wrong talk", true, true);
        Piece ugly = piece(talk, std::string(70000, 'x') + "\n\x01\xff", false, true);
        ugly.act = "give_twine";
        ugly.mood = 2147483647;
        ugly.face = 999;
        ugly.heard = std::string(500, 'h');
        Piece act2 = piece(talk, "", false, true);
        act2.act = "give_twine";
        act2.mood = -2147483647 - 1;
        act2.face = -7;
        Piece done = piece(talk, "", true, true);
        done.act = "trust";
        done.face = HAPPY;
        f.out = {many, ugly, act2, done};
        g.hear(1);
        CHECK(!g.c.waiting && g.c.model && clean(g.c.line));
        CHECK(g.c.line.size() <= MOST_WORDS);
        CHECK(g.c.feel >= 0 && g.c.feel < FEELS);
        CHECK(g.c.heard.size() <= MOST_HEARD);
        CHECK(g.s.mood[OTTO] >= -5 && g.s.mood[OTTO] <= 5);
    }
    // Random pieces with random fields, in random order, always end with an end piece.
    uint32_t rng = 7;
    const auto roll = [&] { rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5; return rng; };
    for (int round = 0; round < 300; round++) {
        const int talk = one(g, f, fallback);
        const int count = 1 + roll() % 8;
        f.out.clear();
        for (int k = 0; k < count; k++) {
            std::string text;
            const int n = roll() % 40;
            for (int j = 0; j < n; j++) text += (char)(roll() % 256);
            Piece p = piece(roll() % 5 ? talk : talk + 1, text, false, roll() & 1);
            if (roll() % 3 == 0) p.act = (roll() & 1) ? "give_twine" : (roll() & 1 ? "trust" : "give_lens");
            p.mood = (int)roll();
            p.face = (int)(roll() % 20) - 5;
            if (roll() % 4 == 0) p.heard = std::string(roll() % 90, 'h');
            f.out.push_back(p);
        }
        Piece end = piece(talk, (roll() & 1) ? " A line from the model." : "", true, roll() & 1);
        end.face = (int)(roll() % 20) - 5;
        end.mood = (int)roll();
        end.act = (roll() & 1) ? "trust" : "bad_action";
        f.out.push_back(end);
        g.hear(1);
        CHECK(!g.c.waiting && clean(g.c.line) && !g.c.line.empty());
        CHECK(g.c.feel >= 0 && g.c.feel < FEELS);
        CHECK(g.s.mood[OTTO] >= -5 && g.s.mood[OTTO] <= 5);
        CHECK(g.c.heard.size() <= MOST_HEARD);
    }
    puts("ALL WELL");
    return 0;
}
