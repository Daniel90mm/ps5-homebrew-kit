// Island's rules: what is true, what is possible, and what happens each frame. No PS4 calls, so the
// same game runs on the laptop. A frame is step(pad, seconds); view.h draws what is here.
#pragma once
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#include "below.h"
#include "dark.h"
#include "things.h"
#include "relay.h"
#include "tongue.h"
#include "story.h"
#include "brain.h"
#include "drama.h"
#include "melody.h"
#include "chronicle.h"
#include "hearing.h"
#include "secrets.h"
#include "modes.h"
#include "director.h"
#include "known.h"
#include "wish.h"

namespace isle {

struct Pad { bool up, down, left, right, cross, circle, square, triangle, options; float x, y; bool run = false, kiko = false, toggle3d = false, strafeL = false, strafeR = false; uint8_t note = 0; float lookX = 0.0f, lookY = 0.0f; };

static int behave(const float (&in)[SENSES]) { return behaveRules(in); }

enum Screen { TITLE, PLAY, TALK, KEYS, JOURNAL, PAUSE, ENDING, PAGE, CAUGHT, KEEPER_, DOOR, BELOW, INTRO };
enum Part { LENS = 1, GEAR = 2, OIL = 4, ALL_PARTS = 7 };
enum Fact { F_LETTER = 1, F_SPANNER = 2, F_TAB = 4, F_SECRET = 8, F_WHO = 16, F_DEPUTY = 32, F_MET = 64 };  // F_MET << who
static const int ALL_FACTS = (F_MET << SPEAKERS) - 1;
enum Item { I_TOPIC = 100, I_GOOD = 200, I_BAD, I_SAY = 300, I_BYE, I_CONTINUE, I_NEW, I_MODE, I_RESUME, I_BOOK, I_STAMPS, I_LEAVE, I_QUIT, I_TOUCH, I_FALSE,
            I_TELL = 400, I_NEWS, I_WHO, I_UNTRUE, I_NEVER, I_OWNED, I_DENIED, I_NAMED, I_ASK = 410, I_ABOUT = 420, I_CLAIM = 440, I_KEEP = 460 };
struct Choice { int id; std::string label; int heard = 0; };  // heard: 1 it went badly, 2 there is nothing more in it, 3 new since something you learned

static const int FINDS = 7, COG = 5, CRACKER = 6;  // finds 0 to 4 are shells
static const float DAY_SECONDS = 420;
static const char *const KEYBOARD[4] = {"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.?"};
static const float MOST_THOUGHT = 14;        // seconds without a word, then the written line; 6.5 were measured on the PS5
static const size_t MOST_TYPED = 100, MOST_HEARD = 60;  // heard: what it keeps of your words

struct Saved {  // everything that is written to disk
    char id[33] = "1";
    double day = 9.0 / 24;
    int days = 0;
    float x = 30 * TILE + 8, y = 24 * TILE + 8;
    int parts = 0, found = 0, shells = 0, twine = 0, cog = 0, fish = 0, facts = 0, follower = -1, won = 0;
    int nights = 0, seen = 0;     // nights spent outside after midnight, and the torn pages read
    std::string heard;            // the last thing you said aloud: it keeps that
    std::string lastNightHeard;   // what it already heard last night; new words buy another night
    Kept below;                   // the chapter under the lighthouse
    int mood[SPEAKERS] = {}, used[SPEAKERS] = {};  // used: topics answered well, bit 3 kind words today, bit 7 you have talked before
    Story t;                      // what everybody believes, and how far each story is
    int mode = MODE_STANDARD;     // Standard, 3D Ironman, Cozy Explorer, Daily Island
    int dailyDate = 0;            // YYYYMMDD when mode == MODE_DAILY
    int known = 0, asked = 0;     // what you have heard of (Know in known.h), and which first questions you asked whom
    uint64_t looked = 0;          // the choices that opened and that you have seen: no longer new
    int bottleTakenDay = -1, bottleReads = 0;  // daily message bottle state persisted across reloads
};

struct Actor {
    float x, y;
    int face = 0, act = B_WORK;  // face: 0 down, 1 up, 2 left, 3 right
    float walk = 0;
    bool moving = false;
    Spot aim;                    // the tile being walked to
};

struct Kiko {
    float x, y;
    int mode = 0, target = -1;  // mode: 0 with you, 1 out to fetch, 2 back
    float flap = 0;
    bool left = false, pointing = false;
};

struct Thing {                   // it walks only while you do not look
    float x = 0, y = 0;
    bool on = false, walks = false;
};

struct Song { float beat = -1, rest = 0.5f; };  // how far a tune is being sung, -1: silence, and how long that lasts
struct Print { float x = 0, y = 0, age = 99; int dir = 0; bool left = false; };  // a step left in sand or wet ground

struct Conversation {
    bool fake = false;         // this is not who it looks like
    int step = 0;
    int who = 0, topic = -1, cursor = 0, talk = 0, kx = 4, ky = 2;  // the keyboard opens on the g, in the middle
    std::string line, you, typed, fallback;
    std::string next;          // your words that wait until this answer has been heard; SQUARE takes them back
    bool waiting = false, model = false;
    float wait = 0, shown = 0, sung = -1;  // letters read aloud of the line, and before it of your own words
    int judge = 0;             // what an answer does to their mood when the game judges it
    bool own = false;          // the player's own words: only these may a model judge
    int tell = 0, about = 0;   // telling them something: 1 about whom, 2 what
    int newsKind = 0;          // what they have just passed on to you
    bool news = false;
    int guessKind = -1, guessAbout = 0, guessGrade = 0, guessDeal = 0;  // what your own words seem to claim
    std::string heard, result; // what a model heard in them, and how the claim was taken
    int feel = CALM;           // the look on their face
    bool taught = false;       // the words of this line are among what you know
    bool mouth = false;        // what is typed came, in part, through the microphone
    bool called = false, done = false;  // you spoke to them while you walked; and what you asked for is done: the talk ends by itself
    // Effects a voice sends with an answer wait for its model end, and an answer applies at most one action.
    bool acted = false;
    std::string pendingAct, pendingHeard;
    int pendingMood = 0, pendingFace = -1;
};

struct Game {
    World world;
    Saved s;
    Spot finds[FINDS];
    Actor folk[FOLK];
    Kiko kiko;
    Conversation c;
    Screen screen = TITLE, before = PLAY;
    Voice *voice = NULL;
    Hearing *ears = NULL;
    Aloud aloud;
    int addressed = -1;        // who listens while you speak on your way
    std::string mouth;         // all you said through the microphone: kept here, and out of every file (unspoken)
    int guide = -1;            // where Kiko flies ahead to, when you asked for it: Wish::to, and whether to their house
    bool guideHome = false;
    std::string dir;           // where the save lives
    std::string notice;
    float noticeTime = 0, noticeX = 0, noticeY = 0, time = 0, saveIn = 20, fishing = 0, biteAt = 0, stride = 0;
    int cursor = 0, page = 0, talks = 0;
    bool walking = false, faceLeft = false, hasSave = false;
    bool intro = false;                          // a platform with a player shows how you come here (intro.h); then you start on the beach
    bool canQuit = false, quit = false;          // a platform that can end the program offers it in the title menu, and ends at quit
    int touch = -1;                              // what the controller lets you feel: 0 nothing, 1 a little, 2 all; -1 no such controller
    int face = 0;
    Pad held = {};
    Thing thing;
    Actor other;               // the one on the square after midnight
    int otherWho = -1, last = MIRA, page_ = 0;
    bool wasDead = false, locked = false, roused = false;
    float caught = 0;          // seconds since it had you; below 0 your lamp goes out and nothing happens yet
    Thing sign;                // the one that only stands far off, in the evening
    float signTime = 7;
    int signs = 0, knocks = 0;
    Song singing, whistling;   // it, in the dark, with your words; and Kiko, who keeps them for you
    float listens = 0;         // how long it still stands and listens to Kiko
    float decoyCooldown = 0, decoyX = 0, decoyY = 0;
    bool decoyBonus = false, decoyActive = false;
    int freshBonus = 0, resonatedDay = -1;
    uint32_t resonanceSeq = 0, decoyEndSeq = 0, chirpSeq = 0;
    float micNoise = 0, micAlertCooldown = 0;
    float voicePitch = 0.5f, voiceSlope = 0.0f;
    int fools = 0, returns = 0;  // times it did so tonight, and times it has come
    bool running = false, ran = false;  // you, just now; and whether it ever ran with you
    float stare = 0, away = 0;  // how long you have looked at it, and how long it stays away after that
    bool opened = false, keyboard = false;  // the journal, ever; and whether the buttons have the names of keys
    bool everRan = false, ever3d = false, everWhistled = false;  // one-time session discovery hints
    bool view3d = false;                   // first-person 3D mode (view3d.h)
    float view3dBlend = 0.0f;              // 0 = 2D, 1 = 3D smooth dive transition (~0.35s)
    float pitch = 0;                       // looking up (above 0) or down, in radians
    float yaw = -1.5707963f, bob = 0;      // camera heading (radians, -pi/2 faces north) and walk head-bob phase
    Below low;                 // while you are under the lighthouse
    uint32_t dice = 2463534242u;
    std::vector<std::string> cards;   // longer news, shown one after the other
    float cardTime = 0;
    int told = 0;                     // which page of tale() the ending shows
    bool book = false, wasOut = false; // the journal's second page; you were outside last night
    int bookAt = 0, journalPage = 0;   // 0=Notes, 1=Beliefs, 2=Chronicle (book stays synced with 1)
    EchoGhost echo;
    bool echoSeen = false, echoOn = false;
    Print prints[64];                  // fixed ring buffer of fading footprints
    int printAt = 0;
    float printDist = 0, ironCalm = 0;
    int wellDay = -1, catchFlags = 0;
    bool confirmNew = false;
    bool useNeural = true;            // A/B toggle: trained neural brains vs written rules
    BrainTrace brain;                 // last evaluated social and stalker snapshot for F3 inspector
    Director director;                // emergent tension-pacing Story Director
    int approachingWho = -1;          // nearest visible outdoor villager <= 48 px walked toward on PLAY
    Request nearSent;                 // last walk-up greeting request sent via voice->expect()
    float playerVx = 0, playerVy = 0; // player movement velocity for Entity ambush lead
    Drama drama;                       // live village speech-bubble gossip & eavesdropping
    Melody melody;                     // playable pocket whistle, Kiko duet, musical secrets
    int lastSecretWho = -1;            // villager who last echoed a secret motif
    Secrets secrets;                   // shortwave crystal radio and daily message bottles
    int selectedMode = MODE_STANDARD;  // Title screen mode selection
    int dailyOverride = 0;             // optional explicit YYYYMMDD for deterministic tests
    StampBook stamps;                  // persistent checksummed 12-stamp Field Guide
    bool stampsOpen = false;           // viewing Stamp Book inside Pause menu
    int stampCursor = 0;
    uint32_t lastDuetSeq = 0;
    int seenGone = -2, seenBlamed = -2, seenBrave = -2;
    bool seenSixth = false;

    // The story: story_play.h.
    void card(const std::string &text);
    bool allowedStory(int who, int d) const;
    void applyStory(int who, int d);
    std::string hello(int who) const;
    int helloFace(int who) const;
    std::vector<Choice> storyChoices() const;
    bool storyChoose(int id);
    Heard hearClaim(int kind, int about, int grade);
    std::string storyAnswer(const std::string &words);
    void storyHeard();
    void storyKnows(int who, std::vector<std::string> &k) const;
    void storyClaims(Request &r) const;
    void storyTick(float dt);
    void gossip(bool heard);
    void endDay();
    void dawn();
    void sleep();
    void storyInteract(int thing_);
    bool newsLeft(int who) const;
    std::vector<Choice> keepers() const;
    std::vector<std::pair<std::string, std::string>> tale() const;

    void awardStamp(int id)
    {
        if (stamps.grant(id)) saveStamps(dir, stamps);
    }

    void syncRealitySeen()
    {
        seenGone = s.t.gone, seenBlamed = s.t.blamed, seenBrave = s.t.brave, seenSixth = s.t.sixth;
    }

    void placeFinds(int mode, int dateKey)
    {
        static const double ANGLES[5] = {95, 130, 55, 200, 340};
        for (int i = 0; i < 5; i++)
            finds[i] = world.shore(mode == MODE_DAILY && dateKey > 0 ? dailyFindAngle(dateKey, i) : ANGLES[i]);
        finds[COG] = SKERRY;
        finds[CRACKER] = BIG_TREE;
    }

    Game(const std::string &d) : dir(d)
    {
        mkdir(dir.c_str(), 0777);
        hasSave = load(s);
        if (!hasSave) s = Saved();
        selectedMode = (s.mode >= 0 && s.mode < MODE_COUNT) ? s.mode : MODE_STANDARD;
        placeFinds(s.mode, s.dailyDate);
        echo = loadEcho(dir);
        secrets.bottleTakenDay = s.bottleTakenDay;
        secrets.bottleReads = s.bottleReads;
        syncSecrets();
        stamps = loadStamps(dir);
        syncRealitySeen();
        place();
    }

    uint32_t roll() { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return dice; }
    double hour() const { return s.day * 24; }
    bool dark() const { return hour() < 6 || hour() >= 21; }
    bool late() const { return hour() < 4; }
    bool dead() const { return late() && !s.won; }  // the hours when the light is missed
    bool isRaining() const {
        if (dead() || screen == ENDING) return false;
        const uint32_t luck = sum(s.id) / 7 + s.days * 2654435761u;
        return (s.days < 3 ? s.days : (int)(luck / 97 % 4)) == 1 && hour() >= 13 && hour() <= 18;
    }
    bool isWet() const {
        if (dead() || screen == ENDING) return false;
        const uint32_t luck = sum(s.id) / 7 + s.days * 2654435761u;
        return (s.days < 3 ? s.days : (int)(luck / 97 % 4)) == 1 && hour() >= 13 && hour() <= 20;
    }
    bool indoors() const { return hour() < 4 || hour() > 23.05; }  // the doors are locked
    bool inside(int i) const { return s.t.gone == i || (indoors() && far(folk[i].x, folk[i].y, centre(doorstep(i).x), centre(doorstep(i).y)) < 20); }
    static Spot tile(float x, float y)
    {
        if (!std::isfinite(x) || !std::isfinite(y)) return {0, 0};
        const float tx = x / TILE, ty = y / TILE;
        const int ix = tx < -1000.0f ? -1000 : tx > 1000.0f ? 1000 : (int)tx;
        const int iy = ty < -1000.0f ? -1000 : ty > 1000.0f ? 1000 : (int)ty;
        return {ix, iy};
    }
    static float centre(int t) { return t * TILE + TILE / 2.0f; }
    static float far(float ax, float ay, float bx, float by) { return hypotf(ax - bx, ay - by); }
    void note(const std::string &words) { const std::string text = plainly(words); learn(teaches(-1, text)), notice = text, noticeTime = std::max(4.0f, text.size() / 14.0f), noticeX = s.x, noticeY = s.y; }

    void place()
    {
        for (int i = 0; i < FOLK; i++) {
            const Spot at = s.follower == i ? tile(s.x, s.y) : dark() ? doorstep(i) : WORK[i];
            folk[i] = Actor();
            folk[i].x = centre(at.x), folk[i].y = centre(at.y), folk[i].aim = at;
        }
        addressed = guide = -1;
        thing = Thing(), otherWho = -1, wasDead = false, singing = Song(), listens = 0, decoyCooldown = 0, decoyActive = false;
        echoOn = false;
        drama.clearActive();
        director.clearPulses();
        approachingWho = -1;
        kiko = Kiko();
        kiko.x = s.x + 14, kiko.y = s.y - 18;
    }

    // ---- Saving: written beside, then renamed, with the last good one kept ----
    static uint32_t sum(const std::string &t)
    {
        uint32_t h = 2166136261u;
        for (char c : t) h = (h ^ (uint8_t)c) * 16777619u;
        return h;
    }

    // Words from the microphone stay in memory: a file gets "" in their place.
    bool spoken(const std::string &words) const { return !words.empty() && mouth.find(words) != std::string::npos; }
    std::string unspoken(const std::string &words) const { return spoken(words) ? "" : words; }
    Kept unspoken(Kept k) const
    {
        for (int i = 0; i < QUESTIONS; i++) if (k.believed[i] != k.paper[i]) k.believed[i] = unspoken(k.believed[i]);  // the paper is always typed
        k.bye = unspoken(k.bye);
        k.said.erase(std::remove_if(k.said.begin(), k.said.end(), [&](const std::string &one) { return spoken(one); }), k.said.end());
        return k;
    }

    std::string text() const
    {
        const std::string last_ = unspoken(s.lastNightHeard);
        char t[512];
        int n = snprintf(t, sizeof t, "island 1\n%s %.6f %d %.1f %.1f %d %d %d %d %d %d %d %d %d\n", s.id, s.day, s.days, s.x, s.y,
                         s.parts, s.found, s.shells, s.twine, s.cog, s.fish, s.facts, s.follower, s.won);
        for (int i = 0; i < SPEAKERS; i++) n += snprintf(t + n, sizeof t - n, "%d %d\n", s.mood[i], s.used[i]);
        return t + ("night " + std::to_string(s.nights) + " " + std::to_string(s.seen) + " " + unspoken(s.heard) + "\n")
               + (last_.empty() ? "" : "lastheard " + last_ + "\n")
               + (s.mode != MODE_STANDARD || s.dailyDate != 0 ? "mode " + std::to_string(s.mode) + " " + std::to_string(s.dailyDate) + "\n" : "")
               + (secrets.bottleTakenDay >= 0 || secrets.bottleReads > 0 ? "bottle " + std::to_string(secrets.bottleTakenDay) + " " + std::to_string(secrets.bottleReads) + "\n" : "")
               + "known " + std::to_string(s.known) + " " + std::to_string(s.asked) + " " + std::to_string(s.looked) + "\n"
               + storyText(s.t) + textOf(unspoken(s.below));
    }

    bool save()
    {
        const std::string body = text(), tmp = dir + "/save.tmp", main = dir + "/save.txt";
        FILE *f = fopen(tmp.c_str(), "wb");
        if (!f) return false;
        bool good = fprintf(f, "%ssum %u\n", body.c_str(), sum(body)) > 0 && fflush(f) == 0;
        fsync(fileno(f));
        good = fclose(f) == 0 && good;
        Saved unused;
        if (good && read_(main, unused)) rename(main.c_str(), (dir + "/save.bak").c_str());  // never a broken one
        good = good && rename(tmp.c_str(), main.c_str()) == 0;
        if (good) hasSave = true;
        return good;
    }

    bool read_(const std::string &path, Saved &to) const
    {
        FILE *f = fopen(path.c_str(), "rb");
        if (!f) return false;
        char bytes[8192];
        const size_t n = fread(bytes, 1, sizeof bytes - 1, f);
        fclose(f);
        const std::string all(bytes, n);
        const size_t at = all.rfind("sum ");
        if (at == std::string::npos || all.rfind("island 1\n", 0) != 0) return false;
        if (strtoul(all.c_str() + at + 4, NULL, 10) != sum(all.substr(0, at))) return false;
        Saved v;
        int used = 0;
        const char *p = all.c_str() + 9;
        if (sscanf(p, "%32[A-Za-z0-9_-] %lf %d %f %f %d %d %d %d %d %d %d %d %d%n", v.id, &v.day, &v.days, &v.x, &v.y,
                   &v.parts, &v.found, &v.shells, &v.twine, &v.cog, &v.fish, &v.facts, &v.follower, &v.won, &used) != 14) return false;
        p += used;
        for (int i = 0; i < SPEAKERS; i++, p += used) {
            if (sscanf(p, "%d %d%n", &v.mood[i], &v.used[i], &used) != 2) return false;
            if (v.mood[i] < -5 || v.mood[i] > 5 || v.used[i] < 0 || v.used[i] > 255) return false;
        }
        if (sscanf(p, " night %d %d%n", &v.nights, &v.seen, &used) == 2) {  // older saves have no such line
            const char *from = p + used + (p[used] == ' '), *to_ = strchr(from, '\n');
            v.heard = plain(std::string(from, to_ ? to_ - from : 0)).substr(0, MOST_HEARD);
            if (v.nights < 0 || v.seen < 0 || v.seen >= 1 << PAGES) return false;
        }
        const size_t lh = all.find("\nlastheard ");
        if (lh != std::string::npos) {
            const char *from = all.c_str() + lh + 11, *to_ = strchr(from, '\n');
            v.lastNightHeard = plain(std::string(from, to_ ? to_ - from : 0)).substr(0, MOST_HEARD);
        }
        const size_t md = all.find("\nmode ");
        if (md != std::string::npos) {
            int mode = MODE_STANDARD, dateKey = 0;
            if (sscanf(all.c_str() + md + 6, "%d %d", &mode, &dateKey) == 2 && mode >= 0 && mode < MODE_COUNT && dateKey >= 0) {
                v.mode = mode;
                v.dailyDate = dateKey;
            }
        }
        const size_t bt = all.find("\nbottle ");
        if (bt != std::string::npos) {
            int takenDay = -1, reads = 0;
            if (sscanf(all.c_str() + bt + 8, "%d %d", &takenDay, &reads) != 2 || takenDay < -1 || takenDay > 10000 || reads < 0 || reads > 100000) return false;
            v.bottleTakenDay = takenDay;
            v.bottleReads = reads;
        }
        const size_t tale = all.find("\nstory 1 ");                              // nor these
        if (tale != std::string::npos && !storyRead(all.c_str() + tale + 8, v.t)) return false;
        if (!readFrom(all.substr(0, at), v.below)) return false;
        const size_t kn = all.find("\nknown ");
        if (kn == std::string::npos) knownFrom(v);
        else {
            unsigned long long looked = 0;
            if (sscanf(all.c_str() + kn + 7, "%d %d %llu", &v.known, &v.asked, &looked) != 3 || v.known < 0 || v.known > K_ALL
                || v.asked < 0 || v.asked >= 1 << FOLK * ASKS) return false;
            v.looked = looked;
        }
        if (!(v.day >= 0 && v.day < 1) || v.days < 0 || v.parts < 0 || v.parts > ALL_PARTS || v.found < 0 || v.found >= 1 << FINDS
            || v.shells < 0 || v.shells > FINDS || v.facts < 0 || v.facts > ALL_FACTS || v.follower < -1 || v.follower >= FOLK)
            return false;
        v.twine = !!v.twine, v.cog = !!v.cog, v.fish = !!v.fish, v.won = !!v.won && v.parts == ALL_PARTS;
        if (!(v.x >= 0 && v.x < MAP_W * TILE && v.y >= 0 && v.y < MAP_H * TILE && free_(v.x, v.y))) v.x = Saved().x, v.y = Saved().y;
        to = v;
        return true;
    }

    // A save from before this was kept: what follows from the people you have met and from what you have done.
    static void knownFrom(Saved &v)
    {
        for (int i = 0; i < FOLK; i++) {
            const int topics = (v.used[i] | v.used[i] >> 4) & 7;
            if (v.facts & F_MET << i) v.known |= 1 << i | K_WHERE;
            if (topics || v.used[i] & 128 || v.t.step[i]) v.asked |= 1 << (i * ASKS + A_BOAT);
            for (int k = 0; k < 3; k++) if (topics >> k & 1) v.known |= teaches(i, TOPICS[i][k].line) | teaches(i, v.used[i] >> k & 1 ? TOPICS[i][k].glad : TOPICS[i][k].cross) | topicNeeds(i, k);
        }
        static const struct { int fact, deal; } TOLD[] = {{F_WHO, WHO_HAS}, {F_DEPUTY, DEPUTY}, {F_TAB, PAY_TAB}, {F_SECRET, TAB_SECRET}, {F_SPANNER, REPORT_OTTO}, {F_LETTER, REPORT_MIRA}};
        for (const auto &t : TOLD) if (v.facts & t.fact) v.known |= dealNeeds(t.deal) | teaches(DEAL[t.deal].who, DEAL[t.deal].line);
        if (v.facts & F_SPANNER) v.known |= K_SPANNER;
        if (v.facts & F_LETTER) v.known |= K_LETTER;
        if (v.facts & F_SECRET) v.known |= K_SECRET;
        if (v.twine) v.known |= dealNeeds(GET_TWINE);
        if (v.parts) v.known |= K_PARTS;
        if (v.parts & LENS || v.t.step[MIRA]) v.known |= K_LENS | K_MIRA;
        if (v.parts & GEAR || v.t.step[OTTO]) v.known |= K_GEAR | K_OTTO;
        if (v.parts & OIL || v.t.step[BEA]) v.known |= K_OIL | K_BEA | K_STEN | K_COFFEE;
        if (v.t.flags & GULL) v.known |= dealNeeds(PIP_GULL);
        for (int who : {v.t.gone, v.t.blamed, v.t.brave}) if (who >= 0 && who < FOLK) v.known |= 1 << who;
        for (int d = 0; d <= v.days && d < DAWNS; d++) v.known |= teaches(-1, DAWN[d].text);
    }

    bool load(Saved &to) const { return read_(dir + "/save.txt", to) || read_(dir + "/save.bak", to); }

    void newGame(uint32_t seed)
    {
        if (s.days > 0 || s.parts > 0 || !s.heard.empty() || s.nights > 0) {
            saveEcho(dir, s.t.gone, s.days, s.won, unspoken(s.heard));
        }
        echo = loadEcho(dir);
        echoSeen = false, echoOn = false;
        journalPage = 0, book = false, bookAt = 0;
        if (voice && hasSave) voice->forget(s.id);
        const int mode = (selectedMode >= 0 && selectedMode < MODE_COUNT) ? selectedMode : MODE_STANDARD;
        if (mode == MODE_DAILY) {
            const int key = dailyOverride > 0 ? dailyOverride : currentDailyKey();
            dice = dailySeed(key);
            s = Saved();
            s.mode = MODE_DAILY;
            s.dailyDate = key;
            snprintf(s.id, sizeof s.id, "d%08d", key);
            for (int i = 0; i < SPEAKERS; i++) s.mood[i] = dailyMoodShift(key, i);
            placeFinds(MODE_DAILY, key);
        } else {
            dice ^= seed * 2654435761u;
            if (!dice) dice = 1;
            s = Saved();
            s.mode = mode;
            s.dailyDate = 0;
            snprintf(s.id, sizeof s.id, "%08x", roll());
            placeFinds(mode, 0);
        }
        low = Below();
        drama = Drama();
        director.reset();
        nearSent = Request();
        melody.reset();
        lastDuetSeq = melody.duetSeq;
        lastSecretWho = -1;
        secrets.reset();
        syncSecrets();
        stampsOpen = false, stampCursor = 0;
        if (mode == MODE_IRONMAN3D) {
            view3d = true, yaw = faceYaw(face), view3dBlend = 1.0f;
        } else {
            view3d = false, view3dBlend = 0.0f;
        }
        syncRealitySeen();
        const bool arrives = intro && mode != MODE_DAILY;       // everybody's daily island starts at the same place
        if (arrives) s.x = centre(ASHORE.x), s.y = centre(ASHORE.y), face = 1;
        decoyCooldown = 0, decoyBonus = false, decoyActive = false, freshBonus = 0, resonatedDay = -1;
        everRan = ever3d = everWhistled = false;
        resonanceSeq = decoyEndSeq = chirpSeq = 0;
        micNoise = 0, micAlertCooldown = 0, voicePitch = 0.5f, voiceSlope = 0.0f;
        place();
        cards.clear(), wasOut = false;
        for (Print &pr : prints) pr.age = 99;
        printAt = 0, printDist = 0, ironCalm = 0, wellDay = -1, catchFlags = 0, confirmNew = false;
        fishing = 0, biteAt = 0, stride = 0, locked = false, roused = false, caught = 0, signs = 0, knocks = 0, saveIn = 20;
        screen = arrives ? INTRO : PLAY, page = 0;
        note(MODE_INFO[mode].startNote);
        save();
        unlink((dir + "/save.bak").c_str());  // what you said on the old island goes with it
    }

    // ---- Rules ----
    // They don't know you until you have talked once, or have said something they like. Kiko has always known you.
    bool stranger(int who) const { return who < FOLK && s.mood[who] <= 0 && !(s.used[who] & 128) && !s.t.step[who]; }
    bool met(int who) const { return s.facts & F_MET << who; }
    bool heardOf(int bits) const { return !(bits & ~s.known); }
    // They have not heard a word from you yet, so you can only say what somebody says who was just washed ashore.
    bool newcomer(int who) const { return stranger(who) && !(s.asked >> who * ASKS & ((1 << ASKS) - 1)); }
    std::string called(int who) const { return who >= FOLK || heardOf(1 << who) ? NAME[who] : UNNAMED[who]; }
    // What the screen tells you uses no name you have not heard. Words in quotation marks are somebody's, and teach it.
    std::string plainly(const std::string &text) const
    {
        std::string out;
        bool quoted = false;
        for (size_t at = 0; at < text.size(); at++) {
            if (text[at] == '"') quoted = !quoted;
            int who = FOLK;
            if (!quoted && (!at || !isalnum((unsigned char)text[at - 1])))
                for (int i = 0; i < FOLK; i++) if (!heardOf(1 << i) && !text.compare(at, strlen(NAME[i]), NAME[i]) && !isalnum((unsigned char)text.c_str()[at + strlen(NAME[i])])) who = i;
            if (who == FOLK) { out += text[at]; continue; }
            const size_t before = out.find_last_not_of(' ');
            out += before == std::string::npos || strchr(".!?", out[before]) ? capital(called(who)) : called(who);
            at += strlen(NAME[who]) - 1;
        }
        return out;
    }
    void learn(int bits)
    {
        s.known |= bits;
        if (bits & K_SPANNER) s.facts |= F_SPANNER;
        if (bits & K_LETTER) s.facts |= F_LETTER;
        if (bits & K_SECRET) s.facts |= F_SECRET;
    }
    // The line has been read to its end: now its words are yours.
    void lineRead()
    {
        if (c.taught || c.fake || low.mode || c.waiting || c.line.empty()) return;
        c.taught = true, learn(teaches(c.who, c.line));
    }
    static uint64_t bitOf(int who, int id)  // 0: a choice that is never new
    {
        if (id > 0 && id < SORRY && id != COME && id != STAY) return 1ull << id;
        return id >= I_TOPIC && id < I_TOPIC + 3 && topicNeeds(who, id - I_TOPIC) ? 1ull << (DEALS + who * 3 + id - I_TOPIC) : 0;
    }
    void lookedAt()  // the list was on the screen, and you went on
    {
        if (screen == TALK && !c.fake && !low.mode && !c.waiting && c.shown >= c.line.size())
            for (const Choice &one : choices()) if (one.heard == 3) s.looked |= bitOf(c.who, one.id);
    }
    bool allowed(int who, int d) const
    {
        if (d <= 0 || d >= DEALS || who < 0 || who >= FOLK || (DEAL[d].who >= 0 && DEAL[d].who != who)) return false;
        const bool lens = !(s.parts & LENS), gear = !(s.parts & GEAR), oil = !(s.parts & OIL), friend_ = s.mood[who] >= 3;
        const bool fresh = s.t.step[who] == 0;  // these only open the story; what they have comes at its end
        if (s.t.gone == who || s.t.gone == YOU) return false;
        if (d > STAY) return allowedStory(who, d);
        switch (d) {
        case LENS_TWINE: return lens && fresh && s.twine;
        case LENS_LETTER: return lens && fresh && s.facts & F_LETTER;
        case LENS_ASK: return lens && fresh && friend_;
        case GEAR_COG: return gear && fresh && s.cog;
        case GEAR_SPANNER: return gear && fresh && s.facts & F_SPANNER;
        case GEAR_ASK: return gear && fresh && friend_;
        case OIL_FISH: return oil && fresh && s.fish;
        case OIL_TAB: return oil && fresh && s.facts & F_TAB;
        case OIL_SECRET: return oil && fresh && s.facts & F_SECRET;
        case OIL_ASK: return oil && fresh && friend_;
        case GET_TWINE: return lens && s.t.step[MIRA] == 0 && !s.twine && s.t.gone != MIRA && s.facts & F_MET << MIRA;
        case DEPUTY: return !(s.facts & F_DEPUTY);
        case SHELL_FINE: return !(s.facts & F_DEPUTY) && s.shells > 0;
        case REPORT_OTTO: return s.facts & F_DEPUTY && unheard(K_SPANNER) && gear && s.t.gone != OTTO;
        case REPORT_MIRA: return s.facts & F_DEPUTY && unheard(K_LETTER) && lens && s.t.gone != MIRA;
        case WHO_HAS: return !(s.facts & F_WHO) && s.mood[STEN] >= 1 && s.t.gone != MIRA && s.t.gone != OTTO && s.t.gone != BEA;
        case PAY_TAB: return oil && !(s.facts & F_TAB) && s.mood[STEN] >= 1 && s.t.gone != BEA && (s.facts & (F_MET << BEA));
        case TAB_SECRET: return oil && unheard(K_SECRET) && s.mood[STEN] >= 2 && s.t.gone != BEA;
        case COME: return s.follower != who && s.mood[who] >= 0 && !stranger(who);
        case STAY: return s.follower == who;
        }
        return false;
    }

    // The only place where something changes hands.
    bool apply(int who, int d)
    {
        if (!allowed(who, d)) return false;
        const int before_ = s.parts;
        switch (d) {
        case LENS_TWINE: s.twine = 0, s.t.step[who] = 1; break;
        case LENS_LETTER: s.t.promised |= 1 << MIRA; // fall through
        case LENS_ASK: case GEAR_SPANNER: case GEAR_ASK: case OIL_TAB: case OIL_SECRET: case OIL_ASK: s.t.step[who] = 1; break;
        case GEAR_COG: s.cog = 0, s.t.step[who] = 1; break;
        case OIL_FISH: s.fish = 0, s.t.step[who] = 1; break;
        case GET_TWINE: s.twine = 1; break;
        case SHELL_FINE: s.shells--; // fall through
        case DEPUTY: s.facts |= F_DEPUTY; break;
        case REPORT_OTTO: s.facts |= F_SPANNER; break;
        case REPORT_MIRA: s.facts |= F_LETTER; break;
        case WHO_HAS: s.facts |= F_WHO; break;
        case PAY_TAB: s.facts |= F_TAB; break;
        case TAB_SECRET: s.facts |= F_SECRET; break;
        case COME: s.follower = who; break;
        case STAY: s.follower = -1; break;
        default: applyStory(who, d);
        }
        if (d <= OIL_ASK) s.t.since[who] = s.days, mood(who, 1), note(std::string(NAME[who]) + (who == BEA ? " wants to ask you something about Sten." : " wants to see you again tomorrow."));
        if (s.parts != before_) {
            if (s.mood[who] < 2) s.mood[who] = 2;
            note(s.parts == ALL_PARTS ? "All three parts! Take them to the lighthouse door."
                 : std::string("You got the ") + (who == MIRA ? "lens." : who == OTTO ? "gear." : "lamp oil."));
            save();
        } else if (d == GET_TWINE) note("You got a ball of twine.");
        return true;
    }

    // ---- Talking ----
    std::vector<std::string> knows(int who) const
    {
        std::vector<std::string> k;
        if (stranger(who)) {
            k.push_back("The storm broke the lighthouse, and no ship comes in without it.");
            k.push_back("You have never met the player before. All you know is that their boat broke on the south beach in the storm.");
            k.push_back("You are careful with strangers: one or two short sentences. Wait for them to say who they are and what they want. Do not name other islanders and do not offer or ask for a favour unless the player brings it up.");
        } else {
            k.push_back("The storm broke the lighthouse. The player is collecting its lens, gear and lamp oil.");
            std::string have = "The player has found: ";
            have += s.parts & LENS ? "lens, " : "";
            have += s.parts & GEAR ? "gear, " : "";
            have += s.parts & OIL ? "lamp oil, " : "";
            k.push_back(s.parts ? have.substr(0, have.size() - 2) + "." : "The player has found no part yet.");
        }
        char when[64];
        snprintf(when, sizeof when, "It is about %d o'clock%s.", (int)hour(), dark() ? " and dark" : "");
        k.push_back(when);
        {                                         // also for a stranger's question, or a small model makes them up
            static const char *const LIVES[FOLK] = {"Mira, the fisher on the quay. ", "Otto, the tinker in his shed. ", "Bea, who has the shop. ",
                                                    "Sten, the old keeper on the bench below the tower. ", "Pip, nine years old, who plays harbour police. "};
            std::string all = "The people here: ";
            for (int i = 0; i < FOLK; i++) if (i != who && i != s.t.gone) all += LIVES[i];
            k.push_back(all + "Nobody else.");
        }
        if (who == MIRA) {
            k.push_back(s.parts & LENS ? "You gave the player the lens." : "The lens came up in your net. Your net is torn.");
            if (s.twine) k.push_back("The player carries a ball of twine.");
            if (s.facts & F_LETTER) k.push_back("The player has heard that you keep a letter you cannot read.");
        } else if (who == OTTO) {
            k.push_back(s.parts & GEAR ? "You gave the player the gear." : "The gear is in your egg timer. A brass cog would replace it.");
            if (s.cog) k.push_back("The player carries a brass cog.");
            if (s.facts & F_SPANNER) k.push_back("The player knows you were at the lighthouse before the storm with a spanner.");
        } else if (who == BEA) {
            k.push_back(s.parts & OIL ? "You gave the player the lamp oil." : "You have one can of lamp oil.");
            if (s.fish) k.push_back("The player carries a fresh fish.");
            if (s.t.gone != STEN) k.push_back(s.facts & F_TAB ? "Sten has just paid his tab." : "Sten officially owes you for thirty-one coffees.");
        } else if (who == STEN) {
            std::string where;
            if (s.t.gone != MIRA) where += "Mira has the lens. ";
            if (s.t.gone != OTTO) where += "Otto has the gear in his egg timer. ";
            if (s.t.gone != BEA) where += "Bea has the oil.";
            if (!where.empty()) k.push_back(where);
        } else if (who == PIP) {
            k.push_back(s.facts & F_DEPUTY ? "The player is your deputy." : "You want a deputy, or a good shell.");
        } else {
            k.push_back("You go everywhere with the player. You can fetch things for them.");
            if (who == PARROT_ID && s.parts != (LENS | GEAR | OIL))
                k.push_back(std::string("The missing parts are not in the lighthouse. You do not know who has them") + (s.t.gone == STEN ? "." : ", but Sten may know."));
        }
        if (s.follower == who) k.push_back("You are walking along with the player.");
        if (who < FOLK && !s.won) k.push_back("Everybody on the island locks the door from midnight to four. If asked why, you get uneasy and change the subject.");
        if (who == PARROT_ID && s.nights) k.push_back("You saw something very tall on the beach after midnight, and you do not want to talk about it.");
        else if (!s.won && who < FOLK && hour() > 19) k.push_back("It is getting late. You lock your door well before midnight, you want the player indoors by then, and you change the subject when they ask why.");
        else if (s.nights) k.push_back("You heard the player walking about outside after midnight. It frightens you, and you want them to stay in.");
        if (who < FOLK && s.seen & 16 && s.below.stage != L_OVER) k.push_back(s.t.gone >= 0 && s.t.gone < FOLK ? "There were five houses here once, and there are four now. You cannot remember who lived in the fifth. If asked, you notice that, and it frightens you." : "There were six houses here once, and there are five now. You cannot remember who lived in the sixth. If asked, you notice that, and it frightens you.");
        storyKnows(who, k);
        low.aftermath(*this, who, k);
        return k;
    }

    // What can be chosen now; the list follows from the state, so it is never out of date.
    std::vector<Choice> choices() const
    {
        std::vector<Choice> list;
        if (screen == TALK && low.mode) return low.choices(*this);
        if (screen == TITLE) {
            if (confirmNew) {
                list.push_back({I_CONTINUE, "Cancel (keep save)"});
                list.push_back({I_NEW, "Start over (delete)"});
            } else {
                if (hasSave) list.push_back({I_CONTINUE, "Continue"});
                list.push_back({I_NEW, "New island"});
                list.push_back({I_MODE, std::string("Mode: ") + modeName(selectedMode)});
                if (canQuit) list.push_back({I_QUIT, "Quit"});
            }
        } else if (screen == KEEPER_) {
            list = keepers();
        } else if (screen == PAUSE) {
            list = {{I_RESUME, "Go on"}, {I_BOOK, "Journal"}, {I_STAMPS, "Stamps"}, {I_LEAVE, "Save and leave"}};
            if (touch >= 0) list.insert(list.end() - 1, {I_TOUCH, touch ? touch == 1 ? "Rumble: low" : "Rumble: full" : "Rumble: off"});
        } else if (screen == TALK && c.fake) {
            list = {{I_FALSE, c.step ? "Go on" : "Is that you?"}, {I_SAY, "Say something..."}, {I_BYE, "Step back slowly"}};
        } else if (screen == TALK && dead() && c.who == PARROT_ID) {
            list.push_back({I_BYE, "Hush now"});
        } else if (screen == TALK && !c.waiting) {
            if (c.who < FOLK && c.topic < 0) list = storyChoices();
            if (!list.empty()) return list;
            if (c.topic >= 0) {
                const Topic &t = TOPICS[c.who][c.topic];
                const Choice good = {I_GOOD, t.good}, bad = {I_BAD, t.bad};
                if ((c.who + c.topic) % 2) list = {bad, good};
                else list = {good, bad};
            } else {
                const auto ask = [&] {
                    static const int KNOWN_[ASKS] = {0, 0, K_WHERE, K_PARTS, 0};
                    for (int a = 0; a < ASKS && c.who < FOLK; a++) {
                        const bool asked = s.asked >> (c.who * ASKS + a) & 1;
                        const bool open = a == A_BOAT ? newcomer(c.who) : a == A_WHO ? !heardOf(1 << c.who) : a == A_IDA ? !asked : !heardOf(KNOWN_[a]);
                        if (open) list.push_back({I_ASK + a, ASK_LABEL[a]});
                    }
                };
                if (c.who < FOLK && newcomer(c.who)) {
                    ask();
                    list.push_back({I_SAY, ears ? "Say something... (or hold L2 and talk)" : "Say something..."});
                    list.push_back({I_BYE, "Goodbye"});
                    return list;
                }
                if (c.news) list = {{I_WHO, "Who told you that?"}, {I_UNTRUE, "That isn't true."}};
                if (c.who < FOLK)
                    for (int d = 1; d < DEALS; d++)
                        if (allowed(c.who, d) && d != STAY && d != COME && heardOf(dealNeeds(d))) list.push_back({d, DEAL[d].label, bitOf(c.who, d) & ~s.looked ? 3 : 0});
                for (int i = 0; i < 3; i++)
                    if (!(s.used[c.who] & 1 << i) && heardOf(topicNeeds(c.who, i)))
                        list.push_back({I_TOPIC + i, TOPICS[c.who][i].label, s.used[c.who] & 16 << i ? 1 : bitOf(c.who, I_TOPIC + i) & ~s.looked ? 3 : 0});
                ask();
                if (c.who < FOLK && !stranger(c.who)) list.push_back({I_NEWS, "What are people saying?", newsLeft(c.who) ? 0 : 2}), list.push_back({I_TELL, "Tell them something about somebody", s.t.told[c.who] == s.days ? 2 : 0});
                list.push_back({I_SAY, ears ? "Say something... (or hold L2 and talk)" : "Say something..."});
                if (c.who < FOLK)
                    for (int d : {COME, STAY})
                        if (allowed(c.who, d)) list.push_back({d, DEAL[d].label});
                for (int i = 0; i < 3; i++)
                    if (s.used[c.who] & 1 << i) list.push_back({I_TOPIC + i, TOPICS[c.who][i].label, unheard(teaches(c.who, TOPICS[c.who][i].line)) ? 0 : 2});
                list.push_back({I_BYE, "Goodbye"});
            }
        }
        return list;
    }

    int unheard(int bits) const { return bits & ~s.known; }
    bool namesGone(const std::string &line) const { return s.t.gone >= 0 && s.t.gone < FOLK && word(line, NAME_WORD[s.t.gone]); }
    // Nobody remembers who is gone: the sentence that names them is left out.
    std::string remembered(const std::string &line) const
    {
        std::string out;
        for (size_t from = 0; from < line.size();) {
            size_t to = line.find_first_of(".!?", from);
            to = to == std::string::npos ? line.size() : to + 1;
            const std::string one = line.substr(from, to - from);
            if (!namesGone(one)) out += one;
            from = to;
        }
        return out;
    }

    // Our own words, whoever else can speak: first meetings, offers, and everything a story cannot go on without.
    void written(const std::string &said, const std::string &line)
    {
        c.you = said, c.line = line, c.model = c.taught = false, c.shown = 0, c.cursor = 0, c.sung = said.empty() ? -1 : 0;
    }

    void say(const std::string &said, const std::string &fallback, const std::string &brief = "")
    {
        c.taught = false;
        c.you = said, c.fallback = fallback, c.shown = 0, c.cursor = 0, c.sung = said.empty() ? -1 : 0;
        if (!voice) {
            c.line = fallback, c.model = false;
            settle();
            if (c.own) storyHeard(), c.own = false;
            return;
        }
        Request r = request(said);
        r.talk = c.talk = ++talks;
        if (!brief.empty()) r.knows.push_back(brief);
        else if (!c.own && c.who < FOLK && !low.mode && unheard(teaches(c.who, fallback))) r.knows.push_back("Tell the player this now, in your own words: " + fallback);
        c.line.clear(), c.waiting = true, c.wait = 0, c.model = false;
        voice->send(r);
    }

    Request greetingRequest(int who) const
    {
        Request r;
        r.who = ID[who], r.save = s.id, r.mood = s.mood[who];
        r.knows = knows(who);
        for (int d = 1; d < DEALS && who < FOLK; d++)
            if (DEAL[d].action[0] && allowed(who, d)) {
                const std::string one = std::string(DEAL[d].action) + " " + DEAL[d].meaning;
                if (std::find(r.may.begin(), r.may.end(), one) == r.may.end()) r.may.push_back(one);
            }
        return r;
    }

    static bool sameRequest(const Request &a, const Request &b)
    {
        return a.who == b.who && a.save == b.save && a.said == b.said && a.mood == b.mood
            && a.knows == b.knows && a.may == b.may && a.about == b.about && a.claims == b.claims;
    }

    Request request(const std::string &said)
    {
        Request r = greetingRequest(c.who);
        r.said = said, r.aloud = spoken(said);
        if (c.own)                                   // who walks with you follows from your words alone (grant), not from what a model makes of them
            r.may.erase(std::remove_if(r.may.begin(), r.may.end(), [](const std::string &one) { return !one.compare(0, 5, "come ") || !one.compare(0, 5, "stay "); }), r.may.end());
        if (c.who < FOLK && !low.mode && !c.fake && !c.model && !c.line.empty())
            r.knows.push_back("You have just said to the player: \"" + c.line + "\"");
        storyClaims(r);
        return r;
    }

    // The keyboard opens for the player's own words: a mind reads all the rest meanwhile.
    void openKeys()
    {
        screen = KEYS, c.typed.clear();
        expectWords();
    }

    void expectWords()
    {
        if (!voice || low.mode || c.fake) return;
        const bool own = c.own;
        c.own = true;
        const Request r = request("words");
        c.own = own;
        voice->expect(r);
    }

    // The words and the one wish of a model. Everything is checked again here.
    void hear(float dt)
    {
        if (!voice || !c.waiting) return;
        std::vector<Piece> pieces;
        voice->take(pieces);
        for (const Piece &p : pieces) {
            if (p.talk != c.talk || !c.waiting) continue;
            c.wait = 0;
            const std::string text = plain(p.text);
            if (c.line.size() < MOST_WORDS) c.line += text.substr(0, MOST_WORDS - c.line.size());
            if (!p.act.empty() && c.pendingAct.empty()) c.pendingAct = p.act;
            if (p.mood) c.pendingMood = std::max(-1, std::min(1, c.pendingMood + (p.mood > 0 ? 1 : -1)));
            if (p.face >= 0 && p.face < FEELS) c.pendingFace = p.face;
            if (!p.heard.empty() && c.pendingHeard.empty()) c.pendingHeard = plain(p.heard).substr(0, MOST_HEARD);
            if (p.end) {
                c.waiting = false, c.model = p.model;
                if (!p.model) continue;
                if (!c.pendingAct.empty()) {
                    if (low.mode) low.wish = true;
                    else if (!c.acted && c.who < FOLK)
                        for (int d = 1; d < DEALS; d++)
                            if (c.pendingAct == DEAL[d].action && !(c.own && (d == COME || d == STAY)) && apply(c.who, d)) {
                                c.acted = true;
                                break;
                            }
                }
                if (c.own) mood(c.who, c.pendingMood);
                if (c.own && !c.pendingHeard.empty()) c.heard = c.pendingHeard;
                if (c.pendingFace >= 0) c.feel = c.pendingFace;
                else if (c.pendingMood) c.feel = c.pendingMood > 0 ? HAPPY : ANGRY;
            }
        }
        if (c.waiting && (c.wait += dt) > MOST_THOUGHT) voice->drop(), c.waiting = false, c.model = false;
        if (c.waiting) return;
        if (!c.model || c.line.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") == std::string::npos)
            c.line = c.fallback, c.shown = 0, c.model = false;
        if (low.mode) { low.settled(*this); return; }
        if (!c.model || !c.own) settle();  // a written answer counts the same whoever speaks
        const bool own = c.own;
        c.judge = 0, c.own = false;
        if (own) storyHeard();
    }

    void settle()
    {
        mood(c.who, c.judge);
        if (c.judge) c.feel = c.judge > 0 ? HAPPY : ANGRY;
        c.judge = 0;
    }
    void mood(int who, int change)
    {
        if (who < 0 || who >= SPEAKERS) return;
        change = std::max(-5, std::min(5, change));
        s.mood[who] = std::max(-5, std::min(5, s.mood[who] + change));
    }

    void open(int who, bool called = false)  // called: your words come next, so nobody greets you first
    {
        c = Conversation();
        c.who = who, c.called = called;
        nearSent = Request();
        if (!cards.empty() && s.days == 0 && cards[0] == DAWN[0].text) cards.erase(cards.begin()), cardTime = 0;
        c.feel = s.mood[who] >= 3 ? HAPPY : s.mood[who] <= -2 ? ANGRY : CALM;
        screen = TALK;
        if (who < FOLK) last = who;
        if (dead() && who == PARROT_ID) {  // no model here: these words are ours
            c.line = KIKO_DARK[talks++ % 3], c.feel = AFRAID;
            return;
        }
        const bool met = this->met(who);
        const bool gave = (who == MIRA && s.parts & LENS) || (who == OTTO && s.parts & GEAR) || (who == BEA && s.parts & OIL)
                          || (who == STEN && s.facts & F_WHO) || (who == PIP && s.facts & F_DEPUTY) || (who == PARROT_ID && met);
        float wRain = 0, wFog = 0, wWind = 0.15f;
        liveWeather(wRain, wFog, wWind);
        const std::string reactive = (who < FOLK) ? secretsGreeting(*this, who, met, wRain, wFog, wWind) : std::string();
        s.facts |= F_MET << who;
        if (called) {
            if (who < FOLK && drama.active && (who == drama.a || who == drama.b)) drama.clearActive();
            return;
        }
        if (s.below.stage == L_OVER && s.below.end == END_NAME && !(low.greeted >> who & 1)) { low.greeted |= 1 << who; say("", FORGOT[who]); return; }
        const std::string first = hello(who);
        if (!first.empty()) c.feel = helloFace(who);
        if (!first.empty() && (s.t.gone == YOU || (who < FOLK && (s.t.ask[who].by >= 0 || s.t.step[who] == 1)))) { c.line = first; return; }  // these words are ours too
        if (who < FOLK && first.empty() && !s.won && newcomer(who)) {  // the first words to somebody they have never seen
            c.line = FIRST[who];
            if (who == OTTO || who == PIP) c.feel = SURPRISED;
            return;
        }
        if (who < FOLK && drama.active && (who == drama.a || who == drama.b)) drama.clearActive();
        if (who < FOLK && first.empty() && s.t.gone != who && s.t.gone != YOU) {
            const int slot = drama.consumeCaught(who);
            if (slot) { c.feel = SURPRISED; say("", dramaCaughtLine(who, slot)); return; }
        }
        if (who < FOLK && first.empty() && !gave && !s.won && !s.t.step[who] && unheard(teaches(who, HELLO[who])) && !namesGone(HELLO[who])) {
            c.line = HELLO[who];                     // an offer, and the choice that takes it opens when you have read it
            return;
        }
        say("", !first.empty() ? first : !met && who < FOLK ? FIRST[who] : !reactive.empty() ? reactive : gave ? AGAIN[who] : HELLO[who]);
    }

    void leave()
    {
        if (low.mode) { low.back(*this); return; }
        lookedAt();
        if (c.waiting && voice) voice->drop();
        c.waiting = false, c.next.clear();
        screen = PLAY;
        if (!c.you.empty() && !c.fake) s.used[c.who] |= 128;
        if (!c.you.empty()) whistling.rest = 2.5f;  // Kiko tries what he just heard
        if (c.fake) {  // it does not need the disguise any more
            c.fake = false, otherWho = -1;
            thing.x = other.x, thing.y = other.y, thing.on = true;
        }
    }

    std::string answer(const std::string &typed)
    {
        std::string t = typed;
        for (char &ch : t) ch = tolower((unsigned char)ch);
        const auto has = [&](const char *w) { return t.find(w) != std::string::npos; };
        const int who = c.who;
        if (who < FOLK) {
            if (has("who are you") || has("your name")) return ASK_LINE[who][A_WHO];
            if (has("where am i") || has("what is this place")) return ASK_LINE[who][A_WHERE];
            if (word(t, "ida") && !(s.t.flags & (KNOWS_IDA | MET_IDA))) return ASK_LINE[who][A_IDA];
            if (stranger(who)) {
                if (word(t, "lens|gear|oil|part|parts|light|lighthouse|lamp")) return ASK_LINE[who][A_LIGHT];
                if (word(t, "boat|ship|storm|rocks|wrecked")) return ASK_LINE[who][A_BOAT];
                if (word(t, "hello|hi|hey")) return "Hello. You look like you've had a hard night. Are you all right?";
            }
        }
        if ((has("please") || has("thank") || has("love") || has("sorry") || has("beautiful")) && !(s.used[c.who] & 8)) {
            s.used[c.who] |= 8;
            c.judge = 1;
            return "Well, that was nicely said.";
        }
        if (word(t, "hello|hi")) return HELLO[c.who];
        if (word(t, "lens|gear|oil|part|parts|light|lighthouse|lamp"))
            return (c.who == MIRA && s.parts & LENS) || (c.who == OTTO && s.parts & GEAR) || (c.who == BEA && s.parts & OIL)
                       ? AGAIN[c.who] : HELLO[c.who];
        if (has("kiko"))
            return c.who == PARROT_ID ? "Kiko is right here! Did you want something?"
                                      : "Is he your parrot? He's lovely. He was looking in through my window this morning.";
        if (has("cracker"))
            return c.who == PARROT_ID ? "Did you say cracker? Kiko heard cracker. Check the old big tree!"
                                      : "Don't give him any biscuits, or he'll follow you around for the rest of your life.";
        if (word(t, "ida|sixth"))
            return s.t.flags & (KNOWS_IDA | MET_IDA)
                       ? "There are some old stones east of the shop. I counted the houses again last night, and I don't want to talk about it."
                       : ASK_LINE[MIRA][A_IDA];
        if (has("midnight") || has("door"))
            return !s.won ? "We all lock our doors before midnight, and you should too. I'd rather not say why."
                          : "Now that the light is back, I think I'll leave my door open tonight.";
        if (has("well"))
            return "It's very deep. Some people throw a shell in, and they say it answers.";
        if (has("ghost") || has("tall"))
            return dead() ? "Keep your eyes on it and don't blink. Whatever you do, keep looking."
                          : "There's nobody that tall on this island. Where did you see them?";
        if (has("sing") || has("whistle"))
            return c.who == PARROT_ID ? "Kiko whistles what you say! Out after dark, it even makes that thing stop and listen."
                                      : "Don't sing outside after midnight. Sometimes the island sings your own words back.";
        return DEFAULT_REPLY[c.who];
    }

    void choose(int id)
    {
        if (id > I_LOW && id < L_LOW_END) { low.choose(*this, id); return; }
        lookedAt();
        if (screen == TALK && !c.fake) c.result.clear();
        if (screen == TALK && !c.fake && storyChoose(id)) return;
        if (id < DEALS || id == I_SAY || (id >= I_TOPIC && id < I_GOOD)) c.news = false;
        if (screen == TITLE && confirmNew && id == I_CONTINUE) { confirmNew = false, cursor = 0; return; }
        if (id == I_CONTINUE) {
            screen = PLAY, low = Below(), stampsOpen = false;
            nearSent = Request();
            secrets.bottleTakenDay = s.bottleTakenDay;
            secrets.bottleReads = s.bottleReads;
            syncSecrets();
            selectedMode = (s.mode >= 0 && s.mode < MODE_COUNT) ? s.mode : MODE_STANDARD;
            placeFinds(s.mode, s.dailyDate);
            if (s.mode == MODE_IRONMAN3D) view3d = true, yaw = faceYaw(face), view3dBlend = 1.0f;
            syncRealitySeen();
            place();
            note("Welcome back.");
        }
        else if (id == I_NEW) {
            if (hasSave && !confirmNew) { confirmNew = true, cursor = 0; return; }
            newGame((uint32_t)(time * 1000));
        }
        else if (id == I_MODE) {
            selectedMode = (selectedMode + 1) % MODE_COUNT;
            cursor = hasSave ? 2 : 1;
        }
        else if (id == I_RESUME) { stampsOpen = false; screen = low.on ? BELOW : PLAY; }
        else if (id == I_BOOK) { stampsOpen = false; screen = JOURNAL, before = PAUSE; }
        else if (id == I_STAMPS) { stampsOpen = true, stampCursor = 0; }
        else if (id == I_LEAVE) { stampsOpen = false; save(); screen = TITLE, cursor = 0; }
        else if (id == I_QUIT) quit = true;
        else if (id == I_TOUCH) touch = (touch + 1) % 3;
        else if (id == I_BYE) leave();
        else if (id == I_FALSE) falseTalk("");
        else if (id >= I_KEEP) s.t.flags |= id == I_KEEP ? KEEPER_YOU : id == I_KEEP + 1 ? KEEPER_STEN : 0, lightUp();
        else if (id == I_SAY) openKeys();
        else if (id >= I_ASK && id < I_ASK + ASKS) {
            const int a = id - I_ASK, bit = 1 << (c.who * ASKS + a);
            const bool again = s.asked & bit;
            const std::string line = a == A_IDA && s.t.flags & (KNOWS_IDA | MET_IDA) ? answer("ida") : remembered(ASK_LINE[c.who][a]);
            s.asked |= bit, c.news = false;
            if (a == A_WHERE) learn(K_WHERE);
            if (a == A_IDA) c.feel = AFRAID;
            if (again) written(ASK_LABEL[a], line);           // the first answer did not say it, so now it is ours
            else say(ASK_LABEL[a], line, "The player asks you that now. Tell them this, in your own words: " + line);
        }
        else if (id >= I_TOPIC && id < I_TOPIC + 3) {
            c.topic = id - I_TOPIC;
            if (s.used[c.who] & 1 << c.topic) {                            // again: they remember, and nothing is won
                const Topic &t = TOPICS[c.who][c.topic];
                c.topic = -1;
                if (unheard(teaches(c.who, t.line))) written(t.label, t.line);
                else if (unheard(teaches(c.who, t.glad))) written(t.label, t.glad);
                else say(t.label, t.glad);
                return;
            }
            written(TOPICS[c.who][c.topic].label, TOPICS[c.who][c.topic].line);  // ours: the two replies answer these words
        } else if (id == I_GOOD || id == I_BAD) {
            const Topic &t = TOPICS[c.who][c.topic];
            s.used[c.who] |= (id == I_GOOD ? 1 : 16) << c.topic;
            c.topic = -1;
            c.judge = id == I_GOOD ? 1 : -1;
            if (s.heard.empty()) s.heard = plain(id == I_GOOD ? t.good : t.bad).substr(0, MOST_HEARD);  // somebody heard that
            say(id == I_GOOD ? t.good : t.bad, id == I_GOOD ? t.glad : t.cross);
        } else if (apply(c.who, id)) {
            c.feel = DEAL[id].feel, written(DEAL[id].label, DEAL[id].line);
        }
    }

    // ---- The world ----
    bool free_(float x, float y) const
    {
        if (s.t.sixth && dead() && x > SIXTH.x * TILE - 5 && x < (SIXTH.x + 4) * TILE + 5 && y > SIXTH.y * TILE + 8 && y < (SIXTH.y + 3) * TILE + 3) return false;
        for (int dx : {-4, 4})
            for (int dy : {-3, 2}) {
                const float px = x + dx, py = y + dy;
                if (px < 0 || py < 0 || !world.walkable((int)px / TILE, (int)py / TILE)) return false;
            }
        return true;
    }

    int nearest() const
    {
        int best = -1;
        float least = 24;
        for (int i = 0; i < FOLK; i++) {
            if (inside(i)) continue;
            const float d = far(s.x, s.y, folk[i].x, folk[i].y) + (s.follower == i ? 10 : 0);  // the others first
            if (d < least) least = d, best = i;
        }
        return best;
    }

    bool near_(Spot t, float range) const { return far(s.x, s.y, centre(t.x), centre(t.y)) < range; }
    bool nearRadio() const { return !low.on && screen == PLAY && near_(RADIO_SPOT, RADIO_RANGE); }
    bool nearBottle() const { return !low.on && screen == PLAY && secretsBottleVisible(secrets, s.days) && near_(secrets.bottleSpot, BOTTLE_RANGE); }
    void syncSecrets() { secretsSyncBottle(secrets, world, s.id, s.days, finds, s.t.gone); }
    void liveWeather(float &rain, float &fog, float &wind) const
    {
        rain = 0, fog = 0, wind = 0.15f;
        if (screen == TITLE || screen == ENDING) return;
        if (dead()) { wind = 0; return; }
        const double h = hour();
        const uint32_t luck = sum(s.id) / 7 + s.days * 2654435761u;
        const int kind = s.days < 3 ? s.days : (int)(luck / 97 % 4);
        const auto band = [&](double from, double to, double soft) {
            return (float)std::max(0.0, std::min(1.0, std::min(h - from, to - h) / soft));
        };
        if (kind == 0) fog = band(5, 11.2, 2.4);
        if (kind == 1) rain = band(13, 18, 1), fog = 0.25f * rain;
        if (kind == 2) wind = std::max(wind, band(15, 24, 2.5));
        if (rain > 0) wind = std::max(wind, 0.5f * rain);
    }

    int findNear(float x, float y, float range, bool special) const
    {
        int best = -1;
        for (int i = 0; i < FINDS; i++) {
            if (s.found & 1 << i || (!special && i >= COG)) continue;
            const float d = far(x, y, centre(finds[i].x), centre(finds[i].y));
            if (d < range) range = d, best = i;
        }
        return best;
    }

    void take(int i)
    {
        s.found |= 1 << i;
        if (i == COG) s.cog = 1, note("Kiko brought a brass cog!");
        else if (i == CRACKER) mood(PARROT_ID, 3), note("Kiko found a cracker, and he's very happy about it.");
        else s.shells++, note("You found a shell.");
    }

    void openFalse()
    {
        c = Conversation();
        c.who = otherWho, c.fake = true, c.line = FALSE_LINES[0];
        awardStamp(STAMP_WHO_ARE_YOU);
        screen = TALK;
    }

    void interact()
    {
        const int who = nearest(), leaf = pageNear();
        if (leaf >= 0) {
            s.seen |= 1 << leaf, page_ = leaf, screen = PAGE;
            if (leaf == 4) s.t.flags |= KNOWS_IDA;  // page five names the sixth house
            awardStamp(STAMP_PAGE_DARK);
            save();
            return;
        }
        if (low.meet(*this)) return;
        if (otherWho >= 0 && far(s.x, s.y, other.x, other.y) < 24) {
            openFalse();
            return;
        }
        int which = 0;
        const int at = touching(which), thing_ = who >= 0 && at != T_SIXTH && at != T_HULL ? T_NONE : at;  // that door and the boat go before anybody beside them
        if (thing_ == T_HULL || thing_ == T_SIXTH || thing_ == T_PLOT) { storyInteract(thing_); return; }
        if (who >= 0) open(who);
        else if (nearBottle() && secretsOpenBottle(secrets, s.days)) {
            s.bottleTakenDay = secrets.bottleTakenDay;
            s.bottleReads = secrets.bottleReads;
            learn(teaches(-1, secrets.bottleText) & K_NAMES);
            return;
        } else if (nearRadio()) {
            secrets.radioOpen = true;
            secrets.needlePos = (float)secrets.band;
            secrets.tuneGlow = 0.7f;
            secrets.tuneSeq++;
            note("Otto's radio takes a moment to get warm, and then it starts to hum.");
            return;
        } else if (thing_ == T_DOOR) knock(which);
        else if (thing_ == T_TOWER) {
            if (s.won && low.enter(*this)) return;
            if (s.won) note("The light is turning. The ships can see the island again.");
            else if (s.parts != ALL_PARTS) {
                std::string miss;
                if (!(s.parts & LENS)) miss += "lens, ";
                if (!(s.parts & GEAR)) miss += "gear, ";
                if (!(s.parts & OIL)) miss += "lamp oil, ";
                miss.resize(miss.size() - 2);
                note("Still missing: " + miss + ".");
            }
            else if (!agreed(s.t, HERE, YOU))
                card("The lens sits, the gear bites and the oil is in the lamp, and it won't catch. The match goes out as if somebody had breathed on it. It seems to want three of them to believe that it'll burn.");
            else screen = KEEPER_, cursor = 0;
        } else if (thing_ == T_FISH) {
            fishing = 0.001f;
            biteAt = isRaining() ? 0.8f + roll() % 110 / 100.0f : 1.5f + roll() % 200 / 100.0f;
            note(isRaining() ? "You throw the line out in the rain, and you wait." : "You throw the line out, and you wait.");
        } else if (thing_ == T_ANVIL && dead()) {
            ironCalm = 10.0f;
            note("You put your hands on the cold iron, and you feel a little calmer.");
        } else if (thing_ == T_BIG_TREE) {
            if (s.t.gone >= 0 && s.t.gone < FOLK)
                note(std::string("There are names carved in the bark. Somebody has scratched out ") + NAME[s.t.gone] + ".");
            else if (dead())
                note("Somebody has carved a name low down in the bark, and it looks new. It says \"Ida\".");
            else if (s.t.flags & (KNOWS_IDA | MET_IDA))
                note("There are names carved in the bark. The lowest one is under the moss, and it says \"Ida\".");
            else note(THINGS[T_BIG_TREE].day);
        } else if (thing_ == T_WELL && s.shells > 0 && wellDay != s.days) {
            s.shells--, wellDay = s.days;
            if (dead()) {
                int best = -1;
                float least = 1e9f;
                for (int i = 0; i < PAGES; i++) {
                    if (s.seen & 1 << i) continue;
                    const float d = far(s.x, s.y, centre(LOG[i].at.x), centre(LOG[i].at.y));
                    if (d < least) least = d, best = i;
                }
                if (best < 0) note("You hear the shell hit the water. You already have all five pages.");
                else {
                    const float dx = centre(LOG[best].at.x) - s.x, dy = centre(LOG[best].at.y) - s.y;
                    const char *ns = dy < -24 ? "north" : dy > 24 ? "south" : "";
                    const char *ew = dx < -24 ? "west" : dx > 24 ? "east" : "";
                    const std::string dir = ns[0] && ew[0] ? std::string(ns) + "-" + ew : ns[0] ? ns : ew;
                    note(dir.empty() ? "The shell falls for a long time. The echo comes from right behind you, and it sounds like paper." : "The shell falls for a long time. The echo doesn't come from the well. It comes from the " + dir + ", and it sounds like paper.");
                }
            } else {
                const char *clue = !(s.parts & LENS) ? "The shell falls for a long time. Then you hear Mira's voice down there, and she's complaining about her net."
                                 : !(s.parts & GEAR) ? "The shell falls for a long time. Then something ticks down there, just like the egg timer in Otto's shed."
                                 : !(s.parts & OIL) ? "The shell falls for a long time. Then you hear Bea's voice down there, counting bottles of lamp oil."
                                 : !s.won ? "The shell falls for a long time. Then you hear people whisper down there. They don't think the lamp will ever burn again."
                                 : "The shell falls for a long time. Then a child counts out loud down there, and she stops at six.";
                note(clue);
            }
            save();
        } else if (thing_ == T_WELL && s.shells > 0 && wellDay == s.days) {
            note("You've already thrown a shell in today. The well is quiet.");
        } else if (thing_) note(dead() ? THINGS[thing_].night : THINGS[thing_].day);
        else note(keyboard ? "Nothing here. K talks with Kiko." : "Nothing here. L1 talks with Kiko.");
    }

    // What X would be used on, when nobody is near. which: whose door.
    int touching(int &which) const
    {
        const bool lost = s.t.gone >= 0 && s.t.gone < FOLK;
        if (near_({SIXTH.x + 1, SIXTH.y + 3}, 24)) return dead() && s.t.sixth ? T_SIXTH : T_SITE;
        if (near_(HULL, 22)) return T_HULL;
        if (lost && near_(doorstep(s.t.gone), 24)) return T_PLOT;
        for (which = 0; which < FOLK; which++)
            if (near_(doorstep(which), 20)) return T_DOOR;
        if (near_(TOWER_DOOR, 30)) return T_TOWER;
        if (near_(FISHING, 26)) return T_FISH;
        if (near_({55, 25}, 26)) return T_BOAT;
        static const int LOOK[4][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        const int x = ((int)s.x + LOOK[face][0] * 13) / TILE, y = ((int)s.y + LOOK[face][1] * 13) / TILE;
        if (!world.inside(x, y)) return T_NONE;
        switch (world.ground[y][x]) {
        case HOUSE: return lost && near_(doorstep(s.t.gone), 70) ? T_PLOT : T_WINDOW;
        case WELLTILE: return T_WELL;
        case LAMPTILE: return T_LAMP;
        case ROCKTILE: return T_ROCK;
        case STALLTILE: return x == WORK[BEA].x + 1 && y == WORK[BEA].y - 1 ? T_STALL : T_ANVIL;
        case TREETILE: return x != BIG_TREE.x || y != BIG_TREE.y ? T_TREE : s.found & 1 << CRACKER ? T_BIG_TREE : T_CRACKER;
        default: return T_NONE;
        }
    }

    void knock(int who)
    {
        const std::string name = NAME[who];
        if (!indoors()) {
            const Actor &a = folk[who];
            const bool work = far(a.x, a.y, centre(WORK[who].x), centre(WORK[who].y)) < 60;
            const bool square = far(a.x, a.y, centre(30), centre(22)) < 90;
            note("Nobody answers. " + name + " is " + (s.follower == who ? "right behind you" : work ? AT_WORK[who] : square ? "on the square" : "out somewhere") + ".");
        } else if (s.won) note(name + " is asleep, and the door isn't locked tonight.");
        else {                                                             // somebody is in there, and each time it is less likely to be them
            const int n = knocks++ % 4;
            if (n == 0) note("The door is locked, but you can hear " + name + " breathing on the other side.");
            else if (n == 1) note("You knock twice. Something knocks back twice, from very low down on the door.");
            else if (n == 2) note(s.heard.empty() ? "Somebody behind the door is breathing in time with you." : "\"" + s.heard + "\", somebody says behind the door.");
            else {
                note("\"Don't open it\", " + name + " whispers. \"I'm not the one who's knocking.\"");
                if (s.mode != MODE_COZY && !thing.on) appear(-150), otherWho = -1;
            }
        }
    }

    // The evening before: far off, somebody much too tall. It only stands there, and it is gone when you come closer.
    void omen(float dt)
    {
        if (s.won || hour() < 21.6 || hour() > 23.9) { sign.on = false, signTime = 7, signs = 0; return; }
        signTime -= dt;
        if (sign.on) {
            if (signTime > 0 && far(s.x, s.y, sign.x, sign.y) > 105) return;
            sign.on = false, signTime = 9 + roll() % 60 / 10.0f;
            if (signs == 2) note("Kiko has stopped talking. He's looking at the same place as you.");
            return;
        }
        if (signTime > 0) return;
        for (int i = 0; i < 20 && !sign.on; i++) {
            const float away = 205 - std::min(s.nights, 4) * 12 - signs * 14 - roll() % 20;
            sign.x = s.x + (roll() % 2 ? away : -away), sign.y = s.y + roll() % 100 - 60.0f;
            sign.on = world.walkable((int)sign.x / TILE, (int)sign.y / TILE);
        }
        signTime = sign.on ? 5 + signs : 2, signs += sign.on;
    }

    void lightUp()
    {
        s.won = 1, s.day = 21.5 / 24, screen = ENDING, page = 0, told = 0;
        s.follower = -1;
        for (int i = 0; i < FOLK; i++) {
            folk[i].x = centre(27 + i * 2), folk[i].y = centre(10 + i % 2), folk[i].face = 1, folk[i].moving = false;
        }
        s.x = centre(31), s.y = centre(12), face = 1;
        cards.clear();
        awardStamp(STAMP_LIGHT);
        save();
    }

    int pageNear() const
    {
        for (int i = 0; i < PAGES && late(); i++)
            if (!(s.seen & 1 << i) && near_(LOG[i].at, 18)) return i;
        return -1;
    }

    // It says its lines, and gives your own words back to you.
    void falseTalk(const std::string &words)
    {
        awardStamp(STAMP_WHO_ARE_YOU);
        if (!words.empty()) s.heard = words.substr(0, MOST_HEARD), Below::overhear(s.below, words);
        if (words.empty() && ++c.step >= FALSE_COUNT) { leave(); return; }
        const char *line = FALSE_LINES[c.step];
        c.you = words, c.shown = 0, c.cursor = 0, c.sung = words.empty() ? -1 : 0;
        if (!words.empty()) c.line = "\"" + s.heard + "\" Was that right? Say it again, slower.";
        else if (line) c.line = line;
        else if (s.heard.empty()) c.line = "You're quiet. The quiet ones take longer, but I've got time, and I like your walk.";
        else c.line = "\"" + s.heard + "\" That's how you say it, isn't it? I heard you, through the wall.";
    }

    static float faceYaw(int f) { return f == 0 ? 1.5707963f : f == 1 ? -1.5707963f : f == 2 ? 3.1415927f : 0.0f; }
    // 3D: the right stick looks both ways, and left and right on the cross turn too. The left stick only walks.
    void lookAround(const Pad &p, float dt)
    {
        float turn = (p.right ? 1.0f : 0) - (p.left ? 1.0f : 0);
        if (fabsf(p.lookX) > 0.15f) turn += p.lookX;
        yaw += std::max(-1.5f, std::min(1.5f, turn)) * 2.3f * dt;
        if (fabsf(p.lookY) > 0.15f) pitch = std::max(-0.44f, std::min(0.44f, pitch - p.lookY * 1.3f * dt));
    }
    static int yawFace(float a)
    {
        const float c = cosf(a), s = sinf(a);
        return fabsf(c) > fabsf(s) ? (c < 0 ? 2 : 3) : (s < 0 ? 1 : 0);
    }
    void setView3d(bool on)
    {
        if (!on && s.mode == MODE_IRONMAN3D && screen != TITLE) return;
        if (on && !view3d) {
            yaw = faceYaw(low.on ? low.face : face);
            view3dBlend = 0.0f;
            if (s.mode != MODE_IRONMAN3D) ever3d = true;
        }
        view3d = on;
        if (!on) view3dBlend = 0.0f;
    }

    bool watched() const  // is it in front of you
    {
        return ahead(thing.x, thing.y);
    }
    bool ahead(float x, float y) const
    {
        const float dx = x - s.x, dy = y - s.y;
        if (view3d) return dx * cosf(yaw) + dy * sinf(yaw) > 0.50f * hypotf(dx, dy);
        static const float LOOK[4][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        return dx * LOOK[face][0] + dy * LOOK[face][1] > 0.45f * hypotf(dx, dy);
    }

    void appear(float ahead)  // out of the dark, 'ahead' of you or, when negative, behind you
    {
        static const float LOOK[4][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        float bestX = s.x + LOOK[face][0] * ahead, bestY = s.y + LOOK[face][1] * ahead * 0.7f;
        for (int tries = 0; tries < 16; tries++) {
            const float tx = s.x + LOOK[face][0] * ahead + (roll() % 60 - 30.0f), ty = s.y + LOOK[face][1] * ahead * 0.7f + (roll() % 40 - 20.0f);
            if (world.walkable((int)tx / TILE, (int)ty / TILE)) { bestX = tx, bestY = ty; break; }
        }
        thing.x = bestX, thing.y = bestY;
        thing.on = true, stare = 0;
    }

    // It has your pace as well as your words: when you run, it runs, and a little faster.
    float hunt() const
    {
        if (s.mode == MODE_IRONMAN3D)
            return running ? 148.0f : std::min(74.0f, (38.0f + s.nights * 8.0f) * 1.18f);
        return running ? 138 : std::min(64.0f, 38 + s.nights * 8.0f);  // slower the first night
    }

    // It can stand being looked at for so long, and a little longer every night. Then it isn't there any more.
    float nerve() const
    {
        const float base = 1.6f + 0.4f * std::min(4, s.nights);
        return s.mode == MODE_IRONMAN3D ? std::max(1.3f, base * 0.90f) : base;
    }

    void haunt(float dt)
    {
        if (s.mode == MODE_COZY) {
            thing.on = false, thing.walks = false, sign.on = false, otherWho = -1, singing = Song();
            listens = 0, decoyActive = false, stare = 0, away = 0;
            return;
        }
        if (decoyCooldown > 0) decoyCooldown = std::max(0.0f, decoyCooldown - dt);
        if (micAlertCooldown > 0) micAlertCooldown = std::max(0.0f, micAlertCooldown - dt);
        omen(dt);
        if (!locked && !s.won && hour() > 23) locked = true, note("It's almost midnight, and everybody is locking their doors.");
        if (hour() > 5 && hour() < 23) locked = false;
        if (dead() != wasDead) {
            wasDead = dead(), thing.on = false, otherWho = -1, roused = false, fools = returns = 0, listens = stare = away = 0;
            decoyActive = false;
            if (wasDead) {
                s.nights++, wasOut = true, kiko.mode = 0, kiko.target = -1, fishing = 0;
                otherWho = last;
                other = Actor();
                other.x = centre(MEET[last].x), other.y = centre(MEET[last].y), other.face = 1;  // its back to you
                const std::string cur = plain(s.heard), prev = plain(s.lastNightHeard);
                const bool fresh = !cur.empty() && !prev.empty() && cur != prev && cur.find_first_not_of(' ') != std::string::npos;
                freshBonus = fresh ? 1 : 0;
                decoyBonus = fresh;
                if (!cur.empty()) s.lastNightHeard = cur;
                if (fresh) chirpSeq++;
                if (s.follower >= 0) note(std::string(NAME[s.follower]) + " has gone home without a word."), s.follower = -1;
                else if (fresh) note("Kiko has been practising what you said today, and he wants to show you.");
                else note("The sea has gone quiet. Somebody on the square is singing the words you said today.");
            } else {
                freshBonus = 0, decoyBonus = false, decoyCooldown = 0;
                if (kiko.mode >= 3) kiko.mode = 0;
                if (!s.heard.empty()) s.lastNightHeard = plain(s.heard);
                note("The sea starts up again, as if nothing had happened.");
            }
        }
        thing.walks = false;
        if (!wasDead) { sing(sign.on && signs > 2, dt); return; }          // the last times it stands there, it hums
        if (otherWho >= 0) sing(far(s.x, s.y, other.x, other.y) > 46, dt);  // until you are close enough to see
        if (otherWho >= 0 && far(s.x, s.y, other.x, other.y) < 60) other.face = 1;
        if (!thing.on) {
            if (away > 0 && micNoise > 0.55f) away -= dt * 3.0f;
            if ((away -= dt) > 0 || hour() < (otherWho < 0 ? 1 : 1.6)) return;
            appear(-210 + 20.0f * std::min(5, returns++)), otherWho = -1, singing = Song();
            if (s.nights == 1 && returns == 1) note("Something is singing behind you. It stops singing when it stops walking.");
            stare = 0;
            return;
        }
        if (listens > 0) {
            float stIn[E_IN], stOut[E_OUT], stHid[E_HID] = {};
            senseStalker(stIn);
            if (useNeural) StalkerBrain::eval(stIn, stOut, stHid);
            else StalkerBrain::rules(stOut);
            StalkerBrain::record(brain, true, stOut, stHid, useNeural);
            const float skepRate = (useNeural && fools > 1) ? (1.0f + 0.8f * stOut[T_SKEPTIC]) : 1.0f;
            listens -= dt * skepRate, singing = Song();
            const float kd = far(thing.x, thing.y, decoyX, decoyY);
            if (kd <= 240.0f && kd > 22.0f) {
                const float step = std::min(kd - 22.0f, 0.85f * hunt() * dt);
                thing.x += (decoyX - thing.x) / kd * step;
                thing.y += (decoyY - thing.y) / kd * step;
            }
            if (listens <= 0) {
                listens = 0;
                if (decoyActive) decoyActive = false, decoyEndSeq++;
                if (kiko.mode == 3) kiko.mode = 4;
                whistling.beat = -1, whistling.rest = 40;
            }
            return;
        }
        const int blamed = s.t.blamed, brave = s.t.brave;
        if (blamed >= 0 && blamed < FOLK && !roused) {  // it stands at somebody else's door, until you come close
            thing.x = centre(doorstep(blamed).x) + 13, thing.y = centre(doorstep(blamed).y) + 4;
            if (far(s.x, s.y, thing.x, thing.y) > 60) return;
            roused = true, note("It heard you. It's turning around, and it's much taller than you thought.");
        }
        if (brave >= 0 && brave < FOLK && far(s.x, s.y, folk[brave].x, folk[brave].y) < 70) {
            director.triggerRelease(s.days, (float)hour(), "PACE: lantern relief");
            return;  // not into the lantern's light
        }
        const float dx = s.x - thing.x, dy = s.y - thing.y, d = hypotf(dx, dy);
        if (d > 235) { appear(175); return; }  // you ran, and it is in front of you
        float stIn[E_IN], stOut[E_OUT], stHid[E_HID] = {};
        senseStalker(stIn);
        if (useNeural) StalkerBrain::eval(stIn, stOut, stHid);
        else StalkerBrain::rules(stOut);
        StalkerBrain::record(brain, true, stOut, stHid, useNeural);
        thing.walks = !watched();
        if (!thing.walks && micNoise > 0.35f) {
            stare = std::max(0.0f, stare - dt * 1.5f);
            if (micNoise > 0.55f) {
                const float creep = 0.55f * hunt() * dt;
                if (d > 0) thing.x += dx / d * creep, thing.y += dy / d * creep;
                if (micAlertCooldown <= 0) note("It heard you breathe."), micAlertCooldown = 6.0f;
                if (far(s.x, s.y, thing.x, thing.y) < 13) { screen = CAUGHT, caught = -1.8f, thing.on = false; return; }
            }
        }
        if (!thing.walks && fabsf(dx) < 225 && fabsf(dy) < 125 && (stare += dt * (ironCalm > 0 ? 1.35f : 1.0f)) > 0.25f && view3d)
            awardStamp(STAMP_STARED_3D);
        if (!thing.walks && fabsf(dx) < 225 && fabsf(dy) < 125 && stare > nerve()) {
            const float rest = std::max(9, 22 - 4 * returns) + roll() % 500 / 100.0f;
            thing.on = false, away = s.mode == MODE_IRONMAN3D ? std::max(6.5f, rest * 0.85f) : rest, singing = Song();
            if (s.nights == 1 && returns == 1) note("It's gone, but it can't be far away.");
            return;
        }
        sing(thing.walks, dt);
        if (!thing.walks) return;
        if (running && !ran) ran = true, note("It started running when you did.");
        const bool releasing = (director.wavePhase == WAVE_RELEASE);
        const float speedScale = useNeural ? clampf_(stOut[T_SPEED], 0.8f, 1.08f) : 1.0f;
        const float go = hunt() * dt * speedScale * (ironCalm > 0 ? 0.85f : 1.0f) * (brave == YOU ? 0.5f : blamed == YOU ? 1.05f : 1);
        if (d > 0) {
            if (releasing) {
                // During an earned Release Valley, linger/back off slightly to re-flank.
                const float side = (fools % 2) ? 1.0f : -1.0f;
                const float bx = -dx / d, by = -dy / d;
                const float tx = -dy / d * side, ty = dx / d * side;
                float rx = (d < 95.0f) ? (bx * 0.65f + tx * 0.76f) : tx;
                float ry = (d < 95.0f) ? (by * 0.65f + ty * 0.76f) : ty;
                const float rl = hypotf(rx, ry);
                if (rl > 1e-3f) rx /= rl, ry /= rl;
                const float rgo = hunt() * dt * ((d < 95.0f) ? 0.42f : 0.48f);
                thing.x = std::max((float)TILE, std::min((float)(MAP_W - 1) * TILE, thing.x + rx * rgo));
                thing.y = std::max((float)TILE, std::min((float)(MAP_H - 1) * TILE, thing.y + ry * rgo));
            } else {
                float tx = s.x, ty = s.y;
                if (useNeural) {
                    const float leadFade = clampf_((d - 28.0f) / 100.0f, 0.0f, 1.0f);
                    tx += playerVx * stOut[T_AMBUSH] * 0.45f * leadFade;
                    ty += playerVy * stOut[T_AMBUSH] * 0.45f * leadFade;
                }
                float vx = tx - thing.x, vy = ty - thing.y, vd = hypotf(vx, vy);
                if (vd < 1e-3f) vx = dx, vy = dy, vd = d;
                float ux = vx / vd, uy = vy / vd;
                if (useNeural) {
                    const float flankFade = clampf_((d - 26.0f) / 90.0f, 0.0f, 1.0f);
                    const float ang = stOut[T_FLANK] * 0.65f * flankFade;
                    const float ca = cosf(ang), sa = sinf(ang);
                    const float rx = ux * ca - uy * sa, ry = ux * sa + uy * ca;
                    ux = rx, uy = ry;
                }
                thing.x += ux * go, thing.y += uy * go;
            }
        }
        if (d < 13) screen = CAUGHT, caught = -1.8f, thing.on = false;
    }

    // What you said last, or what anybody says who hears nothing answer.
    const std::string &tuneWords() const
    {
        static const std::string NOBODY = "Is anybody there?";
        return s.heard.find_first_not_of(' ') == std::string::npos ? NOBODY : s.heard;
    }
    // Notes it still gets wrong: fewer every night, one fewer per decoy, and +1 (capped at 3) for new words.
    int slips() const { return std::max(0, std::min(3, 4 - std::min(3, std::max(1, s.nights)) - fools + freshBonus)); }

    void sing(bool on, float dt)
    {
        if (!on) singing = Song();
        else if (singing.beat < 0) { if ((singing.rest -= dt) <= 0) singing.beat = 0; }
        else if ((singing.beat += dt * (running && thing.on ? 4.2f : 2.3f)) >= tune(tuneWords()).beats) singing = Song();
    }

    // Kiko does voices too. By day he mimics for joy; at night he flies out and sings a spatial decoy.
    void whistle()
    {
        if (s.heard.find_first_not_of(' ') == std::string::npos) { note("You haven't spoken yet. Kiko has nothing to sing."); return; }
        if (listens > 0 || kiko.mode == 3) return;
        if (decoyCooldown > 0) { note("Kiko is catching his breath."); return; }
        static const float LOOK[4][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        float dirX = LOOK[face][0], dirY = LOOK[face][1];
        if (thing.on) {
            const float tx = thing.x - s.x, ty = thing.y - s.y, td = hypotf(tx, ty);
            const float dot = td > 1.0f ? (tx * dirX + ty * dirY) / td : 0.0f;
            if (td > 1.0f && (watched() || dot < -0.3f)) {
                const float side = (fools % 2) ? 1.0f : -1.0f;
                dirX = -ty / td * side, dirY = tx / td * side;
            }
        }
        float px = s.x + dirX * 125.0f, py = s.y + dirY * 125.0f;
        bool found = false;
        static const float DISTS[5] = {125.0f, 115.0f, 138.0f, 110.0f, 140.0f};
        static const float ANGS[7] = {0.0f, 0.35f, -0.35f, 0.7f, -0.7f, 1.1f, -1.1f};
        for (float a : ANGS) {
            const float rx = dirX * cosf(a) - dirY * sinf(a), ry = dirX * sinf(a) + dirY * cosf(a);
            for (float dist : DISTS) {
                const float cx = s.x + rx * dist, cy = s.y + ry * dist;
                if (cx >= TILE && cx < (MAP_W - 1) * TILE && cy >= TILE && cy < (MAP_H - 1) * TILE && world.walkable((int)cx / TILE, (int)cy / TILE)) {
                    px = cx, py = cy, found = true;
                    break;
                }
            }
            if (found) break;
        }
        if (!found) {
            px = std::max((float)TILE, std::min((float)(MAP_W - 2) * TILE, px));
            py = std::max((float)TILE, std::min((float)(MAP_H - 2) * TILE, py));
        }
        if (thing.on && dead()) {
            awardStamp(STAMP_OUTSUNG);
            if (s.mode != MODE_COZY) director.triggerRelease(s.days, (float)hour(), "PACE: decoy relief");
        }
        decoyX = px, decoyY = py, kiko.mode = 3, kiko.target = -1, whistling.beat = 0, decoyActive = true;
        const int curSlips = slips();
        const float bonus = decoyBonus ? 2.0f : 0.0f;
        decoyBonus = false;
        const float baseDur = 2.0f + tune(tuneWords()).beats / 3.2f + bonus;
        if (curSlips >= 3) listens = std::max(2.2f, baseDur);
        else if (curSlips == 2) listens = std::max(2.2f, baseDur * 0.75f);
        else if (curSlips == 1) listens = std::max(2.2f, baseDur * 0.50f);
        else listens = 2.2f + bonus;  // flinch/hesitate floor: never completely bricked
        fools++;
        decoyCooldown = (s.found & (1 << CRACKER)) ? 10.0f : 14.0f;
        if (curSlips == 0) note("Kiko shouts with your voice from somewhere else, and it stops to listen.");
        else if (slips() > 0) note("Kiko flies out and says your words, and something turns around to listen.");
        else note("Kiko gets it to follow him, but it took longer this time.");
    }

    void whistleOn(float dt)
    {
        if (whistling.beat >= 0) {
            if ((whistling.beat += dt * 3.2f) >= tune(tuneWords()).beats) {
                if (listens > 0 && kiko.mode == 3) whistling.beat = 0;  // keep singing while decoy holds
                else whistling.beat = -1, whistling.rest = 40;
            }
        } else if (!s.heard.empty() && !dead() && hour() > 6 && hour() < 23 && (whistling.rest -= dt) <= 0) whistling.beat = 0;
    }

    void fetch()
    {
        if (dead()) { whistle(); return; }
        if (kiko.mode) return;
        int i = -1;
        float least = 16 * TILE;
        for (int k = COG; k < FINDS; k++) {
            const float d = far(s.x, s.y, centre(finds[k].x), centre(finds[k].y));
            if (!(s.found & 1 << k) && d < least) least = d, i = k;
        }
        if (i < 0) i = findNear(s.x, s.y, 9 * TILE, false);
        if (i < 0) {
            whistling.beat = 0, chirpSeq++;
            int nearV = -1;
            float bestD = 60.0f;
            for (int v = 0; v < FOLK; v++) {
                if (inside(v)) continue;
                const float d = far(s.x, s.y, folk[v].x, folk[v].y);
                if (d < bestD) bestD = d, nearV = v;
            }
            const std::string snippet = tuneWords().substr(0, 28);
            if (nearV >= 0) note(std::string(NAME[nearV]) + " looks over as Kiko mimics \"" + snippet + "\".");
            else note("Kiko chirps and mimics \"" + snippet + "\".");
        }
        else kiko.mode = 1, kiko.target = i, note("Kiko takes off!");
    }

    float weatherLevel() const
    {
        if (screen == TITLE || screen == ENDING || dead()) return 0.0f;
        const double h = hour();
        const uint32_t luck = sum(s.id) / 7 + s.days * 2654435761u;
        const int kind = s.days < 3 ? s.days : luck / 97 % 4;  // 0 fog, 1 rain, 2 wind, 3 fair
        const auto band = [&](double from, double to, double soft) {
            return (float)std::max(0.0, std::min(1.0, std::min(h - from, to - h) / soft));
        };
        const float fog = kind == 0 ? band(5, 11.2, 2.4) : 0.0f;
        const float rain = kind == 1 ? band(13, 18, 1) : 0.0f;
        return std::min(1.0f, std::max(rain, 0.55f * fog));
    }

    bool hasHotBelief(int who) const
    {
        if (who < 0 || who >= FOLK) return false;
        for (int k = 0; k < KINDS; k++)
            for (int a = 0; a < SUBJECTS; a++)
                if (a != who && a != s.t.gone && s.t.mind[who][k][a].grade >= 2) return true;
        return false;
    }

    float nearestHouseDist(float x, float y) const
    {
        float best = 1e9f;
        for (int i = 0; i < FOLK; i++) {
            const Spot d = doorstep(i);
            const float dist = far(x, y, centre(d.x), centre(d.y));
            if (dist < best) best = dist;
        }
        return best;
    }

    void senseStalker(float (&in)[E_IN]) const
    {
        static const float LOOK[4][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        const float dx = thing.x - s.x, dy = thing.y - s.y, d = hypotf(dx, dy);
        const float ux = d > 1e-3f ? dx / d : 0.0f, uy = d > 1e-3f ? dy / d : 0.0f;
        const float lx = LOOK[face][0], ly = LOOK[face][1];
        in[E_DIST] = std::min(1.0f, d / 235.0f);
        in[E_COS] = ux * lx + uy * ly;
        in[E_SIN] = lx * uy - ly * ux;
        in[E_RUN] = running ? 1.0f : 0.0f;
        in[E_STARE] = std::min(1.0f, stare / std::max(0.5f, nerve()));
        in[E_NIGHTS] = std::min(1.0f, s.nights / 5.0f);
        if (s.t.brave >= 0 && s.t.brave < FOLK) {
            const float bd = far(s.x, s.y, folk[s.t.brave].x, folk[s.t.brave].y);
            in[E_BRAVE] = 1.0f - std::min(1.0f, bd / 140.0f);
        } else in[E_BRAVE] = 0.0f;
        in[E_DECOY] = listens > 0 ? 1.0f : 0.0f;
        in[E_FOOLS] = std::min(1.0f, fools / 4.0f);
        in[E_TIME] = late() ? std::min(1.0f, (float)(hour() / 4.0)) : 0.0f;
        in[E_COVER] = 1.0f - std::min(1.0f, nearestHouseDist(thing.x, thing.y) / 80.0f);
        in[E_BLAMED] = s.t.blamed == YOU ? 1.0f : (s.t.blamed >= 0 ? 0.5f : 0.0f);
    }

    int decide(int who, const float (&in)[SENSES], bool recordTrace)
    {
        float probs[V_OUT] = {}, hid[V_HID] = {}, conf = 1.0f;
        int act = B_WORK;
        if (useNeural) act = VillagerBrain::eval(in, probs, hid, conf);
        else {
            act = behaveRules(in);
            if (act >= 0 && act < V_OUT) probs[act] = 1.0f;
        }
        if (recordTrace) VillagerBrain::record(brain, who, useNeural, in, act, conf, probs, hid);
        return act;
    }

    void sense(int who, float x, float y, float (&in)[SENSES]) const
    {
        const double a = s.day * 6.2831853;
        in[S_HOUR_SIN] = sin(a), in[S_HOUR_COS] = cos(a);
        in[S_DARK] = dark();
        in[S_DISTANCE] = std::min(1.0f, far(s.x, s.y, x, y) / (20 * TILE));
        in[S_MOOD] = s.mood[who] / 5.0f;
        in[S_TALKING] = ((screen == TALK || screen == KEYS) && c.who == who) || who == addressed;
        in[S_FOLLOWING] = who == PARROT_ID || s.follower == who;
        in[S_FIND] = findNear(x, y, 6 * TILE, who == PARROT_ID) >= 0;
        in[S_HOME] = who < FOLK ? std::min(1.0f, far(x, y, centre(doorstep(who).x), centre(doorstep(who).y)) / (20 * TILE)) : 0;
        in[S_NOON] = hour() >= 12 && hour() < 13.5;
        in[S_EVENING] = hour() >= 18 && hour() < 20.5;
        in[S_WHO] = who / (float)PARROT_ID;
        in[S_WEATHER] = weatherLevel();
        in[S_SHUNNED] = who < FOLK && shunned(s.t, who) ? 1.0f : 0.0f;
        in[S_HOT_BELIEF] = who < FOLK && hasHotBelief(who) ? 1.0f : 0.0f;
        in[S_GONE] = s.t.gone >= 0 ? 1.0f : 0.0f;
    }

    void walk(Actor &a, float dt, float speed)
    {
        const float tx = centre(a.aim.x), ty = centre(a.aim.y), d = far(a.x, a.y, tx, ty), go = speed * dt;
        a.moving = d > 0.5f;
        if (!a.moving) return;
        if (fabsf(tx - a.x) > fabsf(ty - a.y)) a.face = tx < a.x ? 2 : 3;
        else a.face = ty < a.y ? 1 : 0;
        if (d <= go) a.x = tx, a.y = ty;
        else a.x += (tx - a.x) / d * go, a.y += (ty - a.y) / d * go;
        a.walk += dt * 8;
    }

    bool metAnybody() const { return s.facts & ((F_MET << FOLK) - F_MET); }  // Kiko doesn't count
    bool leads() const { return !s.days && !metAnybody() && !s.won && !dark() && stride > 4; }

    // You asked for the way: Kiko flies three tiles ahead on it, until you are there.
    bool guides(Spot &ahead_)
    {
        if (guide < 0) return false;
        const bool person = guide < TO_PLACE;
        if (dead() || (person && s.t.gone == guide)) { guide = -1; return false; }
        const bool home = person && (guideHome || inside(guide));
        const Spot to = !person ? PLACES[guide - TO_PLACE].at : home ? doorstep(guide) : tile(folk[guide].x, folk[guide].y);
        if (near_(to, 40)) {
            note("Kiko sits down. This is " + (!person ? std::string(PLACES[guide - TO_PLACE].name) : home ? called(guide) + "'s house" : called(guide)) + ".");
            guide = -1;
            return false;
        }
        ahead_ = tile(s.x, s.y);
        for (int i = 0; i < 3; i++) {
            const Spot at = ahead_;
            if (world.way(at, to, ahead_) < 0) { guide = -1; return false; }
        }
        return true;
    }

    void live(float dt)
    {
        int watchWho = 0;
        float watchDist = 1e9f;
        for (int i = 0; i < FOLK; i++) {
            if (inside(i)) continue;
            const float pd = far(s.x, s.y, folk[i].x, folk[i].y);
            if (pd < watchDist) watchDist = pd, watchWho = i;
        }
        for (int i = 0; i < FOLK; i++) {
            Actor &a = folk[i];
            float in[SENSES];
            sense(i, a.x, a.y, in);
            a.act = decide(i, in, i == watchWho);
            if (a.act < 0 || a.act >= BEHAVIOURS) a.act = B_WORK;
            if (in[S_TALKING] > 0.5f) a.act = B_GREET;
            if ((a.act == B_MEET || a.act == B_WHISPER) && shunned(s.t, i)) a.act = B_HOME;  // nobody would stand next to them
            const bool lantern = dead() && s.t.brave == i;
            if (late()) a.act = s.follower == i ? a.act : lantern ? B_MEET : B_HOME;  // nobody else stays out
            const bool arrived = far(a.x, a.y, centre(a.aim.x), centre(a.aim.y)) <= 0.5f;
            if (arrived) {
                const Spot at = tile(a.x, a.y), you = tile(s.x, s.y);
                Spot goal = at, next;
                if (a.act == B_WORK) goal = WORK[i];
                if (a.act == B_HOME) goal = doorstep(i);
                if (a.act == B_MEET) goal = lantern ? Spot{30, 25} : MEET[i];
                if (a.act == B_FOLLOW && far(a.x, a.y, s.x, s.y) > 26) goal = you;
                if (a.act == B_HELP) {
                    const int f = findNear(a.x, a.y, 6 * TILE, false);
                    goal = f >= 0 ? finds[f] : you;
                }
                if (a.act == B_HIDE) goal = {HOUSES[i].x + 4, HOUSES[i].y + 3};
                if (a.act == B_WHISPER) {
                    int peer = -1;
                    float bestD = 1e9f;
                    for (int j = 0; j < FOLK; j++) {
                        if (j == i || inside(j) || shunned(s.t, j)) continue;
                        const float pd = far(a.x, a.y, folk[j].x, folk[j].y);
                        if (pd < bestD) bestD = pd, peer = j;
                    }
                    if (peer >= 0 && bestD <= 40.0f) {
                        goal = at;
                        a.face = fabsf(folk[peer].x - a.x) > fabsf(folk[peer].y - a.y) ? (folk[peer].x < a.x ? 2 : 3) : (folk[peer].y < a.y ? 1 : 0);
                    } else if (peer >= 0) {
                        const Spot pt = tile(folk[peer].x, folk[peer].y);
                        const Spot beside = {pt.x + (a.x < folk[peer].x ? -2 : 2), pt.y};
                        goal = world.walkable(beside.x, beside.y) ? beside : pt;
                    } else goal = MEET[i];
                }
                if (director.gatheringActive && !lantern && !shunned(s.t, i) && s.follower != i && (a.act == B_WORK || a.act == B_MEET))
                    goal = Director::harborSpot(i, world);
                if (director.avoidingActive && s.t.blamed >= 0 && s.t.blamed < FOLK && i != s.t.blamed && s.follower != i && !lantern) {
                    const Spot bd = doorstep(s.t.blamed);
                    if (far(centre(goal.x), centre(goal.y), centre(bd.x), centre(bd.y)) < 48.0f)
                        goal = Director::avoidSpot(i, s.t.blamed, world);
                }
                if (world.way(at, goal, next) >= 0) a.aim = next;
            } else if (director.avoidingActive && s.t.blamed >= 0 && s.t.blamed < FOLK && i != s.t.blamed && s.follower != i && !lantern) {
                const Spot bd = doorstep(s.t.blamed);
                if (far(centre(a.aim.x), centre(a.aim.y), centre(bd.x), centre(bd.y)) < 48.0f) {
                    Spot next;
                    if (world.way(tile(a.x, a.y), Director::avoidSpot(i, s.t.blamed, world), next) >= 0) a.aim = next;
                }
            }
            if (a.act == B_GREET) {
                a.moving = false;
                a.face = fabsf(s.x - a.x) > fabsf(s.y - a.y) ? (s.x < a.x ? 2 : 3) : (s.y < a.y ? 1 : 0);
            } else walk(a, dt, a.act == B_FOLLOW && far(a.x, a.y, s.x, s.y) > 3 * TILE ? 100 : 40);
        }
        // Kiko flies over everything.
        float gx = s.x + (faceLeft ? 14 : -14), gy = s.y - 20;
        kiko.pointing = false;
        if (kiko.mode == 1) gx = centre(finds[kiko.target].x), gy = centre(finds[kiko.target].y) - 4;
        else if (kiko.mode == 3) gx = decoyX, gy = decoyY;
        else if (!kiko.mode) {
            float in[SENSES];
            sense(PARROT_ID, s.x, s.y, in);
            const int f = findNear(s.x, s.y, 6 * TILE, true);
            Spot goal;
            if (guides(goal)) gx = centre(goal.x), gy = centre(goal.y) - 18;
            else if (leads()) {                                                  // the first minutes: up the road to Sten
                const float dx = folk[STEN].x - s.x, dy = folk[STEN].y - s.y, d = std::max(1.0f, hypotf(dx, dy));
                gx = s.x + dx / d * std::min(d, 52.0f), gy = s.y + dy / d * std::min(d, 52.0f) - 18;
                if (d < 60) gx = folk[STEN].x - 20;                          // beside him, not on his cap
            } else if (decide(PARROT_ID, in, false) == B_HELP && f >= 0) gx = centre(finds[f].x), gy = centre(finds[f].y) - 26, kiko.pointing = true;
        }
        const float d = far(kiko.x, kiko.y, gx, gy);
        const float speed = kiko.mode == 4 ? 165.0f : kiko.mode == 3 ? 155.0f : kiko.mode ? 130.0f : std::min(160.0f, d * 4);
        const float go = speed * dt;
        if (d > 1) kiko.left = gx < kiko.x;
        if (d <= go) kiko.x = gx, kiko.y = gy;
        else if (d > 0) kiko.x += (gx - kiko.x) / d * go, kiko.y += (gy - kiko.y) / d * go;
        if (kiko.mode == 1 && d <= go) kiko.mode = 2;
        else if (kiko.mode == 2 && far(kiko.x, kiko.y, s.x, s.y - 20) < 20) {
            if (!(s.found & 1 << kiko.target)) take(kiko.target);
            kiko.mode = 0, kiko.target = -1;
        } else if (kiko.mode == 4 && far(kiko.x, kiko.y, s.x, s.y - 20) < 22) {
            kiko.mode = 0;
        }
        kiko.flap += dt * (d > 3 ? 9 : 2);
    }

    void checkMelodySecrets()
    {
        const int v = melody.matchVillager();
        if (v >= 0 && !inside(v) && far(s.x, s.y, folk[v].x, folk[v].y) <= Melody::MOTIF_RANGE) {
            melody.secretSeq++;
            lastSecretWho = v;
            awardStamp(STAMP_SECRET_MOTIF);
            if (melody.motifDay[v] != s.days) {
                melody.motifDay[v] = s.days;
                mood(v, 1);
            }
            note(MOTIF_NOTE[v]);
        }
        if (melody.matchIda() && melody.echoCooldown <= 0.0f) {
            const float dSixth = far(s.x, s.y, centre(SIXTH.x + 1), centre(SIXTH.y + 3));
            const float dTower = far(s.x, s.y, centre(TOWER_DOOR.x), centre(TOWER_DOOR.y));
            if (dSixth <= Melody::ECHO_RANGE || dTower <= Melody::ECHO_RANGE) {
                melody.echoCooldown = 3.0f;
                melody.echoSeq++;
                awardStamp(STAMP_SECRET_MOTIF);
                note("A bell answers you from somewhere far down under the stones.");
            }
        }
    }

    void echoTick()
    {
        const bool dusk = hour() >= 18.0 && hour() < 20.5;
        if (!echo.valid || echoSeen || !dusk) { echoOn = false; return; }
        echoOn = true;
        const float ex = centre(ECHO_SPOT.x), ey = centre(ECHO_SPOT.y);
        if (far(s.x, s.y, ex, ey) < 36.0f) {
            echoSeen = true;
            echoOn = false;
            awardStamp(STAMP_ECHO_GHOST);
            if (!echo.heard.empty())
                note("Kiko tilts his head at the empty sand: \"" + echo.heard + ".\"");
            else if (echo.won)
                note("Kiko whispers to the tide: \"You already lit it once.\"");
            else if (echo.gone >= 0 && echo.gone < FOLK)
                note("Kiko counts the footsteps in the sand and stops at four.");
            else
                note("Kiko stares north at the tower: \"Mind the step. Last time you didn't.\"");
        }
    }

    void updateApproaching()
    {
        approachingWho = -1;
        if (screen != PLAY || !walking || low.on || aloud.stage) return;
        const float vl = hypotf(playerVx, playerVy);
        if (vl < 1.0f) return;
        float bestD = 48.01f;  // <= 3 tiles / 48 px
        for (int i = 0; i < FOLK; i++) {
            if (inside(i)) continue;
            const float dx = folk[i].x - s.x, dy = folk[i].y - s.y;
            const float d = hypotf(dx, dy);
            if (d > 48.0f || d >= bestD) continue;
            if (d <= 1.0f || (dx * playerVx + dy * playerVy) > 0.35f * d * vl) {
                bestD = d;
                approachingWho = i;
            }
        }
        if (voice && approachingWho >= 0 && s.t.gone != YOU) {
            const Request r = greetingRequest(approachingWho);
            if (!sameRequest(r, nearSent)) {
                nearSent = r;
                voice->expect(r);
            }
        }
    }

    void updateDirector(float dt)
    {
        DirectorInput in;
        in.day = s.days;
        in.hour = (float)hour();
        in.mode = s.mode;
        in.dark = dark();
        in.late = late();
        in.dead = dead();
        in.won = s.won != 0;
        in.indoors = indoors();
        in.walking = walking;
        in.running = running;
        in.thingOn = thing.on;
        in.thingWatched = thing.on && watched();
        in.thingDist = thing.on ? far(s.x, s.y, thing.x, thing.y) : 999.0f;
        in.stareFrac = nerve() > 0.01f ? stare / nerve() : 0.0f;
        in.decoyActive = decoyActive;
        in.weatherLevel = weatherLevel();
        float nearLamp = 999.0f;
        for (const Spot &l : LAMPS) {
            const float ld = far(s.x, s.y, centre(l.x), centre(l.y));
            if (ld < nearLamp) nearLamp = ld;
        }
        in.nearLampDist = nearLamp;
        in.dramaActive = drama.active;
        in.dramaFrozen = drama.frozen;
        in.partsFound = (s.parts & LENS ? 1 : 0) + (s.parts & GEAR ? 1 : 0) + (s.parts & OIL ? 1 : 0);
        in.shellsFound = s.shells;
        in.seenPages = s.seen;
        in.nights = s.nights;
        in.belowSaid = (int)s.below.said.size();
        in.gone = s.t.gone;
        in.blamed = s.t.blamed;
        in.brave = s.t.brave;
        in.sixth = s.t.sixth != 0;
        int activeB = 0, hotB = 0, maxM = 0;
        for (int i = 0; i < FOLK; i++) {
            const int am = s.mood[i] < 0 ? -s.mood[i] : s.mood[i];
            if (am > maxM) maxM = am;
            for (int k = 0; k < KINDS; k++) {
                for (int a = 0; a < SUBJECTS; a++) {
                    if (a == i || a == s.t.gone) continue;
                    const int g = s.t.mind[i][k][a].grade;
                    if (g > 0) activeB++;
                    if (g >= NEED[k]) hotB++;
                }
            }
        }
        in.activeBeliefs = activeB;
        in.hotBeliefs = hotB;
        in.maxMoodAbs = maxM;
        in.echoOn = echoOn;
        in.radioOpen = secrets.radioOpen;
        in.bottleOpen = secrets.bottleOpen;
        in.micNoise = micNoise;
        in.follower = s.follower;
        director.tick(in, dt, roll());
    }

    void whistleNote(int note_)                  // 6: the whole phrase
    {
        const uint32_t prevSecret = melody.secretSeq, prevEcho = melody.echoSeq;
        if (note_ <= WHISTLE_NOTES) melody.playNote(note_);
        else melody.queuePhrase();
        checkMelodySecrets();
        if (!everWhistled) {
            everWhistled = true;
            if (melody.secretSeq == prevSecret && melody.echoSeq == prevEcho)
                note(ears ? "You whistle a clear note on your pocket pipe. (Tap L2. Hold it to talk.)" : "You whistle a clear note on your pocket pipe. (1-5 or H)");
        }
    }

    void play(const Pad &p, const Pad &tap, float dt)
    {
        s.day += dt / DAY_SECONDS * (s.won || (hour() >= 4 && hour() < 22) ? 1 : dead() ? 0.4f : 0.5f);  // the night is long
        storyTick(dt);
        if (s.day >= 100.0) {
            const double whole = floor(s.day);
            s.days += (int)std::min(whole, 1e6);
            s.day -= whole;
        }
        while (s.day >= 1) {
            endDay();
            s.day -= 1, s.days++;
            for (int &u : s.used) u &= ~8;
            syncSecrets();
        }
        syncSecrets();
        const auto recordPrint = [&](float ox, float oy) {
            const float moved = far(ox, oy, s.x, s.y);
            if (moved > 0.01f && std::isfinite(s.x) && std::isfinite(s.y)) {
                const Spot pt = tile(s.x, s.y);
                if (!world.inside(pt.x, pt.y)) return;
                const uint8_t gt = world.ground[pt.y][pt.x];
                if (gt == SAND || (isWet() && gt != DOCK && gt != SEA)) {
                    printDist += moved;
                    if (printDist >= 7.0f) {
                        prints[printAt] = {s.x, s.y, 0.0f, face, (printAt & 1) != 0};
                        printAt = (printAt + 1) & 63;
                        printDist = 0;
                    }
                }
            }
        };
        if (view3d) {
            lookAround(p, dt);
            float fwd = (p.up ? 1.0f : 0) - (p.down ? 1.0f : 0);
            if (fabsf(p.y) > 0.25f) fwd = -p.y;
            const float str = fabsf(p.x) > 0.25f ? p.x : (p.strafeR ? 1.0f : 0) - (p.strafeL ? 1.0f : 0);
            const float fx = cosf(yaw), fy = sinf(yaw), rx = -fy, ry = fx;
            float dx = fx * fwd + rx * str, dy = fy * fwd + ry * str;
            const float length = hypotf(dx, dy);
            if (length > 1) dx /= length, dy /= length;
            walking = length > 0, running = walking && p.run;
            face = yawFace(yaw);
            faceLeft = fx < 0;
            if (walking) {
                fishing = 0;
                const float pace = p.run ? 125 : 70;
                playerVx = dx * pace, playerVy = dy * pace;
                const float ox = s.x, oy = s.y;
                const float nx = s.x + dx * pace * dt, ny = s.y + dy * pace * dt;
                if (free_(nx, s.y)) s.x = nx;
                if (free_(s.x, ny)) s.y = ny;
                recordPrint(ox, oy);
                stride += dt * (p.run ? 15 : 9);
                bob += dt * (p.run ? 13.5f : 8.5f);
            } else playerVx = 0, playerVy = 0;
        } else {
            float dx = (p.right ? 1.0f : 0) - (p.left ? 1.0f : 0), dy = (p.down ? 1.0f : 0) - (p.up ? 1.0f : 0);
            if (fabsf(p.x) > 0.25f) dx = p.x;
            if (fabsf(p.y) > 0.25f) dy = p.y;
            const float length = hypotf(dx, dy);
            if (length > 1) dx /= length, dy /= length;
            walking = length > 0, running = walking && p.run;
            if (walking) {
                fishing = 0;
                if (fabsf(dx) > fabsf(dy)) face = dx < 0 ? 2 : 3;
                else face = dy < 0 ? 1 : 0;
                if (dx) faceLeft = dx < 0;
                const float pace = p.run ? 125 : 70;
                playerVx = dx * pace, playerVy = dy * pace;
                const float ox = s.x, oy = s.y;
                const float nx = s.x + dx * pace * dt, ny = s.y + dy * pace * dt;
                if (free_(nx, s.y)) s.x = nx;
                if (free_(s.x, ny)) s.y = ny;
                recordPrint(ox, oy);
                stride += dt * (p.run ? 15 : 9);
            } else playerVx = 0, playerVy = 0;
        }
        if (running) everRan = true;
        if (!cards.empty() && s.days == 0 && stride >= 4 && cardTime > 5 && cards[0] == DAWN[0].text) cards.erase(cards.begin()), cardTime = 0;
        if (noticeTime > 0 && far(s.x, s.y, noticeX, noticeY) >= 80.0f) noticeTime = 0, notice.clear();
        const int f = findNear(s.x, s.y, 10, false);
        if (f >= 0) take(f);
        if (fishing > 0) {
            fishing += dt;
            if (fishing > biteAt + 1.2f) fishing = 0, note("It got away. Cast again.");
        }
        live(dt);
        dramaTick(drama, *this, dt);
        if (melody.tick(dt)) checkMelodySecrets();
        if (melody.duetSeq != lastDuetSeq) { lastDuetSeq = melody.duetSeq; awardStamp(STAMP_DUET); }
        whistleOn(dt);
        echoTick();
        haunt(dt);
        updateDirector(dt);
        updateApproaching();
        if (screen != PLAY) { approachingWho = -1; return; }
        if (tap.note >= 1 && tap.note <= 6) whistleNote(tap.note);
        if (tap.cross) {
            if (fishing > 0) {
                if (fishing >= biteAt) {
                    if (isRaining() || weatherLevel() > 0.25f) awardStamp(STAMP_STORM_ANGLER);
                    if (!s.fish && !dead()) {
                        s.fish = 1, note("You caught a big herring! Bea buys fish."), save();
                    } else if (dead()) {
                        note(s.heard.empty() ? "There's nothing on the hook, but somebody has tied three small knots in your line."
                                             : "There's nothing on the hook, but the line is humming. It sounds like \"" + s.heard + "\".");
                    } else if (isRaining()) {
                        static const char *const BOTTLES[3] = {
                            "There's a note in the bottle. 'When I was little, we had six houses here.'",
                            "There's a note in the bottle. 'We couldn't see your light from the ship. Is everybody all right?'",
                            "There's a note in the bottle. 'Please write back if you find this. I'm bored. Pip'",
                        };
                        note(BOTTLES[roll() % 3]);
                    } else if (hour() >= 17.5 && hour() < 21.5 && !(catchFlags & 1)) {
                        catchFlags |= 1, mood(PIP, 1);
                        note("You caught a little brass ring. Pip would love this.");
                    } else {
                        const int pick = roll() % 3;
                        if (pick == 0) s.fish = 1, note("You caught a big herring! Bea buys fish."), save();
                        else if (pick == 1) note("You caught an old boot.");
                        else if (s.shells < FINDS) s.shells++, note("You caught a sea shell. It's a nice one."), save();
                        else note("You caught another shell, but your pockets are full, so you throw it back.");
                    }
                } else note("You pulled too early, and the fish got away.");
                fishing = 0;
            } else interact();
        }
        if (tap.square) fetch();
        if (tap.kiko) { open(PARROT_ID); return; }
        if (tap.triangle) screen = JOURNAL, before = PLAY, opened = true;
        if (tap.options) screen = PAUSE, cursor = 0;
        if ((saveIn -= dt) <= 0) saveIn = 20, save();
    }

    void keys(const Pad &tap)
    {
        const int rows = 5, width = c.ky == 4 ? 3 : 10;
        if (tap.up) c.ky = (c.ky + rows - 1) % rows;
        if (tap.down) c.ky = (c.ky + 1) % rows;
        if (c.ky == 4 && c.kx > 2) c.kx = c.kx / 4;
        if (tap.left) c.kx = (c.kx + (c.ky == 4 ? 3 : width) - 1) % (c.ky == 4 ? 3 : 10);
        if (tap.right) c.kx = (c.kx + 1) % (c.ky == 4 ? 3 : 10);
        bool send = tap.options || (tap.run && !keyboard), erase = tap.square, space = tap.triangle;
        if (tap.cross) {
            if (c.ky < 4) { if (c.typed.size() < MOST_TYPED) c.typed += KEYBOARD[c.ky][c.kx]; }
            else if (c.kx == 0) space = true;
            else if (c.kx == 1) erase = true;
            else send = true;
        }
        if (space && !c.typed.empty() && c.typed.size() < MOST_TYPED) c.typed += ' ';
        if (erase && c.typed.empty()) c.typed.swap(c.next);
        else if (erase) c.typed.pop_back();
        if (tap.circle) screen = TALK;
        if (send && c.mouth) mouth += plain(c.typed) + "\n", c.mouth = false;
        if (send && !c.typed.empty() && c.waiting && !low.mode) { if (later(c.typed)) c.typed.clear(); }
        else if (send && !c.typed.empty() && !c.waiting) {  // and the conversation goes on: you can answer at once
            const std::string words = c.typed;
            c.typed.clear();
            if (low.mode) {
                low.tell(*this, words, true);
                if (low.wants(*this)) screen = KEYS;
            }
            else tell(words);
        }
    }

    // Words for somebody who is still thinking: said after the answer, never dropped. False: too long to add to those that wait.
    bool later(const std::string &words)
    {
        const std::string all = c.next.empty() ? words : c.next + " " + words;
        if (all.size() > 2 * MOST_TYPED) return false;
        if (spoken(words) || spoken(c.next)) mouth += plain(all) + "\n";
        c.next = all;
        return true;
    }

    void sayNext(float dt)     // a second after the answer was read to its end
    {
        if (c.next.empty() || c.waiting || aloud.stage || c.sung >= 0 || c.shown < c.line.size() || (c.wait += dt) < 1) return;
        std::string words;
        words.swap(c.next), tell(words);
    }

    // The player's own words, typed or spoken.
    void tell(const std::string &words)
    {
        if (low.mode) { low.tell(*this, words, false); return; }
        if (c.fake) { falseTalk(words); return; }
        s.heard = plain(words).substr(0, MOST_HEARD);
        Below::overhear(s.below, words);
        learn(teaches(-1, words) & K_NAMES);                   // a name you say yourself is a name you have
        {   // Musical name-motif resonance: a tune matching a villager motif or "Ida" rings a bell chord
            const Tune spoken = tune(words);
            float best = resonance(spoken, tune("Ida"));
            int whoMatch = -1;  // -1 means Ida
            for (int i = 0; i < FOLK; i++) {
                const float r = resonance(spoken, tune(std::string(NAME[i]) + " " + TRADE[i]));
                if (r > best) best = r, whoMatch = i;
            }
            if (best >= 0.72f) {
                resonanceSeq++;
                if (resonatedDay != s.days) {
                    resonatedDay = s.days;
                    if (c.who < FOLK) mood(c.who, 1);
                    if (whoMatch >= 0) note("A small bell answers you from over by " + std::string(NAME[whoMatch]) + "'s house.");
                    else note("A bell answers you from across the water. Somebody knows that tune.");
                }
            }
        }
        c.topic = -1, c.judge = 0, c.own = true;
        c.news = false, c.result.clear();
        if (!voice) c.feel = CALM;
        std::string brief;
        const std::string granted = grant(words, brief);
        if (!granted.empty()) { say(words, granted, brief); return; }
        std::string reply = answer(words);  // may set the judgement too
        const std::string claimed = storyAnswer(words);
        if (!claimed.empty()) reply = claimed;
        say(words, reply);
    }

    // Does what your words plainly ask for (wish.h), and gives the answer: "" when they ask for nothing. brief: the same for a model,
    // which finds its own words for what has happened already.
    std::string grant(const std::string &words, std::string &brief)
    {
        const Wish w = wish(words);
        const int who = c.who;
        const bool kiko_ = who == PARROT_ID;
        if (!w.kind || (w.named >= 0 && w.named != who)) return "";
        switch (w.kind) {
        case W_COME:
            if (kiko_) { brief = "The player asks you to come along. You always do."; return "Kiko always comes along. Somebody has to look after you."; }
            if (apply(who, COME)) { c.done = true, brief = "The player asked you to walk along with them. You said yes, and you are coming now."; return DEAL[COME].line; }
            if (s.follower == who) { brief = "The player asks you to walk along. You are with them already."; return "I'm right behind you."; }
            if (stranger(who)) { brief = "The player asks you to walk along. You will not: you do not know them yet, and want to talk a little first."; return "We've only just met. Talk with me a little first."; }
            brief = "The player asks you to walk along. You will not, because of how they have treated you.";
            return "No. I don't feel like walking with you today.";
        case W_STAY:
            if (kiko_) { guide = -1, brief = "The player asks you to wait. You never leave them, and stay close."; return "Kiko stays right here, with you."; }
            if (!apply(who, STAY)) return "";
            c.done = true, brief = "The player asked you to stop walking along. You go back to your own day now.";
            return DEAL[STAY].line;
        case W_FETCH:
            if (!kiko_ || dead()) return "";
            fetch();
            if (kiko.mode != 1) { brief = "The player asks you to fetch something. You see nothing to fetch here."; return "Kiko looks and looks, but there's nothing to fetch here."; }
            c.done = true, brief = "The player asked you to fetch what lies near. You are flying off to get it now.";
            return "Kiko sees something! Kiko gets it!";
        case W_SHOW: {
            if (dead() || (w.to < TO_PLACE && s.t.gone == w.to)) return "";
            if (w.to == who && !w.home) return "I'm right here.";
            guide = w.to, guideHome = w.home, c.done = true;
            const std::string goal = w.to >= TO_PLACE ? PLACES[w.to - TO_PLACE].name : std::string(NAME[w.to]) + (w.home ? "'s house" : "");
            brief = "The player asked the way to " + goal + (kiko_ ? ". You know it, and fly ahead now to show it." : ". Kiko, the player's parrot, knows it and flies ahead now. Tell them to follow him.");
            return kiko_ ? "Kiko knows the way! Follow Kiko!" : "To " + goal + "? Your parrot knows the way. Just follow him.";
        }
        }
        return "";
    }

    bool canTalk() const
    {
        if (screen == PLAY) return ears && !low.on;
        return ears && (screen == TALK || screen == KEYS) && !(dead() && c.who == PARROT_ID) && s.t.gone != YOU;
    }

    // Who hears you when you speak on your way: the nearest in front of you, or right beside you. -1: nobody.
    static constexpr float EARSHOT = 80;
    enum { FALSE_ONE = 100 };                                    // the one on the square after midnight
    int hearer() const
    {
        int best = -1;
        float least = EARSHOT;
        const auto near__ = [&](const Actor &a, int who, float more) {
            const float d = far(s.x, s.y, a.x, a.y);
            if (d + more < least && (d < 24 || who == s.follower || ahead(a.x, a.y))) least = d + more, best = who;
        };
        if (s.t.gone == YOU) return -1;
        for (int i = 0; i < FOLK; i++) if (!inside(i)) near__(folk[i], i, s.follower == i ? 10 : 0);   // the others first, as in nearest()
        if (otherWho >= 0) near__(other, FALSE_ONE, 0);
        return best;
    }
    bool hears(int who) const { return who == FALSE_ONE ? otherWho >= 0 : who >= 0 && !inside(who) && far(s.x, s.y, folk[who].x, folk[who].y) < EARSHOT * 1.3f; }

    // Now that the words are known: the one you called by name, else the one who listened.
    int hearerOf(const std::string &words) const
    {
        const Wish w = wish(words);
        const int named = w.named >= 0 ? w.named : calledFirst(words);
        if (s.t.gone == YOU) return -1;
        const int kiko_ = dead() ? -1 : (int)PARROT_ID;            // in those hours he says nothing
        if (named == WHO_KIKO || w.kind == W_FETCH) return kiko_;
        if (named >= 0 && hears(named)) return named;
        const int who = hears(addressed) ? addressed : hearer();
        return who < 0 && w.kind == W_SHOW ? kiko_ : who;                                // Kiko is always there
    }

    // Somebody turns to you, and the mind reads what the question to them will begin with, while you still speak.
    void address(int who)
    {
        addressed = who;
        if (who < 0 || who >= FOLK) return;
        const Conversation was = c;
        c = Conversation(), c.who = who;
        expectWords();
        c = was, nearSent = Request();
    }

    void leaveWhenDone(const Pad &tap, float dt)               // you called on your way, they did it: on you go
    {
        if (tap.cross || tap.square || tap.up || tap.down) c.done = false;
        if (!c.called || !c.done || c.waiting || aloud.stage || !c.next.empty() || c.sung >= 0 || c.shown < c.line.size()) return;
        if ((c.wait += dt) > 2) leave();
    }

    // Your own voice, with the button of p.note. True: the other buttons were for this.
    bool talkAloud(const Pad &p, const Pad &tap, float dt)
    {
        if (!ears) return false;
        const bool can = canTalk(), down = p.note != 0, onWay = screen == PLAY;
        ears->near(can);
        if (aloud.stage != Aloud::LISTENS && aloud.stage != Aloud::WORKS) addressed = -1;
        if (!can) {
            addressed = -1;
            if (aloud.stage) ears->drop();
            aloud = Aloud(), aloud.spent = down;
            return false;
        }
        if (!down) aloud.spent = false;
        aloud.held = down ? aloud.held + dt : 0, aloud.time += dt, aloud.level = ears->level();
        std::string words;
        const Hearing::Heard got = ears->heard(words);
        const Hearing::State now = ears->state();
        if (aloud.stage != Aloud::LISTENS && aloud.stage != Aloud::WORKS && down && !aloud.spent && !(low.mode && c.waiting)) {
            if (now == Hearing::READY) {
                ears->hold(true), aloud.to(Aloud::LISTENS);
                if (onWay) { address(hearer()); return true; }
                c.shown = 1e9, c.sung = -1;                 // they stop talking when you begin
                if (!c.waiting) expectWords();
            } else if (now == Hearing::OFF && aloud.held > 0.7f) aloud.spent = true, aloud.to(Aloud::SORRY, "The microphone is off, or it is not ready yet.");
            return true;
        }
        switch (aloud.stage) {
        case Aloud::QUIET: return false;
        case Aloud::SORRY: {
            const bool any = tap.cross || tap.circle || tap.square || tap.triangle || tap.options || tap.up || tap.down || tap.left || tap.right || tap.run;
            if (any || aloud.time > Aloud::SORRY_FOR) aloud.to(Aloud::QUIET);
            return any && !onWay;
        }
        case Aloud::LISTENS:
            if (tap.circle) ears->drop(), aloud.spent = true, aloud.to(Aloud::QUIET);
            else if (now == Hearing::OFF) ears->drop(), aloud.spent = true, aloud.to(Aloud::SORRY, "The microphone stopped.");
            else if (!down || aloud.time > Aloud::MOST_SPEECH) ears->hold(false), aloud.spent = true, aloud.to(Aloud::WORKS);
            else if (onWay && !hears(addressed)) {
                const int who = hearer();
                if (who != addressed) address(who);
            }
            return true;
        case Aloud::WORKS:
            if (tap.circle) { ears->drop(), aloud.to(Aloud::QUIET); return true; }
            if (got == Hearing::WORDS) {
                words = plain(words).substr(0, Aloud::MOST_WORDS_ALOUD), mouth += words + "\n";
                if (words.find_first_not_of(" .?!,") == std::string::npos) aloud.to(Aloud::SORRY, "I heard no words. Hold L2 and say it again.");
                else if (onWay) {
                    const int who = hearerOf(words);
                    addressed = -1, aloud.to(Aloud::QUIET);
                    if (who < 0) note(s.t.gone == YOU ? "Your words go past everybody today, as if nobody had spoken." : dead() ? "Nobody answers. It's very quiet out here."
                                      : "Nobody is close enough to hear you. But Kiko listens when you say his name.");
                    else {
                        if (who == FALSE_ONE) openFalse();
                        else open(who, true);
                        aloud.to(Aloud::SHOWN, words);
                    }
                }
                else if (screen == KEYS && !low.mode) {     // on the line you are typing, to change or send
                    c.mouth = true;
                    if (!c.typed.empty() && c.typed.back() != ' ') c.typed += ' ';
                    c.typed = (c.typed + words).substr(0, MOST_TYPED), aloud.to(Aloud::QUIET);
                } else aloud.to(Aloud::SHOWN, words);
            }
            else if (got == Hearing::SLIP && onWay) aloud.to(Aloud::QUIET), whistleNote(6);   // a tap of the button is the pipe
            else if (got == Hearing::SLIP) aloud.to(Aloud::SORRY, "Hold L2 for as long as you talk.");
            else if (got == Hearing::SILENCE) aloud.to(Aloud::SORRY, "I heard nothing. Is the microphone muted?");
            else if (got == Hearing::UNSURE) aloud.to(Aloud::SORRY, "I'm not sure what you said. Hold L2 and say it again.");
            else if (aloud.time > Aloud::MOST_WORK) ears->drop(), aloud.to(Aloud::SORRY, "That took too long. Hold L2 and say it again.");
            return true;
        case Aloud::SHOWN:
            if (tap.circle) {
                aloud.to(Aloud::QUIET);
                if (c.called && c.you.empty()) screen = PLAY;    // nothing was said to them after all
            }
            else if (tap.square && !low.mode) { const std::string yours = aloud.words.substr(0, MOST_TYPED); aloud.to(Aloud::QUIET), openKeys(), c.typed = yours, c.mouth = true; }
            else if (tap.cross || aloud.time > Aloud::LET_SEE) {
                const std::string yours = aloud.words;
                if (!c.waiting) aloud.to(Aloud::QUIET), tell(yours), c.sung = -1;   // you said it and read it: the answer does not wait for it again
                else if (later(yours)) aloud.to(Aloud::QUIET);
                else aloud.to(Aloud::SORRY, "Wait for the answer first.");
            }
            return true;
        }
        return false;
    }

    void readAloud(float dt)  // first your words, then theirs
    {
        if (c.sung >= 0) c.sung = readOn(c.you, c.sung, V_YOU, dt), c.sung = c.sung < c.you.size() ? c.sung : -1;
        else c.shown = readOn(c.line, c.shown, c.who, dt);
    }

    void step(const Pad &p, float dt)
    {
        if (!std::isfinite(dt) || dt <= 0.0f) return;
        Pad tap = {p.up && !held.up, p.down && !held.down, p.left && !held.left, p.right && !held.right,
                   p.cross && !held.cross, p.circle && !held.circle, p.square && !held.square,
                   p.triangle && !held.triangle, p.options && !held.options, 0, 0, p.run && !held.run, p.kiko && !held.kiko,
                   p.toggle3d && !held.toggle3d, p.strafeL && !held.strafeL, p.strafeR && !held.strafeR,
                   (uint8_t)((p.note && p.note != held.note) ? p.note : 0)};
        tap.up = tap.up || (p.y < -0.6f && held.y >= -0.6f);
        tap.down = tap.down || (p.y > 0.6f && held.y <= 0.6f);
        tap.left = tap.left || (p.x < -0.6f && held.x >= -0.6f);
        tap.right = tap.right || (p.x > 0.6f && held.x <= 0.6f);
        held = p;
        time += dt;
        stamps.tick(dt);
        if (noticeTime > 0 && cards.empty()) noticeTime -= dt;   // it waits its turn behind a card
        if (ironCalm > 0) ironCalm = std::max(0.0f, ironCalm - dt);
        for (Print &pr : prints) if (pr.age < 18.0f) pr.age += dt;
        if (tap.toggle3d && s.mode != MODE_IRONMAN3D && (screen == PLAY || screen == BELOW)) setView3d(!view3d);
        if (view3d && view3dBlend < 1.0f) view3dBlend = std::min(1.0f, view3dBlend + dt / 0.35f);
        else if (!view3d && view3dBlend > 0.0f) view3dBlend = std::max(0.0f, view3dBlend - dt / 0.35f);
        if (view3d && low.on && screen == BELOW) {
            Pad mp = p, mtap = tap;
            mp.up = mp.down = mp.left = mp.right = false;
            mtap.up = mtap.down = mtap.left = mtap.right = false;
            if (low.jolt >= 2 && low.fade <= 0) {
                lookAround(p, dt);
                float fwd = (p.up ? 1.0f : 0) - (p.down ? 1.0f : 0);
                if (fabsf(p.y) > 0.25f) fwd = -p.y;
                const float str = fabsf(p.x) > 0.25f ? p.x : (p.strafeR ? 1.0f : 0) - (p.strafeL ? 1.0f : 0);
                const float fx = cosf(yaw), fy = sinf(yaw), rx = -fy, ry = fx;
                float mx = fx * fwd + rx * str, my = fy * fwd + ry * str;
                const float length = hypotf(mx, my);
                if (length > 1) mx /= length, my /= length;
                if (length > 0.01f) {
                    const float pace = p.run ? 96.0f : 54.0f;
                    // Avoid below_rules.h's 0.25 per-axis deadzone clipping shallow angles.
                    if (fabsf(mx) > 0.001f && fabsf(mx) <= 0.25f) {
                        if (low.free_(s.below, low.x + mx * pace * dt, low.y)) low.x += mx * pace * dt;
                        mx = 0;
                    }
                    if (fabsf(my) > 0.001f && fabsf(my) <= 0.25f) {
                        if (low.free_(s.below, low.x, low.y + my * pace * dt)) low.y += my * pace * dt;
                        my = 0;
                    }
                    bob += dt * (p.run ? 13.0f : 8.0f);
                }
                mp.x = mx, mp.y = my;
                low.face = yawFace(yaw);
            } else {
                mp.x = mp.y = 0;
            }
            if (low.frame(*this, mp, mtap, dt)) return;
        } else if (low.frame(*this, p, tap, dt)) return;
        if (secrets.tuneGlow > 0.0f) secrets.tuneGlow = std::max(0.0f, secrets.tuneGlow - dt * 2.2f);
        secrets.needlePos += ((float)secrets.band - secrets.needlePos) * std::min(1.0f, dt * 14.0f);
        if (screen != PLAY) secrets.radioOpen = false, secrets.bottleOpen = false;
        if (secrets.radioOpen) {
            approachingWho = -1;
            if (tap.left || tap.strafeL) {
                secrets.band = (secrets.band + RADIO_BANDS - 1) % RADIO_BANDS;
                secrets.tuneSeq++;
                secrets.tuneGlow = 1.0f;
                if (secrets.band == RB_KIKO) secrets.kikoSeed++;
            } else if (tap.right || tap.strafeR) {
                secrets.band = (secrets.band + 1) % RADIO_BANDS;
                secrets.tuneSeq++;
                secrets.tuneGlow = 1.0f;
                if (secrets.band == RB_KIKO) secrets.kikoSeed++;
            } else if (tap.cross || tap.circle || tap.options) {
                secrets.radioOpen = false;
                secrets.tuneSeq++;
            }
            return;
        }
        if (secrets.bottleOpen) {
            approachingWho = -1;
            if (tap.cross || tap.circle || tap.options) secrets.bottleOpen = false;
            return;
        }
        if (talkAloud(p, tap, dt)) tap = Pad();
        if (screen == PLAY) play(p, tap, dt);
        else if (screen == KEYS) {
            hear(dt), readAloud(dt), sayNext(dt);
            keys(tap);
        } else if (screen == JOURNAL) {
            if (tap.left || tap.right) {
                journalPage = (journalPage + (tap.right ? 1 : 2)) % 3;
                book = (journalPage == 1);
                bookAt = 0;
            }
            if (journalPage == 2 && (dark() || s.t.gone >= 0)) awardStamp(STAMP_BROADSHEET);
            if ((journalPage == 1 || book) && (tap.up || tap.down)) bookAt = std::max(0, bookAt + (tap.down ? 1 : -1));
            if (tap.cross || tap.circle || tap.triangle) screen = before;
        } else if (screen == ENDING) {
            kiko.x += (centre(31) - kiko.x) * std::min(1.0f, dt), kiko.y += (centre(3) - 30 - kiko.y) * std::min(1.0f, dt);
            kiko.flap += dt * 6;
            if (tap.cross && page == 1 && ++told < (int)tale().size()) return;
            if (tap.cross && ++page >= ENDINGS) screen = TITLE, cursor = 0;
        } else if (screen == INTRO) {
            if (tap.circle || (tap.cross && ++page >= INTROS)) screen = PLAY, page = 0;
        } else if (screen == PAGE) {
            if (tap.cross || tap.circle) {
                screen = PLAY;
                if (s.mode != MODE_COZY && dead() && !thing.on && away <= 0 && hour() > (s.nights > 1 ? 0.5 : 1)) appear(-150), otherWho = -1;  // it was reading along
            }
        } else if (screen == DOOR) {
            if (tap.cross && ++page >= 3) screen = PLAY, page = 0;
        } else if (screen == CAUGHT) {
            if ((caught += dt) > 5 && (tap.cross || caught > 9)) {
                s.day = 6.2 / 24, s.x = centre(31), s.y = centre(38), face = 0, screen = PLAY;
                place();
                awardStamp(STAMP_SALT);
                note("You wake up on the beach with wet feet. Kiko is sitting very close to you.");
                if (!s.won) grow(s.t, MIRA, DROWN, YOU, s.days), card("Mira was on the quay before it got light. She watched you come up out of the water, and she hasn't said a word about it. Not to you.");
                save();
            }
        } else if (screen == PAUSE && stampsOpen) {
            if (tap.left) stampCursor = (stampCursor + STAMP_COUNT - 1) % STAMP_COUNT;
            if (tap.right) stampCursor = (stampCursor + 1) % STAMP_COUNT;
            if (tap.up) stampCursor = (stampCursor + STAMP_COUNT - 4) % STAMP_COUNT;
            if (tap.down) stampCursor = (stampCursor + 4) % STAMP_COUNT;
            if (tap.cross || tap.circle || tap.options) stampsOpen = false;
        } else {
            const bool reading = c.shown < c.line.size();                  // when the button went down
            if (screen == TALK) hear(dt), readAloud(dt), sayNext(dt), leaveWhenDone(tap, dt);
            if (screen == PLAY) return;
            const std::vector<Choice> list = choices();
            int &at = screen == TALK ? c.cursor : cursor;
            const int n = list.size();
            if (n) {
                if (at >= n) at = n - 1;
                if (tap.up) at = (at + n - 1) % n;
                if (tap.down) at = (at + 1) % n;
            }
            if (screen == TITLE && !confirmNew && (tap.left || tap.right)) {
                selectedMode = (selectedMode + (tap.right ? 1 : MODE_COUNT - 1)) % MODE_COUNT;
            } else if (screen == TALK) {
                if (tap.circle) leave();
                else if (tap.square && !c.waiting && !(dead() && c.who == PARROT_ID) && s.t.gone != YOU) c.news = false, openKeys();
                else if (tap.cross && (reading || c.shown < c.line.size())) c.shown = 1e9, c.sung = -1;
                else if (tap.cross && n) choose(list[at].id);
            } else if (tap.cross && n) {
                const int id = list[at].id;
                cursor = 0;
                choose(id);
            } else if (screen == TITLE && confirmNew && tap.circle) { confirmNew = false, cursor = 0; }
            else if ((screen == PAUSE || screen == KEEPER_) && (tap.circle || tap.options)) { stampsOpen = false; screen = low.on ? BELOW : PLAY; }
        }
        if ((screen == TALK || screen == KEYS) && c.sung < 0 && c.shown >= c.line.size()) lineRead();
        if (screen != PLAY) approachingWho = -1;
        if (screen != TITLE && (s.t.gone != seenGone || s.t.blamed != seenBlamed || s.t.brave != seenBrave || s.t.sixth != seenSixth)) {
            syncRealitySeen();
            awardStamp(STAMP_REALITY);
        }
    }
};

}  // namespace isle

#include "story_play.h"
#include "below_rules.h"
