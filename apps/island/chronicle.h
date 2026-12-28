// The Morning Chronicle ("THE QUAY SHEET") and the persistent previous-run Echo Ghost (echo.txt).
// Zero external assets, strictly ASCII, portable C++17 (host g++ and OpenOrbis PS4 clang).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <string>
#include "art.h"
#include "story.h"

namespace isle {

static const Spot ECHO_SPOT = {31, 38};
static const size_t ECHO_MAX_HEARD = 60;

struct EchoGhost {
    bool valid = false;
    int gone = -1;
    int days = 0;
    int won = 0;
    std::string heard;
};

static inline uint32_t echoSum(const std::string &t)
{
    uint32_t h = 2166136261u;
    for (char c : t) h = (h ^ (uint8_t)c) * 16777619u;
    return h;
}

static inline std::string echoClean(const std::string &raw, size_t limit = ECHO_MAX_HEARD)
{
    const std::string asc = plain(raw);
    std::string out;
    out.reserve(std::min(asc.size(), limit));
    bool lastSpace = true;
    for (char c : asc) {
        if (c < 32 || c >= 127) continue;
        if (c == ' ') {
            if (lastSpace) continue;
            lastSpace = true;
        } else {
            lastSpace = false;
        }
        out.push_back(c);
        if (out.size() >= limit) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

static inline std::string echoLine(const EchoGhost &e)
{
    const std::string clean = echoClean(e.heard, ECHO_MAX_HEARD);
    char head[64];
    snprintf(head, sizeof head, "echo 1 %d %d %d ", e.gone, e.days, e.won ? 1 : 0);
    const std::string body = std::string(head) + clean;
    return body + " sum=" + std::to_string(echoSum(body)) + "\n";
}

static inline bool saveEcho(const std::string &dir, int gone, int days, int won, const std::string &heard)
{
    if (gone < -1 || gone > FOLK || days < 0 || days > 10000) return false;
    EchoGhost e;
    e.valid = true;
    e.gone = gone;
    e.days = days;
    e.won = won ? 1 : 0;
    e.heard = echoClean(heard, ECHO_MAX_HEARD);
    const std::string line = echoLine(e);
    const std::string tmp = dir + "/echo.tmp";
    const std::string dst = dir + "/echo.txt";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(line.data(), 1, line.size(), f) == line.size() && fflush(f) == 0;
    fsync(fileno(f));
    ok = fclose(f) == 0 && ok;
    if (ok) ok = rename(tmp.c_str(), dst.c_str()) == 0;
    if (!ok) unlink(tmp.c_str());
    return ok;
}

static inline EchoGhost loadEcho(const std::string &dir)
{
    EchoGhost empty;
    const std::string path = dir + "/echo.txt";
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return empty;
    char buf[513];
    const size_t n = fread(buf, 1, 512, f);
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
    if ((uint32_t)got != echoSum(body)) return empty;
    if (body.rfind("echo 1 ", 0) != 0) return empty;
    int gone = -1, days = 0, won = 0, used = 0;
    const char *p = body.c_str() + 7;
    if (sscanf(p, "%d %d %d%n", &gone, &days, &won, &used) != 3) return empty;
    if (gone < -1 || gone > FOLK || days < 0 || days > 10000 || (won != 0 && won != 1)) return empty;
    const char *tail = p + used;
    if (*tail != '\0' && *tail != ' ') return empty;
    if (*tail == ' ') tail++;
    EchoGhost out;
    out.valid = true;
    out.gone = gone;
    out.days = days;
    out.won = won;
    out.heard = echoClean(std::string(tail), ECHO_MAX_HEARD);
    return out;
}

static inline std::string upperAscii(std::string s)
{
    for (char &c : s)
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return s;
}

static inline bool chronicleHasName(const std::string &text, const char *name)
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

static inline std::string clampAscii(const std::string &s, size_t maxLen)
{
    if (s.size() <= maxLen) return s;
    if (maxLen <= 3) return s.substr(0, maxLen);
    size_t cut = s.rfind(' ', maxLen - 3);
    if (cut == std::string::npos || cut < maxLen / 2) cut = maxLen - 3;
    return s.substr(0, cut) + "...";
}

// ---- Procedural pixel woodcuts for THE QUAY SHEET (58 x 46 framed box, 52 x 40 engraving) ----
enum Woodcut { WC_LIGHTHOUSE, WC_LIGHTHOUSE_LIT, WC_FOUNDATION, WC_LANTERN, WC_WAVE, WC_BOAT };

template <class V> static void wcLine(V &v, int x0, int y0, int x1, int y1, char c, int minX = 0, int minY = 0, int maxX = 480, int maxY = 270)
{
    const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= minX && x0 < maxX && y0 >= minY && y0 < maxY) v.dot(x0, y0, ink(c));
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) err += dy, x0 += sx;
        if (e2 <= dx) err += dx, y0 += sy;
    }
}

template <class V> static void drawWoodcut(V &v, int x, int y, Woodcut kind)
{
    // Double-ink engraving frame.
    v.box(x, y, 58, 46, 'N');
    v.box(x + 1, y + 1, 56, 44, 'C');
    v.box(x + 2, y + 2, 54, 42, 'E');
    const int ax = x + 3, ay = y + 3, aw = 52, ah = 40;
    v.box(ax, ay, aw, ah, 'C');

    if (kind == WC_LIGHTHOUSE || kind == WC_LIGHTHOUSE_LIT) {
        const bool lit = kind == WC_LIGHTHOUSE_LIT;
        // Sky engraving hatch.
        for (int j = 0; j < 26; j++)
            for (int i = 0; i < aw; i++) {
                const bool hatch = lit ? (j % 4 == 0 && (i + j) % 3 == 0) : (((i + j) % 4 == 0) || (j < 12 && (i + j * 2) % 3 == 0));
                if (hatch) v.dot(ax + i, ay + j, ink(lit ? 'M' : 'L'));
            }
        // Beam rays when lit.
        if (lit) {
            for (int r = 0; r < 24; r++) {
                const int spread = r / 4 + 1;
                for (int dy = -spread; dy <= spread; dy++) {
                    if ((r + dy) % 2 == 0) {
                        const char bc = abs(dy) <= 1 ? 'Y' : 'B';
                        if (28 + r < aw && 9 + dy >= 0 && 9 + dy < ah) v.dot(ax + 28 + r, ay + 9 + dy, ink(bc));
                        if (23 - r >= 0 && 9 + dy >= 0 && 9 + dy < ah) v.dot(ax + 23 - r, ay + 9 + dy, ink(bc));
                    }
                }
            }
        }
        // Headland cliff and waves.
        for (int j = 28; j < ah; j++)
            for (int i = 0; i < aw; i++) {
                const bool rock = i >= 12 && i <= 40 && j >= 28 + abs(i - 26) / 4;
                if (rock) v.dot(ax + i, ay + j, ink((i + j) % 3 == 0 ? 'E' : 'N'));
                else if (j >= 32) v.dot(ax + i, ay + j, ink(((j % 3 == 0) && ((i + j) % 5 != 0)) ? 'N' : 'M'));
            }
        // Tower silhouette with classic stripe bands.
        for (int j = 12; j <= 29; j++) {
            const int half = 3 + (j - 12) / 5;
            for (int i = 26 - half; i <= 26 + half; i++) {
                const bool stripe = ((j - 12) / 4) % 2 == 1;
                const bool rim = i == 26 - half || i == 26 + half;
                v.dot(ax + i, ay + j, ink(rim || stripe ? 'N' : 'C'));
            }
        }
        // Lantern room and cupola.
        v.box(ax + 22, ay + 11, 9, 2, 'N');
        v.box(ax + 23, ay + 7, 7, 4, lit ? 'Y' : 'L');
        v.box(ax + 23, ay + 7, 1, 4, 'N');
        v.box(ax + 29, ay + 7, 1, 4, 'N');
        v.box(ax + 22, ay + 6, 9, 1, 'N');
        v.box(ax + 24, ay + 4, 5, 2, 'N');
        v.dot(ax + 26, ay + 3, ink('N'));
        // Tiny moon or cloud streak when dark.
        if (!lit) {
            wcLine(v, ax + 5, ay + 6, ax + 16, ay + 6, 'C');
            wcLine(v, ax + 34, ay + 9, ax + 46, ay + 9, 'C');
        }
    } else if (kind == WC_FOUNDATION) {
        // Dark stippled twilight sky.
        for (int j = 0; j < 22; j++)
            for (int i = 0; i < aw; i++)
                if (j % 2 == 0 || (i + j) % 3 == 0) v.dot(ax + i, ay + j, ink(j < 12 ? 'L' : 'E'));
        // Crescent moon.
        for (int dy = -4; dy <= 4; dy++)
            for (int dx = -4; dx <= 4; dx++)
                if (dx * dx + dy * dy <= 16 && (dx - 2) * (dx - 2) + dy * dy > 11)
                    v.dot(ax + 40 + dx, ay + 9 + dy, ink('C'));
        // Faint dashed outline of the house that is gone.
        for (int i = 11; i <= 40; i += 3) v.dot(ax + i, ay + 18, ink('C'));
        for (int j = 11; j <= 18; j += 2) {
            v.dot(ax + 25 - (j - 11) * 2, ay + j, ink('M'));
            v.dot(ax + 26 + (j - 11) * 2, ay + j, ink('M'));
        }
        // Empty grassy lot and broken stone foundation.
        for (int j = 22; j < ah; j++)
            for (int i = 0; i < aw; i++)
                if ((i * 7 + j * 13) % 9 == 0) v.dot(ax + i, ay + j, ink('M'));
        // Foundation stone blocks (perspective rectangle).
        wcLine(v, ax + 9, ay + 28, ax + 42, ay + 28, 'N');
        wcLine(v, ax + 6, ay + 34, ax + 45, ay + 34, 'N');
        wcLine(v, ax + 9, ay + 28, ax + 6, ay + 34, 'N');
        wcLine(v, ax + 42, ay + 28, ax + 45, ay + 34, 'N');
        for (int i = 11; i < 40; i += 6) v.box(ax + i, ay + 27, 4, 2, 'N');
        for (int i = 9; i < 43; i += 7)
            if (i < 21 || i > 29) v.box(ax + i, ay + 33, 5, 2, 'N');
        // Doorstep slab.
        v.box(ax + 22, ay + 34, 8, 3, 'E');
        v.box(ax + 22, ay + 34, 8, 1, 'N');
        // Nettles sprouting inside the plot.
        for (int k = 0; k < 6; k++) {
            const int nx = ax + 13 + k * 5;
            wcLine(v, nx, ay + 31, nx, ay + 25 - (k % 2) * 2, 'N');
            v.dot(nx - 1, ay + 27, ink('E'));
            v.dot(nx + 1, ay + 26, ink('E'));
        }
    } else if (kind == WC_LANTERN) {
        // Crosshatched night sky.
        for (int j = 0; j < ah; j++)
            for (int i = 0; i < aw; i++)
                if (((i + j) % 2 == 0) && (hypot((float)(i - 27), (float)(j - 21)) > 11.0f))
                    v.dot(ax + i, ay + j, ink('L'));
        // Radiant glow rings.
        for (int j = 8; j < 34; j++)
            for (int i = 13; i < 41; i++) {
                const float d = hypotf((float)(i - 27), (float)(j - 21));
                if (d < 12.0f && ((int)d % 2 == 0 || d < 7.0f))
                    v.dot(ax + i, ay + j, ink(d < 6.0f ? 'Y' : 'B'));
            }
        // Iron post and arm.
        v.box(ax + 12, ay + 6, 3, 34, 'N');
        v.box(ax + 12, ay + 6, 17, 3, 'N');
        wcLine(v, ax + 14, ay + 14, ax + 21, ay + 8, 'N');
        // Hanging lantern.
        v.box(ax + 26, ay + 9, 2, 4, 'N');
        v.box(ax + 22, ay + 13, 10, 2, 'N');
        v.box(ax + 24, ay + 11, 6, 2, 'N');
        v.box(ax + 23, ay + 15, 8, 12, 'N');
        v.box(ax + 24, ay + 16, 6, 10, 'Y');
        v.box(ax + 26, ay + 19, 2, 4, 'B');
        v.box(ax + 26, ay + 20, 2, 2, 'W');
        v.box(ax + 21, ay + 27, 12, 2, 'N');
        v.box(ax + 23, ay + 29, 8, 1, 'N');
    } else if (kind == WC_WAVE) {
        // Slanted squall rain lines, strictly clipped to the engraving box.
        for (int k = -10; k < aw + 10; k += 5)
            wcLine(v, ax + k, ay + 1, ax + k - 10, ay + 24, 'M', ax, ay, ax + aw, ay + ah);
        // Dark storm clouds above.
        for (int j = 0; j < 10; j++)
            for (int i = 0; i < aw; i++)
                if (j < 6 + (int)(2.5f * sinf(i * 0.28f))) v.dot(ax + i, ay + j, ink((i + j) % 2 ? 'N' : 'L'));
        // Dramatic curling woodcut wave.
        for (int j = 14; j < ah; j++)
            for (int i = 0; i < aw; i++) {
                const float crest = 22.0f - 8.0f * sinf(i * 0.085f);
                const float lip = (i >= 24 && i <= 38) ? 14.0f + (i - 30) * (i - 30) * 0.09f : 99.0f;
                if (j >= crest) {
                    const bool curl = j < crest + 2.5f || (j >= lip && j < lip + 2.0f);
                    const bool line = ((j - (int)crest) % 4 == 0) && ((i + j) % 3 != 0);
                    v.dot(ax + i, ay + j, ink(curl ? 'C' : line ? 'N' : 'E'));
                } else if (j >= lip && j < lip + 3.0f) {
                    v.dot(ax + i, ay + j, ink('C'));
                }
            }
        // Foam spray flecks.
        static const int SPRAY[6][2] = {{26, 13}, {30, 11}, {34, 12}, {37, 15}, {23, 15}, {40, 17}};
        for (int k = 0; k < 6; k++) v.dot(ax + SPRAY[k][0], ay + SPRAY[k][1], ink('N'));
    } else {  // WC_BOAT
        // Calm-grey engraving sky with clouds.
        for (int j = 0; j < 12; j++)
            for (int i = 0; i < aw; i++)
                if (j % 4 == 1 && ((i > 6 && i < 20) || (i > 30 && i < 47))) v.dot(ax + i, ay + j, ink('M'));
        // Quay piling on left edge.
        v.box(ax + 3, ay + 18, 5, 22, 'N');
        v.box(ax + 2, ay + 17, 7, 2, 'E');
        wcLine(v, ax + 8, ay + 23, ax + 16, ay + 27, 'N');  // mooring rope
        // Wooden skiff hull.
        for (int j = 0; j < 7; j++) {
            const int x0 = 14 + j, x1 = 44 - j;
            for (int i = x0; i <= x1; i++)
                v.dot(ax + i, ay + 25 + j, ink(j == 0 || j == 6 || j == 3 ? 'N' : i == x0 || i == x1 ? 'N' : 'B'));
        }
        // Single mast and folded sail.
        v.box(ax + 28, ay + 8, 2, 17, 'N');
        wcLine(v, ax + 29, ay + 9, ax + 41, ay + 22, 'N');
        wcLine(v, ax + 29, ay + 22, ax + 41, ay + 22, 'N');
        for (int j = 11; j < 22; j++)
            for (int i = 30; i < 30 + (j - 10); i++)
                if ((i + j) % 2 == 0) v.dot(ax + i, ay + j, ink('M'));
        // Stippled sea water below.
        for (int j = 31; j < ah; j++)
            for (int i = 0; i < aw; i++)
                if ((j % 2 == 0 && (i + j) % 4 != 0) || (j == 31 && i >= 12 && i <= 44))
                    v.dot(ax + i, ay + j, ink(j == 31 ? 'C' : 'N'));
    }
}

struct Game;
static std::string buttons(const Game &g, std::string s);

template <class V, class G, class W> static void morningChronicle(V &v, const G &g, const W &w)
{
    const auto &s = g.s;
    const auto &t = s.t;
    const int gone = (t.gone >= 0 && t.gone < FOLK) ? t.gone : -1;

    // 1. Journal-matched outer panel (436 x 250) filled with warm cream parchment.
    v.panel(22, 10, 436, 250);
    v.box(25, 13, 430, 244, 'C');
    // Subtle aged-paper Bayer edge speckle.
    for (int i = 25; i < 455; i++) {
        if ((i & 3) == 0) v.dot(i, 13, ink('M')), v.dot(i, 256, ink('M'));
    }
    for (int j = 13; j < 257; j++) {
        if ((j & 3) == 0) v.dot(25, j, ink('M')), v.dot(454, j, ink('M'));
    }
    // Hairline inner ink border.
    v.box(28, 16, 424, 1, 'E');
    v.box(28, 253, 424, 1, 'E');
    v.box(28, 16, 1, 238, 'E');
    v.box(451, 16, 1, 238, 'E');

    // 2. Double ink rule header + masthead.
    v.box(36, 20, 408, 2, 'N');
    v.box(36, 23, 408, 1, 'E');

    v.text("EST. 1889", 9, 36, 29, 'E');
    v.box(139, 31, 4, 4, 'N');
    v.box(337, 31, 4, 4, 'N');
    v.text("THE QUAY SHEET", 14, 156, 26, 'N', 2);
    v.text("3/3 < >", 7, 402, 29, 'E');

    v.box(36, 42, 408, 1, 'E');
    v.box(36, 44, 408, 1, 'N');

    // Edition line: Day, Hour, Weather, Price.
    const int hr = std::max(0, std::min(23, (int)g.hour()));
    const int mn = std::max(0, std::min(59, (int)((g.hour() - hr) * 60.0)));
    const char *wx = w.rain > 0.4f ? "HEAVY SQUALL" : w.rain > 0.08f ? "LIGHT RAIN" : w.fog > 0.35f ? "SEA FOG" : w.wind > 0.45f ? "HIGH WIND" : "FAIR SKY";
    char edition[96];
    snprintf(edition, sizeof edition, "DAY %d - %02d:%02d - %s - PRICE: 1 SHELL", s.days + 1, hr, mn, wx);
    const int edLen = (int)strlen(edition);
    v.text(edition, edLen, 240 - edLen * 3, 47, 'L');
    v.box(36, 56, 408, 2, 'N');

    // 3. Dynamic headline + woodcut + dispatch copy.
    std::string headline;
    std::string lead;
    std::string col1;
    std::string col2;
    Woodcut wc = WC_LIGHTHOUSE;

    if (s.won) {
        headline = "THE LIGHTHOUSE IS WORKING AGAIN";
        lead = "The first ship has already called to say that it can see us.";
        col1 = g.plainly("It came on last night, and everybody ran outside to look. Bea made coffee for the whole island, and she says that nobody has to pay for it.");
        wc = WC_LIGHTHOUSE_LIT;
    } else if (gone >= 0) {
        headline = "FOUR PEOPLE LIVE ON THE ISLAND";
        lead = "We counted this morning, and it has always been four.";
        col1 = "There are some old stones where a house could have been, but nobody can remember who would have lived there. It must be from before our time.";
        wc = WC_FOUNDATION;
    } else if (t.blamed >= 0 && t.blamed < FOLK) {
        const std::string who = g.called(t.blamed);
        const std::string nm = upperAscii(who);
        headline = nm + "'S DOOR WAS SCRATCHED";
        lead = "There are deep marks next to the handle on " + who + "'s door.";
        col1 = "Nobody saw who did it. Some people say it was somebody from the island, and there was a loud argument about it by the well this morning.";
        wc = WC_BOAT;
    } else if (t.brave >= 0 && t.brave < FOLK) {
        const std::string who = g.called(t.brave);
        const std::string nm = upperAscii(who);
        headline = nm + " STAYED OUT ALL NIGHT";
        lead = capital(who) + " stood on the square with a lamp until it got light.";
        col1 = "Everybody else stayed in behind locked doors. We looked out at the lamp now and then, and it was easier to sleep when we knew it was there.";
        wc = WC_LANTERN;
    } else if (w.rain > 0.4f) {
        headline = "STAY INDOORS, SAYS THE HARBOUR";
        lead = "It's blowing hard today, and all the boats are up on land.";
        col1 = g.plainly("The waves came all the way over the quay and took two of Mira's nets with them. If you find them, please hang them on her door.");
        wc = WC_WAVE;
    } else {
        headline = "LIGHTHOUSE STILL OUT";
        lead = "The lamp still needs some of its parts, and no ship can come in.";
        col1 = "The storm broke it, and it can't be lit before everything is back in place. Please be home well before midnight, and lock your door.";
        wc = WC_LIGHTHOUSE;
    }

    // Center headline cleanly at scale 2 (safe fallback to scale 1 if ever > 34 chars).
    if ((int)headline.size() * 12 <= 408) {
        v.text(headline, 240 - (int)headline.size() * 6, 61, 'N', 2);
    } else {
        v.text(headline, 240 - (int)headline.size() * 3, 65, 'N', 1);
    }
    v.box(36, 77, 408, 1, 'E');

    // Left column: woodcut emblem + lead + body copy.
    drawWoodcut(v, 36, 82, wc);
    v.wrap(lead, 100, 83, 22, 'N', 1 << 30, 4);
    v.wrap(col1, 36, 134, 32, 'L', 1 << 30, 5);

    // Column gutter divider.
    v.box(239, 81, 1, 116, 'E');

    // Right column: harbour status dispatch + OVERHEARD quote box.
    v.box(246, 82, 198, 10, 'N');
    v.text("HARBOUR DISPATCH", 16, 251, 83, 'C');

    int gotParts = 0;
    for (int i = 0; i < 3; i++) gotParts += (s.parts >> i) & 1;
    int pagesSeen = 0;
    for (int i = 0; i < PAGES; i++) pagesSeen += (s.seen >> i) & 1;
    char status[192];
    if (s.won) {
        snprintf(status, sizeof status, "All the lighthouse parts are back. Pages found from the keeper's book: %d of 5. Ships can come in again.", pagesSeen);
    } else {
        snprintf(status, sizeof status, "Lighthouse parts found: %d of 3. Pages found from the keeper's book: %d of 5. High tide in the evening.", gotParts, pagesSeen);
    }
    v.wrap(status, 246, 97, 32, 'L', 1 << 30, 4);

    // Find hottest safe rumour (never naming a vanished villager, case-insensitive whole-word check).
    std::string overheard;
    if (!s.heard.empty()) {
        overheard = "\"" + clampAscii(echoClean(s.heard, ECHO_MAX_HEARD), 58) + "\"";
        if (gone >= 0 && chronicleHasName(overheard, NAME[gone])) overheard.clear();
    }
    if (overheard.empty()) {
        int bestScore = 0, bestKind = -1, bestAbout = -1, bestGrade = 0;
        for (int a = 0; a < SUBJECTS; a++) {
            if (gone >= 0 && a == gone) continue;
            for (int k = 0; k < KINDS; k++) {
                int maxG = 0, sure = 0;
                for (int i = 0; i < FOLK; i++) {
                    if (gone >= 0 && i == gone) continue;
                    const Belief &b = t.mind[i][k][a];
                    if (!(b.flags & KNOWN) || !b.grade) continue;
                    maxG = std::max(maxG, b.grade);
                    sure += b.grade >= NEED[k];
                }
                const int score = sure * 4 + maxG;
                if (maxG && score > bestScore) {
                    bestScore = score;
                    bestKind = k;
                    bestAbout = a;
                    bestGrade = maxG;
                }
            }
        }
        if (bestKind >= 0) {
            overheard = "\"" + clampAscii(capital(claim(bestKind, bestGrade, bestAbout, "you")), 72) + ".\"";
        } else {
            overheard = gone >= 0 ? "\"I set the table for five today. I don't know why.\"" : "\"Has anybody seen my other boot?\"";
        }
    }

    // OVERHEARD framed quote box.
    v.box(246, 144, 198, 50, 'N');
    v.box(247, 145, 196, 48, 'C');
    v.box(247, 145, 3, 48, 'B');
    v.box(253, 140, 62, 9, 'N');
    v.text("OVERHEARD", 9, 257, 141, 'C');
    v.wrap(overheard, 254, 153, 30, 'N', 1 << 30, 3);

    // 4. Previous edition footnote (when EchoGhost exists) or shipping forecast.
    v.box(36, 199, 408, 1, 'E');
    if (g.echo.valid) {
        v.box(36, 204, 84, 9, 'E');
        v.text("PREV. EDITION", 13, 39, 205, 'C');
        char meta[96];
        const char *fate = g.echo.won ? "TOWER LIT" : "TOWER DARK";
        if (g.echo.gone >= 0 && g.echo.gone < FOLK)
            snprintf(meta, sizeof meta, "DAY %d - %s - FOUR HOUSES", g.echo.days + 1, fate);
        else
            snprintf(meta, sizeof meta, "DAY %d - %s", g.echo.days + 1, fate);
        v.text(meta, (int)strlen(meta), 126, 205, 'L');
        const bool echoHide = gone >= 0 && !g.echo.heard.empty() && chronicleHasName(g.echo.heard, NAME[gone]);
        const std::string foot = (!g.echo.heard.empty() && !echoHide)
                                     ? "Last words kept: \"" + clampAscii(g.echo.heard, 46) + "\""
                                     : g.echo.won ? "Somebody lit the lamp here once before."
                                                  : "Somebody was here before you, and they never said their name.";
        v.wrap(foot, 36, 217, 67, 'E', 1 << 30, 1);
    } else {
        v.box(36, 204, 108, 9, 'E');
        v.text("SHIPPING FORECAST", 17, 39, 205, 'C');
        v.wrap("Be home before midnight, lock the door, and don't sing outside.", 36, 217, 67, 'L', 1 << 30, 1);
    }

    // 5. Footer navigation strip.
    v.box(36, 232, 408, 1, 'E');
    const std::string nav = buttons(g, "Left/Right: Journal pages, O back");
    v.text(nav.c_str(), (int)nav.size(), 36, 239, 'L');
    v.text("QUAY PRESS", 10, 384, 239, 'E');
}

}  // namespace isle
