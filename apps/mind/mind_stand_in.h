// A mind without a model: fixed answers at a steady speed, the same calls in the same order as the real one.
// For building and testing a game on the laptop, and for a game on a console without the model file.
// It keeps time by calls of poll, so a test gives the same result each run.
#pragma once
#include <string.h>

#include "mind.h"

namespace mind {

class StandIn : public Mind {
public:
    // Set these before open to try the bad cases.
    int pollsToLoad = 30, pollsToRead = 15, pollsAPiece = 2;
    bool failLoading = false;               // loading ends in FAILED
    bool failAnswer = false;                // each answer ends early, with error() set; READY again after it
    const char *fixed = nullptr;            // this answer each time, in place of the three below

    bool open(const char *folder) override {
        if (status != CLOSED || !folder) return refuse(folder ? "the mind is open already" : "no folder");
        problem = "";
        status = LOADING;
        waited = 0;
        return true;
    }

    bool ask(const Turn *turns, int count, int most) override {
        if (status != READY) return refuse("the mind is not ready");
        if (count < 1 || !turns || turns[count - 1].role != USER) return refuse("the last turn must be the user's");
        if (most < 1) return refuse("an answer needs at least one token");
        size_t letters = 0;
        for (int i = 0; i < count; i++) {
            if (!turns[i].text) return refuse("a turn has no text");
            letters += strlen(turns[i].text);
        }
        if (letters / 4 + size_t(most) > 2000) return refuse("the text is too long");
        static const char *const answers[] = {
            "Hello, traveller. The tide is low today, a good time to look for shells.",
            "I have lived here since before the lighthouse. Café or tea? 🐚",
            "The bridge? Bring me three planks and I will mend it.",
        };
        answer = fixed ? fixed : answers[asked % 3];
        asked++;
        left = most;
        problem = "";
        status = READING;
        stopping = false;
        pieces = waited = 0;
        return true;
    }

    News poll(char *text, size_t room) override {
        News news;
        if (text && room) text[0] = 0;
        waited++;
        if (status == LOADING && waited >= pollsToLoad) {
            status = failLoading ? FAILED : READY;
            if (failLoading) problem = "stand-in: the model file is missing";
        } else if (status == READING && (stopping || waited >= pollsToRead)) {
            status = WRITING;
            waited = 0;
        } else if (status == WRITING && (stopping || waited >= pollsAPiece) && text && room >= 8) {
            waited = 0;
            bool fail = failAnswer && pieces == 3;
            if (fail) problem = "stand-in: the answer broke off";
            if (!stopping && !fail && left > 0) {       // a word, or the part of it that fits, cut between letters
                size_t n = 0;
                while (answer[n] && n < room - 1 && !(n && answer[n] == ' ')) n++;
                while (n && (answer[n] & 0xC0) == 0x80) n--;
                memcpy(text, answer, n);
                text[n] = 0;
                answer += n;
                news.bytes = n;
                left--;
                pieces++;
            }
            if (stopping || fail || !*answer || left <= 0) {
                news.finished = true;
                status = READY;
            }
        }
        news.status = status;
        news.loaded = status == LOADING ? float(waited) / float(pollsToLoad) : status == CLOSED || status == FAILED ? 0 : 1;
        return news;
    }

    void stop() override { stopping = status == READING || status == WRITING; }
    float speed() const override { return asked ? 30 : 0; }
    const char *error() const override { return problem; }

private:
    bool refuse(const char *why) { problem = why; return false; }

    Status status = CLOSED;
    const char *problem = "", *answer = "";
    int waited = 0, pieces = 0, left = 0;
    unsigned asked = 0;
    bool stopping = false;
};

}
