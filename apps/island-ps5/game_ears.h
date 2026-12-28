// The game's Hearing (hearing.h) from the controller's microphone and the speech model (apps/voice/ears.h).
#pragma once
#include "../voice/ears.h"
#include "../voice/names.h"
#include "hearing.h"

struct GameEars : isle::Hearing {
    Ears ears;                                   // static storage: its thread uses it
    void near(bool talking) override { ears.near(talking); }
    void hold(bool down) override { ears.hold(down); }
    void drop() override { ears.drop(); }
    float level() override { return ears.level(); }
    State state() override
    {
        static const State AS[] = {OFF, READY, LISTENS, WORKS};
        return AS[ears.state()];
    }
    Heard heard(std::string &words) override
    {
        static const Heard AS[] = {NOT_YET, WORDS, SLIP, SILENCE, UNSURE};
        const Heard how = AS[ears.heard(words)];
        if (how == WORDS) words = rightNames(words);   // talks.jsonl keeps what the model wrote
        return how;
    }
};
