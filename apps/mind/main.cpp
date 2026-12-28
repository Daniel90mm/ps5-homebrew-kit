// Asks the language model on the PS5 two fixed questions, without a laptop: the smallest use of mind.h, as a game would
// use it. Writes the answers, the speed and the temperature to the PS5's log and ends. Needs in /data/beak: mind.bundle and
// mind.vocab (model/bonsai_bundle.py, bonsai_vocab.py) and the model's two .beak files. build.sh builds it.
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#include "machine_ps5.h"
#include "mind_model.h"

#ifndef FOLDER
#define FOLDER "/data/beak"
#endif
enum { SECONDS = 90, FRAME_US = 16000, ALL_GOOD = 10, FAILED_HERE = 8, ENDED = 9 };        // SECONDS: then the last answer is stopped

static double seconds()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

template <class... T> static void say(const char *format, T... values)
{
    char line[400];
    snprintf(line, sizeof line, format, values...);
    machine_say(line);
}

// Frames of a game that draws nothing, until the mind is ready or its answer complete. False: it cannot go on.
static bool frames(mind::Model &m, std::string &answer, double until)
{
    double slowest = 0, first = 0;
    const double start = seconds();
    char text[256];
    for (mind::Status before = mind::CLOSED;;) {
        const double begun = seconds();
        const mind::News news = m.poll(text, sizeof text);
        slowest = std::max(slowest, seconds() - begun);
        answer += text;
        if (news.bytes && !first) first = seconds();
        if (news.status == mind::FAILED || news.finished || (news.status == mind::READY && before == mind::LOADING)) {
            say("%.2f s, first text after %.0f ms, slowest poll %.2f ms", seconds() - start, first ? (first - start) * 1e3 : 0, slowest * 1e3);
            return news.status != mind::FAILED;
        }
        before = news.status;
        if (seconds() > until) {
            if (before == mind::LOADING) return false;
            m.stop();
        }
        if (seconds() > until + 10) return false;
        usleep(FRAME_US);
    }
}

static int talk(const Machine &machine, double until)
{
    mind::Model m(machine);
    std::string answer;
    if (!m.open(FOLDER) || !frames(m, answer, until)) { say("the mind did not open: %s", m.error()); return FAILED_HERE; }
    say("loaded, %d C", machine_celsius());
    std::string said;
    mind::Turn turns[4] = {{mind::SYSTEM, "You are Runa, an old fisher on a small island. You answer in one or two short sentences."},
                           {mind::USER, "Good morning! Who are you?"}, {mind::ASSISTANT, ""}, {mind::USER, "What did you catch today?"}};
    for (int count = 2; count <= 4; count += 2) {
        if (count == 4) turns[2].text = said.c_str();
        answer.clear();
        if (!m.ask(turns, count, 80)) { say("not asked: %s", m.error()); return FAILED_HERE; }
        const bool fine = frames(m, answer, until);
        say("asked: %s", turns[count - 1].text);
        for (size_t at = 0; at < answer.size(); at += 200) say("answer: %s", answer.substr(at, 200).c_str());
        say("%.1f tokens a second, %d tokens of text, %d C", m.speed(), m.length(), machine_celsius());
        if (*m.error()) say("error: %s", m.error());
        if (!fine || *m.error() || answer.empty()) return FAILED_HERE;
        said = answer;
    }
    return ALL_GOOD;
}

int main(int count, char **words)
{
    const char *slot = getenv("BEAKLAB_APP_SLOT");
    bool app_slot = slot && *slot && *slot != '0';
    for (int i = 1; i < count; i++) app_slot |= !strcmp(words[i], "--app-slot");
    signal(SIGPIPE, SIG_IGN);
    machine_end_on_signals(ENDED);
    const double start = seconds();
    size_t need[2];
    Machine machine;
    if (!engine::Engine::needs(FOLDER, need)) {
        machine_say("no mind.bundle in " FOLDER);
        machine_end(FAILED_HERE);
    }
    say("needs %zu MB shared and %zu MB graphics memory", (need[CACHED] >> 20) + 1, (need[GPU] >> 20) + 1);
    void *const room = malloc(48 << 20);            // the vocabulary and the bundle's tables; new cannot say no
    if (!room) {
        machine_say("not 48 MB of ordinary memory");
        machine_end(FAILED_HERE);
    }
    free(room);
    machine_open(&machine, need[CACHED], need[GPU], SECONDS + 30, app_slot);
    const int code = talk(machine, start + SECONDS);
    machine_say(code == ALL_GOOD ? "ALL GOOD" : "FAILED");
    machine_end(code);
}
