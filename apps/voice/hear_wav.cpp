// Writes the words in recordings: hear_wav [-t THREADS] [-l en|da] [-s LEAST_SECONDS] [-c CONTEXT] MODEL WAV...
// WAV: 16 kHz, 16 bits, one channel. One line each: milliseconds, tokens, how likely speech, how sure, if the game would take it, the words.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vector>
#include "wav.h"
#include "whisper.h"

static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

int main(int count, char **word)
{
    int threads = 4, i = 1;
    float least = 30;
    const char *context = nullptr;
    Whisper::Language language = Whisper::ENGLISH;
    for (; i + 1 < count && word[i][0] == '-' && word[i][1] != 'h' && word[i][1] != '-'; i += 2) {
        const char *v = word[i + 1];
        if (word[i][1] == 't') threads = atoi(v);
        else if (word[i][1] == 'l') language = strcmp(v, "da") ? Whisper::ENGLISH : Whisper::DANISH;
        else if (word[i][1] == 's') least = (float)atof(v);
        else if (word[i][1] == 'c') context = v;
        else return fprintf(stderr, "no option %s\n", word[i]), 2;
    }
    if (count - i < 2) {
        puts("hear_wav [-t THREADS] [-l en|da] [-s LEAST_SECONDS] [-c CONTEXT] MODEL WAV...\nThe words in recordings (16 kHz, 16 bits, one channel).");
        return count > 1 && word[1][0] == '-' && (word[1][1] == 'h' || word[1][1] == '-') ? 0 : 2;
    }
    Whisper ears;
    if (!ears.open(word[i], threads)) return fprintf(stderr, "%s\n", ears.error), 1;
    for (i++; i < count; i++) {
        std::vector<int16_t> whole;
        const char *why = read_wav(word[i], whole);
        if (*why) return fprintf(stderr, "%s: %s\n", word[i], why), 1;
        std::vector<float> sound(whole.size());
        for (size_t k = 0; k < sound.size(); k++) sound[k] = whole[k] / 32768.0f;
        std::string text;
        const double start = now();
        ears.hear(sound.data(), sound.size(), language, text, context, least);
        printf("%.0f ms %d tokens speech %.3f sure %.3f %s: %s\n", (now() - start) * 1e3, ears.tokens, ears.speech, ears.sure, ears.understood() ? "understood" : "not sure", text.c_str());
    }
}
