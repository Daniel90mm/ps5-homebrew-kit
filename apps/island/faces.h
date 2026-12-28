// The look on a face while its owner talks: brows, eyes, mouth and the colour of the air behind it, one for each Feel.
// Included at the end of view.h. The portrait is a 22 x 22 map drawn twice as large, its corner at x + 4, y + 8.
#pragma once

namespace isle {

inline void View::backdrop(int feel, int x, int y, bool moody)
{
    static const char TOP[FEELS] = {'i', 'J', 'r', 'Q', 'U', 'A'}, LOW[FEELS] = {'I', '9', 'R', 'a', 'v', '7'};
    static const char MTOP[FEELS] = {'3', 'Q', 'r', 'l', 'N', 'l'}, MLOW[FEELS] = {'l', '3', 'n', 'N', '3', 'Q'};
    const char top = moody ? MTOP[feel] : TOP[feel], low = moody ? MLOW[feel] : LOW[feel];
    for (int j = 2; j < 54; j++)
        for (int i = 2; i < 50; i++) {
            const bool corner = (i < 6 || i > 45) && (j < 6 || j > 49);
            const char c = moody && corner ? 'N' : (j / 52.0f + (dither(i, j) - 0.5f) * 0.5f < 0.5f ? top : low);
            dot(x + i, y + j, ink(c));
        }
    if (moody) {                                                           // cool midnight rim around the inner frame
        for (int i = 2; i < 50; i++) dot(x + i, y + 2, ink('A'));
        for (int j = 2; j < 54; j++) dot(x + 2, y + j, ink('Q'));
    }
}

inline void View::look(int who, int feel, int x, int y, float time, int open, bool round, bool moody, bool thinking)  // open: 0 to 3, by the letter
{
    const int shake = feel == ANGRY || feel == AFRAID ? (int)(time * 14) % 2 : 0;
    if (who == PARROT_ID) {                                                // the eye is at x + 14, y + 12
        const int ex = x + 14, ey = y + 12;
        if (thinking) {                                                    // glancing eye while mulling it over
            const int gx = fmodf(time * 1.4f, 2.0f) < 1.0f ? 2 : 0;
            box(ex - 2, ey - 2, 6, 6, 'c');
            box(ex + gx, ey - 1, 2, 2, 'n');
            if (((int)(time * 4.0f) % 3) == 0) box(x + 24, y - 1, 2, 4, 'R');
            if (moody) dot(x + 6, y + 18, ink('A')), dot(x + 6, y + 20, ink('I')), dot(x + 6, y + 22, ink('A'));
            return;
        }
        if (feel == HAPPY) {
            box(ex - 4, ey - 2, 10, 8, 'c');
            for (int k = 0; k < 4; k++) box(ex - 2 + k, ey + 2 - k, 2, 2, 'n'), box(ex + 4 - k, ey + 2 - k, 2, 2, 'n');
            // cheek blush + happy sparkle
            dot(ex + 7, ey + 6, ink('e')), dot(ex + 8, ey + 6, ink('e'));
            const int sy = (int)(fmodf(time * 8, 8));
            const int sx = x + 39, py = y + 14 - sy / 2;
            dot(sx, py, ink('W')), dot(sx - 1, py, ink('Y')), dot(sx + 1, py, ink('Y')), dot(sx, py - 1, ink('Y')), dot(sx, py + 1, ink('Y'));
        } else if (feel == ANGRY) for (int k = 0; k < 7; k++) box(ex - 5 + k * 2, ey - 2 - k / 2 + shake, 2, 3, 'r');
        else if (feel == SAD) for (int k = 0; k < 7; k++) box(ex - 5 + k * 2, ey - 5 + k / 2, 2, 5, 'R');
        else if (feel >= AFRAID) box(ex - 3, ey - 3, 10, 10, 'W'), box(ex + (feel == AFRAID ? 1 : 0), ey + (feel == AFRAID ? 1 : 0), feel == AFRAID ? 2 : 4, feel == AFRAID ? 2 : 4, 'n');
        else {                                                             // smooth periodic blink while calm
            const float bp = fmodf(time + 2.3f, 3.9f);
            if (bp < 0.06f || (bp > 0.14f && bp < 0.19f)) box(ex - 2, ey - 2, 6, 2, 'c');
            else if (bp >= 0.06f && bp <= 0.14f) box(ex - 2, ey - 2, 6, 5, 'c'), box(ex - 2, ey + 2, 6, 1, 'n');
        }
        if (feel == SAD || feel == AFRAID) {
            const int jitter = feel == AFRAID ? (int)lroundf(sinf(time * 28)) : 0;
            const int dy = (int)(time * 6) % 8;
            box(ex + 1 + jitter, ey + 9 + dy, 2, 3, 'f'), dot(ex + 1 + jitter, ey + 9 + dy, ink('W'));
        }
        if (feel == SURPRISED) {                                           // exclamation puff
            const int p = (int)(time * 6) % 2;
            box(x + 41, y + 6 - p, 2, 4, 'Y'), dot(x + 41, y + 12, ink('W'));
            dot(x + 38, y + 8, ink('W')), dot(x + 44, y + 7, ink('Y'));
        }
        if (feel == ANGRY || feel == SURPRISED) for (int k = 0; k < 4; k++) box(x + 22 + k * 5, y - 1 + k % 2 * 2, 2, 5, 'R');  // feathers up
        if (moody) dot(x + 6, y + 18, ink('A')), dot(x + 6, y + 20, ink('I')), dot(x + 6, y + 22, ink('A'));
        return;
    }
    const char skin = LOOKS[who].skin, brow = who == STEN ? 'h' : 'n';
    const char hair = brow == 'h' ? LOOKS[who].hair : brow;
    const int left = x + 16, right = x + 30, eye = y + 24, mouth = y + 34;  // eyes 6 wide, 4 high
    if (thinking) {                                                        // thoughtful upward glance and gentle brow tilt
        const bool alt = ((int)(time * 0.85f + who * 0.4f) & 1) != 0;
        const int shift = sinf(time * 2.2f + who) > 0.0f ? 3 : 1;
        if (who != STEN && who != OTTO) box(left, y + 22, 6, 2, skin), box(right, y + 22, 6, 2, skin);
        for (int k = 0; k < 7; k++) {                                      // gentle puzzled brow arch (one raised, one level)
            const int arch = (k >= 1 && k <= 4) ? -1 : 0;
            const int lLift = alt ? (arch - 1) : 0;
            const int rLift = alt ? 0 : (arch - 1);
            box(left - 1 + k, y + 20 + lLift, 1, 1, hair);
            box(right + 6 - k, y + 20 + rLift, 1, 1, hair);
        }
        for (int s : {left, right}) {
            box(s, eye, 6, 4, 'W');
            box(s + shift, eye, 2, 2, 'n');
        }
        const int mxOff = alt ? 1 : -1;
        box(x + 22, mouth, 8, 2, who == STEN ? 'w' : skin);
        box(x + 23 + mxOff, mouth + 1, 6, 1, 'r');
        if (moody) {
            for (int k = 0; k < 14; k += 2) dot(x + 12, y + 18 + k, ink(k < 6 ? 'I' : 'A'));
        }
        return;
    }
    if (feel != CALM && who != STEN && who != OTTO) box(left, y + 22, 6, 2, skin), box(right, y + 22, 6, 2, skin);
    for (int k = 0; k < 7; k++) {                                          // brows, from the outside in
        const int lift = feel == ANGRY ? k / 2 - 2 : feel == SAD || feel == AFRAID ? 1 - k / 2 : feel == SURPRISED ? -4 : feel == HAPPY ? -2 + abs(k - 3) / 2 : 99;
        if (lift != 99) box(left - 1 + k, y + 21 + lift, 1, 2, hair), box(right + 6 - k, y + 21 + lift, 1, 2, hair);
    }
    if (feel == HAPPY && who != OTTO)                                      // eyes shut with pleasure
        for (int s : {left, right}) {
            box(s, eye, 6, 4, skin);
            for (int k = 0; k < 6; k++) box(s + k, eye + (k == 0 || k == 5 ? 2 : k == 1 || k == 4 ? 1 : 0), 1, 2, 'n');
        }
    if (feel == AFRAID || feel == SURPRISED)
        for (int s : {left, right}) box(s, eye - 1, 6, 6, 'W'), box(s + 2, eye + 1, 2, feel == AFRAID ? 2 : 3, 'n');
    if (feel == SAD)
        for (int s : {left, right}) box(s, eye, 6, 1, skin), box(s, eye + 3, 6, 1, 'I'), box(s + 1, eye + 5 + (int)(time * 5 + s) % 9, 2, 3, 'f');
    if (feel == CALM || feel == ANGRY) {                                   // smooth 4-second periodic blink
        const float bp = fmodf(time + who * 1.13f, 4.1f);
        if (bp < 0.055f || (bp > 0.135f && bp < 0.19f)) {
            for (int s : {left, right}) box(s, eye, 6, 2, skin), box(s, eye + 2, 6, 1, 'n');
        } else if (bp >= 0.055f && bp <= 0.135f) {
            for (int s : {left, right}) box(s, eye, 6, 4, skin), box(s, eye + 3, 6, 1, 'n');
        }
    }
    if (feel == HAPPY || feel == ANGRY)
        for (int s : {left - 3, right + 3})
            for (int k = 0; k < 12; k++) if ((k + k / 6) % 2) dot(s + k % 6, y + 30 + k / 6, ink(feel == HAPPY ? 'e' : 'R'));
    if (feel != CALM) box(x + 22, mouth, 8, 2, skin);
    switch (feel) {
    case HAPPY: {
        box(x + 19, mouth - 2, 2, 2, 'r'), box(x + 31, mouth - 2, 2, 2, 'r'), box(x + 20, mouth, 12, 2, 'r');
        box(x + 21, mouth, 10, 1, 'c'), box(x + 22, mouth + 2, 8, 1 + open, 'r');
        if (open > 1) box(x + 23, mouth + 1 + open, 6, 1, 'e');
        // two warm floating sparkle twinkles
        const float f1 = fmodf(time * 0.9f + who * 0.3f, 1.0f), f2 = fmodf(time * 0.9f + who * 0.3f + 0.5f, 1.0f);
        const int y1 = y + 15 - (int)(f1 * 7), y2 = y + 17 - (int)(f2 * 7);
        dot(x + 42, y1, ink('W'));
        if (f1 < 0.7f) dot(x + 41, y1, ink('Y')), dot(x + 43, y1, ink('Y')), dot(x + 42, y1 - 1, ink('Y')), dot(x + 42, y1 + 1, ink('Y'));
        dot(x + 9, y2, ink('W'));
        if (f2 < 0.7f) dot(x + 8, y2, ink('Y')), dot(x + 10, y2, ink('Y'));
        break;
    }
    case ANGRY:
        box(x + 21, mouth, 10, 3 + open, 'n'), box(x + 22, mouth + 1, 8, 1, 'c');
        box(x + 19, mouth + 2, 2, 3, 'n'), box(x + 31, mouth + 2, 2, 3, 'n');
        box(x + 38, y + 11 + shake, 2, 6, 'R'), box(x + 36, y + 13 + shake, 6, 2, 'R');  // a vein
        break;
    case SAD: box(x + 22, mouth + 1, 8, 2, 'r'), box(x + 20, mouth + 3, 2, 2, 'r'), box(x + 30, mouth + 3, 2, 2, 'r'); if (open) box(x + 23, mouth + 3, 6, open, 'n'); break;
    case AFRAID: {
        for (int k = 0; k < 6; k++) box(x + 20 + k * 2, mouth + (k + shake) % 2 * 2, 2, 2, 'n');
        // trembling sweat drop with pale glint
        const int jitter = (int)lroundf(sinf(time * 28));
        const int sy = y + 18 + (int)(time * 4) % 7;
        box(x + 41 + jitter, sy, 3, 4, 'f'), dot(x + 42 + jitter, sy - 1, ink('f')), dot(x + 41 + jitter, sy, ink('W'));
        break;
    }
    case SURPRISED: {
        box(x + 23, mouth, 6, 5 + open, 'n'), box(x + 24, mouth + 3, 4, 1 + open, 'r');
        // exclamation puff on upper right
        const int p = (int)(time * 6) % 2;
        box(x + 41, y + 7 - p, 2, 5, 'Y'), dot(x + 41, y + 14, ink('W'));
        dot(x + 38, y + 8, ink('W')), dot(x + 44, y + 7, ink('Y')), dot(x + 45, y + 11, ink('Y'));
        break;
    }
    default: {                                                             // the lips of the letter that is said
        const int wide = round ? 5 : 9 - open;
        if (!open) break;
        box(x + 21, mouth, 10, 2, who == STEN ? 'w' : skin), box(x + 26 - wide / 2, mouth, wide, 1 + open * 2, 'r');
        box(x + 27 - wide / 2, mouth + 1, wide - 2, open * 2 - 1, 'n');
        if (open == 3) box(x + 27 - wide / 2, mouth + 5, wide - 2, 1, 'e');
    }
    }
    if (moody) {                                                           // subtle cool rim light along the left side after midnight
        for (int k = 0; k < 14; k += 2) dot(x + 12, y + 18 + k, ink(k < 6 ? 'I' : 'A'));
    }
}

}  // namespace isle
