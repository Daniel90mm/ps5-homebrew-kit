// Island secrets: Otto's 5-band shortwave crystal radio, daily tide-washed message bottles,
// and Morning Chronicle headline-reactive villager greetings.
// Zero external assets, strictly ASCII, portable C++17 (host g++ and OpenOrbis PS4 clang).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include "chronicle.h"
#include "melody.h"
#include "story.h"
#include "world.h"

namespace isle {

static const Spot RADIO_SPOT = {21, 29};  // beside Otto's shed, anvil, and lamp post
static const float RADIO_RANGE = 26.0f;
static const float BOTTLE_RANGE = 24.0f;
static const int RADIO_BANDS = 5;

enum RadioBand { RB_WEATHER = 0, RB_DISTRESS = 1, RB_NUMBERS = 2, RB_IDA = 3, RB_KIKO = 4 };
enum HeadlineKind { HL_LIT, HL_GONE, HL_BLAMED, HL_BRAVE, HL_SQUALL, HL_RAIN, HL_FOG, HL_WIND, HL_DARK };

struct Secrets {
    bool radioOpen = false;
    bool bottleOpen = false;
    int band = RB_WEATHER;
    uint32_t tuneSeq = 0;
    uint32_t kikoSeed = 0;
    float tuneGlow = 0.0f;
    float needlePos = 0.0f;  // smooth animated dial needle 0..4

    int bottleDay = -1;
    int bottleTakenDay = -1;
    int bottleClue = 0;
    int bottleReads = 0;
    Spot bottleSpot = {31, 39};
    std::string bottleText;

    void reset() { *this = Secrets(); }
};

static inline uint32_t secretsHash(const char *id, uint32_t salt)
{
    uint32_t h = 2166136261u ^ salt;
    for (const char *p = id; p && *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    h ^= h >> 13;
    h *= 1274126177u;
    return h ^ (h >> 16);
}

static inline const char *motifWord(uint8_t n)
{
    static const char *const W[6] = {"zero", "one", "two", "three", "four", "five"};
    return n <= 5 ? W[n] : "one";
}

static inline std::string secretsMotifPhrase(const uint8_t (&m)[3])
{
    return std::string(motifWord(m[0])) + ", " + motifWord(m[1]) + ", " + motifWord(m[2]);
}

static inline bool secretsBottleVisible(const Secrets &sc, int days)
{
    return sc.bottleDay == days && sc.bottleTakenDay != days;
}

static inline bool secretsHasName(const std::string &text, const char *name)
{
    if (!name || !name[0]) return false;
    const size_t nLen = strlen(name);
    for (size_t i = 0; i + nLen <= text.size(); i++) {
        if (i > 0 && isalpha((unsigned char)text[i - 1])) continue;
        if (i + nLen < text.size() && isalpha((unsigned char)text[i + nLen])) continue;
        bool match = true;
        for (size_t j = 0; j < nLen; j++) {
            if (tolower((unsigned char)text[i + j]) != tolower((unsigned char)name[j])) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

static inline void secretsFillBottle(Secrets &sc, int clue, int gone = -1)
{
    int c = ((clue % (FOLK + 1)) + (FOLK + 1)) % (FOLK + 1);
    if (gone >= 0 && gone < FOLK && c == gone) c = (c + 1) % (FOLK + 1);
    sc.bottleClue = c;
    static const char *const LORE[FOLK + 1] = {
        "Dear Mira, the fish are good out here, so I'll be late. When you hear me whistle this, put the kettle on, because then I'm almost home.",
        "To whoever finds this: I'm testing how far a bottle can float. If you get it, come to my shed and whistle this, so I know it worked! Otto",
        "Flour, tea, candles, sugar, and something nice for Sunday. I can't get this tune out of my head today. Bea",
        "I whistle this every evening on my way up the stairs. It's a long way to the top, and it makes the time go faster. Sten",
        "THIS IS THE POLICE MARCH. When you see me you have to whistle it, and then I salute, and that's the law. Pip, harbour police",
        "My parrot can whistle this now! I taught him on our doorstep. He does it when he wants to come in. Ida, 7 years old",
    };
    sc.bottleText = LORE[c];
}

static inline void secretsSyncBottle(Secrets &sc, const World &w, const char *saveId, int days, const Spot finds[7], int gone = -1)
{
    if (sc.bottleDay == days) {
        if (gone >= 0 && gone < FOLK && sc.bottleClue == gone) secretsFillBottle(sc, sc.bottleClue, gone);
        return;
    }
    sc.bottleDay = days;
    const uint32_t h = secretsHash(saveId, (uint32_t)days * 2654435761u + 0xB0771Eu);
    static const double ANGLES[12] = {78, 112, 148, 172, 224, 250, 290, 315, 22, 42, 160, 274};
    Spot chosen = w.shore(ANGLES[h % 12]);
    for (int tryIdx = 0; tryIdx < 12; tryIdx++) {
        const Spot cand = w.shore(ANGLES[(h + tryIdx) % 12]);
        bool crowded = false;
        if (!w.walkable(cand.x, cand.y) || w.ground[cand.y][cand.x] != SAND) crowded = true;
        for (int i = 0; i < 7 && !crowded; i++) {
            if (abs(cand.x - finds[i].x) <= 2 && abs(cand.y - finds[i].y) <= 2) crowded = true;
        }
        if (!crowded && abs(cand.x - ECHO_SPOT.x) <= 2 && abs(cand.y - ECHO_SPOT.y) <= 2) crowded = true;
        if (!crowded && abs(cand.x - HULL.x) <= 2 && abs(cand.y - HULL.y) <= 2) crowded = true;
        if (!crowded) { chosen = cand; break; }
    }
    sc.bottleSpot = chosen;
    secretsFillBottle(sc, (int)((h / 17u + (uint32_t)days) % (FOLK + 1)), gone);
}

static inline bool secretsOpenBottle(Secrets &sc, int days)
{
    if (!secretsBottleVisible(sc, days)) return false;
    sc.bottleTakenDay = days;
    sc.bottleOpen = true;
    sc.bottleReads++;
    return true;
}

template <class G> static inline bool secretsNumbersActive(const G &g)
{
    return g.hour() >= 22.0 || g.hour() < 4.0;
}

template <class G> static inline int secretsUnreadPage(const G &g)
{
    for (int i = 0; i < PAGES; i++)
        if (!(g.s.seen & (1 << i))) return i;
    return -1;
}

static inline std::string secretsPageLandmark(int idx)
{
    static const char *const LAND[PAGES] = {
        "by the lighthouse door",
        "out on the east quay",
        "near the well",
        "under the big tree",
        "on the south beach",
    };
    return (idx >= 0 && idx < PAGES) ? LAND[idx] : "under the lighthouse";
}

template <class G>
static inline void secretsRadioText(const G &g, float rain, float fog, float wind, int band,
                                    std::string &freq, std::string &station, std::string &signal,
                                    std::string &body, std::string &sub)
{
    const auto &s = g.s;
    const int b = ((band % RADIO_BANDS) + RADIO_BANDS) % RADIO_BANDS;
    if (b == RB_WEATHER) {
        freq = "162.4 MHz";
        station = "WEATHER BUOY 04";
        signal = ".-. .  MARINE WX";
        const char *cond = rain > 0.4f ? "a heavy squall, and the waves are getting higher"
                         : rain > 0.08f ? "light rain along the coast"
                         : fog > 0.35f ? "thick fog, and it's hard to see the island at all"
                         : wind > 0.45f ? "a strong wind from the west"
                         : "clear sky and small waves";
        char line[192];
        snprintf(line, sizeof line, "Here is the weather for day %d: %s. Rain %d percent, fog %d percent, wind %d percent.",
                 s.days + 1, cond, (int)(rain * 100.0f), (int)(fog * 100.0f), (int)(wind * 100.0f));
        body = line;
        sub = s.won ? "The lighthouse is working again." : "All small boats should stay in. The lighthouse is still out.";
    } else if (b == RB_DISTRESS) {
        freq = "2182 kHz";
        station = s.won ? "BEACON ALL CLEAR" : "DISTRESS BEACON";
        if (s.won) {
            signal = "-.-. .-.. .-.  CLEAR";
            body = "Beacon acknowledged. We can see your light from twelve miles out. Thank you, whoever you are.";
            sub = "Somebody on the ship is cheering.";
        } else {
            signal = "... --- ...  SOS";
            body = "MAYDAY. We can't see the lighthouse, and we don't know where the rocks are. We're staying out here until it's lit again.";
            sub = "The message starts over every few seconds.";
        }
    } else if (b == RB_NUMBERS) {
        freq = "4625 kHz";
        station = "NUMBERS STATION";
        if (!secretsNumbersActive(g)) {
            signal = "---  OFF AIR";
            body = "There's only noise here now. Somebody has written on the dial in pencil: 22:00 to 04:00.";
            sub = g.heardOf(1 << OTTO) ? "It looks like Otto's handwriting." : "It looks like somebody's handwriting.";
        } else {
            signal = "07 - 19 - 03  LIVE";
            const int pg = secretsUnreadPage(g);
            const std::string heard = echoClean(s.heard, 34);
            std::string msg;
            if (pg >= 0) {
                const float dx = g.centre(LOG[pg].at.x) - g.s.x;
                const float dy = g.centre(LOG[pg].at.y) - g.s.y;
                const char *ns = dy < -24 ? "north" : dy > 24 ? "south" : "";
                const char *ew = dx < -24 ? "west" : dx > 24 ? "east" : "";
                std::string dir = ns[0] && ew[0] ? std::string(ns) + "-" + ew : ns[0] ? ns : ew[0] ? ew : "";
                char buf[192];
                snprintf(buf, sizeof buf, "%d. %d. %d. You are looking for page %d. Go %s%slook %s.",
                         (pg + 1) * 3, 14 + pg, 91, pg + 1, dir.c_str(), dir.empty() ? "nowhere, you are close, and " : " and ", secretsPageLandmark(pg).c_str());
                msg = buf;
            } else {
                msg = "All five pages. Thank you. Now go to the flat stones when it is dark, and count the steps. There are ninety-one.";
            }
            body = msg;
            if (!heard.empty() && s.t.gone >= 0 && s.t.gone < FOLK && secretsHasName(heard, NAME[s.t.gone])) {
                sub = "Somebody says a name, but the noise covers it.";
            } else if (!heard.empty()) {
                sub = "Behind the numbers somebody whispers: \"" + heard + "\"";
            } else {
                sub = "It sounds like a woman reading from a list.";
            }
        }
    } else if (b == RB_IDA) {
        freq = "614 kHz";
        station = "UNKNOWN CARRIER";
        signal = "II - IV - III";
        if (s.t.flags & (KNOWS_IDA | MET_IDA)) {
            body = "It's Ida. She hums her three notes, " + secretsMotifPhrase(IDA_MOTIF) + ", and then she waits, as if it's your turn.";
            sub = "You can hear a door creak behind her, and the wind.";
        } else {
            body = "Somebody is humming, very far away. It's the same three notes every time, and it sounds like a child.";
            sub = "After the third note she always waits a little.";
        }
    } else {
        freq = "7110 kHz";
        station = "KIKO BAND";
        signal = "CHIRP - HISS - CHIRP";
        const std::string heard = echoClean(s.heard, 28);
        const uint32_t pick = (g.secrets.kikoSeed + (uint32_t)s.days) % 4;
        if (pick == 0) {
            body = "Good morning, this is Kiko with the news! There is no news. Kiko had bread for breakfast, and it was very good.";
            sub = "Kiko is sitting on the microphone.";
        } else if (pick == 1) {
            body = "Hello? Kiko can hear himself in the box! Can the Kiko in the box also have a cracker?";
            sub = "The radio hisses, and Kiko hisses back.";
        } else if (pick == 2 && !heard.empty()) {
            body = "Testing, testing! \"" + heard + "\" That was you. Kiko says it better, doesn't he?";
            sub = "He does your voice very well.";
        } else {
            body = "Hello, ships! This is Kiko. Kiko lives in the lighthouse now, so please bring biscuits when you come.";
            sub = "Nobody answers, but Kiko waits very politely.";
        }
    }
}

template <class G>
static inline HeadlineKind secretsHeadline(const G &g, float rain, float fog, float wind)
{
    const auto &s = g.s;
    const auto &t = s.t;
    if (s.won) return HL_LIT;
    if (t.gone >= 0 && t.gone < FOLK) return HL_GONE;
    if (t.blamed >= 0 && t.blamed < FOLK) return HL_BLAMED;
    if (t.brave >= 0 && t.brave < FOLK) return HL_BRAVE;
    if (rain > 0.4f) return HL_SQUALL;
    if (rain > 0.08f) return HL_RAIN;
    if (fog > 0.35f) return HL_FOG;
    if (wind > 0.45f) return HL_WIND;
    return HL_DARK;
}

template <class G>
static inline std::string secretsHeadlineName(HeadlineKind k, const G &g)
{
    const auto &t = g.s.t;
    switch (k) {
    case HL_LIT: return "THE LIGHTHOUSE IS WORKING AGAIN";
    case HL_GONE: return "FOUR PEOPLE LIVE ON THE ISLAND";
    case HL_BLAMED: return (t.blamed >= 0 && t.blamed < FOLK) ? upperAscii(g.called(t.blamed)) + "'S DOOR WAS SCRATCHED" : "A DOOR WAS SCRATCHED";
    case HL_BRAVE: return (t.brave >= 0 && t.brave < FOLK) ? upperAscii(g.called(t.brave)) + " STAYED OUT ALL NIGHT" : "SOMEBODY STAYED OUT ALL NIGHT";
    case HL_SQUALL: return "STAY INDOORS, SAYS THE HARBOUR";
    case HL_RAIN: return "RAIN ALL DAY";
    case HL_FOG: return "FOG ALL OVER THE ISLAND";
    case HL_WIND: return "STRONG WIND TODAY";
    default: return "LIGHTHOUSE STILL OUT";
    }
}

// Organic morning-headline & live-event villager greeting. Returns empty if no special line applies.
template <class G>
static inline std::string secretsGreeting(const G &g, int who, bool met, float rain, float fog, float wind)
{
    const auto &s = g.s;
    const auto &t = s.t;
    if (who < 0 || who >= FOLK || t.gone == YOU) return "";
    const HeadlineKind hk = secretsHeadline(g, rain, fog, wind);
    static const int DEPUTY_FACT = 32;  // matches Fact::F_DEPUTY in game.h
    const bool dep = (s.facts & DEPUTY_FACT) != 0;

    // Keep first-ever calm greeting on HELLO[who] so item quests remain crystal clear.
    if (!met && !s.fish && hk == HL_DARK) return "";

    if (hk == HL_LIT) {
        static const char *const L[FOLK] = {
            "Did you see the light last night? It lit up my whole boat. Thank you for doing that.",
            "It works! I went outside three times last night just to look at it.",
            "Good morning, dear! Everybody's talking about the light. I'm so glad you came here.",
            "I sat outside and watched the light all evening. I never thought I'd see it again.",
            "The light works! I stayed up really late to see it, but don't tell anyone!",
        };
        return L[who];
    }
    if (hk == HL_GONE) {
        static const char *const L[FOLK] = {
            "It's quiet today, isn't it? I don't know why, but I feel like I've forgotten something.",
            "Is it only me, or is it emptier here than yesterday? I can't work out what's missing.",
            "I put out one cup too many this morning, dear. I must be getting old.",
            "I didn't sleep well. I keep thinking there's somebody I should go and visit.",
            "I counted the houses today, and I got four, and that's right, isn't it? It feels wrong.",
        };
        return L[who];
    }
    if (hk == HL_BLAMED && t.blamed >= 0 && t.blamed < FOLK) {
        if (t.blamed == who) return who == PIP ? "Something scratched our door last night! I heard it, and I didn't dare to look." : "Something was scratching at my door last night. I didn't dare to open it.";
        const std::string nm = NAME[t.blamed];
        switch (who) {
        case MIRA: return "Have you seen " + nm + "'s door? I don't know what makes marks like that.";
        case OTTO: return "Something scratched " + nm + "'s door last night. I've put an extra lock on mine.";
        case BEA: return "Did you hear about " + nm + "'s door, dear? People say the most awful things about it.";
        case STEN: return "I went over and looked at " + nm + "'s door. I've never seen marks like that before.";
        default: return "Somebody scratched " + nm + "'s door, and I'm going to find out who, but not when it's dark!";
        }
    }
    if (hk == HL_BRAVE && t.brave >= 0 && t.brave < FOLK) {
        if (t.brave == who) return who == PIP ? "Everybody says I'm brave because I was outside last night! I was a bit scared, though." : "People keep telling me how brave I was last night. To be honest, I was terrified.";
        const std::string nm = NAME[t.brave];
        switch (who) {
        case MIRA: return nm + " was out there all night with a lantern. I wouldn't have dared to do that.";
        case OTTO: return "Did you hear that " + nm + " was outside last night? In the dark, all alone!";
        case BEA: return nm + " stood outside all night, dear. The coffee is free for " + nm + " today.";
        case STEN: return "I saw " + nm + " out there with a lantern last night. That was brave.";
        default: return nm + " was outside ALL NIGHT and nothing happened! I want to do that too!";
        }
    }
    if (s.fish) {
        static const char *const L[FOLK] = {
            "That's a nice fish. Did you catch it yourself?",
            "Oh, you've been fishing! Could you hold it a bit further away from the kettle?",
            "What a lovely fish, dear. If you don't need it yourself, I'd be happy to trade you something for it.",
            "That's a good fish. I never had the patience for it myself.",
            "Stop! Is that fish yours? Did you catch it? Can I hold it?",
        };
        return L[who];
    }
    if (hk == HL_SQUALL) {
        static const char *const L[FOLK] = {
            "I'm not going out in this weather. I had to tie the boat up twice.",
            "Can you hear the rain on the roof? Come in under here before you get soaked.",
            "What awful weather, dear! Come in and get warm.",
            "You shouldn't be out in this. Do you want to sit here until it passes?",
            "My hat almost blew into the sea! Did you see that?",
        };
        return L[who];
    }
    if (hk == HL_RAIN) {
        static const char *const L[FOLK] = {
            "At least the fish like the rain. How are you?",
            "Watch out for the bucket, the roof is leaking again.",
            "You're all wet, dear! Do you want a towel?",
            "It's only a bit of rain. I don't mind it.",
            "I jumped in every puddle from here to the harbour! But that was police work.",
        };
        return L[who];
    }
    if (hk == HL_FOG) {
        static const char *const L[FOLK] = {
            "I'm staying on land today. You can hardly see the end of the dock.",
            "I walked straight into my own door this morning. I've never seen fog like this!",
            "Can you believe this fog, dear? I didn't see you until you were right in front of me.",
            "Be careful if you go down to the water. You can hardly see anything in this fog.",
            "Who's there? Oh, it's you. I can't see any suspects in this fog!",
        };
        return L[who];
    }
    if (hk == HL_WIND) {
        static const char *const L[FOLK] = {
            "It's too windy to go out, so I'm fixing the net instead.",
            "The wind keeps blowing my papers around. Could you close that for me? Thanks.",
            "The wind has been banging on the windows all morning, dear. I hardly slept.",
            "It's windy today. Stay away from the edge of the cliff, will you?",
            "The wind took my notebook, and I had to run all the way to the beach to get it!",
        };
        return L[who];
    }
    // Somebody you know, on a quiet day.
    static const char *const L[FOLK] = {
        "Hello again. Have you found anything for the lighthouse yet?",
        "Oh, hello! How is it going with the lighthouse?",
        "Hello, dear. Are you getting enough to eat?",
        "Hello again. Did you sleep all right?",
        "Hello! I'm on duty, but you can talk to me anyway.",
    };
    return L[who];
}

// ---- 2D World Props ----

template <class V, class G>
static inline void drawRadioPrompt(V &v, const G &g)
{
    if (!g.nearRadio() || g.secrets.radioOpen || g.secrets.bottleOpen || g.nearest() >= 0 || g.pageNear() >= 0) return;
    const int cx = RADIO_SPOT.x * TILE - v.camX + 8;
    const int cy = RADIO_SPOT.y * TILE - v.camY + 8;
    const std::string verb = "radio";
    const int wide = (int)verb.size() * 6 + 5;
    v.panel(cx - wide / 2, cy - 26, wide, 13);
    v.text(verb, cx - wide / 2 + 3, cy - 23, 'B');
}

template <class V, class G>
static inline void drawBottlePrompt(V &v, const G &g)
{
    if (!g.nearBottle() || g.secrets.radioOpen || g.secrets.bottleOpen || g.nearest() >= 0 || g.pageNear() >= 0) return;
    const int bx = g.secrets.bottleSpot.x * TILE - v.camX + 8;
    const int by = g.secrets.bottleSpot.y * TILE - v.camY + 9;
    const std::string verb = "bottle";
    const int wide = (int)verb.size() * 6 + 5;
    v.panel(bx - wide / 2, by - 20, wide, 13);
    v.text(verb, bx - wide / 2 + 3, by - 17, 'C');
}

template <class V, class G>
static inline void drawRadioWorld(V &v, const G &g)
{
    const int cx = RADIO_SPOT.x * TILE - v.camX + 8;
    const int cy = RADIO_SPOT.y * TILE - v.camY + 8;
    // Wooden crate/stand + compact crystal radio receiver + copper whip antenna
    v.shadowSpot(cx, cy + 5, 7, 2);
    v.box(cx - 5, cy + 1, 10, 5, 'd');
    v.box(cx - 5, cy + 1, 10, 1, 'b');
    // Receiver box
    v.box(cx - 5, cy - 5, 10, 6, 'b');
    v.box(cx - 4, cy - 4, 8, 4, 'd');
    // Speaker grille & backlit tuning dial
    v.dot(cx - 3, cy - 3, ink('n'));
    v.dot(cx - 3, cy - 1, ink('n'));
    v.dot(cx - 1, cy - 3, ink('n'));
    v.dot(cx - 1, cy - 1, ink('n'));
    const bool pulse = ((int)(g.time * 3.0f) % 2) == 0;
    v.box(cx + 1, cy - 3, 3, 2, pulse ? 'Y' : 'g');
    // Tuning knob
    v.dot(cx + 2, cy, ink('y'));
    // Antenna mast & wire
    v.box(cx + 4, cy - 12, 1, 8, 'O');
    v.dot(cx + 4, cy - 13, ink(pulse ? 'B' : 'c'));
    if (g.dark() || g.hour() >= 18.0) v.glow(cx + 2, cy - 2, 14, 0.45f);
}

template <class V, class G>
static inline void drawBottleWorld(V &v, const G &g)
{
    if (!secretsBottleVisible(g.secrets, g.s.days)) return;
    const int bx = g.secrets.bottleSpot.x * TILE - v.camX + 8;
    const int by = g.secrets.bottleSpot.y * TILE - v.camY + 9;
    const int bob = ((int)(g.time * 2.0f) % 3 == 0) ? -1 : 0;
    v.shadowSpot(bx, by + 3, 4, 1);
    // Corked green-glass bottle lying angled on the sand
    v.box(bx - 3, by - 1 + bob, 6, 3, 'g');
    v.box(bx - 2, by - 2 + bob, 4, 1, 'D');
    v.box(bx - 2, by + 1 + bob, 4, 1, 'D');
    v.box(bx + 3, by + bob, 2, 2, 's');   // neck
    v.dot(bx + 5, by + bob, ink('b'));     // cork
    v.box(bx - 1, by + bob, 3, 1, 'c');    // rolled parchment inside
    // Subtle repeating shore glint
    const float phase = fmodf(g.time * 1.4f + g.s.days * 0.7f, 2.6f);
    if (phase < 0.45f) {
        v.dot(bx - 2, by - 2 + bob, ink('W'));
        if (phase < 0.22f) {
            v.dot(bx - 3, by - 2 + bob, ink('M'));
            v.dot(bx - 1, by - 2 + bob, ink('M'));
            v.dot(bx - 2, by - 3 + bob, ink('M'));
            v.dot(bx - 2, by - 1 + bob, ink('M'));
        }
        v.glow(bx, by + bob, 11, 0.35f);
    }
}

// ---- Overlays ----

template <class V, class G, class W>
static inline void drawRadioOverlay(V &v, const G &g, const W &w)
{
    v.dim();
    const int x = 44, y = 24, wd = 392, ht = 222;
    // Wooden cabinet frame
    v.panel(x, y, wd, ht);
    v.box(x + 3, y + 3, wd - 6, ht - 6, 'd');
    v.box(x + 6, y + 6, wd - 12, ht - 12, 'n');
    // Brass corner rivets
    for (int rx : {x + 8, x + wd - 10})
        for (int ry : {y + 8, y + ht - 10}) v.box(rx, ry, 2, 2, 'y');

    // Header plate
    v.box(x + 14, y + 11, wd - 28, 18, 'E');
    const char *radioTitle = g.heardOf(1 << OTTO) ? "OTTO'S SHORTWAVE CRYSTAL RADIO" : "SHORTWAVE CRYSTAL RADIO";
    v.text(radioTitle, (int)strlen(radioTitle), x + 22, y + 16, 'Y');
    char bandTag[16];
    snprintf(bandTag, sizeof bandTag, "BAND %d/%d", g.secrets.band + 1, RADIO_BANDS);
    v.text(bandTag, (int)strlen(bandTag), x + wd - 72, y + 16, 'M');

    std::string freq, station, signal, body, sub;
    secretsRadioText(g, w.rain, w.fog, w.wind, g.secrets.band, freq, station, signal, body, sub);

    // Analog glowing tuning dial window
    const int dx = x + 16, dy = y + 36, dw = wd - 32, dh = 54;
    v.box(dx, dy, dw, dh, 'E');
    v.box(dx + 2, dy + 2, dw - 4, dh - 4, 'N');
    // Subtle scanline phosphor glow across dial glass
    for (int j = dy + 4; j < dy + dh - 4; j += 2)
        for (int i = dx + 4; i < dx + dw - 4; i += 4)
            v.dot(i, j, ink('L'));

    static const char *const TICKS[RADIO_BANDS] = {"WX", "SOS", "NUM", "IDA", "KIKO"};
    const bool knowsIdaTick = (g.s.t.flags & (KNOWS_IDA | MET_IDA)) != 0;
    for (int i = 0; i < RADIO_BANDS; i++) {
        const int tx = dx + 32 + i * 74;
        const bool active = (i == g.secrets.band);
        const char *tick = (i == RB_IDA && !knowsIdaTick) ? "???" : TICKS[i];
        const int lw = (int)strlen(tick) * 6;
        v.box(tx, dy + 15, 1, active ? 18 : 11, active ? 'Y' : 'M');
        if (i + 1 < RADIO_BANDS) {
            for (int k = 1; k < 5; k++)
                v.box(tx + k * 15, dy + 22, 1, k == 2 ? 7 : 4, 'E');
        }
        v.text(tick, (int)strlen(tick), tx - lw / 2, dy + 37, active ? 'Y' : 'M');
        if (active) v.box(tx - lw / 2, dy + 46, lw, 1, 'B');
    }
    // Horizontal scale rail
    v.box(dx + 18, dy + 26, dw - 36, 1, 'E');
    // Animated tuning needle (stops cleanly above band labels so text stays legible)
    const float jitter = g.secrets.tuneGlow > 0.0f ? sinf(g.time * 42.0f) * 3.0f * g.secrets.tuneGlow : 0.0f;
    const int nx = dx + 32 + (int)lroundf(g.secrets.needlePos * 74.0f + jitter);
    v.box(nx - 1, dy + 6, 3, 27, 'B');
    v.box(nx, dy + 6, 1, 27, 'W');

    // Status strip: frequency + live carrier lamp + signal bars (using shining UI inks so night stays sharp)
    const int sy = dy + dh + 10;
    const bool numLive = (g.secrets.band == RB_NUMBERS && secretsNumbersActive(g));
    const char lampC = g.secrets.band == RB_DISTRESS ? (g.s.won ? 'Y' : 'B')
                     : g.secrets.band == RB_NUMBERS ? (numLive ? 'B' : 'M')
                     : g.secrets.band == RB_IDA ? 'C'
                     : g.secrets.band == RB_KIKO ? 'Y' : 'Y';
    v.box(x + 18, sy + 1, 7, 7, 'E');
    v.box(x + 19, sy + 2, 5, 5, ((int)(g.time * 3.0f) % 2 == 0 || g.secrets.band != RB_DISTRESS || g.s.won) ? lampC : 'L');
    v.text(station, x + 31, sy + 1, 'C');
    v.text(freq, x + wd - 18 - (int)freq.size() * 6, sy + 1, 'B');

    // Signal strength meter + Morse/carrier readout
    const int my = sy + 16;
    v.box(x + 16, my, wd - 32, 16, 'E');
    v.text(signal, x + 24, my + 4, g.secrets.band == RB_NUMBERS && !numLive ? 'M' : 'Y');
    const int strength = (g.secrets.band == RB_NUMBERS && !numLive) ? 1 : (g.secrets.band == RB_IDA ? 2 : 4 + ((int)(g.time * 2.0f) % 2));
    for (int i = 0; i < 6; i++) {
        const int bh = 3 + i * 2;
        v.box(x + wd - 60 + i * 6, my + 13 - bh, 4, bh, i < strength ? 'Y' : 'L');
    }

    // Transcript box
    const int ty = my + 22, th = 62;
    v.box(x + 16, ty, wd - 32, th, 'L');
    v.box(x + 16, ty, wd - 32, 1, 'E');
    v.box(x + 16, ty + th - 1, wd - 32, 1, 'E');
    v.wrap(body, x + 24, ty + 8, 56, 'C', 1 << 30, 3);
    v.wrap(sub, x + 24, ty + 43, 56, 'M', 1 << 30, 2);

    // Footer controls
    v.box(x + 16, y + ht - 22, wd - 32, 1, 'E');
    v.text("Left/Right or Q/E: Tune", 23, x + 20, y + ht - 16, 'M');
    v.text("X / O: Close", 12, x + wd - 92, y + ht - 16, 'B');
}

template <class V, class G>
static inline void drawBottleOverlay(V &v, const G &g)
{
    v.dim();
    const int x = 72, y = 44, wd = 336, ht = 182;
    v.panel(x, y, wd, ht);
    v.box(x + 4, y + 4, wd - 8, ht - 8, 'C');
    // Double ink rule border inside parchment
    v.box(x + 8, y + 8, wd - 16, 1, 'E');
    v.box(x + 8, y + ht - 9, wd - 16, 1, 'E');
    v.box(x + 8, y + 8, 1, ht - 16, 'E');
    v.box(x + wd - 9, y + 8, 1, ht - 16, 'E');
    v.wrap(g.secrets.bottleText, x + 24, y + 28, 47, 'N', 1 << 30, 6);
    // The tune, by hand on five lines: the lowest line is the first note of the whistle. Nobody says what it is for.
    const uint8_t (&tune)[3] = g.secrets.bottleClue < FOLK ? VILLAGER_MOTIF[g.secrets.bottleClue] : IDA_MOTIF;
    const int left = x + 98, low = y + 142;
    for (int i = 0; i < 5; i++)
        for (int k = 0; k < 140; k++) v.box(left + k, low - i * 7 + (V::mix(k / 23, i) & 1), 1, 1, 's');
    for (int i = 0; i < 3; i++) {
        const int nx = left + 30 + i * 38, ny = low - (tune[i] - 1) * 7;
        v.box(nx - 3, ny - 1, 7, 4, 'N'), v.box(nx - 2, ny - 2, 5, 6, 'N'), v.box(nx + 3, ny - 19, 1, 19, 'N');
    }

    v.text("X / O: Put away", 15, x + wd / 2 - 45, y + ht - 22, 'E');
}

}  // namespace isle
