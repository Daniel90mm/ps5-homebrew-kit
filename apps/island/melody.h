// Playable pocket whistle, Kiko's duet harmony, and diegetic musical secrets.
// No PS4 calls, no heap allocation. game.h ticks Melody; sound.h synthesizes its notes and echo.
#pragma once
#include <math.h>
#include <stdint.h>
#include <algorithm>
#include "story.h"

namespace isle {

static const int WHISTLE_NOTES = 5;
static const int MELODY_BUF = 6;
static const int MELODY_QUEUE = 8;

// 3-note pentatonic secret motifs (notes 1..5). Distinct from quick phrase {1, 3, 5}.
static const uint8_t VILLAGER_MOTIF[FOLK][3] = {
    {1, 3, 2},  // Mira
    {5, 3, 1},  // Otto
    {2, 3, 5},  // Bea
    {4, 2, 1},  // Sten
    {3, 5, 4},  // Pip
};
static const uint8_t IDA_MOTIF[3] = {2, 4, 3};
static const uint8_t QUICK_PHRASE[3] = {1, 3, 5};

static const char *const MOTIF_NOTE[FOLK] = {
    "Mira looks up from her net and hums the rest of it.",
    "Otto starts tapping along with a spanner, and then he laughs.",
    "Bea stops counting and whistles the next part back to you.",
    "Sten closes his eyes and taps along on the bench.",
    "Pip stands up straight and salutes you.",
};

struct Melody {
    static constexpr float DUET_GAP = 1.6f;     // max seconds between notes for a phrase
    static constexpr float DUET_DELAY = 0.15f;  // Kiko answers a third above after 0.15s
    static constexpr float PHRASE_STEP = 0.22f; // spacing for quick phrase (H / L2)
    static constexpr float MOTIF_RANGE = 75.0f; // px from villager
    static constexpr float ECHO_RANGE = 96.0f;  // px from SIXTH plot or TOWER_DOOR

    struct Pending { float wait = -1.0f; uint8_t note = 0; };
    struct NoteEvt { uint8_t note = 0; uint8_t kiko = 0; };

    uint8_t buf[MELODY_BUF] = {};
    float age[MELODY_BUF] = {};
    int len = 0;
    int closeCount = 0;
    float sinceLast = 99.0f;
    float echoCooldown = 0.0f;

    Pending phrase[MELODY_QUEUE] = {};
    Pending duet[MELODY_QUEUE] = {};

    NoteEvt evts[MELODY_QUEUE] = {};
    uint32_t evtCount = 0;

    uint32_t playSeq = 0;
    uint32_t duetSeq = 0;
    uint32_t secretSeq = 0;
    uint32_t echoSeq = 0;
    uint8_t lastNote = 0;
    uint8_t lastDuetNote = 0;

    int motifDay[FOLK] = {-1, -1, -1, -1, -1};

    void reset() { *this = Melody(); }

    void emit(uint8_t note, bool isKiko)
    {
        evts[evtCount++ % MELODY_QUEUE] = {note, (uint8_t)(isKiko ? 1 : 0)};
        if (isKiko) duetSeq++, lastDuetNote = note;
        else playSeq++, lastNote = note;
    }

    void queueDuet(uint8_t note, float delay)
    {
        for (Pending &p : duet) {
            if (p.wait < 0.0f) { p.wait = delay, p.note = note; return; }
        }
    }

    void queuePhrase()
    {
        for (Pending &p : phrase) p.wait = -1.0f;
        playNote(QUICK_PHRASE[0]);
        for (int i = 1; i < 3; i++) {
            phrase[i - 1].wait = PHRASE_STEP * i;
            phrase[i - 1].note = QUICK_PHRASE[i];
        }
    }

    // Plays a pentatonic note (1..5), updates the 6-note buffer, and schedules Kiko's duet
    // a third above (+0.15s delay) once 3 notes are played close together.
    void playNote(int note)
    {
        if (note < 1 || note > WHISTLE_NOTES) return;
        const uint8_t n = (uint8_t)note;
        if (sinceLast <= DUET_GAP) closeCount++;
        else closeCount = 1;
        sinceLast = 0.0f;

        if (len < MELODY_BUF) {
            buf[len] = n;
            age[len] = 0.0f;
            len++;
        } else {
            for (int i = 1; i < MELODY_BUF; i++) {
                buf[i - 1] = buf[i];
                age[i - 1] = age[i];
            }
            buf[MELODY_BUF - 1] = n;
            age[MELODY_BUF - 1] = 0.0f;
        }

        emit(n, false);
        if (closeCount >= 3) queueDuet(n, DUET_DELAY);
    }

    bool endsWith(const uint8_t (&motif)[3]) const
    {
        if (len < 3) return false;
        return buf[len - 3] == motif[0] && buf[len - 2] == motif[1] && buf[len - 1] == motif[2];
    }

    int matchVillager() const
    {
        for (int v = 0; v < FOLK; v++)
            if (endsWith(VILLAGER_MOTIF[v])) return v;
        return -1;
    }

    bool matchIda() const { return endsWith(IDA_MOTIF); }

    // Returns true if a queued player phrase note fired this tick.
    bool tick(float dt)
    {
        bool played = false;
        sinceLast += dt;
        if (echoCooldown > 0.0f) echoCooldown = std::max(0.0f, echoCooldown - dt);
        for (int i = 0; i < len; i++) age[i] += dt;
        if (sinceLast > DUET_GAP * 2.0f) closeCount = 0;

        for (Pending &p : phrase) {
            if (p.wait >= 0.0f) {
                p.wait -= dt;
                if (p.wait <= 0.0f) {
                    const uint8_t n = p.note;
                    p.wait = -1.0f;
                    playNote(n);
                    played = true;
                }
            }
        }
        for (Pending &p : duet) {
            if (p.wait >= 0.0f) {
                p.wait -= dt;
                if (p.wait <= 0.0f) {
                    const uint8_t n = p.note;
                    p.wait = -1.0f;
                    emit(n, true);
                }
            }
        }
        return played;
    }
};

}  // namespace isle
