// Game modes, deterministic Daily Island seed, and the persistent checksummed 12-stamp Field Guide.
// Zero external assets, strictly ASCII, portable C++17 (host g++ and OpenOrbis PS4 clang).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include "art.h"

namespace isle {

enum GameMode {
    MODE_STANDARD = 0,
    MODE_IRONMAN3D = 1,
    MODE_COZY = 2,
    MODE_DAILY = 3,
    MODE_COUNT = 4
};

struct ModeInfo {
    const char *name;
    const char *shortDesc;
    const char *startNote;
};

static const ModeInfo MODE_INFO[MODE_COUNT] = {
    {"Standard", "The whole story. Get the light working again.",
     "The storm broke the lighthouse, and three of its parts are missing."},
    {"3D Ironman", "Always in 3D, and the nights are harder.",
     "You'll see everything through your own eyes this time, so look around you at night."},
    {"Cozy Explorer", "Nothing will hurt you. Walk, fish and talk.",
     "Nothing will hurt you here, not even at night. Take all the time you want."},
    {"Daily Island", "A new island every day, the same for everybody.",
     "This is today's island. Tomorrow there will be another one."},
};

static inline const char *modeName(int m)
{
    if (m < 0 || m >= MODE_COUNT) m = MODE_STANDARD;
    return MODE_INFO[m].name;
}

static inline int currentDailyKey(time_t now = 0)
{
    if (now == 0) now = time(NULL);
    struct tm *t = gmtime(&now);
    if (!t) return 20260101;
    return (t->tm_year + 1900) * 10000 + (t->tm_mon + 1) * 100 + t->tm_mday;
}

static inline std::string formatDailyKey(int key)
{
    if (key <= 0) return "today";
    char buf[16];
    snprintf(buf, sizeof buf, "%04d-%02d-%02d", key / 10000, (key / 100) % 100, key % 100);
    return buf;
}

static inline uint32_t dailySeed(int yyyymmdd)
{
    uint32_t h = (uint32_t)(yyyymmdd > 0 ? yyyymmdd : 20260101);
    h ^= 0x9E3779B9u;
    h = (h ^ (h >> 16)) * 0x85EBCA6Bu;
    h = (h ^ (h >> 13)) * 0xC2B2AE35u;
    h = h ^ (h >> 16);
    return h ? h : 1u;
}

static inline double dailyFindAngle(int yyyymmdd, int idx)
{
    static const double BASE[5] = {95, 130, 55, 200, 340};
    if (idx < 0 || idx >= 5) return 0;
    const uint32_t h = dailySeed(yyyymmdd + idx * 131);
    const int shift = (int)(h % 51) - 25;
    double a = BASE[idx] + shift;
    while (a < 0) a += 360.0;
    while (a >= 360.0) a -= 360.0;
    return a;
}

static inline int dailyMoodShift(int yyyymmdd, int speaker)
{
    const uint32_t h = dailySeed(yyyymmdd + 977 + speaker * 53);
    return (int)(h % 3) - 1;  // -1, 0, or +1
}

// ---- Persistent checksummed 12-stamp Field Guide ("Island Stamp Book") ----
enum StampId {
    STAMP_REALITY = 0,
    STAMP_SALT = 1,
    STAMP_OUTSUNG = 2,
    STAMP_PAGE_DARK = 3,
    STAMP_WHO_ARE_YOU = 4,
    STAMP_STARED_3D = 5,
    STAMP_DUET = 6,
    STAMP_ECHO_GHOST = 7,
    STAMP_BROADSHEET = 8,
    STAMP_LIGHT = 9,
    STAMP_STORM_ANGLER = 10,
    STAMP_SECRET_MOTIF = 11,
    STAMP_COUNT = 12
};

static const uint32_t STAMP_ALL_MASK = (1u << STAMP_COUNT) - 1u;

struct StampInfo {
    const char *shortTitle;  // <= 15 chars for 4x3 grid socket
    const char *title;       // exact display title
    const char *clue;        // <= 64 chars for footer strip
    const char *note;        // <= 64 chars shown when earned
    char wax;                // main wax/ink color from art.h INKS
    char rim;                // shaded rim/border color from art.h INKS
    char mark;               // emblem ink color from art.h INKS
};

static const StampInfo STAMP_INFO[STAMP_COUNT] = {
    {"They Believed It", "Everybody Believed It",
     "Tell the same story until the island believes it.",
     "They all believed it, and in the morning it was true.",
     'p', 'U', 'C'},
    {"Wet Feet", "Wet Feet",
     "Wake up on the beach after a bad night.",
     "You woke up on the beach, and you don't know how you got there.",
     'u', '5', 'f'},
    {"Good Bird", "Good Bird",
     "Send Kiko out to trick the thing in the dark.",
     "Kiko shouted with your voice, and it went the wrong way.",
     'g', 'D', 'C'},
    {"Night Reading", "Night Reading",
     "Read a page from the keeper's book after midnight.",
     "You read the page outside, in the dark, on your own.",
     'L', 'N', 'Y'},
    {"Who Are You?", "Who Are You?",
     "Talk to somebody on the square after midnight.",
     "It looked like a friend, but it wasn't.",
     'R', 'r', 'C'},
    {"Don't Blink", "Don't Blink",
     "Keep looking at it, in 3D, until it stops.",
     "You looked straight at it, and it stood still.",
     'B', 'Z', 'W'},
    {"Duet", "Duet With Kiko",
     "Whistle something for Kiko.",
     "You whistled, and Kiko whistled along.",
     'G', 'D', 'Y'},
    {"Old Footprints", "Old Footprints",
     "Look for footprints on the beach in the evening.",
     "Somebody was here before you, and they looked a lot like you.",
     'i', 'Q', 'f'},
    {"Late Paper", "The Late Paper",
     "Read the Quay Sheet at night.",
     "The paper says other things at night.",
     'E', 'N', 'C'},
    {"The Light", "The Light Is Back",
     "Get the lighthouse working again.",
     "The light is back, and the ships can see the island.",
     'y', 'q', 'N'},
    {"Bad Weather", "Bad Weather Fishing",
     "Catch something in rain or fog.",
     "Everybody else stayed indoors, and you caught a fish.",
     'A', '5', 'C'},
    {"Three Notes", "Three Notes",
     "Whistle a tune that somebody on the island knows.",
     "You whistled it right, and a bell answered.",
     'o', 'q', 'Y'},
};

struct StampBook {
    uint32_t mask = 0;
    bool loaded = false;
    int recentId = -1;
    float recentTime = 0.0f;

    bool has(int id) const { return id >= 0 && id < STAMP_COUNT && (mask & (1u << id)) != 0; }
    int count() const
    {
        int n = 0;
        for (int i = 0; i < STAMP_COUNT; i++) n += has(i) ? 1 : 0;
        return n;
    }
    bool grant(int id)
    {
        if (id < 0 || id >= STAMP_COUNT) return false;
        const uint32_t bit = 1u << id;
        if (mask & bit) return false;
        mask |= bit;
        recentId = id;
        recentTime = 4.5f;
        return true;
    }
    void tick(float dt)
    {
        if (recentTime > 0.0f) {
            recentTime = std::max(0.0f, recentTime - dt);
            if (recentTime == 0.0f) recentId = -1;
        }
    }
};

static inline uint32_t stampSum(const std::string &t)
{
    uint32_t h = 2166136261u;
    for (char c : t) h = (h ^ (uint8_t)c) * 16777619u;
    return h;
}

static inline int stampPopcount(uint32_t mask)
{
    int n = 0;
    while (mask) {
        n += (int)(mask & 1u);
        mask >>= 1;
    }
    return n;
}

static inline std::string stampLine(uint32_t mask)
{
    const uint32_t clean = mask & STAMP_ALL_MASK;
    char head[64];
    snprintf(head, sizeof head, "stamps 1 %u %d", clean, stampPopcount(clean));
    const std::string body(head);
    return body + " sum=" + std::to_string(stampSum(body)) + "\n";
}

static inline bool saveStamps(const std::string &dir, const StampBook &b)
{
    const std::string line = stampLine(b.mask);
    const std::string tmp = dir + "/stamps.tmp";
    const std::string dst = dir + "/stamps.txt";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(line.data(), 1, line.size(), f) == line.size() && fflush(f) == 0;
    fsync(fileno(f));
    ok = fclose(f) == 0 && ok;
    if (ok) ok = rename(tmp.c_str(), dst.c_str()) == 0;
    if (!ok) unlink(tmp.c_str());
    return ok;
}

static inline StampBook loadStamps(const std::string &dir)
{
    StampBook empty;
    const std::string path = dir + "/stamps.txt";
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return empty;
    char buf[129];
    const size_t n = fread(buf, 1, 128, f);
    const bool eof = feof(f) != 0;
    fclose(f);
    if (!n || !eof) return empty;
    for (size_t i = 0; i < n; i++)
        if (buf[i] == '\0') return empty;
    std::string line(buf, n);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    if (line.empty() || line.find('\n') != std::string::npos || line.find('\r') != std::string::npos) return empty;
    const size_t sumPos = line.rfind(" sum=");
    if (sumPos == std::string::npos || sumPos < 10) return empty;
    const std::string sumStr = line.substr(sumPos + 5);
    if (sumStr.empty() || sumStr.size() > 10) return empty;
    for (char c : sumStr)
        if (c < '0' || c > '9') return empty;
    char *endNum = NULL;
    const unsigned long long got = strtoull(sumStr.c_str(), &endNum, 10);
    if (!endNum || *endNum != '\0' || got > 0xFFFFFFFFull) return empty;
    const std::string body = line.substr(0, sumPos);
    if ((uint32_t)got != stampSum(body)) return empty;
    if (body.rfind("stamps 1 ", 0) != 0) return empty;
    unsigned int mask = 0;
    int count = 0, used = 0;
    const char *p = body.c_str() + 9;
    if (sscanf(p, "%u %d%n", &mask, &count, &used) != 2) return empty;
    if (p[used] != '\0') return empty;
    if (mask > STAMP_ALL_MASK || count < 0 || count > STAMP_COUNT || stampPopcount(mask) != count) return empty;
    StampBook out;
    out.mask = mask;
    out.loaded = true;
    return out;
}

// ---- Procedural pixel-art ink/wax stamp rendering (reuses View helpers) ----
template <class V> static void stampPx(V &v, int x, int y, char c) { v.dot(x, y, ink(c)); }

template <class V> static void stampEmblem(V &v, int id, int ox, int oy, char c, char accent)
{
    // 16x16 pixel-art stamp emblems centered inside the 28x28 wax seal.
    static const char *const GLYPH[STAMP_COUNT][16] = {
        // 0: Reality Rewritten (cracked house + eye)
        {
            "................",
            ".......##.......",
            ".....##..##.....",
            "...##..#...##...",
            ".##...#.#....##.",
            "..#.######...#..",
            "..#.#..+..#..#..",
            "..#.#.#+#.#..#..",
            "..#.#..+..#..#..",
            "..#..######..#..",
            "..#...#......#..",
            "..#..#.#.....#..",
            "..#...#......#..",
            "..############..",
            "................",
            "................",
        },
        // 1: Brought Back From Salt (curling wave + drop)
        {
            "................",
            ".......++.......",
            "......++++......",
            "......++++......",
            ".......++.......",
            "................",
            "....###...###...",
            "..##...###...##.",
            ".#..###...###..#",
            "###...#####...##",
            "..####.....####.",
            ".#..###...###..#",
            "###...#####...##",
            "..####.....####.",
            "................",
            "................",
        },
        // 2: Outsung The Dark (parrot + note)
        {
            "................",
            "...........###..",
            "....###....#.#..",
            "...#..##...#.#..",
            "...#.###...#.#..",
            "..##.###..##.#..",
            "..######..##.##.",
            ".##.###.........",
            ".##.##.....++...",
            "..#####....++...",
            "..###.##...++...",
            "...##.##..+++...",
            "....#.#...++....",
            "...##.##........",
            "................",
            "................",
        },
        // 3: Read In The Dark (open torn page + candle spark)
        {
            "................",
            ".......++.......",
            "......++++......",
            ".......++.......",
            ".#####....#####.",
            ".#...##..##...#.",
            ".#.###.##.###.#.",
            ".#.....##.....#.",
            ".#.###.##.###.#.",
            ".#.....##.....#.",
            ".#.###.##.###.#.",
            ".#...##..##...#.",
            ".#####....#####.",
            ".......##.......",
            "................",
            "................",
        },
        // 4: Who Are You? (mask silhouette + question mark)
        {
            "................",
            "....########....",
            "...##......##...",
            "..##..####..##..",
            "..##.##..##.##..",
            "..##....##..##..",
            "..##...##...##..",
            "..##...++...##..",
            "..##........##..",
            "..##...++...##..",
            "...##......##...",
            "....###..###....",
            "......####......",
            "................",
            "................",
            "................",
        },
        // 5: Stared It Down In 3D (wide staring eye + rays)
        {
            "................",
            "...#...##...#...",
            "....#..##..#....",
            "................",
            ".....######.....",
            "...##......##...",
            "..#...####...#..",
            ".#...#.##.#...#.",
            ".#...#.++.#...#.",
            ".#...#.##.#...#.",
            "..#...####...#..",
            "...##......##...",
            ".....######.....",
            "....#..##..#....",
            "...#...##...#...",
            "................",
        },
        // 6: Duet With Kiko (twin eighth notes)
        {
            "................",
            ".....#########..",
            ".....#.......#..",
            ".....#########..",
            ".....#.......#..",
            ".....#.......#..",
            ".....#.......#..",
            ".....#.......#..",
            "...###.....###..",
            "..####....####..",
            "..####....####..",
            "...##......##...",
            "................",
            ".....+.+.+.+....",
            "................",
            "................",
        },
        // 7: Ghost On The Sand (echo figure + shore)
        {
            "................",
            "......####......",
            ".....#....#.....",
            ".....#.++.#.....",
            ".....#....#.....",
            "......####......",
            ".....######.....",
            "....#.#..#.#....",
            "....#.#..#.#....",
            ".....##..##.....",
            ".....#.##.#.....",
            "...#.#.##.#.#...",
            ".####.####.####.",
            "................",
            "..##..##..##..##",
            "................",
        },
        // 8: Midnight Broadsheet (folded Quay Sheet)
        {
            "................",
            "..############..",
            "..#..........#..",
            "..#.########.#..",
            "..#..........#..",
            "..#.###.####.#..",
            "..#.#+#......#..",
            "..#.###.####.#..",
            "..#..........#..",
            "..#.####.###.#..",
            "..#......###.#..",
            "..#.####.###.#..",
            "..#..........#..",
            "..############..",
            "................",
            "................",
        },
        // 9: Light Restored (striped lighthouse + beam)
        {
            "................",
            ".......##.......",
            "......####......",
            "++...######...++",
            ".++..#++++#..++.",
            "++...######...++",
            ".....######.....",
            ".....#....#.....",
            ".....######.....",
            "....#......#....",
            "....########....",
            "....#......#....",
            "..############..",
            ".##.########.##.",
            "................",
            "................",
        },
        // 10: Storm Angler (fish + rain)
        {
            "................",
            "..+....+....+...",
            ".+....+....+....",
            "................",
            ".........##.....",
            "......#####.#...",
            "....###.##..##..",
            "..###..#.#..##..",
            ".##.+..###..##..",
            "..###..###..##..",
            "....###.##..##..",
            "......#####.#...",
            ".........##.....",
            "................",
            "...##...##...##.",
            "................",
        },
        // 11: Secret Motif (bell + waves)
        {
            "................",
            ".......##.......",
            "......####......",
            ".....##..##.....",
            ".+...#....#...#.",
            ".+..##....##..+.",
            "....#......#....",
            "...##......##...",
            "...#........#...",
            "..############..",
            "................",
            "......++++......",
            ".......++.......",
            "................",
            "................",
            "................",
        },
    };
    if (id < 0 || id >= STAMP_COUNT) return;
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            const char ch = GLYPH[id][j][i];
            if (ch == '#') stampPx(v, ox + i, oy + j, c);
            else if (ch == '+') stampPx(v, ox + i, oy + j, accent);
        }
}

template <class V> static void drawStampSeal(V &v, int id, int x, int y, bool unlocked)
{
    // 30x30 scalloped wax/ink seal (or empty recessed socket when locked).
    const int cx = x + 15, cy = y + 15;
    if (!unlocked) {
        for (int j = 0; j < 30; j++)
            for (int i = 0; i < 30; i++) {
                const int dx = i - 15, dy = j - 15;
                const int d2 = dx * dx + dy * dy;
                if (d2 <= 196 && d2 >= 152 && ((i + j) % 2 == 0)) stampPx(v, x + i, y + j, 't');
                else if (d2 < 152 && ((i + j) % 4 == 0)) stampPx(v, x + i, y + j, 'w');
            }
        stampEmblem(v, id, x + 7, y + 7, 'V', 't');
        return;
    }
    const StampInfo &info = STAMP_INFO[id];
    const bool inkPostmark = (id == STAMP_BROADSHEET || id == STAMP_PAGE_DARK);
    if (inkPostmark) {
        // Postmark double-ruled square ink stamp.
        v.box(x + 2, y + 2, 26, 26, info.rim);
        v.box(x + 3, y + 3, 24, 24, info.wax);
        v.box(x + 5, y + 5, 20, 20, info.rim);
        v.box(x + 6, y + 6, 18, 18, info.wax);
    } else {
        // Scalloped circular wax seal with outer bead and inner press ring.
        for (int j = 0; j < 30; j++)
            for (int i = 0; i < 30; i++) {
                const int dx = i - 15, dy = j - 15;
                const int d2 = dx * dx + dy * dy;
                const int scallop = ((i * 3 + j * 5) & 7) == 0 ? 12 : 0;
                if (d2 <= 196 + scallop) {
                    const bool outer = d2 >= 145;
                    const bool innerRing = d2 >= 100 && d2 <= 122;
                    const bool bevel = (dx + dy < -10) && d2 >= 135 && d2 <= 178;
                    char col = outer ? info.rim : innerRing ? info.rim : info.wax;
                    if (bevel) col = (id == STAMP_LIGHT) ? 'C' : (info.mark == 'N' ? 'Y' : info.mark);
                    stampPx(v, x + i, y + j, col);
                }
            }
        stampPx(v, cx - 8, cy - 8, 'W');
        stampPx(v, cx - 7, cy - 9, 'W');
    }
    stampEmblem(v, id, x + 7, y + 7, info.mark, (id == STAMP_LIGHT || id == STAMP_SECRET_MOTIF || id == STAMP_PAGE_DARK || id == STAMP_DUET) ? 'Y' : 'W');
}

template <class V, class G> static void drawStampBook(V &v, const G &g)
{
    const StampBook &sb = g.stamps;
    const int earned = sb.count();
    const int sel = std::max(0, std::min(STAMP_COUNT - 1, g.stampCursor));

    // Journal-matched warm parchment binder (436 x 250).
    v.panel(22, 10, 436, 250);
    v.box(25, 13, 430, 244, 'C');
    v.box(26, 14, 428, 242, 'w');
    v.box(27, 15, 426, 240, 'C');

    // Header.
    v.text(std::string("Island Stamp Book"), 36, 18, 'N', 2);
    char countBuf[24];
    snprintf(countBuf, sizeof countBuf, "%d / %d", earned, STAMP_COUNT);
    v.text(std::string(countBuf), 444 - (int)strlen(countBuf) * 6, 17, earned == STAMP_COUNT ? 'B' : 'N');
    for (int i = 0; i < STAMP_COUNT; i++) {
        v.box(370 + i * 6, 28, 5, 4, sb.has(i) ? STAMP_INFO[i].wax : 'V');
        if (!sb.has(i)) v.box(371 + i * 6, 29, 3, 2, 'C');
    }
    v.box(34, 35, 412, 1, 'E');

    // 4 x 3 grid of stamp sockets.
    for (int idx = 0; idx < STAMP_COUNT; idx++) {
        const int col = idx % 4, row = idx / 4;
        const int cx = 34 + col * 104, cy = 41 + row * 54;
        const bool isSel = (idx == sel);
        const bool has = sb.has(idx);

        // Socket frame and parchment backing.
        v.box(cx, cy, 100, 50, isSel ? 'B' : has ? 'E' : 'V');
        v.box(cx + 1, cy + 1, 98, 48, isSel ? 'N' : has ? 'C' : 'w');
        v.box(cx + 2, cy + 2, 96, 46, isSel ? 'X' : has ? 'C' : 'w');

        // Corner ticks when selected.
        if (isSel) {
            v.box(cx, cy, 5, 2, 'B');
            v.box(cx + 95, cy, 5, 2, 'B');
            v.box(cx, cy + 48, 5, 2, 'B');
            v.box(cx + 95, cy + 48, 5, 2, 'B');
        }

        drawStampSeal(v, idx, cx + 35, cy + 4, has);

        // Short centered label (<= 15 chars = 90px inside 100px box).
        const char *lbl = STAMP_INFO[idx].shortTitle;
        const int lw = (int)strlen(lbl) * 6;
        v.text(std::string(lbl), cx + (100 - lw) / 2, cy + 38, has ? 'N' : 'F');
    }

    // Detail footer strip.
    const StampInfo &cur = STAMP_INFO[sel];
    const bool curHas = sb.has(sel);
    v.box(34, 205, 412, 36, 'N');
    v.box(35, 206, 410, 34, 'X');
    v.box(37, 208, 6, 30, curHas ? cur.wax : 'V');
    v.text(std::string(cur.title), 48, 211, 'N');
    const char *tag = curHas ? "[EARNED]" : "[LOCKED]";
    v.text(std::string(tag), 440 - (int)strlen(tag) * 6, 211, curHas ? cur.rim : 'F');
    v.text(std::string(curHas ? cur.note : cur.clue), 48, 224, curHas ? 'E' : 'F');

    // Bottom hint line.
    v.text(std::string("Arrows: select   O / X: back"), 34, 246, 'E');
    if (earned == STAMP_COUNT) v.text(std::string("Complete Field Guide!"), 318, 246, 'B');
}

}  // namespace isle
