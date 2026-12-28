// Talking to the villagers: hold the button, speak, let go. What a platform with a microphone gives the game, and where the
// game is with your words. Nothing here waits. Without a microphone Game::ears is NULL and none of this is seen.
#pragma once
#include <string>

namespace isle {

struct Hearing {
    enum State { OFF, READY, LISTENS, WORKS };                   // OFF: no microphone, or it is still opening
    enum Heard { NOT_YET, WORDS, SLIP, SILENCE, UNSURE };        // UNSURE: words, but not to be trusted
    virtual void near(bool talking) = 0;                         // every frame: only during a talk is the microphone open
    virtual void hold(bool down) = 0;
    virtual void drop() = 0;                                     // what was said last is forgotten
    virtual State state() = 0;
    virtual float level() = 0;                                   // 0 to 1, how loud it is now
    virtual Heard heard(std::string &words) = 0;                 // once after each hold
    virtual ~Hearing() {}
};

struct Aloud {
    enum Stage { QUIET, LISTENS, WORKS, SHOWN, SORRY };          // SHOWN: these words are said soon, unless you cancel
    enum { MOST_WORDS_ALOUD = 200 };
    static constexpr float LET_SEE = 1.4f, SORRY_FOR = 3, MOST_SPEECH = 14, MOST_WORK = 8, TAIL = 0.2f;
    Stage stage = QUIET;
    std::string words;                                           // yours, or why there are none
    float time = 0, held = 0, level = 0;                         // time in this stage; how long the button is down
    bool spent = true;                                           // this press has done its work: let go first
    void to(Stage next, const std::string &with = "") { stage = next, words = with, time = 0; }
    bool open() const { return stage == LISTENS || (stage == WORKS && time < TAIL); }  // the microphone counts: be softer
};

}
