// A long talk with one villager: how many tokens are read after each question. test_long_talk MODEL_FOLDER MEMORY_FOLDER QUESTIONS
// The game's own requests, mind_voice.h, mind_model.h and engine.h with the real bundle and vocabulary; only the chip is made up
// (test_mind_chip.h). It takes 3 ms a token, on a clock that runs SPEED times too fast. Made by test_long_talk.py.
#include <stdarg.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "sound.h"
#include "view.h"
#include "mind_voice.h"
#include "../apps/mind/mind_model.h"
#include "test_mind_chip.h"

using namespace isle;
enum { SPEED = 10 };
static int tokensRead = -1, tokensAll;
static float waited;
extern "C" void say(const char *format, ...)
{
    char line[600];
    va_list all;
    va_start(all, format);
    vsnprintf(line, sizeof line, format, all);
    va_end(all);
    if (const char *at = strstr(line, "first words after")) sscanf(at, "first words after %f s, %d of %d", &waited, &tokensRead, &tokensAll);
    else puts(line);
}

static Chip chip;
static uint8_t *pool[2];

static double seconds()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return SPEED * (t.tv_sec + t.tv_nsec * 1e-9);
}

int main(int, char **word)
{
    const std::string folder = word[1];
    Machine machine = Machine();
    if (!chip.open(folder) || !engine::Engine::needs(word[1], machine.size, 7)) return puts("no bundle"), 1;
    for (int i = 0; i < 2; i++) {
        pool[i] = (uint8_t *)mmap(NULL, machine.size[i], PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        machine.address[i] = 0x400000000ull * (i + 1);
    }
    machine.write = [](void *, Pool p, uint64_t at, const void *from, size_t n) { memcpy(pool[p] + at, from, n); return true; };
    machine.read = [](void *, Pool p, uint64_t at, void *to, size_t n) { memcpy(to, pool[p] + at, n); return true; };
    machine.load = [](void *, Pool, uint64_t, const char *, uint64_t, uint64_t) { return true; };   // this chip needs no weights
    machine.submit = [](void *, uint64_t at, uint32_t n, uint32_t) { usleep(18000 / SPEED); return chip.run(pool[CACHED], pool[GPU], at, n); };
    machine.rest = [](void *) { return 0; };
    static mind::Model mind(machine);
    tokens::Tokens vocabulary;
    char none[8];
    if (!vocabulary.open((folder + "/mind.vocab").c_str()) || !mind.open(word[1])) return puts("no vocabulary"), 1;
    while (mind.poll(none, sizeof none).status == mind::LOADING) usleep(1000);

    Game game(word[2]);
    game.screen = TALK, game.c.who = 1, strcpy(game.s.id, "talk");
    MindVoice voice(mind, word[2]);
    game.voice = &voice;
    printf("%s, %d people kept\n", ID[1], mind.people());
    for (int i = 0; i < atoi(word[3]); i++) {
        const std::string n = std::to_string(i);
        chip.script = vocabulary.encode("Aye, number " + n + " was a cold one out past the " + n + " rocks, and I did not like the look of that water. You could ask Bea about it, she was up late with her lamp.\n[mood=" + (i % 3 ? "0" : "1") + "] [face=calm]", true);
        for (const double end = seconds() + 5; seconds() < end; usleep(500)) voice.tick(seconds());
        game.expectWords();                     // the keyboard opens
        for (const double end = seconds() + 0.5; seconds() < end; usleep(500)) voice.tick(seconds());
        game.c.own = true;                      // typed, not chosen
        Request r = game.request("What did you see from the pier on night number " + n + ", when my boat broke?");
        game.c.own = false, r.talk = i + 1, tokensRead = -1;
        voice.send(r);
        std::vector<Piece> pieces;
        for (bool over = false; !over; usleep(500)) {
            voice.tick(seconds()), voice.take(pieces);
            for (const Piece &p : pieces) {
                over |= p.end;
                if (p.end) game.s.mood[1] = std::min(5, game.s.mood[1] + p.mood);
            }
        }
        printf("question %d: %d of %d tokens read, %.2f s\n", i + 1, tokensRead, tokensAll, waited);
    }
    voice.rest();
}
