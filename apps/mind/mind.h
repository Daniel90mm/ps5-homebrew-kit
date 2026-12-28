// Characters that talk: what a game needs from the language model on the console, and nothing more.
// No call here waits for the model. Call all of them from one thread, the game's; a thread of the mind's own does the work.
//
//   mind::StandIn m;                     mind_stand_in.h: fixed answers, no GPU, no files. mind_model.h has the real one.
//   m.open("/data/beak");                once, at the start; loading takes a while, so go on drawing
//   ... each frame:
//   char text[256];
//   mind::News news = m.poll(text, sizeof text);
//   if (news.bytes) bubble.add(text);    // whole letters of UTF-8, as they come
//   if (news.finished) ...               // this answer is complete: after its end, stop() or an error
//   ... when the player speaks to someone, and news.status is READY:
//   mind::Turn turns[] = {{mind::SYSTEM, "You are Runa, ..."}, {mind::USER, "Hello!"}};
//   m.ask(turns, 2, 60);
#pragma once
#include <stddef.h>

namespace mind {

enum Role { SYSTEM, USER, ASSISTANT };      // ASSISTANT: what the character said before

struct Turn {
    Role role;
    const char *text;                       // UTF-8, copied by ask. "<|im_end|>" and the like in it are only letters.
};

enum Status {
    CLOSED,                                 // open was not called, or failed at once
    LOADING,                                // the model is being read; News.loaded says how far
    READY,                                  // waits for ask
    READING,                                // reads the question, no text yet
    WRITING,                                // text comes
    FAILED                                  // cannot go on, error() says why. The game goes on without the mind.
};

struct News {
    Status status = CLOSED;
    size_t bytes = 0;                       // new text put in the buffer, without the 0 at its end
    bool finished = false;                  // true in exactly one poll for each ask that returned true, with its last text
    float loaded = 0;                       // 0 to 1
    bool ahead = false;                     // it reads what prepare gave it
    int tokens = 0, read = 0;               // once text has come: the question's length, and how much of it was read after ask
    float chip = 0;                         // seconds the graphics chip worked on that reading
};

class Mind {
public:
    virtual ~Mind() {}

    // Starts to load the model from a folder. False: could not start, see error(). Whether it worked shows in poll.
    virtual bool open(const char *folder) = 0;

    // Starts an answer to the whole conversation so far, oldest turn first. most: the longest answer in tokens (about 3
    // tokens to 2 words of English). False: nothing was started, see error(): not READY, or the text is too long.
    // One answer at a time: the mind has one head, which all characters share. Reading a new character's text takes
    // time; a conversation that only grew is read from where it was left.
    virtual bool ask(const Turn *turns, int count, int most) = 0;

    // Reads the start of a conversation before anybody asks, so that ask is quick later: the turns that are sure already,
    // oldest first. The first turn, if it is SYSTEM, is kept for a long time, a few people's at once; what stands before the
    // two last SYSTEM turns, until another conversation is read. So put what
    // changes rarely before what changes often. A newer call takes the place of this one, and ask ends it.
    // room: tokens that must fit after it, for the rest of the question and the answer.
    // False: not READY, or the text is too long. It changes no answer, only the time to its first word.
    virtual bool prepare(const Turn *turns, int count, int room = 0) { (void)turns, (void)count, (void)room; return false; }

    // How many people's first turns it keeps. 0: before READY, or the memory is too small for it.
    virtual int people() const { return 0; }

    // What happened since the last call. Puts new text and a 0 in the buffer; what does not fit comes next time.
    // room: at least 8. Never waits, never allocates.
    virtual News poll(char *text, size_t room) = 0;

    // Ends the answer soon. poll still says finished once, a little later; then the mind is READY again.
    virtual void stop() = 0;

    // Tokens a second of the answer so far, or of the last one. 0: none yet.
    virtual float speed() const = 0;

    // Why the last call returned false, or why the answer or the loading ended early. "": nothing went wrong.
    // The text holds until the next call of open or ask.
    virtual const char *error() const = 0;
};

}
