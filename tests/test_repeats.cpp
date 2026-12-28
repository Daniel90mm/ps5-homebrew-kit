// Answers of the PS5, 26 December 2026, letter by letter as the model wrote them: what the player sees and what is kept.
//   test_repeats FOLDER   (made by test_mind_voice.py)
#include <stdio.h>
#include <stdlib.h>
#include "story.h"
#include "../apps/island-ps5/mind_voice.h"
using namespace isle;
extern "C" void say(const char *, ...) {}

struct Parrot : mind::Mind {
    std::string answer;
    size_t at = 0, step = 3;
    bool busy = false;
    std::string asked;
    bool open(const char *) override { return true; }
    bool ask(const mind::Turn *turns, int count, int) override
    {
        asked.clear(), at = 0;
        for (int i = 1; i < count - 3; i++) asked += std::string(turns[i].text) + "\n";
        return busy = true;
    }
    bool prepare(const mind::Turn *, int, int) override { return true; }
    int people() const override { return 0; }
    mind::News poll(char *to, size_t) override
    {
        mind::News news;
        news.status = mind::READY;
        const std::string part = busy ? answer.substr(at, step) : "";
        strcpy(to, part.c_str()), news.bytes = (int)part.size(), at += part.size();
        if (busy && at >= answer.size()) news.finished = true, busy = false;
        return news;
    }
    void stop() override {}
    float speed() const override { return 0; }
    const char *error() const override { return ""; }
};

int main(int, char **word)
{
    const std::string radio = " Do you want to see the radio I'm working on?", tags = "\n[mood=0][face=calm]";
    struct { std::string answer, shown; } all[] = {
        {"Sorry, that's the kettle. I took it apart on Monday, and now it rattles and I can't find out why.", ""}  /* an example of the sheet */,
        {"I'm just tinkering with a few things, but mostly I'm trying to get Agnes to stop getting stuck." + radio, "I'm just tinkering with a few things, but mostly I'm trying to get Agnes to stop getting stuck." + radio},
        {"I haven't seen it yet, but I'm sure it's somewhere on the island." + radio, "I haven't seen it yet, but I'm sure it's somewhere on the island."},
        {"I don't know anything about Pip, but I suppose he could have done it." + radio + " No? Do you want tea?", "I don't know anything about Pip, but I suppose he could have done it. No? Do you want tea?"},
        {"I don't have any jokes, but I do have a radio that makes a funny noise sometimes. Do you want to see it?", "I don't have any jokes, but I do have a radio that makes a funny noise sometimes. Do you want to see it?"},
        {"I haven't seen it yet, but I'm sure it's somewhere on the island. Do you want to see the ra", "I haven't seen it yet, but I'm sure it's somewhere on the island."},  // the same answer again is an answer; cut in the middle
        {"Yes. Yes. Of course.", "Yes. Yes. Of course."},
        // Asked again in other words, as Kiko did in the first spoken talk; and a sentence that the room cuts.
        {"The tower is high up. Do you want to go down to the bench to ask Sten for help?", "The tower is high up. Do you want to go down to the bench to ask Sten for help?"},
        {"I'm not scared of you. Do you want to go to the bench to ask Sten about the lens?", "I'm not scared of you."},
        {"The dark is coming. Do you want to hear a story about it?", "The dark is coming. Do you want to hear a story about it?"},
        {"I'm not angry anymore and I feel happy that you are sorry, but I still need to find the parts before the dark gets too bad for us. We could look in the old shed behind the tower, where nobody has been since the storm.",
         "I'm not angry anymore and I feel happy that you are sorry, but I still need to find the parts before the dark gets too bad for us."},
    };
    for (const size_t step : {(size_t)1, (size_t)4, (size_t)999}) {
        Parrot mind;
        MindVoice voice(mind, std::string(word[1]) + std::to_string(step));
        mind.step = step;
        double now = 0;
        int talk = 0;
        for (const auto &one : all) {
            Request r;
            r.who = "otto", r.save = "one", r.said = "And?", r.talk = ++talk;
            mind.answer = one.answer + (one.answer.back() == 'a' ? "" : tags);
            voice.send(r);
            std::string shown;
            bool end = false, model = false;
            std::vector<Piece> pieces;
            for (int i = 0; i < 999 && !end; i++) {
                voice.tick(now += 1 / 60.0), voice.take(pieces);
                for (const Piece &p : pieces) shown += p.text, end = p.end, model = p.model;
            }
            if (!end || shown != one.shown || model != !one.shown.empty()) return printf("step %zu, answer %d: \"%s\"\nnot \"%s\"\n", step, talk, shown.c_str(), one.shown.c_str()), 1;
        }
        size_t times = 0;
        for (size_t i = mind.asked.find(radio); i != std::string::npos; i = mind.asked.find(radio, i + 1)) times++;
        if (times != 1) return printf("kept %zu times:\n%s", times, mind.asked.c_str()), 1;
    }
    // The files of older builds have empty replies, and Pip learned from them to say nothing. And none is written now.
    Memory memory;
    const std::string file = std::string(word[1]) + "1/old.txt";
    FILE *f = fopen(file.c_str(), "w");
    fputs("talks 3\nsaid Who told you that?\nreply I saw Sten standing outside one night.\nsaid What are people saying?\nreply \nsaid You're weird.\nreply I'm not!\n", f), fclose(f);
    memory.load(file);
    memory.add("Who told you?", "I saw Sten standing outside one night.", "");
    if (memory.recent.size() != 3 || memory.recent[1].second != "I'm not!" || memory.recent[2].second.empty()) return puts("an empty reply was kept"), 1;
    puts("ALL WELL");
}
