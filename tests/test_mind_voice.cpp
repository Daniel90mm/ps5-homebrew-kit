// Tests what apps/island-ps5/mind_voice.h reads before anybody asks: test_mind_voice FOLDER   (made by test_mind_voice.py)
#include <stdio.h>
#include <stdlib.h>
#include "story.h"
#include "../apps/island-ps5/mind_voice.h"

using namespace isle;
#define CHECK(what) do { if (!(what)) { printf("line %d: not true: %s\n", __LINE__, #what); exit(1); } } while (0)

extern "C" void say(const char *, ...) {}         // the log
typedef std::vector<std::pair<int, std::string>> Text;

struct Ears : mind::Mind {
    Text ahead, asked;
    int reads = 0, prepared = 0;                 // polls until the text ahead is read; calls of prepare
    int keeps = 7;
    bool answering = false;
    static Text text(const mind::Turn *turns, int count)
    {
        Text all;
        for (int i = 0; i < count; i++) all.push_back({turns[i].role, turns[i].text});
        return all;
    }
    bool open(const char *) override { return true; }
    bool ask(const mind::Turn *turns, int count, int) override { asked = text(turns, count), reads = 0; return answering = true; }
    size_t letters = 1 << 30;                    // more do not fit
    bool prepare(const mind::Turn *turns, int count, int room) override
    {
        size_t n = 0;
        for (int i = 0; i < count; i++) n += strlen(turns[i].text);
        if (n + room > letters) return false;
        ahead = text(turns, count), reads = 3, prepared++;
        return true;
    }
    int people() const override { return keeps; }
    mind::News poll(char *to, size_t) override
    {
        mind::News news;
        to[0] = 0, news.status = mind::READY;
        if (answering) strcpy(to, "Good day.\n[mood=1]"), news.bytes = strlen(to), news.finished = true, answering = false;
        else if (reads) news.ahead = --reads > 0;
        return news;
    }
    void stop() override {}
    float speed() const override { return 0; }
    const char *error() const override { return ""; }
};

static double now = 0;
static void wait(MindVoice &voice, double seconds)
{
    std::vector<Piece> pieces;
    for (const double end = now + seconds; now < end; now += 1 / 60.0) voice.tick(now), voice.take(pieces);
}

// The text read ahead is all of the question but the player's words.
static bool fits(const Ears &m)
{
    return m.ahead.size() + 1 == m.asked.size() && std::equal(m.ahead.begin(), m.ahead.end(), m.asked.begin());
}

int main(int, char **word)
{
    Ears m;
    MindVoice voice(m, word[1]);
    // Nobody talks: each fixed part once, then rest.
    wait(voice, 5);
    CHECK(m.prepared == 7 && m.ahead.size() == 1);

    // She comes near, once: the fixed part and what was said. Then the question, and after it the next.
    Request r;
    r.who = "mira", r.save = "one", r.said = "Hello", r.knows = {"It rains."}, r.may = {"tell say what you saw"};
    r.about = {"otto the fisher"}, r.claims = {"drowned is dead at sea"};
    for (int i = 0; i < 9; i++) voice.near(r.who, r.save), wait(voice, 0.1);
    CHECK(m.prepared == 8 && m.ahead.size() == 1 && m.ahead[0].second.find("Mira") != std::string::npos);
    r.talk = 1, voice.send(r), wait(voice, 0.5);
    CHECK(m.asked.size() == 4 && m.asked[0] == m.ahead[0] && m.prepared == 9);
    r.talk = 2, r.mood++, r.said = "How are you?";
    voice.send(r), wait(voice, 0.01);
    CHECK(fits(m) && m.asked.size() == 6);
    wait(voice, 0.5);

    // What the game expects wins over the guess, also when it is said twice.
    r.mood = -3, r.knows = {"It is dry."}, r.said = "words";
    voice.expect(r), wait(voice, 0.5);
    r.talk = 3, r.said = "Is it?";
    voice.send(r), wait(voice, 0.01);
    CHECK(fits(m) && m.asked.size() == 8);
    // A long talk that does not fit any more: the text read ahead leaves out the same old words as the question.
    for (int i = 0; i < 4; i++) r.talk++, voice.send(r), wait(voice, 0.5);
    const size_t long_ = m.ahead.size();
    m.letters = 0;
    for (const auto &turn : m.ahead) m.letters += turn.second.size();
    m.letters += 230;                            // the room that ahead asks for, so one more exchange is too much
    r.talk++, voice.send(r), wait(voice, 0.5);
    CHECK(m.ahead.size() == long_ + 2 - 8);
    r.talk++, r.mood++, voice.send(r), wait(voice, 0.01);
    CHECK(fits(m));
    m.letters = 1 << 30, wait(voice, 0.5);
    voice.near("nobody", "one"), voice.near("mira", "../x"), wait(voice, 0.5);

    // A walk away in the first seconds, and long rest: nothing is read again and again.
    const int before = m.prepared;
    voice.near("otto", "one"), wait(voice, 60);
    CHECK(m.prepared == before + 1);

    // Interrupted before all were read: goes on when nobody has talked for a while, and ends with the last talk.
    Ears n;
    MindVoice other(n, word[1]);
    now = 0;
    wait(other, 0.1);
    CHECK(n.prepared > 0 && n.prepared < 7);
    r.talk++, other.send(r), wait(other, 1);
    const int talked = n.prepared;
    wait(other, 15);
    CHECK(n.prepared == talked);
    wait(other, 30);
    CHECK(n.prepared >= 8 && n.ahead.size() > 2);

    // Said through the microphone: remembered while the game runs, never in a file. What was typed is.
    Request s = r;
    s.save = "two", s.talk = 100, s.said = "typed one", voice.send(s), wait(voice, 0.5);
    s.talk++, s.said = "spoken secret", s.aloud = true, voice.send(s), wait(voice, 0.5);
    s.talk++, s.said = "typed two", s.aloud = false, voice.send(s), wait(voice, 0.01);
    CHECK(std::any_of(m.asked.begin(), m.asked.end(), [](const auto &turn) { return turn.second.find("spoken secret") != std::string::npos; }));
    wait(voice, 0.5);
    std::string kept;
    FILE *f = fopen((std::string(word[1]) + "/two/mira.txt").c_str(), "r");
    CHECK(f);
    for (int ch; (ch = fgetc(f)) != EOF;) kept += (char)ch;
    fclose(f);
    CHECK(kept.find("typed one") != std::string::npos && kept.find("typed two") != std::string::npos && kept.find("secret") == std::string::npos);

    // No room to keep anybody: only what the next question needs.
    Ears small;
    small.keeps = 0;
    MindVoice third(small, word[1]);
    wait(third, 60);
    CHECK(!small.prepared);
    puts("ALL WELL");
}
