// Glass Box live engine inspector: a compact semi-transparent pixel-art developer overlay
// cycled with F3 across Off / Brain + Sound / Director (60-sample Tension Sparkline + Event Log).
// Drawn directly onto the final 480x270 BGRA/RGBX buffer so it stays crisp and untinted over
// both 2D and 3D views (and allocates nothing per frame; zero cost when off).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include "art.h"
#include "director.h"
#include "game.h"
#include "story.h"
#include "weather.h"

namespace isle {

enum InspectMode {
    INSPECT_OFF = 0,
    INSPECT_BRAIN = 1,      // Mode 1: Brain + Sound + Beliefs + Relay
    INSPECT_DIRECTOR = 2,   // Mode 2: Director + 60-sample Tension Sparkline + Event Log
    INSPECT_AUTO = -1       // Toggle-on callers (window.cc): alternate Brain/Director on rising edge
};

// Optional telemetry fed from the host (window.cc / main loop / tests).
// Phase 4 brain integration can set hasBrain=true, populate brainIn/brainHid,
// and provide stalkerNote; audio thread feeds live f1/f2/f3 and phoneme.
struct InspectData {
    bool on = false;
    int mode = INSPECT_AUTO;
    float frameMs = 0.0f;
    bool view3d = false;               // Set inspect.view3d = g.view3d after 3D merge
    float f1 = 0.0f, f2 = 0.0f, f3 = 0.0f;
    float voiceLevel = 0.0f, hissLevel = 0.0f;
    const char *speaker = "idle";
    const char *phoneme = "-";
    int tuneNotes = 0;
    bool hasBrain = false;
    float brainIn[8] = {};
    float brainHid[8] = {};
    const char *stalkerNote = "";
};

// Clean 3-state cycle helper: Off (0) -> Brain + Sound (1) -> Director (2) -> Off (0).
static inline int inspectCycleMode(InspectData &d)
{
    int cur = d.mode;
    if (cur < INSPECT_OFF || cur > INSPECT_DIRECTOR) cur = d.on ? INSPECT_BRAIN : INSPECT_OFF;
    cur = (cur + 1) % 3;
    d.mode = cur;
    d.on = (cur != INSPECT_OFF);
    return cur;
}

namespace inspect_ui {

static inline uint32_t blend(uint32_t dst, uint32_t src, int alpha)
{
    const int inv = 255 - alpha;
    const uint32_t r = ((dst >> 16 & 255) * inv + (src >> 16 & 255) * alpha) >> 8;
    const uint32_t g = ((dst >> 8 & 255) * inv + (src >> 8 & 255) * alpha) >> 8;
    const uint32_t b = ((dst & 255) * inv + (src & 255) * alpha) >> 8;
    return r << 16 | g << 8 | b;
}

static inline void rectAlpha(uint32_t *out, int w, int h, int x, int y, int rw, int rh, uint32_t rgb, int alpha)
{
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(w, x + rw), y1 = std::min(h, y + rh);
    for (int py = y0; py < y1; py++) {
        uint32_t *row = out + py * w;
        for (int px = x0; px < x1; px++) row[px] = blend(row[px], rgb, alpha);
    }
}

static inline void rect(uint32_t *out, int w, int h, int x, int y, int rw, int rh, uint32_t rgb)
{
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(w, x + rw), y1 = std::min(h, y + rh);
    for (int py = y0; py < y1; py++) {
        uint32_t *row = out + py * w;
        for (int px = x0; px < x1; px++) row[px] = rgb;
    }
}

static inline void panelAlpha(uint32_t *out, int w, int h, int x, int y, int rw, int rh)
{
    const uint32_t bg = 0x0A1614, rim = 0x2F5A52, hi = 0x4E8A7E;
    rectAlpha(out, w, h, x + 1, y, rw - 2, rh, bg, 204);
    rectAlpha(out, w, h, x, y + 1, 1, rh - 2, bg, 204);
    rectAlpha(out, w, h, x + rw - 1, y + 1, 1, rh - 2, bg, 204);
    rectAlpha(out, w, h, x + 1, y, rw - 2, 1, rim, 230);
    rectAlpha(out, w, h, x + 1, y + rh - 1, rw - 2, 1, rim, 230);
    rectAlpha(out, w, h, x, y + 1, 1, rh - 2, rim, 230);
    rectAlpha(out, w, h, x + rw - 1, y + 1, 1, rh - 2, rim, 230);
    rect(out, w, h, x + 2, y, 8, 1, hi);
    rect(out, w, h, x + rw - 10, y + rh - 1, 8, 1, hi);
}

static inline void glyphText(uint32_t *out, int w, int h, const char *s, int x, int y, uint32_t rgb, int maxChars = 64)
{
    for (int i = 0; i < maxChars && s[i]; i++, x += 6) {
        const unsigned char c = (unsigned char)s[i];
        const char *g = FONT[c >= 32 && c < 127 ? c - 32 : '?' - 32];
        const int tail = (c && strchr("gjpqy,;", (char)c)) ? 1 : 0;
        for (int row = 0; row < 7; row++) {
            const int py = y + row + tail;
            if (py < 0 || py >= h) continue;
            for (int col = 0; col < 5; col++) {
                const int px = x + col;
                if (px >= 0 && px < w && g[row * 6 + col] == '#') out[py * w + px] = rgb;
            }
        }
    }
}

static inline void hbar(uint32_t *out, int w, int h, int x, int y, int bw, int bh, float frac, uint32_t fg, uint32_t bg = 0x162925)
{
    const int fill = std::max(0, std::min(bw, (int)lroundf(frac * bw)));
    rectAlpha(out, w, h, x, y, bw, bh, bg, 220);
    if (fill > 0) rect(out, w, h, x, y, fill, bh, fg);
}

static inline uint32_t cellColor(float v)
{
    // Negative: cool blue/teal. Zero: dark slate. Positive: warm amber/green.
    const float c = std::max(-1.0f, std::min(1.0f, v));
    const float a = fabsf(c);
    if (c >= 0.0f) {
        const uint32_t r = (uint32_t)(24 + a * 231);
        const uint32_t g = (uint32_t)(42 + a * 173);
        const uint32_t b = (uint32_t)(38 + a * 30);
        return r << 16 | g << 8 | b;
    }
    const uint32_t r = (uint32_t)(24 + a * 36);
    const uint32_t g = (uint32_t)(42 + a * 116);
    const uint32_t b = (uint32_t)(48 + a * 185);
    return r << 16 | g << 8 | b;
}

static inline const char *weatherLabel(const Weather &w)
{
    if (w.rain > 0.2f) return "RAIN";
    if (w.fog > 0.2f) return "FOG";
    if (w.wind > 0.35f) return "WIND";
    return "CLEAR";
}

static inline const char *actLabel(int act)
{
    static const char *const ACTS[BEHAVIOURS] = {"WORK", "HOME", "MEET", "GREET", "FOLLOW", "HELP", "HIDE", "WHISPR"};
    return act >= 0 && act < BEHAVIOURS ? ACTS[act] : "?";
}

static inline const char *subjectShort(int about)
{
    if (about >= 0 && about < FOLK) return NAME[about];
    if (about == YOU) return "YOU";
    if (about == IDA) return "IDA";
    return "?";
}

static inline const char *kindShort(int kind, int about)
{
    if (hope(kind, about)) return "LIGHT";
    static const char *const K[KINDS] = {"DROWN", "BLAME", "BRAVE", "HERE"};
    return kind >= 0 && kind < KINDS ? K[kind] : "?";
}

static inline int countParts(int parts)
{
    return (parts & LENS ? 1 : 0) + (parts & GEAR ? 1 : 0) + (parts & OIL ? 1 : 0);
}

static inline int nearestAny(const Game &g, float *outDist)
{
    int best = -1;
    float least = 1e9f;
    for (int i = 0; i < FOLK; i++) {
        if (g.s.t.gone == i) continue;
        const float dist = Game::far(g.s.x, g.s.y, g.folk[i].x, g.folk[i].y);
        if (dist < least) least = dist, best = i;
    }
    if (outDist) *outDist = best >= 0 ? least : 0.0f;
    return best;
}

static inline void computeSenses(const Game &g, int who, float (&in)[8])
{
    if (who < 0 || who >= FOLK) { memset(in, 0, sizeof in); return; }
    const double ang = g.s.day * 6.2831853;
    const float dist = Game::far(g.s.x, g.s.y, g.folk[who].x, g.folk[who].y);
    in[0] = (float)sin(ang);
    in[1] = (float)cos(ang);
    in[2] = g.dark() ? 1.0f : 0.0f;
    in[3] = std::min(1.0f, dist / 240.0f);
    in[4] = g.s.mood[who] / 5.0f;
    in[5] = (g.screen == TALK || g.screen == KEYS) && g.c.who == who ? 1.0f : 0.0f;
    in[6] = g.s.follower == who ? 1.0f : 0.0f;
    in[7] = g.inside(who) ? 1.0f : 0.0f;
}

static inline uint32_t tensionColor(float t)
{
    if (t >= 0.78f) return 0xE23D38;  // red (PEAK)
    if (t >= 0.56f) return 0xFF8B3D;  // orange (DREAD)
    if (t >= 0.34f) return 0xFFC53A;  // yellow (UNEASY)
    return 0x4FD08A;                  // green (CALM)
}

static inline uint32_t phaseColor(const char *phase)
{
    if (!phase) return 0xF4ECD9;
    if (!strcmp(phase, "PEAK")) return 0xE23D38;
    if (!strcmp(phase, "DREAD")) return 0xFF8B3D;
    if (!strcmp(phase, "UNEASY")) return 0xFFC53A;
    if (!strcmp(phase, "CURIOUS")) return 0x62B6F5;
    if (!strcmp(phase, "LIT")) return 0xFFD76A;
    if (!strcmp(phase, "COZY")) return 0x73D2B8;
    return 0x4FD08A;
}

static inline uint32_t eventKindColor(uint8_t kind)
{
    switch (kind) {
        case DE_GATHER:  return 0x4FD08A;
        case DE_AVOID:   return 0xFF8B3D;
        case DE_FLICKER: return 0xFFC53A;
        case DE_ECHO:    return 0x62B6F5;
        case DE_RUFFLE:  return 0xE23D38;
        case DE_SHIFT:   return 0xC49EFF;
        case DE_RUMOR:   return 0xFFD76A;
        case DE_FIND:    return 0x73D2B8;
        case DE_NIGHT:   return 0x85B4E0;
        default:         return 0x8FAE9F;
    }
}

static inline const char *modeShortTag(int m)
{
    switch (m) {
        case MODE_IRONMAN3D: return "3DI";
        case MODE_COZY:      return "COZY";
        case MODE_DAILY:     return "DAY";
        default:             return "STD";
    }
}

static inline int resolveMode(const Game &g, const InspectData &d)
{
    if (!d.on || d.mode == INSPECT_OFF) return INSPECT_OFF;
    if (d.mode == INSPECT_BRAIN || d.mode == INSPECT_DIRECTOR) return d.mode;
    static double lastAutoTime = -1.0;
    static int autoMode = INSPECT_BRAIN;
    if (lastAutoTime < 0.0) {
        autoMode = INSPECT_BRAIN;
    } else if (g.time < lastAutoTime - 0.05 || (g.time - lastAutoTime) > 0.15) {
        autoMode = (autoMode == INSPECT_BRAIN) ? INSPECT_DIRECTOR : INSPECT_BRAIN;
    }
    lastAutoTime = g.time;
    return autoMode;
}

static inline void drawDirectorOverlay(const Game &g, uint32_t *out, const InspectData &d)
{
    const int W = 480, H = 270;
    const uint32_t C_HEAD = 0xFFD76A;
    const uint32_t C_TEXT = 0xF4ECD9;
    const uint32_t C_MUTE = 0x8FAE9F;
    const uint32_t C_DIV  = 0x264A42;
    const uint32_t C_GOOD = 0x4FD08A;
    const uint32_t C_WARN = 0xFFC53A;
    const uint32_t C_BAD  = 0xE23D38;
    const uint32_t C_ORG  = 0xFF8B3D;
    const uint32_t C_BLU  = 0x62B6F5;
    const uint32_t C_MYS  = 0xC49EFF;
    const uint32_t C_SOC  = 0xFF9E44;

    const Director &dir = g.director;
    const Weather w = weather(g);
    const bool talking = g.screen == TALK || g.screen == KEYS;
    const bool cozy = (g.s.mode == MODE_COZY);
    char buf[80];

    // ---- RIGHT PANEL: DIRECTOR METRICS + 60-SAMPLE SPARKLINE (clears top card when !talking) ----
    const int rx = 248, ry = talking ? 20 : 38, rw = 228, rh = 132;
    panelAlpha(out, W, H, rx, ry, rw, rh);

    const int hr = (int)g.hour();
    const int mn = (int)(g.hour() * 6) % 6 * 10;
    snprintf(buf, sizeof buf, "DIRECTOR [F3] %02d:%02d", hr, mn);
    glyphText(out, W, H, buf, rx + 5, ry + 3, C_HEAD, 19);
    glyphText(out, W, H, d.view3d ? "3D" : "2D", rx + rw - 43, ry + 3, d.view3d ? C_GOOD : C_ORG, 2);
    glyphText(out, W, H, "2/2", rx + rw - 23, ry + 3, C_MUTE, 3);
    rect(out, W, H, rx + 4, ry + 12, rw - 8, 1, C_DIV);

    // Phase + frame time + weather
    const char *ph = dir.phase(cozy, g.s.won != 0);
    glyphText(out, W, H, "PH:", rx + 5, ry + 15, C_MUTE, 3);
    glyphText(out, W, H, ph, rx + 26, ry + 15, phaseColor(ph), 7);
    const uint32_t msCol = d.frameMs > 3.0f ? C_BAD : d.frameMs > 2.0f ? C_WARN : C_GOOD;
    snprintf(buf, sizeof buf, "%4.2fms", d.frameMs);
    glyphText(out, W, H, buf, rx + 132, ry + 15, msCol, 6);
    glyphText(out, W, H, weatherLabel(w), rx + rw - 35, ry + 15, C_MUTE, 5);

    // 4 bounded [0, 1] pacing bars
    struct Meter { const char *lbl; float val; uint32_t col; };
    const Meter meters[4] = {
        {"TEN", dir.tension, tensionColor(dir.tension)},
        {"CUR", dir.curiosity, C_BLU},
        {"MYS", dir.mysteryDepth, C_MYS},
        {"SOC", dir.socialHeat, C_SOC},
    };
    for (int i = 0; i < 4; i++) {
        const int my = ry + 26 + i * 10;
        glyphText(out, W, H, meters[i].lbl, rx + 5, my, C_MUTE, 3);
        hbar(out, W, H, rx + 26, my + 1, 150, 5, meters[i].val, meters[i].col);
        snprintf(buf, sizeof buf, "%3.0f%%", meters[i].val * 100.0f);
        glyphText(out, W, H, buf, rx + 182, my, meters[i].col, 4);
    }

    // 60-sample rolling Tension Sparkline (3px per sample * 60 = 180px wide, 30px tall)
    const int sx = rx + 26, sy = ry + 68, sw = 180, sh = 30;
    rectAlpha(out, W, H, sx, sy, sw, sh, 0x060F0D, 235);
    rect(out, W, H, sx, sy + sh / 4, sw, 1, 0x162C27);
    rect(out, W, H, sx, sy + sh / 2, sw, 1, 0x22423B);
    rect(out, W, H, sx, sy + (sh * 3) / 4, sw, 1, 0x162C27);
    rect(out, W, H, sx, sy, sw, 1, C_DIV);
    rect(out, W, H, sx, sy + sh - 1, sw, 1, C_DIV);
    glyphText(out, W, H, "1.0", rx + 5, sy, C_MUTE, 3);
    glyphText(out, W, H, "0.5", rx + 5, sy + 11, C_MUTE, 3);
    glyphText(out, W, H, "0.0", rx + 5, sy + 23, C_MUTE, 3);
    glyphText(out, W, H, "30s", sx + sw + 2, sy + 23, C_MUTE, 3);

    const int nSamp = dir.sparkCount;
    const int offset = Director::SPARK_N - nSamp;  // right-align live samples
    for (int i = 0; i < nSamp; i++) {
        const float tVal = dir.sparkFromOldest(i);
        const float hVal = dir.heatFromOldest(i);
        const int colX = sx + (offset + i) * 3;
        const int barH = std::max(1, std::min(sh - 2, (int)lroundf(tVal * (sh - 2))));
        const int topY = sy + sh - 1 - barH;
        const uint32_t col = tensionColor(tVal);
        // Subtle body fill + crisp top cap for fast readability over 2D/3D backgrounds
        rectAlpha(out, W, H, colX, topY, 2, barH, col, 130);
        rect(out, W, H, colX, topY, 2, 1, col);
        // Secondary socialHeat trace pixel
        const int heatY = sy + sh - 1 - std::max(1, std::min(sh - 2, (int)lroundf(hVal * (sh - 2))));
        rect(out, W, H, colX, heatY, 1, 1, C_SOC);
    }

    // Bottom micro-event pulse badges + counts
    rect(out, W, H, rx + 4, ry + 102, rw - 8, 1, C_DIV);
    struct Badge { const char *lbl; bool hot; uint32_t col; uint32_t count; };
    const Badge badges[5] = {
        {"GATH",  dir.gatheringActive, C_GOOD, dir.gatherCount},
        {"AVOID", dir.avoidingActive,  C_ORG,  dir.avoidCount},
        {"LAMP",  dir.lampFlicker > 0.05f, C_WARN, dir.flickerCount},
        {"ECHO",  dir.stepEcho > 0.05f,    C_BLU,  dir.echoCount},
        {"KIKO",  dir.kikoRuffle > 0.05f,  C_BAD,  dir.ruffleCount},
    };
    for (int i = 0; i < 5; i++) {
        const int bx = rx + 6 + i * 44;
        const int by = ry + 106;
        rectAlpha(out, W, H, bx, by, 40, 10, badges[i].hot ? badges[i].col : 0x162925, badges[i].hot ? 225 : 210);
        rect(out, W, H, bx, by, 40, 1, badges[i].hot ? C_TEXT : C_DIV);
        const uint32_t txtCol = badges[i].hot ? 0x0A1614 : C_MUTE;
        const int lw_ = (int)strlen(badges[i].lbl) * 6;
        glyphText(out, W, H, badges[i].lbl, bx + (40 - lw_) / 2, by + 2, txtCol, 5);
        snprintf(buf, sizeof buf, "%u", (unsigned)std::min(999u, badges[i].count));
        const int cw = (int)strlen(buf) * 6;
        glyphText(out, W, H, buf, bx + (40 - cw) / 2, by + 13, badges[i].count > 0 ? C_TEXT : C_MUTE, 4);
    }

    // ---- LEFT PANEL: EVENT LOG (shifts clear of portrait during TALK) ----
    const int lx = talking ? 72 : 4;
    const int ly = talking ? 20 : 38;
    const int lw = talking ? 170 : 238;
    const int lh = 132;
    panelAlpha(out, W, H, lx, ly, lw, lh);

    glyphText(out, W, H, "EVENT LOG", lx + 5, ly + 3, C_HEAD, 9);
    snprintf(buf, sizeof buf, "EV:%u", (unsigned)std::min(9999u, dir.eventSeq));
    const int evw = (int)strlen(buf) * 6;
    glyphText(out, W, H, buf, lx + lw - 5 - evw, ly + 3, C_TEXT, 8);
    rect(out, W, H, lx + 4, ly + 12, lw - 8, 1, C_DIV);

    const int maxTag = talking ? 19 : 30;
    if (dir.eventCount == 0) {
        glyphText(out, W, H, "no director events yet", lx + 5, ly + 22, C_MUTE, talking ? 24 : 30);
    } else {
        const int shown = std::min(8, dir.eventCount);
        for (int i = 0; i < shown; i++) {
            const DirectorEvent *e = dir.eventAt(i);
            if (!e) continue;
            const int ey = ly + 16 + i * 10;
            const uint32_t ecol = eventKindColor(e->kind);
            rect(out, W, H, lx + 5, ey + 1, 2, 6, ecol);
            const int ehr = (int)e->hour;
            const int emn = (int)(e->hour * 6.0f) % 6 * 10;
            snprintf(buf, sizeof buf, "%02d:%02d", ehr, emn);
            glyphText(out, W, H, buf, lx + 10, ey, i == 0 ? C_TEXT : C_MUTE, 5);
            glyphText(out, W, H, e->tag, lx + 44, ey, i == 0 ? C_TEXT : ecol, maxTag);
        }
    }

    rect(out, W, H, lx + 4, ly + 102, lw - 8, 1, C_DIV);
    if (talking) {
        snprintf(buf, sizeof buf, "AVG:%3.0f%% MAX:%3.0f%%", dir.avgTension() * 100.0f, dir.tensionMax * 100.0f);
        glyphText(out, W, H, buf, lx + 5, ly + 107, C_TEXT, 26);
        snprintf(buf, sizeof buf, "D%d %s SPK:%d/%d", g.s.days + 1, modeShortTag(g.s.mode), dir.sparkCount, Director::SPARK_N);
        glyphText(out, W, H, buf, lx + 5, ly + 119, C_MUTE, 26);
    } else {
        snprintf(buf, sizeof buf, "AVG:%3.0f%% MAX:%3.0f%%  CUR:%3.0f%%",
                 dir.avgTension() * 100.0f, dir.tensionMax * 100.0f, dir.avgCuriosity() * 100.0f);
        glyphText(out, W, H, buf, lx + 5, ly + 107, C_TEXT, 37);
        snprintf(buf, sizeof buf, "D%d %-4s MYS:%3.0f%% SOC:%3.0f%% SPK:%2d/60",
                 g.s.days + 1, modeShortTag(g.s.mode),
                 dir.mysteryMax * 100.0f, dir.socialMax * 100.0f, dir.sparkCount);
        glyphText(out, W, H, buf, lx + 5, ly + 119, C_MUTE, 38);
    }
}

}  // namespace inspect_ui

template <class V>
static void drawInspect(const V &, const Game &g, uint32_t *out, const InspectData &d)
{
    using namespace inspect_ui;
    const int activeMode = resolveMode(g, d);
    if (activeMode == INSPECT_OFF) return;
    if (activeMode == INSPECT_DIRECTOR) {
        drawDirectorOverlay(g, out, d);
        return;
    }

    const int W = 480, H = 270;
    const uint32_t C_HEAD = 0xFFD76A;   // amber gold
    const uint32_t C_TEXT = 0xF4ECD9;   // warm cream
    const uint32_t C_MUTE = 0x8FAE9F;   // seafoam muted
    const uint32_t C_DIV  = 0x264A42;   // subtle divider
    const uint32_t C_GOOD = 0x4FD08A;   // green
    const uint32_t C_WARN = 0xFFC53A;   // yellow
    const uint32_t C_BAD  = 0xE23D38;   // red
    const uint32_t C_ORG  = 0xFF8B3D;   // orange
    const uint32_t C_BLU  = 0x62B6F5;   // blue

    char buf[64];
    const Weather w = weather(g);
    const bool talking = g.screen == TALK || g.screen == KEYS;

    // ---- RIGHT PANEL: FRAME / THROAT / BRAIN (x=306..476, y=21..145) ----
    const int rx = 306, ry = 21, rw = 170, rh = 124;
    panelAlpha(out, W, H, rx, ry, rw, rh);

    const int hr = (int)g.hour();
    const int mn = (int)(g.hour() * 6) % 6 * 10;
    snprintf(buf, sizeof buf, "GLASS BOX [F3] %02d:%02d", hr, mn);
    glyphText(out, W, H, buf, rx + 5, ry + 3, C_HEAD, 20);
    glyphText(out, W, H, d.view3d ? "3D" : "2D", rx + rw - 41, ry + 3, d.view3d ? C_GOOD : C_ORG, 2);
    glyphText(out, W, H, "1/2", rx + rw - 23, ry + 3, C_MUTE, 3);
    rect(out, W, H, rx + 4, ry + 12, rw - 8, 1, C_DIV);

    // 1. FPS / MS
    const uint32_t msCol = d.frameMs > 3.0f ? C_BAD : d.frameMs > 2.0f ? C_WARN : C_GOOD;
    const int fps = d.frameMs > 0.05f ? std::min(999, (int)(1000.0f / d.frameMs + 0.5f)) : 60;
    snprintf(buf, sizeof buf, "%4.2fms %3dfps %-5s", d.frameMs, fps, weatherLabel(w));
    glyphText(out, W, H, buf, rx + 5, ry + 15, msCol, 20);
    glyphText(out, W, H, g.low.on ? "BELOW" : g.dead() ? "NIGHT" : "ISLE", rx + rw - 35, ry + 15, g.dead() ? C_BAD : C_MUTE, 5);
    hbar(out, W, H, rx + 5, ry + 24, rw - 10, 4, d.frameMs / 6.0f, msCol);
    // 3.0ms budget tick in the center of the 0..6ms bar
    rect(out, W, H, rx + 5 + (rw - 10) / 2, ry + 23, 1, 6, C_TEXT);
    rect(out, W, H, rx + 4, ry + 31, rw - 8, 1, C_DIV);

    // 2. THROAT (3-bar formant spectrum)
    const char *spk = (d.speaker && d.speaker[0]) ? d.speaker : "idle";
    const char *ph = (d.phoneme && d.phoneme[0]) ? d.phoneme : "-";
    const int noteCount = d.tuneNotes;
    snprintf(buf, sizeof buf, "THROAT %-6s [%c] N:%d", spk, ph[0], noteCount);
    glyphText(out, W, H, buf, rx + 5, ry + 34, C_HEAD, 26);

    const float fVals[3] = {d.f1, d.f2, d.f3};
    const float fMax[3] = {1000.0f, 3000.0f, 3500.0f};
    const uint32_t fCol[3] = {C_ORG, C_WARN, C_BLU};
    static const char *const FLBL[3] = {"F1", "F2", "F3"};
    for (int i = 0; i < 3; i++) {
        const int fy = ry + 43 + i * 8;
        glyphText(out, W, H, FLBL[i], rx + 5, fy, C_MUTE, 2);
        hbar(out, W, H, rx + 19, fy + 1, 114, 5, fVals[i] / fMax[i], fVals[i] > 1.0f ? fCol[i] : 0x26423D);
        snprintf(buf, sizeof buf, "%4.0f", fVals[i]);
        glyphText(out, W, H, buf, rx + 137, fy, fVals[i] > 1.0f ? C_TEXT : C_MUTE, 4);
    }
    rect(out, W, H, rx + 4, ry + 68, rw - 8, 1, C_DIV);

    // 3. BRAIN (nearest NPC + behaviour + mood + 8-cell sense/hidden strip)
    float nearDist = 0.0f;
    const int npc = talking && g.c.who < FOLK ? g.c.who : nearestAny(g, &nearDist);
    const char *npcName = npc >= 0 ? NAME[npc] : "none";
    const int act = npc >= 0 ? g.folk[npc].act : 0;
    const int mood = npc >= 0 ? g.s.mood[npc] : 0;
    snprintf(buf, sizeof buf, "BRAIN %-5s %-6s", npcName, actLabel(act));
    glyphText(out, W, H, buf, rx + 5, ry + 71, C_HEAD, 20);
    glyphText(out, W, H, d.hasBrain ? "NET" : "RULE", rx + rw - 29, ry + 71, d.hasBrain ? C_GOOD : C_MUTE, 4);

    // Mood bar (-5 to +5 with center tick)
    glyphText(out, W, H, "MD", rx + 5, ry + 80, C_MUTE, 2);
    const int mx = rx + 19, mw = 114, mid = mx + mw / 2;
    rectAlpha(out, W, H, mx, ry + 81, mw, 5, 0x162925, 220);
    if (mood > 0) rect(out, W, H, mid, ry + 81, mood * (mw / 2) / 5, 5, C_GOOD);
    else if (mood < 0) {
        const int bw = (-mood) * (mw / 2) / 5;
        rect(out, W, H, mid - bw, ry + 81, bw, 5, C_BAD);
    }
    rect(out, W, H, mid, ry + 80, 1, 7, C_TEXT);
    snprintf(buf, sizeof buf, "%+d", mood);
    glyphText(out, W, H, buf, rx + 139, ry + 80, mood > 0 ? C_GOOD : mood < 0 ? C_BAD : C_TEXT, 3);

    // 8-cell activation strips: BrainTrace when available, live Sense inputs otherwise
    float sense[8] = {};
    if (!d.hasBrain) computeSenses(g, npc, sense);
    const float *inRow = d.hasBrain ? d.brainIn : sense;
    glyphText(out, W, H, d.hasBrain ? "IN" : "SN", rx + 5, ry + 90, C_MUTE, 2);
    for (int i = 0; i < 8; i++) {
        const int cx = rx + 19 + i * 17;
        rect(out, W, H, cx, ry + 90, 15, 7, 0x264A42);
        rect(out, W, H, cx + 1, ry + 91, 13, 5, cellColor(inRow[i]));
    }
    if (d.hasBrain) {
        glyphText(out, W, H, "HD", rx + 5, ry + 99, C_MUTE, 2);
        for (int i = 0; i < 8; i++) {
            const int cx = rx + 19 + i * 17;
            rect(out, W, H, cx, ry + 99, 15, 7, 0x264A42);
            rect(out, W, H, cx + 1, ry + 100, 13, 5, cellColor(d.brainHid[i]));
        }
    } else {
        glyphText(out, W, H, "DR", rx + 5, ry + 99, C_MUTE, 2);
        snprintf(buf, sizeof buf, "dist:%3.0f  acts:%d", nearDist, BEHAVIOURS);
        glyphText(out, W, H, buf, rx + 19, ry + 99, C_MUTE, 22);
    }
    const char *note = (d.stalkerNote && d.stalkerNote[0]) ? d.stalkerNote : (g.thing.on ? "STALK: HUNTING" : g.dead() ? "STALK: DORMANT" : "STALK: CLEAR");
    glyphText(out, W, H, note, rx + 5, ry + 111, g.thing.on ? C_BAD : C_MUTE, 26);

    // ---- LEFT PANEL: BELIEFS / RELAY (shifts clear of portrait during TALK) ----
    const int lx = talking ? 72 : 4;
    const int ly = talking ? 21 : 44;
    const int lw = 160, lh = 98;
    panelAlpha(out, W, H, lx, ly, lw, lh);

    // 4. BELIEFS (top 3 active rumours from g.s.t, 1/3, 2/3, 3/3 consensus bars)
    glyphText(out, W, H, "BELIEFS (CONSENSUS)", lx + 5, ly + 3, C_HEAD, 20);
    rect(out, W, H, lx + 4, ly + 12, lw - 8, 1, C_DIV);

    struct TopRumour { int kind, about, grade, sure, score; };
    TopRumour top[3] = {};
    int found = 0;
    for (int a = 0; a < SUBJECTS; a++) {
        for (int k = 0; k < KINDS; k++) {
            int maxG = 0, sure = 0;
            for (int i = 0; i < FOLK; i++) {
                const Belief &b = g.s.t.mind[i][k][a];
                if (!b.grade || i == a || i == g.s.t.gone) continue;
                if (b.grade > maxG) maxG = b.grade;
                if (b.grade >= NEED[k]) sure++;
            }
            if (!maxG) continue;
            const int score = sure * 16 + maxG * 4 + (hope(k, a) ? 1 : 0);
            int pos = found;
            while (pos > 0 && score > top[pos - 1].score) pos--;
            if (pos >= 3) continue;
            if (found < 3) found++;
            for (int j = found - 1; j > pos; j--) top[j] = top[j - 1];
            top[pos] = {k, a, maxG, sure, score};
        }
    }

    if (found == 0) {
        glyphText(out, W, H, "no active rumours", lx + 5, ly + 22, C_MUTE, 22);
    } else {
        for (int i = 0; i < found; i++) {
            const TopRumour &r = top[i];
            const int by = ly + 16 + i * 12;
            const int shown = std::min(3, r.sure);
            const uint32_t col = shown >= 3 ? C_BAD : shown == 2 ? C_WARN : C_MUTE;
            snprintf(buf, sizeof buf, "%-5s %-5s", subjectShort(r.about), kindShort(r.kind, r.about));
            glyphText(out, W, H, buf, lx + 5, by, shown >= 3 ? C_TEXT : C_MUTE, 11);
            for (int seg = 0; seg < 3; seg++) {
                rect(out, W, H, lx + 88 + seg * 11, by + 1, 9, 5, seg < shown ? col : 0x1A2E2A);
            }
            snprintf(buf, sizeof buf, "%d/3", shown);
            glyphText(out, W, H, buf, lx + 124, by, col, 3);
        }
    }
    rect(out, W, H, lx + 4, ly + 53, lw - 8, 1, C_DIV);

    // 5. RELAY (MODEL vs WRITTEN, may/heard, memory/day)
    const bool fromModel = g.c.model;
    glyphText(out, W, H, "RELAY:", lx + 5, ly + 56, C_HEAD, 6);
    glyphText(out, W, H, fromModel ? "MODEL" : "WRITTEN", lx + 44, ly + 56, fromModel ? C_GOOD : C_WARN, 7);
    snprintf(buf, sizeof buf, "D%d", g.s.days + 1);
    glyphText(out, W, H, buf, lx + lw - 22, ly + 56, C_TEXT, 3);

    int mayCount = 0;
    if (talking && g.c.who < FOLK) {
        for (int d_ = 1; d_ < DEALS; d_++) mayCount += g.allowed(g.c.who, d_) ? 1 : 0;
    }
    const int memCount = (int)g.s.below.said.size();
    snprintf(buf, sizeof buf, "MAY:%d MEM:%d PTS:%d/3", mayCount, memCount, countParts(g.s.parts));
    glyphText(out, W, H, buf, lx + 5, ly + 66, C_TEXT, 25);

    const char *heardStr = !g.c.heard.empty() ? g.c.heard.c_str() : "none";
    snprintf(buf, sizeof buf, "HEARD: %s", heardStr);
    glyphText(out, W, H, buf, lx + 5, ly + 76, !g.c.heard.empty() ? C_ORG : C_MUTE, 25);

    const char *resStr = !g.c.result.empty() ? g.c.result.c_str() : (!g.s.heard.empty() ? g.s.heard.c_str() : "none");
    snprintf(buf, sizeof buf, "LAST: %s", resStr);
    glyphText(out, W, H, buf, lx + 5, ly + 86, C_MUTE, 25);
}

}  // namespace isle
