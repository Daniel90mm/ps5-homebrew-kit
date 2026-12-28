// What the house under the lighthouse looks like (below.h). Included at the end of view.h.
#pragma once
#include "view.h"

namespace isle {

// The only light is your lamp, so the hour of the day does not count here.
inline bool View::belowTint(const Game &g, float (&t)[3]) const
{
    const Below &b = g.low;
    if (!b.on || g.screen == TITLE) return false;
    const bool scene = b.jolt > 2 && (g.screen != PAUSE && g.screen != BELOW && (b.mode == M_THING || b.mode == M_TRIAL || b.mode == M_TIE || b.mode == M_CHOICE || b.mode == M_END));
    const float out = b.jolt < 0 ? std::max(0.0f, (-2 - b.jolt) / 3) : 1, seen = std::min(1.0f, 1 - b.fade) * (0.25f + 0.75f * out);
    t[0] = scene ? .80f : .085f * seen, t[1] = scene ? .72f : .105f * seen, t[2] = scene ? .66f : .16f * seen;
    return true;
}

inline void View::below(const Game &g)
{
    const Below &b = g.low;
    memset(px, ink('n'), sizeof px);                                       // darker than any room
    if (g.screen == TALK || g.screen == KEYS) {
        if (b.mode == M_THING || b.mode == M_CHOICE) { lowTable(g); lowTalk(g); return; }
        if (b.mode == M_TRIAL || b.mode == M_TIE) { lowDoor(g); lowTalk(g); return; }
        if (b.mode == M_END) { lowEnd(g); return; }
    }
    if (b.jolt >= 0 && b.jolt < 2) {                                       // it has turned round
        gape = 9, smile = -0.6f;
        if (b.jolt < 1) lowFace(236, 112, 0.12f, 1, 1.75f + b.jolt * 0.45f, false, 1.05f, SURPRISED);
        for (int y = 0; y < LOW_H; y++)                                     // your lamp is all the light there is on it
            for (int x = 0; x < LOW_W; x++)
                if (px[y][x] == ink('N')) px[y][x] = ink('n');
                else if (px[y][x] != ink('n')) light[y][x] = 9;
        smile = gape = 0;
        return;
    }
    lowRoom(g);
    if (g.screen == TALK || g.screen == KEYS) { lowTalk(g); return; }
    if (b.jolt < 2) return;
    const int lamp = g.s.below.lamp;                                       // how much oil is left
    panel(4, 4, 13 + LAMP_FULL * 9, 17);
    for (int i = 0; i < LAMP_FULL; i++) {
        const int x = 11 + i * 9;
        if (i < lamp) box(x + 1, 8, 2, 2, 'B'), box(x, 10, 4, 5, 'Y'), box(x + 1, 12, 2, 2, 'C');
        else box(x, 13, 4, 2, 'E');
    }
    if (g.noticeTime > 0 && !g.notice.empty() && b.fade < 0.5f) {
        const int wide = std::min(476, (int)g.notice.size() * 6 + 16);
        panel((LOW_W - wide) / 2, LOW_H - 30, wide, 18), middle(g.notice, LOW_H - 25, 'C');
    }
    if (g.screen == PAUSE) {
        panel(176, 90, 128, 68), text("Paused", 6, 222, 98, 'B');
        list(g.choices(), std::min(g.cursor, 2), 182, 115, 116, 3);
    }
}

// ---- The rooms, seen like the island: the back wall stands up, the floor lies down ----
inline void View::lowRoom(const Game &g)
{
    const Below &b = g.low;
    const Kept &k = g.s.below;
    const int w = FLOOR[b.room].w, h = FLOOR[b.room].h, wall = 46;
    const bool talking = g.screen == TALK || g.screen == KEYS;
    int ox = w < LOW_W - 40 ? (LOW_W - w) / 2 : LOW_W / 2 - (int)b.x, oy = h < 200 ? (LOW_H - h + wall) / 2 : LOW_H / 2 - (int)b.y;
    if (talking) oy = 104 - (int)b.y;
    if (w >= LOW_W - 40) ox = std::min(30, std::max(LOW_W - w - 30, ox));
    camX = -ox, camY = -oy;                                                // so that the grain of the light stays with the floor
    static const char *const FLOORS[ROOMS] = {"lFvv", "ndbb", "nZdb", "ndbb", "lvFv", "nndb", "db00"};
    static const char *const WALLS[ROOMS] = {"lFvF", "nUUp", "lQFi", "nrrZ", "lFvv", "lUUF", "d08X"};
    for (int y = std::max(0, oy - wall); y < std::min(LOW_H, oy + h); y++)
        for (int x = std::max(0, ox); x < std::min(LOW_W, ox + w); x++) {
            const int u = x - ox, v = y - oy;
            char c;
            if (b.room == R_STAIR && v >= 0) {
                const int step = v % 8;                                     // ninety-one steps, or so
                c = step == 7 ? 'n' : step == 0 ? 't' : noise(u + 9, v + 9, 7, 31) > 0.55f ? 'v' : 'F';
                if (u < 5 || u >= w - 5) c = 'l';
            } else if (v >= 0) {                                            // boards, or flags in the pantry
                const int row = v / 9, along = u + (int)(mix(row, b.room) % 60);
                const float grain = noise(u + 7, v * 3 + 7, 13, 32 + b.room);
                c = v % 9 == 8 || along % 58 == 0 ? FLOORS[b.room][0] : FLOORS[b.room][1 + (grain > 0.42f) + (grain > 0.75f)];
                const int rx = abs(u - w / 2), rim_ = b.room == R_HALL || b.room == R_LONG ? 0 : 1;
                if (!rim_ && v > 20 && v < h - 12 && u > 8 && u < w - 8) c = v == 21 || v == h - 13 ? 'q' : (u / 6 + v / 6) % 5 ? 'r' : 'R';
                if (b.room == R_PARLOUR && rx < 66 && v > 26 && v < 80) c = rx > 62 || v < 30 || v > 76 ? 'y' : (rx / 5 + v / 5) % 4 ? 'p' : 'U';
                if (v < 3) c = 'n';
            } else {                                                        // paper on the wall, stains, a rail and a skirting board
                const int up = -v;
                const float stain = noise(u + 3, up + 3, 19, 40 + b.room);
                const bool stripe = u / 7 % 2, dot_ = (u % 14 == 3 || u % 14 == 10) && up % 12 == (u % 28 < 14 ? 4 : 9);
                c = WALLS[b.room][stain * 1.4f - 0.55f > dither(u, up) ? 0 : stripe ? 1 : 2];
                if (dot_ && b.room != R_PANTRY && b.room != R_STAIR) c = WALLS[b.room][3];
                if (b.room == R_PANTRY || b.room == R_STAIR) c = up % 11 == 0 || (u + up / 11 * 9) % 21 == 0 ? 'l' : WALLS[b.room][1 + (stain > 0.4f)];
                if (up < 6) c = up == 5 ? '0' : 'd';
                if (up > wall - 3) c = 'd';
                if (b.room == R_LONG && up < 40 && noise(u, up + 80, 9, 44) * 1.6f - 0.8f > dither(u, up)) c = 'l';
            }
            px[y][x] = ink(c);
        }
    // Light first; what is drawn afterwards is lit by it too.
    const float hush = b.ear == 0 ? 1.0f : b.ear == 1 ? 0.75f : 0.55f;
    const int sx = ox + (int)b.x, sy = oy + (int)b.y;
    const float flame = 1 + 0.02f * sinf(g.time * 7.3f) + 0.02f * sinf(g.time * 11.9f);
    const float left = b.jolt < 0 ? std::max(0.0f, (-2 - b.jolt) / 3) : 1;  // the lamp sinks for three seconds, then two without it
    if (b.fade < 0.6f && left > 0.05f) glow(sx, sy - 6, (int)(left * (52 + k.lamp * 13) * hush * flame), (0.70f + 0.05f * k.lamp) * std::min(1.0f, 1.6f - b.fade * 1.6f));
    if (b.room == R_STAIR && k.stage < L_VOICES) {                          // far up the light goes round, slowly
        const float turn = std::max(0.0f, sinf(g.time * 0.5f));
        glow(ox + 38, oy - 10, 90, 0.30f + 0.45f * turn * turn);
    }
    if (b.room == R_KITCHEN && k.stage <= L_TABLE) glow(ox + 112, oy + 44, 74, 0.8f * flame);
    if (b.room == R_NURSERY) glow(ox + 74, oy + 10, 96, 0.75f);

    const std::vector<Fixture> all = b.fixtures(k);
    const int reach = g.screen == BELOW ? b.near_(k) : -1;
    if (b.room == R_LONG) {                                                 // your own back, always at the edge of the light
        const int at = ox + (int)b.shade;
        const bool there = b.shade >= 900;
        if (left > 0.05f) glow(at, sy - 4, 17, 0.16f);
        lowFigure(at, oy + 30, there ? 0 : 3, b.moving && !there, b.stride, 1);
    }
    bool drawn = false;
    for (int pass = 0; pass < 2; pass++)                                    // what stands behind you, you, what stands in front
        for (size_t i = 0; i < all.size(); i++) {
            const Fixture &f = all[i];
            const bool front = f.y + f.h > b.y;
            if (pass == 1 && !drawn) person(FOLK, sx, sy, b.face, b.moving, b.stride), box(sx + (b.face == 2 ? -8 : 6), sy - 8, 3, 4, left > 0.05f ? 'Y' : 'd'), box(sx + (b.face == 2 ? -8 : 6), sy - 9, 3, 1, 'd'), drawn = true;
            if (front == (pass == 1)) lowFixture(g, f, ox + f.x, oy + f.y);
        }
    if (reach >= 0) {
        const Fixture &f = all[reach];
        const int bob = (int)(g.time * 2) % 2, tx = ox + f.x, ty = oy + f.y - (f.y ? 26 : 50) - (f.kind == K_EXIT ? -8 : 0);
        box(tx - 2, ty - 2 + bob, 5, 2, 'B'), box(tx - 1, ty + bob, 3, 1, 'B'), box(tx, ty + 1 + bob, 1, 1, 'B');
    }
}

// Somebody with your coat. hollow 1: no face to speak of.
inline void View::lowFigure(int x, int y, int face, bool moving, float walk, int hollow)
{
    person(FOLK, x, y, face, moving, walk);
    if (hollow && face == 0) box(x - 3, y - 11, 2, 2, 'N'), box(x + 1, y - 11, 2, 2, 'N'), box(x - 1, y - 8, 3, 2, 'N');
}

inline void View::lowFixture(const Game &g, const Fixture &f, int x, int y)
{
    const Kept &k = g.s.below;
    const bool lateOn = k.stage >= L_VOICES;
    if (x < -120 || x > LOW_W + 120 || y < -80 || y > LOW_H + 80) return;
    const auto door = [&](char leaf, char edge, bool handle) {
        box(x - 13, y - 37, 26, 38, 'd'), box(x - 11, y - 35, 22, 36, leaf);
        box(x - 11, y - 35, 22, 1, edge), box(x - 11, y - 35, 1, 36, edge);
        for (int j : {-31, -15}) box(x - 7, y + j, 14, 12, 'd'), box(x - 6, y + j + 1, 13, 11, leaf);
        if (handle) box(x + 6, y - 17, 3, 2, 'y');
    };
    switch (f.kind) {
    case K_DOOR: door('b', '0', true); break;
    case K_FALSEDOOR: door('Z', 'b', false); break;
    case K_EXIT:
        if (!f.x) for (int j = -30; j < 26; j++) box(x - 12, y + j, 14, 1, 'n');
        else box(x - 14, y - 8, 28, 5, 'q'), box(x - 12, y - 7, 24, 3, 'Z');
        break;
    case K_TOP:
        if (!lateOn) box(x - 13, y - 38, 26, 39, 'i'), box(x - 11, y - 36, 22, 37, 'f'), box(x - 11, y - 12, 22, 13, '6');
        else door('v', 'F', false);
        break;
    case K_TALLY: for (int i = 0; i < 9; i++) for (int j = 0; j < 4; j++) box(x - 3 + j * 2, y - 40 + i * 9, 1, 6, 's'); break;
    case K_GIRLDOOR: {
        door('8', '9', false);
        dot(x + 7, y - 16, ink('n')), dot(x + 7, y - 17, ink('n'));
        if (k.stage != L_ROOM || !k.lost) {                                 // the light under it, and two small feet
            box(x - 10, y, 20, 1, 'Y'), glow(x, y + 3, 24, 0.75f);
            if (k.stage < L_LONG && fmodf(g.time, 9) > 3) box(x - 4, y, 3, 1, 'd'), box(x + 2, y, 3, 1, 'd');
        }
        break;
    }
    case K_COATS: {
        static const char COAT[7] = {'i', 'F', 'r', 'v', 'd', 'y', 'g'};
        box(x - 36, y - 33, 74, 2, 'd');
        for (int i = 0; i < (k.stage < L_LONG ? 6 : 7); i++) {
            const int cx = x - 32 + i * 11, tall_ = i == 5 ? 12 : 22;
            box(cx, y - 32, 1, 3, 'y'), box(cx - 3, y - 29, 7, 3, COAT[i]), box(cx - 4, y - 26, 9, tall_ - 3, COAT[i]), box(cx + 3, y - 26, 2, tall_ - 3, darker(COAT[i])), box(cx, y - 27, 1, tall_ - 4, 'n');
        }
        break;
    }
    case K_TABLE: {
        const int left = x - 42, deep = f.h;
        box(left, y + deep - 6, 84, 10, 'd'), box(left + 3, y + deep + 4, 4, 6, 'n'), box(left + 77, y + deep + 4, 4, 6, 'n');
        for (int j = 0; j < deep; j++) for (int i = 0; i < 84; i++) dot(left + i, y - 6 + j, ink(noise(i + 5, j * 4 + 5, 11, 51) > 0.5f ? 'w' : 'V'));
        box(left, y + deep - 7, 84, 1, 'X');
        const int seats[4][2] = {{-26, 5}, {4, 5}, {-26, 20}, {26, 13}};
        for (int i = 0; i < 4; i++) {                                       // plates; the fourth is yours
            const int px_ = x + seats[i][0], py = y - 6 + seats[i][1];
            box(px_ - 5, py - 2, 11, 5, 'c'), box(px_ - 4, py - 3, 9, 7, 'c'), box(px_ - 3, py - 1, 7, 3, !lateOn || i == 3 ? 'q' : 's');
        }
        box(x + 10, y - 2, 5, 7, k.stage <= L_TABLE ? 'Y' : 'v'), box(x + 9, y + 5, 7, 2, 'd');
        const int out = lateOn ? 14 : 6;                                    // the fourth chair
        box(x + 42 + out, y - 6, 3, 22, 'b'), box(x + 34 + out, y + 6, 10, 3, 'b'), box(x + 34 + out, y + 9, 2, 9, 'd'), box(x + 42 + out, y + 16, 2, 4, 'd');
        for (int s : {-26, 4}) box(x + s - 6, y - 20, 13, 14, 'b'), box(x + s - 4, y - 18, 9, 10, 'd'), box(x + s - 1, y - 18, 2, 10, 'b');
        if (k.stage == L_TABLE) tall(x - 11, y - 3, g.time, true);
        break;
    }
    case K_STOVE:
        box(x - 18, y - 26, 36, 36, 'l'), box(x - 18, y - 26, 36, 2, 'v'), box(x - 12, y - 14, 24, 14, 'n'), box(x - 10, y - 12, 20, 2, 'F'), box(x + 6, y - 46, 7, 20, 'l');
        break;
    case K_MARKS:
        box(x - 2, y - 45, 4, 46, 'b');
        for (int i = 0; i < 9; i++) box(x - 6, y - 10 - i * 4, 5 + i % 2 * 2, 1, 'c');
        break;
    case K_CUPBOARD:
        box(x - 11, y - 40, 22, 41, 'd'), box(x - 9, y - 38, 18, 37, 'r'), box(x, y - 38, 1, 37, 'n');
        if (k.voices & 1) box(x - 9, y - 38, 6, 37, 'N');
        break;
    case K_PAINTINGS: {
        const int n = (k.voices & 1) + (k.voices >> 1 & 1) + (k.voices >> 2 & 1);
        for (int i = 0; i < (n > 1 ? 6 : 5); i++) {
            const int cx = x - 60 + i * 22 + (i == 5 ? 6 : 0), cy = y - 38;
            const Look &l = LOOKS[i];
            box(cx - 8, cy, 17, 21, 'y'), box(cx - 6, cy + 2, 13, 17, 'n');
            box(cx - 3, cy + 5, 7, 8, i == 5 ? 'w' : l.skin), box(cx - 4, cy + 3, 9, 3, i == 5 ? 'o' : l.hair), box(cx - 5, cy + 13, 11, 6, l.shirt);
            if (i < 5 && !n) box(cx - 2, cy + 8, 2, 1, l.skin == 'k' ? 'j' : 'b'), box(cx + 2, cy + 8, 2, 1, l.skin == 'k' ? 'j' : 'b');
            else if (i < 5) box(cx - 2, cy + 7, 2, 2, 'c'), box(cx + 2, cy + 7, 2, 2, 'c'), dot(cx - 1, cy + 8, ink('n')), dot(cx + 3, cy + 8, ink('n'));
        }
        break;
    }
    case K_CLOCK:
        box(x - 8, y - 42, 16, 50, 'd'), box(x - 6, y - 40, 12, 12, 'c'), box(x - 1, y - 38, 1, 5, 'n'), box(x - 1, y - 34, 4, 1, 'n'), box(x - 5, y - 24, 10, 26, 'n');
        box(x - 1 + (int)lroundf(sinf(g.low.walked / 22 * 6.28f) * 3), y - 12, 3, 4, 'y');
        break;
    case K_ARMCHAIR:
        box(x - 12, y - 18, 24, 16, 'g'), box(x - 12, y - 18, 24, 2, 'P'), box(x - 14, y - 8, 5, 20, 'D'), box(x + 9, y - 8, 5, 20, 'D'), box(x - 9, y - 2, 18, 12, 'g'), box(x - 9, y + 10, 18, 3, '3');
        break;
    case K_JARS:
        for (int j = 0; j < 3; j++) {
            box(x - 30, y - 6 - j * 13, 60, 2, 'b');
            for (int i = 0; i < 8; i++) {
                const int jx = x - 28 + i * 7;
                box(jx, y - 13 - j * 13, 5, 7, (i + j) % 3 ? 'F' : '3'), box(jx, y - 14 - j * 13, 5, 1, '0'), dot(jx + 1, y - 12 - j * 13, ink('s'));
                if (sinf(g.time * 1.7f + i * 2 + j * 5) > 0.93f) dot(jx + 2, y - 9 - j * 13, ink('c'));
            }
        }
        box(x - 31, y - 44, 2, 46, 'd'), box(x + 29, y - 44, 2, 46, 'd');
        break;
    case K_HATCH:
        box(x - 14, y - 9, 28, 20, 'n'), box(x - 12, y - 7, 24, 16, 'd'), box(x - 12, y - 1, 24, 1, 'n'), box(x + 5, y - 3, 8, 3, 't');
        if (lateOn && !(k.voices & 2)) box(x - 12, y - 7 - (int)(g.time * 3) % 2, 24, 1, 'N');   // it lifts a little, and lies down again
        break;
    case K_BED: box(x - 20, y - 14, 40, 44, 'b'), box(x - 18, y - 10, 36, 38, 'c'), box(x - 18, y + 4, 36, 24, 'I'), box(x - 12, y - 7, 24, 8, 'X'), box(x - 20, y + 28, 40, 4, 'n'); break;
    case K_DRAWINGS:
        for (int i = 0; i < 3; i++) box(x - 24 + i * 19, y - 38 + i % 2 * 5, 16, 18, 'X');
        for (int i = 0; i < 6; i++) box(x - 23 + i % 3 * 5, y - 33 + i / 3 * 8, 3, 3, i == 5 ? 'r' : 'i'), dot(x - 22 + i % 3 * 5, y - 34 + i / 3 * 8, ink('r'));
        box(x + 2, y - 31, 1, 12, 'n'), box(x + 1, y - 32, 3, 3, 'n');
        for (int i = 0; i < 5; i++) box(x + 16 + i * 2, y - 34 + i * 3, 3, 1, 'n');
        box(x + 20, y - 32, 2, 4, 'o');
        break;
    case K_GIRL: lowGirl(x, y + 5, true, k.named); break;
    case K_COPY: {
        const int shift = sinf(g.time * 0.9f) > 0 ? 1 : 0;
        lowFigure(x + shift, y + 7, 1, false, 0, 1);
        break;
    }
    }
}

// Small, in a yellow coat that has lost its colour until she has her name back.
inline void View::lowGirl(int x, int y, bool still, bool named)
{
    static const char *const GIRL[15] = {
        "...hhhh..", "..hhhhhh.", ".hhhhhhhh", ".hhkkkkhh", ".hknkknkh", ".hkkkkkkh", ".hhkkkkh.", "..hxxxxh.",
        "..xxdxxx.", ".xxxxdxxx", ".kxxdxxxk", ".xxxxdxxx", "..zz.zz..", "..zz.zz..", "..nn.nn.."};
    static const Look IDA = {'q', 'y', 'c', 'k', BUN, 0}, LOST = {'F', 'V', 'v', 'w', BUN, 0};
    blit(GIRL, 15, x - 4, y - 14 - (still ? 0 : x & 1), 1, false, named ? &IDA : &LOST);
}

// ---- Its face, lit from below by the lamp on the table. like 0: itself; 1: nearly you. ----
// It has learned which mouth goes with which feeling, and nobody has told it about the eyes.
inline void View::lowFace(int cx, int cy, float like, float t, float size, bool speaking, float show, int feel)
{
    static const float CURVE[FEELS] = {1, 1.7f, 0.05f, -0.9f, 0.3f, 0.5f}, GAPE[FEELS] = {0, 0, 0, 0, 1.5f, 4};
    smile += (CURVE[feel] - smile) * 0.04f, gape += (GAPE[feel] - gape) * 0.04f;   // slowly, while you watch
    const float sway = sinf(t * 0.5f) * 2.5f, wide = (43 - 7 * like) * size, high = (72 - 26 * like) * size;
    const float blink = fmodf(t, 7.1f) < 0.22f ? 1 : 0, talk = speaking ? 0.5f + 0.5f * sinf(t * 13) : 0;
    for (int y = (int)(cy - high) - 14; y < cy + high; y++)
        for (int x = (int)(cx - wide) - 12; x < cx + wide + 14; x++) {
            if (y < 0 || y >= LOW_H || x < 0 || x >= LOW_W) continue;
            const float v = (y - cy) / size, u = (x - cx - sway * (1 - v / 90)) / size - (1 - like) * v * 0.05f;
            const float W_ = wide / size - std::max(0.0f, v) * (0.20f - 0.08f * like), H_ = high / size;
            const float r = u * u / (W_ * W_) + v * v / (H_ * H_);
            const float hoodR = u * u / ((W_ + 7) * (W_ + 7)) + (v + 5) * (v + 5) / ((H_ + 6) * (H_ + 6));
            if (like > 0.45f && hoodR < 1 && (r > 0.93f || v < -H_ * 0.62f)) {  // your hood
                const float lit = 0.18f + v / 90 + (dither(x, y) - 0.5f) * 0.3f - (1.0f - like) * 0.5f;
                dot(x, y, ink(lit * show > 0.38f ? 'o' : lit * show > 0.16f ? 'q' : lit * show > 0.02f ? 'Z' : lit * show > -0.12f ? 'd' : 'l'));
                continue;
            }
            if (r > 1) continue;
            float lit = 0.50f + v / (H_ * 2.1f) - r * 0.42f + (noise(x + 60, y + 60, 9, 61) - 0.5f) * 0.16f * (1 - like * 0.6f);
            lit -= (0.22f - 0.12f * like) * std::max(0.0f, 1 - fabsf(fabsf(u) - W_ * 0.62f + v * 0.1f) / 8);
            const float eyeY = -H_ * (0.20f - 0.05f * like), eyeX = 15 - like * 1.5f, eyeH = 11 - 5.5f * like;
            for (int s : {-1, 1}) {
                const float ex = (u - s * eyeX) / (8.5f - like), ey = (v - eyeY - s * 2.5f * (1 - like)) / eyeH, e = ex * ex + ey * ey;
                lit -= std::max(0.0f, 1.7f - e) * 0.75f;
                if (!blink && (u - s * eyeX - 0.6f) * (u - s * eyeX - 0.6f) + (v - eyeY - s * 2.5f * (1 - like) - 1) * (v - eyeY - s * 2.5f * (1 - like) - 1) < 1.5f) lit = 1.6f;
            }
            lit += 0.12f * std::max(0.0f, 1 - fabsf(u) / 4) * (v > eyeY && v < eyeY + 20 ? 1 : 0);    // the ridge of the nose
            // A closed smile that goes on a little further than a mouth does; it hardly moves when it speaks.
            const float reach = (23 - 9 * like) * (gape > 5 ? 0.62f : 1), howl = gape > 5 ? 1 : 0, mouth = H_ * (0.42f - 0.12f * howl) - u * u / (reach * 1.9f) * (1 - 0.7f * like) * smile, gap = fabsf(v - mouth) / (howl > 0 && v > mouth ? 3 : 1);
            if (fabsf(u) < reach && gap < 1.3f + gape * (1 - u * u / (reach * reach)) + talk * (1 + 2 * like)) lit -= 1.1f;
            else if (fabsf(u) < reach + 3 && gap < 4) lit -= 0.12f;
            lit = lit * show + (dither(x, y) - 0.5f) * 0.20f;
            if (lit < 0.05f && show < 0.9f && r > 0.8f) continue;
            dot(x, y, ink(lit > 1.2f ? 'W' : lit > 0.74f ? 'X' : lit > 0.56f ? 'w' : lit > 0.40f ? 'V' : lit > 0.24f ? 'v' : lit > 0.10f ? 'l' : 'N'));
        }
}

// Across the table from it. On three plates lies what it has of you, in its own reading of the sound.
inline void View::lowTable(const Game &g)
{
    const Below &b = g.low;
    const Kept &k = g.s.below;
    const bool stairs = b.mode == M_CHOICE;
    if (g.screen == KEYS && !g.keyboard) return;                            // the letters are there
    const float progress = stairs ? 1 : b.q < 0 ? 0.08f * (b.turns + b.asks * 0.5f) : 0.35f + 0.16f * std::min(b.q, 4);
    const float flame = 1 + 0.03f * sinf(g.time * 7.3f) + 0.02f * sinf(g.time * 12.1f);
    for (int y = 0; y < 150; y++)                                           // what the lamp reaches of the wall behind it
        for (int x = 60; x < 420; x++) {
            const float d = ((x - 240) * (x - 240) / 26000.0f + (y - 118) * (y - 118) / 7000.0f);
            const float q = (1 - d) * 0.55f * flame + (dither(x, y) - 0.5f) * 0.35f - (x / 9 % 2 ? 0.07f : 0);
            if (q > 0.12f) px[y][x] = ink(q > 0.44f ? 'Z' : q > 0.30f ? 'd' : 'n');
        }
    const float show = std::min(1.0f, 0.62f + progress * 0.45f) * flame;
    const int cy = 66 - (int)(progress * 6);
    for (int y = cy + 34; y < 128; y++) {                                   // shoulders, in your coat when it gets there
        const int half = 26 + (y - cy - 34) * 2 / 3;
        for (int x = 240 - half; x < 240 + half; x++) dot(x, y, ink(progress > 0.55f && dither(x, y) < progress - 0.45f ? (x < 240 ? 'D' : '3') : 'N'));
    }
    lowFace(240, cy, std::min(1.0f, progress), g.time, 0.86f, g.c.shown < g.c.line.size() && !g.c.waiting, show, g.c.feel);
    if (stairs) return;
    for (int y = 112; y < 150; y++)                                         // the table top
        for (int x = 96 - (y - 112) * 2; x < 384 + (y - 112) * 2; x++) {
            const float d = (x - 240) * (x - 240) / 30000.0f + (y - 126) * (y - 126) / 2600.0f;
            const float q = 0.95f * flame - d + (dither(x, y) - 0.5f) * 0.25f + (noise(x + 5, y * 4, 17, 62) - 0.5f) * 0.2f;
            dot(x, y, ink(y == 112 ? '0' : q > 0.8f ? '0' : q > 0.5f ? 'b' : q > 0.25f ? 'd' : 'n'));
        }
    box(236, 104, 8, 11, 'Y'), box(238, 101, 4, 4, 'W'), box(233, 115, 14, 3, 'd'), box(235, 98, 10, 2, 'd');
    static const char *const LABEL[QUESTIONS] = {"a name", "a fear", "a reason"};
    for (int i = 0; i < QUESTIONS; i++) {
        const int x = 92 + i * 148, y = i == 1 ? 126 : 122;
        for (int j = -7; j <= 7; j++) for (int u = -52; u <= 52; u++) {
            const float r = u * u / 2704.0f + j * j / 49.0f;
            if (r <= 1) dot(x + u, y + j, ink(r > 0.82f ? 'V' : 'w'));
        }
        std::string has = k.believed[i].empty() ? LABEL[i] : k.believed[i].substr(0, 16);
        if (k.believed[i].size() > 16 && has.rfind(' ') > 5 && has.rfind(' ') != std::string::npos) has.resize(has.rfind(' '));
        text(has, x - (int)has.size() * 3, y - 3, k.believed[i].empty() ? 'V' : 'r');
    }
}

// Two of you, one door.
inline void View::lowDoor(const Game &g)
{
    if (g.screen == KEYS && !g.keyboard) return;
    const Below &b = g.low;
    const float flame = 1 + 0.03f * sinf(g.time * 7.3f) + 0.02f * sinf(g.time * 12.1f);
    for (int y = 0; y < 150; y++)
        for (int x = 0; x < LOW_W; x++) {
            const float low = (x - 240) * (x - 240) / 9000.0f + (y - 138) * (y - 138) / 900.0f, own = (x - 128) * (x - 128) / 11000.0f + (y - 100) * (y - 100) / 7000.0f;
            const float q = std::max(1 - low, (1 - own) * 0.7f * flame) + (dither(x, y) - 0.5f) * 0.3f - (x / 12 % 2 && y < 126 ? 0.10f : 0);
            if (q > 0.1f) px[y][x] = ink(y >= 126 ? (q > 0.7f ? 'b' : q > 0.35f ? 'd' : 'n') : q > 0.6f ? 'p' : q > 0.3f ? 'U' : 'n');
        }
    box(204, 14, 72, 114, 'd'), box(208, 18, 64, 110, '8');
    for (int j : {26, 76}) box(218, j, 44, 40, 'd'), box(220, j + 2, 42, 38, '0');
    box(262, 74, 3, 3, 'n'), box(208, 126, 64, 2, 'Y');
    for (int s : {0, 1}) if (fmodf(g.time, 11) > 2) box(230 + s * 12, 126, 7, 2, 'd');
    const auto big = [&](int x, bool right, bool it) {
        const Look &l = LOOKS[FOLK];
        const int s = 5, y = 146 - 19 * s + (int)lroundf(sinf(g.time * 1.1f + (it ? 0.35f : 0)) * 1.2f);   // it breathes a moment after you
        static const Look DIM = {'l', '3', 'l', 'v', HOOD, 3};
        blit(SIDE_VIEW, 17, x, y, s, right, it ? &DIM : &l);
        blit(l.hat, l.rows, x, y - 2 * s, s, right, it ? &DIM : &l, it ? 'Z' : 0);
        if (it) box(x + 3 * s + 2, y + 4 * s + 2, 2, 2, 'W');
    };
    big(98, true, false), big(322, false, true);
    box(164, 100, 8, 11, 'Y'), box(166, 97, 4, 3, 'W'), box(163, 111, 10, 2, 'd');
    if (b.mode == M_TRIAL)                                                  // what she has asked so far
        for (int i = 0; i < QUESTIONS; i++) box(231 + i * 7, 5, 4, 4, i < b.q + (b.step == 2) ? 'B' : 'E');
}

inline void View::lowEnd(const Game &g)
{
    const Below &b = g.low;
    const Kept &k = g.s.below;
    const bool two = k.end != END_LEFT;
    if (b.page == 0 && k.end == END_PAPER) {                                // it tries to read
        for (int y = 0; y < 200; y++)
            for (int x = 90; x < 390; x++) {
                const float q = (1 - ((x - 240) * (x - 240) / 18000.0f + (y - 150) * (y - 150) / 9000.0f)) * 0.6f + (dither(x, y) - 0.5f) * 0.3f;
                if (q > 0.12f) px[y][x] = ink(q > 0.42f ? 'Z' : q > 0.28f ? 'd' : 'n');
            }
        lowFace(240, 98, 0.15f, g.time, 1.0f, false, 1, SAD);
        for (int y = 0; y < 26; y++) for (int x = -46 - y / 2; x < 46 + y / 2; x++) dot(240 + x, 168 + y, ink(y % 7 == 5 && abs(x) < 34 && mix(x / 5, y) % 5 ? 'F' : 'X'));
    } else if (b.page == b.endPages() - 1) {
        tall(240, 104, g.time);
        for (int y = 108; y < 112; y++) box(150 + (y - 108) * 3, y, 180 - (y - 108) * 6, 1, 'E');
        text("BELOW THE LIGHT", 15, 105, 134, 'C', 3);
        middle(k.end == END_PAPER ? "The stair goes on down." : "There are more islands than there are lights.", 166, 'M');
    } else {                                                                // the stair, from the side, and who is on it
        for (int i = 0; i < 30; i++) {
            const int x = 40 + i * 14, y = 196 - i * 5;
            for (int j = y; j < 206; j++) for (int u = x; u < x + 14; u++) {      // stone, darker the further down
                const float lit = i / 26.0f - (j - y) / 110.0f + (dither(u, j) - 0.5f) * 0.3f - (((j - y) % 12 == 11 || (u + (j - y) / 12 * 9) % 26 == 0) ? 0.12f : 0);
                dot(u, j, ink(lit > 0.86f ? 'V' : lit > 0.62f ? 'v' : lit > 0.36f ? 'F' : lit > 0.12f ? 'l' : 'n'));
            }
            box(x, y, 14, 1, i > 18 ? '9' : i > 9 ? 't' : 'F');
        }
        for (int y = 0; y < 90; y++) for (int x = 330; x < LOW_W; x++) {    // morning, at the top
            const float q = 1 - ((x - 462) * (x - 462) / 15000.0f + (y - 24) * (y - 24) / 5200.0f) + (dither(x, y) - 0.5f) * 0.35f;
            if (q > 0.25f && y < 196 - (x - 40) / 14 * 5) px[y][x] = ink(q > 0.85f ? '9' : q > 0.6f ? 'I' : q > 0.4f ? 'i' : 'Q');
        }
        const int at = std::min(27, (b.page == 3 ? 21 : b.page * 7 + 4) + (int)std::min(3.0f, g.c.shown / 80));
        const auto foot = [](int i) { return Spot{47 + i * 14, 196 - i * 5}; };
        const Spot you = foot(at);
        lowFigure(you.x, you.y, 3, true, g.time * 4, 0), box(you.x + 6, you.y - 8, 3, 4, 'Y');
        if (two) lowGirl(foot(at - 1).x + 2, foot(at - 1).y, false, k.named);
        const Spot last = foot(std::max(0, at - 7));
        if (at > 7) dot(last.x - 1, last.y - 30, ink('s')), dot(last.x + 3, last.y - 31, ink('s'));    // a third pair of feet
    }
    panel(20, 206, 440, 58);
    const int lines = wrap(g.c.line, 40, 215, 67, 'C', (int)std::min(g.c.shown, 1e6f), 3);
    (void)lines;
    middle("X", 251, 'B');
}

// ---- The talk box down here, in the frame of the one above ----
inline void View::lowPaper(const Game &g)                                   // you write, and it cannot read
{
    const Below &b = g.low;
    const int down = g.keyboard ? 70 : 0;
    for (int y = 6; y < 106; y++)
        for (int x = 66 + (int)(noise(7, y + 50, 5, 71) * 4); x < 412 - (int)(noise(9, y + 50, 4, 72) * 6); x++)
            px[y + down][x] = ink(noise(x, y + 60, 40, 73) * 0.35f + 0.02f > dither(x, y) || y > 103 ? 'w' : 'c'), light[y + down][x] = 11;
    text(b.mode == M_NAME ? "What was I called?" : ASKED[b.q], 84, 18 + down, 'N');
    const int before_ = b.mode == M_PAPER ? b.q : 0;
    for (int i = 0; i < before_; i++) text(g.s.below.paper[i], 84, 38 + i * 13 + down, 'E');
    text(g.c.typed.substr(0, MOST_ANSWER) + ((int)(g.time * 2) % 2 && g.c.typed.size() < MOST_ANSWER ? "_" : ""), 84, 38 + before_ * 13 + down, 'N');
    const bool said = g.c.line != ASKED[b.q] && b.mode == M_PAPER;          // she had something to say about it
    if (said) wrap(g.c.line, 84, 78 + down, 52, 'E', 1 << 30, 2);
    else text("It can't read. It only hears.", 84, 90 + down, 'E');
    if (g.keyboard) middle("Enter writes it down.", 184, 'M');
}

inline void View::lowTalk(const Game &g)
{
    const Conversation &c = g.c;
    const Below &b = g.low;
    const bool typing = g.screen == KEYS, keys = typing && !g.keyboard, paper = b.mode == M_PAPER || b.mode == M_NAME;
    if (typing && paper) { lowPaper(g); return; }
    const int top = keys ? 6 : 150, from = 20;
    std::string name, under;
    switch (b.mode) {
    case M_VOICE: name = NAME[b.who], under = b.answered ? "it isn't" : "from behind the wall"; break;
    case M_THING: under = b.q < 0 ? "It isn't anybody just now." : b.q < QUESTIONS ? "It's putting somebody together." : b.q == Q_BYE ? "You know that coat." : "It's nearly you."; break;
    case M_CHOICE: name = "You", under = "at the foot of the stair"; break;
    case M_GIRL: case M_PAPER: name = "A girl", under = "behind the door, very quietly"; break;
    case M_ROOM: case M_NAME: name = g.s.below.named ? GIRL_NAME : "A girl"; break;
    case M_TRIAL: name = b.step == 1 ? "You" : "The door", under = b.step == 1 ? "the other one" : ""; break;
    case M_TIE: name = "The door"; break;
    case M_IDA: name = GIRL_NAME, under = g.s.below.end == END_NAME ? "the only one who knows you" : "back"; break;
    }
    panel(8, top, 464, keys ? 72 : 114);
    if (!keys && (b.mode == M_VOICE || b.mode == M_ROOM || b.mode == M_NAME || b.mode == M_IDA)) {
        const int x = 14, y = top - 60;
        const bool speaking = !c.waiting && c.shown < c.line.size();
        panel(x, y, 52, 56);
        box(x - 1, y - 1, 54, 1, 'C'), box(x - 1, y + 56, 54, 1, 'C'), box(x - 1, y, 1, 56, 'C'), box(x + 52, y, 1, 56, 'C');
        box(x + 2, y + 2, 48, 52, 'N');
        if (b.mode == M_VOICE) {                                            // the outline of somebody you know, with nothing in it
            blit(FACE, 22, x + 4, y + 8, 2, false, NULL, 'E'), blit(FACES[b.who].over, FACES[b.who].rows, x + 4, y + 8, 2, false, NULL, 'L');
            if (b.answered || c.shown > c.line.size() * 0.7f) dot(x + 21, y + 25, ink('M')), dot(x + 33, y + 25, ink('M'));
        } else {
            static const Look IDA = {'q', 'y', 'd', 'k', BUN, 0}, LOST = {'F', 'V', 'd', 'k', BUN, 0};
            const bool lit = g.s.below.named || b.mode == M_IDA;
            if (b.mode == M_IDA) backdrop(c.feel, x, y);
            blit(FACE, 22, x + 4, y + 8, 2, false, lit ? &IDA : &LOST);
            look(BEA, c.feel, x, y, g.time, speaking ? 1 : 0, false);
            for (int j = 0; j < 52; j++) for (int i = 0; i < 48; i++) light[y + 2 + j][x + 2 + i] = g.low.on ? (lit ? 9 : 6) : 0;
        }
    }
    int line = top + 8;
    if (!name.empty() || !under.empty()) text(name, from, line, 'Y'), text(under, from + (name.empty() ? 0 : (int)name.size() + 1) * 6, line, 'M'), line += 14;
    const int shown = (int)std::min(c.shown, 1e6f), lines = wrap(c.line, from, line, 73, 'C', 0);
    wrap(c.line, from, line, 73, 'C', shown, 4, std::max(0, lines - 4));
    if (c.waiting && c.line.empty()) text(std::string("...").substr(0, 1 + (int)(g.time * 2) % 3), from, line, 'M');
    if (!c.you.empty()) {
        const std::string you = "You: " + c.you.substr(0, 60);
        const int x = 472 - (int)you.size() * 6 - 14, y = keys ? 82 : top - 18;
        panel(x, y, you.size() * 6 + 14, 16), text(you, x + 7, y + 5, 'M');
    }
    if (keys) return;
    box(from, top + 68, 442, 1, 'E');
    if (typing) {
        text(">", 1, from, top + 75, 'B');
        wrap(c.typed + ((int)(g.time * 2) % 2 ? "_" : ""), from + 12, top + 75, 70, 'C', 1 << 30, 2);
        text(c.waiting ? "" : "Enter says it aloud, Esc for the choices", from + 12, top + 101, 'M');
        return;
    }
    const std::vector<Choice> all = g.choices();
    if (!all.empty()) list(all, std::min<int>(c.cursor, all.size() - 1), from, top + 73, 442, 3);
}

// On the island: the door that opens after midnight, and the girl by day.
inline void View::aboveIt(const Game &g)
{
    if (g.low.open(g)) {
        const int x = TOWER_DOOR.x * TILE - camX, y = TOWER_DOOR.y * TILE - camY;
        box(x - 4, y - 16, 8, 16, 'N'), box(x - 4, y - 3, 8, 1, 'n'), box(x - 3, y - 6, 6, 1, 'n');
        glow(x, y + 3, 18 + (int)(sinf(g.time * 1.3f) * 2), 0.5f);
    }
    if (g.low.girlUp(g)) lowGirl(IDA_AT.x * TILE + 8 - camX, IDA_AT.y * TILE + 8 - camY, true, true);
}

}  // namespace isle
