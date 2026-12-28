// Pictures for the story: what the island says, an empty plot, the sixth house, and longer news. Templates, so that
// View can call them before it is complete.
#pragma once
#include "game.h"

namespace isle {

// Where a house was: nettles, a line of foundation stones, and the doorstep.
template <class V> static void emptyPlot(V &v, int tx, int ty)
{
    const int x = tx * TILE - v.camX, y = ty * TILE - v.camY;
    for (int j = 2; j < 48; j++)
        for (int i = 0; i < 64; i++) {
            const float q = V::noise(i + tx * 16, j + ty * 16, 9, 91) + (V::dither(i, j) - 0.5f) * 0.5f;
            v.dot(x + i, y + j, ink(q > 0.62f ? 'P' : q > 0.35f ? 'g' : 'D'));
        }
    for (int i = 0; i < 64; i += 7) {
        if (V::mix(i + tx, 1) % 4) v.box(x + i, y + 4, 5, 3, 't'), v.box(x + i, y + 7, 5, 1, 'v');
        if (V::mix(i + tx, 2) % 4 && (i < 14 || i > 27)) v.box(x + i, y + 44, 5, 3, 't'), v.box(x + i, y + 47, 5, 1, 'v');
    }
    for (int j = 11; j < 42; j += 7) {
        if (V::mix(j, 3 + tx) % 3) v.box(x, y + j, 4, 4, 't'), v.box(x, y + j + 4, 4, 1, 'v');
        if (V::mix(j, 4 + tx) % 3) v.box(x + 60, y + j, 4, 4, 't'), v.box(x + 60, y + j + 4, 4, 1, 'v');
    }
    for (int k = 0; k < 26; k++) {  // nettles, taller towards the back
        const int nx = x + 6 + V::mix(k, tx) % 52, ny = y + 12 + V::mix(k, ty + 9) % 30;
        v.box(nx, ny - 5, 1, 6, 'D'), v.dot(nx - 1, ny - 3, ink('g')), v.dot(nx + 1, ny - 4, ink('P'));
    }
    v.box(x + 14, y + 47, 18, 3, 't'), v.box(x + 14, y + 50, 18, 1, 'v');
}

// It is only there after midnight, and only while three of them remember it.
template <class V> static void sixthHouse(V &v, const Game &g)
{
    const int x = SIXTH.x * TILE - v.camX, y = SIXTH.y * TILE - v.camY;
    for (int j = 0; j < 24; j++)
        for (int i = 0; i < 60; i++) v.dot(x + 2 + i, y + 24 + j, ink(V::mix(i / 5 + 7, j / 3) % 7 == 0 ? 'l' : 'v'));
    for (int j = 0; j < 30; j++) {
        const int in = j < 14 ? 14 - j : 0;
        const int sag = j < 5 ? (int)(2 * sinf(j * 0.6f)) : 0;
        for (int i = -2 + in; i < 66 - in; i++)
            if (V::mix(i / 6 + 3, j / 4) % 11) v.dot(x + i, y + j - 4 + sag, ink(j % 4 == 3 || (i + j / 4 * 3) % 6 == 0 ? 'N' : 'l'));
    }
    v.box(x + 47, y - 12, 9, 18, 'l');                       // no smoke
    v.box(x + 16, y + 30, 14, 18, 'N'), v.box(x + 17, y + 31, 9, 17, 'd');  // the door stands open a hand's width
    v.box(x + 26, y + 31, 3, 17, 'Y'), v.glow(x + 27, y + 46, 20);
    v.box(x + 39, y + 30, 13, 12, 'd'), v.box(x + 40, y + 31, 11, 10, 'Y');
    v.box(x + 45, y + 31, 1, 10, 'd'), v.box(x + 40, y + 36, 11, 1, 'd');
    if (fmodf(g.time, 9) < 6.5f) v.box(x + 47, y + 36, 3, 5, 'N'), v.box(x + 47, y + 34, 3, 2, 'N');  // somebody small
    v.glow(x + 45, y + 40, 44);
    v.box(x + 14, y + 47, 18, 3, 't');
}

template <class V> static void hull(V &v)  // an upturned boat on the south beach
{
    const int x = HULL.x * TILE - 8 - v.camX, y = HULL.y * TILE - 4 - v.camY;
    for (int j = 0; j < 15; j++) {
        const int half = (int)(17 * sqrtf(1 - (14 - j) * (14 - j) / 225.0f * 0.9f));
        for (int i = -half; i <= half; i++) v.dot(x + 16 + i, y + j, ink(j % 4 == 3 ? 'd' : i < -half + 3 || j < 2 ? 'O' : 'b'));
    }
    v.box(x + 1, y + 6, 31, 1, 'd'), v.box(x + 12, y + 11, 8, 4, 'N'), v.box(x - 2, y + 15, 36, 2, 'l');
}

// What the storm left of your boat: a few boards and an oar in the sand, next to where you wake up.
template <class V> static void wreck(V &v)
{
    const int x = ASHORE.x * TILE - v.camX, y = ASHORE.y * TILE - v.camY;
    static const int BOARD[6][4] = {{20, 2, 15, -2}, {24, 9, 12, 3}, {-16, 8, 13, 2}, {-20, -5, 9, -4}, {18, 15, 9, 0}, {-9, 17, 14, -1}};  // where, how long, how far it leans
    for (const auto &b : BOARD)
        for (int k = 0; k < b[2]; k++) {
            const int up = b[3] * k / b[2];
            v.box(x + b[0] + k, y + b[1] - up, 1, 3, k % 5 ? 'b' : 'd'), v.dot(x + b[0] + k, y + b[1] - up, ink('0')), v.dot(x + b[0] + k, y + b[1] - up + 3, ink('T'));
        }
    v.box(x - 22, y + 13, 19, 1, '0'), v.box(x - 25, y + 12, 5, 3, 'b');
}

// Four strokes and a year for each: the last one is at the height of your chest.
template <class V> static void behindTheDoor(V &v, const Game &g)
{
    static const char *const TEXT[3] = {
        "The table is laid for three and the soup is still warm. Nobody is here. On the door frame somebody has marked a child's height, every spring, with a year beside each line.",
        "The last line says \"Ida, nine\". There's an old perch by the window, chewed at one end, and beside it, in a careful round hand: \"KIKO'S PLACE. DO NOT TIDY.\"",
        "Kiko doesn't say anything for a long time. Then he says it in a voice you've never heard him do, a girl's voice, very small. \"Mind the light, Kiko. I'll only be a minute.\"",
    };
    memset(v.light, 0, sizeof v.light);
    v.box(0, 0, 480, 270, 'N');
    for (int y = 0; y < 176; y++)
        for (int x = 150; x < 330; x++) {
            const float q = 1.25f - hypotf(x - 250, (y - 120) * 1.2f) / 105 + (V::dither(x, y) - 0.5f) * 0.4f;
            if (q > 0.2f) v.dot(x, y, ink(q > 0.95f ? 'w' : q > 0.62f ? 'V' : 'v'));
        }
    v.box(166, 0, 20, 176, 'd'), v.box(168, 0, 14, 176, 'b'), v.box(168, 0, 3, 176, 'O');
    for (int i = 0; i < 6; i++) {
        const int y = 160 - i * 15 - i;
        v.box(171, y, 11, 1, 'N'), v.text(std::to_string(4 + i), 190, y - 4, i == 5 ? 'r' : 'l');
    }
    v.box(262, 60, 2, 96, 'd'), v.box(244, 60, 38, 3, 'b'), v.box(244, 60, 4, 1, 'N');      // the perch
    v.box(252, 156, 22, 4, 'd');
    if (g.page > 0) v.blit(KIWI[0], 9, 257 + (g.page == 2 && (int)(g.time * 3) % 2), 44, 2);
    v.panel(20, 184, 440, 74);
    v.wrap(TEXT[std::min(g.page, 2)], 34, 194, 68, 'C');
    v.text("X", 1, 444, 244, 'B');
}

struct Known { int kind, about, grade, sure; };  // one row: what, how strong at most, and how many are sure enough

static char kindInk(int kind)
{
    return kind == HERE ? 'I' : kind == BRAVE ? 'Y' : kind == BLAME ? 'B' : 'R';
}

static const char *kindName(int kind)
{
    return kind == HERE ? "HERE" : kind == BRAVE ? "BRAVE" : kind == BLAME ? "BLAME" : "DROWN";
}

static std::vector<Known> knownClaims(const Game &g)
{
    std::vector<Known> rows;
    for (int a = 0; a < SUBJECTS; a++)
        for (int k = 0; k < KINDS; k++) {
            Known row = {k, a, 0, 0};
            for (int i = 0; i < FOLK; i++) {
                const Belief &b = g.s.t.mind[i][k][a];
                if (!(b.flags & KNOWN) || !b.grade) continue;
                row.grade = std::max(row.grade, b.grade), row.sure += b.grade >= NEED[k];
            }
            if (row.grade) rows.push_back(row);
        }
    std::stable_sort(rows.begin(), rows.end(), [](const Known &a, const Known &b) { return a.sure * 4 + a.grade > b.sure * 4 + b.grade; });
    return rows;
}

// Dashed line or pixel thread between two constellation nodes.
template <class V> static void drawThread(V &v, int x0, int y0, int x1, int y1, char color, bool dashed, float phase, bool animate)
{
    const float dx = (float)(x1 - x0), dy = (float)(y1 - y0);
    const int steps = std::max(1, (int)hypotf(dx, dy));
    for (int s = 0; s <= steps; s++) {
        if (dashed && (s / 3) % 2) continue;
        const int px = x0 + (int)lroundf(dx * s / steps);
        const int py = y0 + (int)lroundf(dy * s / steps);
        v.dot(px, py, ink(color));
    }
    if (animate && steps > 8) {
        const float u = fmodf(phase, 1.0f);
        const int bx = x0 + (int)lroundf(dx * u);
        const int by = y0 + (int)lroundf(dy * u);
        v.box(bx - 1, by - 1, 2, 2, color);
        v.dot(bx, by, ink('W'));
    }
}

// Hollow dashed node outline for a vanished villager, or solid bordered badge for living ones.
template <class V> static void drawNode(V &v, int cx, int cy, const char *label, char rim, bool gone, bool subject)
{
    const int n = (int)strlen(label);
    const int w = std::max(28, n * 6 + 6), h = 13;
    const int x = cx - w / 2, y = cy - h / 2;
    if (gone) {
        for (int i = 0; i < w; i++) {
            if ((i / 3) % 2 == 0) v.dot(x + i, y, ink('F')), v.dot(x + i, y + h - 1, ink('F'));
        }
        for (int j = 0; j < h; j++) {
            if ((j / 3) % 2 == 0) v.dot(x, y + j, ink('F')), v.dot(x + w - 1, y + j, ink('F'));
        }
        v.text(label, n, cx - n * 3, cy - 3, 'F');
        return;
    }
    v.box(x, y, w, h, rim);
    v.box(x + 1, y + 1, w - 2, h - 2, subject ? 'E' : 'L');
    if (subject) {
        v.dot(x - 1, y - 1, ink(rim)), v.dot(x + w, y - 1, ink(rim));
        v.dot(x - 1, y + h, ink(rim)), v.dot(x + w, y + h, ink(rim));
    }
    v.text(label, n, cx - n * 3, cy - 3, subject ? 'W' : 'C');
}

// 3-pip midnight reality countdown bar (1/3, 2/3, 3/3 lit pips).
template <class V> static void drawPips(V &v, int x, int y, int sure, char kindColor)
{
    const int lit = std::max(0, std::min(MANY, sure));
    const char col = lit >= MANY ? 'R' : lit == 2 ? 'Y' : kindColor;
    for (int p = 0; p < MANY; p++) {
        v.box(x + p * 8, y, 6, 5, p < lit ? col : 'E');
        if (p < lit) v.box(x + p * 8 + 1, y + 1, 4, 3, col);
    }
    char ratio[8];
    snprintf(ratio, sizeof ratio, "%d/%d", lit, MANY);
    v.text(ratio, 3, x + 26, y - 1, lit >= MANY ? 'R' : 'M');
}

// 5-node pentagon Belief Constellation graph + active rumours with 3-pip midnight countdown bars.
template <class V> static void whatTheySay(V &v, const Game &g)
{
    const Story &t = g.s.t;
    v.panel(18, 12, 444, 246);
    v.text("Belief Constellation", 20, 30, 20, 'B', 2);
    v.text("2/3", 3, 398, 23, 'M');
    v.text("< >", 3, 424, 23, 'M');

    // Pentagon node positions matching actual island bearings (HOUSES[]):
    // STEN NW, BEA NE, MIRA E, PIP S, OTTO W, YOU center, IDA east when known.
    static const int NX[SUBJECTS] = {178, 66, 162, 82, 122, 122, 214};
    static const int NY[SUBJECTS] = {116, 116, 66, 66, 164, 116, 88};
    static const char *const SHORT[SUBJECTS] = {"MIRA", "OTTO", "BEA", "STEN", "PIP", "YOU", "IDA"};
    static const int RING[FOLK] = {STEN, BEA, MIRA, PIP, OTTO};

    // Subtle constellation frame.
    v.box(28, 42, 206, 148, 'L');
    v.box(29, 43, 204, 146, 'N');
    for (int i = 0; i < FOLK; i++) {
        const int a = RING[i], b = RING[(i + 1) % FOLK];
        drawThread(v, NX[a], NY[a], NX[b], NY[b], 'E', true, 0, false);
    }

    const std::vector<Known> rows = knownClaims(g);
    const int n = (int)rows.size(), at = n ? g.bookAt % n : 0;

    // Draw color-coded pixel threads for traced source-to-listener pairs (and player origin).
    const bool showIda = (t.flags & KNOWS_IDA) != 0 || t.sixth;
    if (n) {
        const Known &sel = rows[at];
        for (int i = 0; i < FOLK; i++) {
            const Belief &b = t.mind[i][sel.kind][sel.about];
            if (!(b.flags & KNOWN) || !b.grade) continue;
            const bool fromYou = b.from == YOU;
            const bool traced = b.from < FOLK && ((t.traced >> (i * FOLK + b.from)) & 1u);
            if (!fromYou && !traced) continue;
            const int src = fromYou ? YOU : b.from;
            if (src == IDA && !showIda) continue;
            const float phase = g.time * 0.55f + (i * 0.19f) + (src * 0.31f);
            drawThread(v, NX[src], NY[src], NX[i], NY[i], kindInk(sel.kind), false, phase, true);
        }
    } else {
        // When no specific rumour is selected yet, show any traced villager threads faintly.
        for (int i = 0; i < FOLK; i++)
            for (int from = 0; from < FOLK; from++)
                if (i != from && ((t.traced >> (i * FOLK + from)) & 1u))
                    drawThread(v, NX[from], NY[from], NX[i], NY[i], 'I', false, g.time * 0.45f + i * 0.23f, true);
    }

    // Draw the 5 villagers + YOU + IDA (when known).
    for (int i = 0; i < FOLK; i++) {
        char rim = 'E';
        bool subj = false;
        if (n) {
            const Known &sel = rows[at];
            subj = sel.about == i;
            const Belief &b = t.mind[i][sel.kind][sel.about];
            if (b.flags & KNOWN && b.grade) rim = b.grade >= NEED[sel.kind] ? kindInk(sel.kind) : 'Y';
        }
        drawNode(v, NX[i], NY[i], g.heardOf(1 << i) ? SHORT[i] : "?", rim, t.gone == i, subj);
    }
    const bool youSubj = n && rows[at].about == YOU;
    drawNode(v, NX[YOU], NY[YOU], SHORT[YOU], youSubj ? kindInk(rows[at].kind) : 'M', t.gone == YOU, youSubj);
    if (showIda) {
        const bool idaSubj = n && rows[at].about == IDA;
        drawNode(v, NX[IDA], NY[IDA], SHORT[IDA], idaSubj ? kindInk(rows[at].kind) : 'I', false, idaSubj);
    }

    // Colour key strip under the constellation.
    static const int ORDER[4] = {HERE, BRAVE, BLAME, DROWN};
    for (int k = 0; k < 4; k++) {
        const int lx = 30 + k * 52;
        v.box(lx, 195, 5, 5, kindInk(ORDER[k]));
        v.text(kindName(ORDER[k]), lx + 7, 194, 'M');
    }

    // Right column: top active rumours with 3-pip midnight countdown bars.
    const int rx = 242, rw = 208;
    v.text("Active rumours", 14, rx, 44, 'M');
    if (rows.empty()) {
        v.wrap("Nothing heard yet. Stand near villagers to eavesdrop on the square, or ask what people say.", rx, 62, 33, 'C');
    }
    const int from = std::max(0, std::min(at - 2, n - 5));
    for (int r = from; r < std::min(n, from + 5); r++) {
        const Known &k = rows[r];
        const int ry = 58 + (r - from) * 27;
        const char kc = kindInk(k.kind);
        if (r == at) v.box(rx - 2, ry - 2, rw, 24, 'E');
        v.box(rx - 2, ry - 2, 2, 24, kc);
        std::string what = capital(claim(k.kind, k.grade, k.about, "you"));
        if (what.size() > 32) {
            size_t sp = what.rfind(' ', 29);
            what = what.substr(0, sp == std::string::npos ? 29 : sp) + "...";
        }
        v.text(what, rx + 4, ry, k.sure >= MANY ? 'R' : r == at ? 'C' : 'M');
        drawPips(v, rx + 4, ry + 11, k.sure, kc);
        // Crisp believer letter pills on the right of the pip row.
        for (int i = 0; i < FOLK; i++) {
            const Belief &b = t.mind[i][k.kind][k.about];
            const bool heard = (b.flags & KNOWN) && b.grade;
            const char dotc = heard ? (b.grade >= NEED[k.kind] ? kc : 'Y') : 'l';
            const int px = rx + 150 + i * 10, py = ry + 10;
            v.box(px, py, 8, 9, dotc);
            v.text(g.heardOf(1 << i) ? NAME[i] : "?", 1, px + 2, py + 1, heard ? 'N' : 'F');
        }
    }

    // Bottom detail & warning strip.
    v.box(28, 206, 422, 1, 'E');
    if (n) {
        const Known &k = rows[at];
        std::string way = capital(claim(k.kind, k.grade, k.about, "you")) + ".";
        for (int i = 0; i < FOLK; i++) {
            const Belief &b = t.mind[i][k.kind][k.about];
            if (!(b.flags & KNOWN) || !b.grade) continue;
            const bool traced = b.from == YOU || (b.from < FOLK && ((t.traced >> (i * FOLK + b.from)) & 1u));
            way += " " + capital(g.called(i)) + (b.from == YOU ? ": from you." : traced ? ": from " + g.called(b.from) + "." : ": source unknown.");
        }
        v.wrap(way, 30, 211, 68, 'C', 1 << 30, 2);
    }
    v.wrap(t.flags & TAUGHT ? "Three sure at midnight makes a rumour real." : "Three agreeing at midnight might mean nothing.", 30, 234, 68, t.flags & TAUGHT ? 'R' : 'M');
    v.text("Up/Down: cycle rumours. Left/Right: Journal pages.", 30, 245, 'M');
    const char *backKey = g.keyboard ? "Esc" : "O";
    const int backLen = (int)strlen(backKey);
    const int bx = 450 - (backLen + 5) * 6;
    v.text(backKey, backLen, bx, 245, 'B');
    v.text(" back", 5, bx + backLen * 6, 245, 'M');
}

// What each part is waiting for, in the journal.
static std::string storyHint(const Game &g, int who)
{
    const Story &t = g.s.t;
    if (t.gone == who) return "Someone who kept this is gone. Check the nettles where their house stood.";
    if (t.broken & 1 << who) return capital(g.called(who)) + " knows you told. Say sorry and come back tomorrow.";
    if (t.step[who] != 1) return "";
    if (who == BEA) return g.plainly(t.flags & ASKED_STEN ? "Sten has answered. Tell Bea what you choose." : "Ask Sten if he would still visit Bea owing nothing.");
    if (g.s.days <= t.since[who]) return capital(g.called(who)) + " says come back tomorrow. Rest under the boat on the south beach.";
    return g.plainly(who == MIRA ? "Mira is waiting with her brother's letter." : "Otto has the gear out and wants to confess.");
}

}  // namespace isle
