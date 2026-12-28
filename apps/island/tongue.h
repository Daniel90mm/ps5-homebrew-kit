// The tongue of the island. One rule: a word always has the same sounds and the same few notes. So people sing a
// little when they talk, a name is a theme, and what you say becomes a tune that can be learnt by whoever listens.
// Plain functions of text: sound.h sings them, view.h moves the letters to them, game.h lets the dark use them.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <string>
#include "talk.h"

namespace isle {

static const int V_YOU = SPEAKERS, V_IT = SPEAKERS + 1, VOICES = SPEAKERS + 2;

// key: half notes from D3; size: a small head sounds high; span: how far the melody goes; rate: letters a second.
struct Voice_ { int key; float size, span, rate, breath; };
static const Voice_ VOICE[VOICES] = {
    {7, 1.08f, 0.45f, 32, 0.06f}, {0, 1.0f, 1.0f, 40, 0.10f}, {12, 1.18f, 0.6f, 33, 0.04f}, {-5, 0.92f, 0.4f, 26, 0.16f},
    {19, 1.38f, 1.0f, 42, 0.05f}, {24, 1.55f, 1.0f, 38, 0.30f}, {0, 1.06f, 1.0f, 36, 0.08f}, {-12, 0.80f, 1.0f, 12, 0.35f},
};

// ---- A tune: a note for every syllable ----
static const int MOST_NOTES = 14;
struct Note { int degree, beats, from, to; };       // degree: step of a scale of five notes; from, to: its letters
struct Tune {
    Note note[MOST_NOTES];
    int n = 0, beats = 0;
    // The note that sounds after so many beats, and how far into it; -1 when the tune is over.
    int at(float beat, float *part = NULL) const
    {
        for (int i = 0; i < n && beat >= 0; beat -= note[i++].beats)
            if (beat < note[i].beats) { if (part) *part = beat / note[i].beats; return i; }
        return -1;
    }
};

static bool letter(char c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }
static bool vowel(char c) { return c && strchr("aeiou", c | 32) && letter(c); }

// Calls each(degree, from, to, last of its word) for every syllable.
template <class F> void syllables(const std::string &s, F each)
{
    const int n = s.size();
    for (int i = 0; i < n;) {
        if (!letter(s[i]) && !(s[i] >= '0' && s[i] <= '9')) { i++; continue; }
        const int start = i;
        while (i < n && (letter(s[i]) || s[i] == '\'' || (s[i] >= '0' && s[i] <= '9'))) i++;
        const auto open = [&](int k) { return vowel(s[k]) || ((s[k] | 32) == 'y' && k > start) || (s[k] >= '0' && s[k] <= '9'); };
        int from = start, held = -1, heldFrom = 0, heldTo = 0;
        for (int k = start; k < i;) {
            if (!open(k)) { k++; continue; }
            int end = k + 1;
            while (end < i && open(end)) end++;
            if (held >= 0 && end == i && end - k == 1 && (s[k] | 32) == 'e') break;      // the e of "name" is silent
            if (held >= 0) each(held, heldFrom, heldTo, false);
            static const int HIGH[] = {2, 3, 5, 1, 0, 4};
            static const char *const OPEN = "aeiouy";
            const char *v = strchr(OPEN, s[k] | 32);
            const int before = k > start ? (s[k - 1] | 32) % 3 - 1 : 0;
            held = std::max(0, std::min(7, (v ? HIGH[v - OPEN] : s[k] % 7) + before));
            heldFrom = from, heldTo = end, from = k = end;
        }
        if (held < 0) held = 2, heldFrom = start;
        each(held, heldFrom, i, true);
    }
}

static Tune tune(const std::string &s)
{
    Tune t;
    syllables(s, [&](int degree, int from, int to, bool last) {
        if (t.n < MOST_NOTES) t.note[t.n++] = {degree, last && to - from > 2 ? 2 : 1, from, to};
    });
    if (t.n) t.note[t.n - 1].degree = t.note[t.n - 1].degree < 3 ? 0 : 5, t.note[t.n - 1].beats = 3;  // it comes home
    for (int i = 0; i < t.n; i++) t.beats += t.note[i].beats;
    return t;
}

// Contour and interval similarity between two tunes, 0.0 to 1.0.
// Slides the shorter motif across the longer phrase so a matching name contour rings true.
static float resonance(const Tune &a, const Tune &b)
{
    if (a.n <= 0 || b.n <= 0) return 0.0f;
    if (a.n == 1 && b.n == 1) return a.note[0].degree == b.note[0].degree ? 1.0f : 0.4f;
    if (a.n == 1 || b.n == 1) {
        const Tune &short_ = a.n == 1 ? a : b, &long_ = a.n == 1 ? b : a;
        for (int i = 0; i < long_.n; i++)
            if (long_.note[i].degree == short_.note[0].degree) return 0.35f;
        return 0.0f;
    }
    const Tune &sh = a.n <= b.n ? a : b, &lo = a.n <= b.n ? b : a;
    const int sInt = sh.n - 1, lInt = lo.n - 1;
    const float lenRatio = (float)sh.n / (float)lo.n;
    const float lenScale = 0.70f + 0.30f * lenRatio;
    float best = 0.0f;
    for (int off = 0; off <= lInt - sInt; off++) {
        float iSum = 0.0f, dSum = 0.0f;
        for (int i = 0; i < sInt; i++) {
            const int da = sh.note[i + 1].degree - sh.note[i].degree;
            const int db = lo.note[off + i + 1].degree - lo.note[off + i].degree;
            const int sa = (da > 0) - (da < 0), sb = (db > 0) - (db < 0);
            if (da == db) iSum += 1.0f;
            else if (sa == sb) iSum += 0.80f;
            else if (sa == 0 || sb == 0) iSum += 0.20f;
        }
        for (int i = 0; i < sh.n; i++) {
            const int diff = std::abs(sh.note[i].degree - lo.note[off + i].degree);
            dSum += std::max(0.0f, 1.0f - diff / 5.0f);
        }
        const float score = (0.70f * (iSum / sInt) + 0.30f * (dSum / sh.n)) * lenScale;
        if (score > best) best = score;
    }
    return std::max(0.0f, std::min(1.0f, best));
}

// Subtle pitch and glide echo from a real speaking voice.
// pitch01: 0..1 (0.5 neutral, shifts +/- 3 semitones). slope: -1..1 (glides +/- 2 semitones across a note).
static float voiceMod(float hz, float pitch01, float slope, float progress01)
{
    const float p = std::max(0.0f, std::min(1.0f, pitch01));
    const float s = std::max(-1.0f, std::min(1.0f, slope));
    const float t = std::max(0.0f, std::min(1.0f, progress01));
    const float semitones = (p - 0.5f) * 6.0f + s * (t - 0.5f) * 4.0f;
    return hz * powf(2.0f, semitones / 12.0f);
}

// ---- A line to speak: for every letter its sound and its note ----
struct Read {
    int n = 0;
    char letter[320];
    int8_t degree[320];
    bool asks = false;
};

// The islanders' own language: ours with the letters changed about, only names stay as they are.
static char island(char c)
{
    static const char *const FROM = "abcdefghijklmnopqrstuvwxyz", *const TO = "odkgasbheypnmrutkrfviswkwz";
    const char *p = letter(c) ? strchr(FROM, c | 32) : NULL;
    return p ? TO[p - FROM] : c;
}

static void read(const std::string &s, Read &r)
{
    r.n = std::min<int>(s.size(), sizeof r.letter);
    r.asks = s.find('?') != std::string::npos;
    for (int i = 0; i < r.n;) {
        int end = i;
        while (end < r.n && letter(s[end])) end++;
        bool name = false;
        for (const char *known : {"Mira", "Otto", "Bea", "Sten", "Pip", "Kiko", "Gudrun", "Agnes"}) name = name || s.compare(i, end - i, known) == 0;
        for (; i < end; i++) r.letter[i] = name ? s[i] | 32 : island(s[i]);
        if (i < r.n && !letter(s[i])) r.letter[i] = s[i], i++;
    }
    memset(r.degree, 2, sizeof r.degree);
    syllables(s, [&](int degree, int from, int to, bool) { for (int i = from; i < std::min(to, r.n); i++) r.degree[i] = degree; });
}

// Reading aloud: a comma takes a breath, a full stop a longer one.
static float readOn(const std::string &line, float shown, int voice, float dt)
{
    const int at = (int)shown;
    float rate = VOICE[voice].rate;
    if (at > 0 && at < (int)line.size() && line[at] == ' ' && strchr(",;:.!?", line[at - 1])) rate = line[at - 1] == ',' ? 6 : 3.2f;
    return shown + dt * rate;
}

// How wide a mouth stands open for a letter, 0 to 3, and whether the lips are round.
static int mouth(char c, bool &round)
{
    c |= 32;
    round = c == 'o' || c == 'u' || c == 'w';
    return c == 'a' ? 3 : c == 'e' || c == 'o' ? 2 : c == 'i' || c == 'u' || c == 'y' || strchr("lrwdtkgnszhj", c) ? 1 : 0;
}

}  // namespace isle
