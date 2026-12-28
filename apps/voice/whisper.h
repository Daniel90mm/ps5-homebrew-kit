// Speech to text on the processor: OpenAI's whisper-tiny or whisper-small, from hearing.bin or small.bin (whisper_file.py makes them).
//
//   Whisper ears;
//   if (!ears.open("/data/beak/hearing.bin", 6)) say(ears.error);
//   std::string text;
//   ears.hear(samples, count, Whisper::ENGLISH, text);      // 16 kHz, one channel, -1 to 1; the thread that calls it works too
//
// About 41 MB for the model and up to 45 MB to work in. One call at a time. whisper.cpp must be compiled with -mavx2 -mfma.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

class Whisper {
public:
    enum { RATE = 16000, MOST_SECONDS = 30 };
    enum Language { ENGLISH = 50259, DANISH = 50285 };

    const char *error = "";                 // why open returned false
    float speech = 0, sure = 0;             // of the last hear: how likely it was speech at all, and each word, 0 to 1
    int tokens = 0;                         // and how many tokens it wrote
    bool understood() const { return speech >= 0.6f && sure >= 0.35f; }     // else ask again: guides/microphone.md says where these come from

    ~Whisper();
    // threads: with the calling one, 1 to 16. start is called first on each new thread, for its place and rank.
    bool open(const char *path, int threads, void (*start)(int number) = nullptr);

    // The words in the sound, "" for none. What is after 30 seconds is not heard. context: words that may come up, such as
    // names, as they are written; nullptr for none. The model reads at least least seconds, silence included: 30 is what it
    // learned with, less is quicker (guides/microphone.md says what that costs). False: not open.
    bool hear(const float *samples, size_t count, Language language, std::string &text, const char *context = nullptr, float least = 30);

private:
    struct Model;
    Model *model = nullptr;
};
