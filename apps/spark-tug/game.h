// Spark Tug: gather drifting sparks with R2, push comets away with L2, dash with Cross. Three comet hits end the run.
// The game, and nothing of the PS5: what happens in a step, what it looks like, and which sounds it asks for.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "canvas.h"

struct Input { float x, y, l2, r2; bool go; };     // the stick -1 to 1, the triggers 0 to 1, go: Cross went down in this step

struct Game {
    enum State { TITLE, PLAY, OVER };
    enum Event { NOTHING, START, COLLECT, DASH, HIT, PUSH, OVER_EVENT, EVENTS };
    enum { SPARKS = 5, COMETS = 4, HULLS = 3, MAX_COMBO = 9 };
    enum { W = Canvas::W, H = Canvas::H };
    struct Spark { float x, y, vx, vy; };
    struct Comet { float x, y, vx, vy; };

    State state = TITLE;
    Spark spark[SPARKS];
    Comet comet[COMETS];
    float time = 0, playTime = 0;
    float px = W / 2, py = H / 2, faceX = 1, faceY = 0;
    float dashTimer = 0, dashCooldown = 0, invuln = 0, flash = 0;
    float pullShown = 0, pushShown = 0, pan = 0;
    int score = 0, best = 0, hull = HULLS, combo = 0;
    int bestAtStart = 0;
    bool newBest = false, pushing = false;
    uint32_t dice = 0x31415926u;                 // our own random numbers: each start of the program plays the same, each round differs

    Game() { reset_round(); }
    float random() { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return (float)(dice >> 8) / (1 << 24); }
    static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

    static int weight(Event e)
    {
        switch (e) {
        case OVER_EVENT: return 6;
        case HIT: return 5;
        case COLLECT: return 4;
        case DASH: return 3;
        case PUSH: return 2;
        case START: return 1;
        default: return 0;
        }
    }
    static Event louder(Event a, Event b) { return weight(b) > weight(a) ? b : a; }

    void spawn_spark(Spark &s, bool near)
    {
        if (near) {
            const float angle = random() * 6.2831853f, dist = 70 + random() * 120;
            s.x = clampf(px + cosf(angle) * dist, 18, W - 18);
            s.y = clampf(py + sinf(angle) * dist, 42, H - 34);
            s.vx = (random() - 0.5f) * 24;
            s.vy = (random() - 0.5f) * 24;
            return;
        }
        const float speed = 16 + random() * 18;
        switch ((int)(random() * 4) & 3) {
        case 0: s.x = 8; s.y = 40 + random() * (H - 84); s.vx = speed; s.vy = (random() - 0.5f) * 20; break;
        case 1: s.x = W - 8; s.y = 40 + random() * (H - 84); s.vx = -speed; s.vy = (random() - 0.5f) * 20; break;
        case 2: s.x = 20 + random() * (W - 40); s.y = 34; s.vx = (random() - 0.5f) * 20; s.vy = speed; break;
        default: s.x = 20 + random() * (W - 40); s.y = H - 34; s.vx = (random() - 0.5f) * 20; s.vy = -speed; break;
        }
    }

    void spawn_comet(Comet &c, int side)
    {
        const float speed = 20 + random() * 16 + fminf(playTime, 30.0f) * 1.8f;
        if (side < 0) side = (int)(random() * 4) & 3;
        switch (side) {
        case 0: c.x = -8; c.y = 42 + random() * (H - 86); c.vx = speed * (0.8f + 0.2f * random()); c.vy = (random() - 0.5f) * speed * 0.7f; break;
        case 1: c.x = W + 8; c.y = 42 + random() * (H - 86); c.vx = -speed * (0.8f + 0.2f * random()); c.vy = (random() - 0.5f) * speed * 0.7f; break;
        case 2: c.x = 24 + random() * (W - 48); c.y = 32; c.vx = (random() - 0.5f) * speed * 0.7f; c.vy = speed * (0.8f + 0.2f * random()); break;
        default: c.x = 24 + random() * (W - 48); c.y = H - 32; c.vx = (random() - 0.5f) * speed * 0.7f; c.vy = -speed * (0.8f + 0.2f * random()); break;
        }
    }

    void reset_round()
    {
        score = 0; combo = 0; hull = HULLS; playTime = 0;
        bestAtStart = best; newBest = false;
        px = W / 2; py = H / 2 + 8; faceX = 1; faceY = 0;
        dashTimer = dashCooldown = invuln = flash = 0;
        pullShown = pushShown = 0; pan = 0; pushing = false;
        for (int i = 0; i < SPARKS; i++) spawn_spark(spark[i], true);
        for (int i = 0; i < COMETS; i++) spawn_comet(comet[i], i);
    }

    void drift_spark(Spark &s, float dt)
    {
        s.x += s.vx * dt; s.y += s.vy * dt;
        if (s.x < 14) s.x = 14, s.vx = fabsf(s.vx);
        if (s.x > W - 14) s.x = W - 14, s.vx = -fabsf(s.vx);
        if (s.y < 38) s.y = 38, s.vy = fabsf(s.vy);
        if (s.y > H - 34) s.y = H - 34, s.vy = -fabsf(s.vy);
    }

    Event step(const Input &in, float seconds)
    {
        if (seconds < 0) seconds = 0;
        if (seconds > 0.05f) seconds = 0.05f;
        time += seconds;

        if (state == TITLE) {
            for (Spark &s : spark) drift_spark(s, seconds);
            pullShown = pushShown = 0;
            if (!in.go) return NOTHING;
            reset_round();
            state = PLAY;
            return START;
        }
        if (state == OVER) {
            for (Spark &s : spark) drift_spark(s, seconds * 0.35f);
            pullShown = pushShown = 0;
            if (!in.go) return NOTHING;
            state = TITLE;
            reset_round();
            return NOTHING;
        }

        playTime += seconds;
        pullShown = in.r2;
        pushShown = in.l2;
        dashTimer -= seconds; dashCooldown -= seconds; invuln -= seconds; flash -= seconds;
        if (dashTimer < 0) dashTimer = 0;
        if (dashCooldown < 0) dashCooldown = 0;
        if (invuln < 0) invuln = 0;
        if (flash < 0) flash = 0;

        float ix = in.x, iy = in.y;
        float move = sqrtf(ix * ix + iy * iy);
        if (move > 1) ix /= move, iy /= move, move = 1;
        if (move > 0.12f) faceX = ix / move, faceY = iy / move;

        Event event = NOTHING;
        if (in.go && dashCooldown <= 0) {
            dashTimer = 0.16f; dashCooldown = 0.55f;
            if (invuln < 0.25f) invuln = 0.25f;
            event = louder(event, DASH);
        }

        if (dashTimer > 0) px += faceX * 520 * seconds, py += faceY * 520 * seconds;
        else px += ix * 145 * seconds, py += iy * 145 * seconds;
        px = clampf(px, 16, W - 16); py = clampf(py, 42, H - 30);

        const bool nowPush = in.l2 > 0.15f;
        if (nowPush && !pushing) event = louder(event, PUSH);
        pushing = nowPush;

        for (Spark &s : spark) {
            drift_spark(s, seconds);
            float dx = px - s.x, dy = py - s.y, d = sqrtf(dx * dx + dy * dy);
            if (in.r2 > 0.05f && d < 130 && d > 0.01f) {
                const float pull = (150 + 140 * in.r2) * in.r2 * seconds;
                s.x += dx / d * pull; s.y += dy / d * pull;
                dx = px - s.x; dy = py - s.y; d = sqrtf(dx * dx + dy * dy);
            }
            if (d < 15) {
                if (combo < MAX_COMBO) combo++;
                score += 10 + combo;
                pan = clampf((s.x - px) / 120, -1, 1);
                spawn_spark(s, false);
                event = louder(event, COLLECT);
            }
        }

        for (Comet &c : comet) {
            c.x += c.vx * seconds; c.y += c.vy * seconds;
            float dx = px - c.x, dy = py - c.y, d = sqrtf(dx * dx + dy * dy);
            if (in.l2 > 0.05f && d < 110 && d > 0.01f) {
                const float push = (150 + 160 * in.l2) * in.l2 * seconds;
                c.x -= dx / d * push; c.y -= dy / d * push;
                dx = px - c.x; dy = py - c.y; d = sqrtf(dx * dx + dy * dy);
            }
            if (c.x < -14 || c.x > W + 14 || c.y < 22 || c.y > H - 20) {
                spawn_comet(c, -1);
                continue;
            }
            if (d < 17 && invuln <= 0) {
                hull--; combo = 0; invuln = 1.1f; flash = 0.3f;
                pan = clampf((c.x - px) / 120, -1, 1);
                if (hull <= 0) {
                    hull = 0;
                    newBest = score > bestAtStart;
                    if (score > best) best = score;
                    state = OVER;
                    return OVER_EVENT;
                }
                event = louder(event, HIT);
            }
        }
        if (score > best) best = score;
        return event;
    }

    void paint_stars(Canvas &c) const
    {
        for (int y = 0; y < H; y++) c.box(0, y, W, 1, Canvas::mix(0x050814, 0x231238, (float)y / H));
        for (int i = 0; i < 80; i++) {
            const int x = (i * 97 + 13) % W, y = (i * 53 + 7) % (H - 20) + 10;
            const float tw = 0.45f + 0.55f * (0.5f + 0.5f * sinf(time * 1.6f + (float)i * 1.3f));
            c.box(x, y, i % 11 == 0 ? 2 : 1, 1, Canvas::mix(0x18203c, 0xc0d0ff, tw * 0.75f));
        }
        for (int x = 0; x < W; x += 8) {
            const int h = 252 + (int)(5 * sinf((float)x * 0.021f + time * 0.25f));
            c.box(x, h, 8, 2, 0x1a1d3c);
        }
    }

    void paint_sparks(Canvas &c) const
    {
        for (int i = 0; i < SPARKS; i++) {
            const Spark &s = spark[i];
            const int x = (int)s.x, y = (int)s.y;
            const int r = 2 + (int)(1.5f * (0.5f + 0.5f * sinf(time * 5 + i * 1.7f)));
            c.box(x - r, y, 2 * r + 1, 1, 0xffc846);
            c.box(x, y - r, 1, 2 * r + 1, 0xffc846);
            c.box(x - r + 1, y - 1, 2 * r - 1, 3, 0xffe27a);
            c.box(x - 1, y - r + 1, 3, 2 * r - 1, 0xffe27a);
            c.box(x - 1, y - 1, 3, 3, 0xffffff);
        }
    }

    void paint_comets(Canvas &c) const
    {
        for (int i = 0; i < COMETS; i++) {
            const Comet &m = comet[i];
            const int x = (int)m.x, y = (int)m.y;
            const float speed = sqrtf(m.vx * m.vx + m.vy * m.vy);
            if (speed > 1) {
                const float tx = x - m.vx / speed * 14, ty = y - m.vy / speed * 14;
                c.box((int)tx - 2, (int)ty - 2, 5, 5, 0x3a1024);
                c.box((int)((tx + x) / 2) - 2, (int)((ty + y) / 2) - 2, 5, 5, 0x5a1832);
            }
            c.box(x - 6, y - 1, 13, 3, 0x9a2848);
            c.box(x - 1, y - 6, 3, 13, 0x9a2848);
            c.box(x - 4, y - 4, 9, 9, 0x4a1028);
            c.box(x - 3, y - 3, 7, 7, 0x160712);
            c.box(x - 2, y - 2, 5, 5, 0xff5a7a);
            c.box(x - 1, y - 1, 3, 3, 0xffc0d0);
        }
    }

    void paint_tug(Canvas &c) const
    {
        const int x = (int)px, y = (int)py;
        if (pullShown > 0.05f) {
            const float radius = 22 + 70 * pullShown;
            for (int k = 0; k < 16; k++) {
                const float a = k * 0.3926991f + time * 1.4f;
                const int rx = x + (int)(cosf(a) * radius), ry = y + (int)(sinf(a) * radius);
                c.box(rx - 1, ry - 1, 3, 3, Canvas::mix(0x254a62, 0x7fe7ff, pullShown));
            }
            for (int i = 0; i < SPARKS; i++) {
                const float dx = spark[i].x - px, dy = spark[i].y - py;
                if (dx * dx + dy * dy < 130 * 130)
                    for (int k = 1; k <= 2; k++) {
                        const int tx = x + (int)(dx * k / 3.0f), ty = y + (int)(dy * k / 3.0f);
                        c.box(tx, ty, 2, 2, 0x3c7f98);
                    }
            }
        }
        if (pushShown > 0.05f) {
            const float radius = 24 + 55 * pushShown;
            for (int k = 0; k < 12; k++) {
                const float a = k * 0.5235988f - time * 1.1f;
                const int rx = x + (int)(cosf(a) * radius), ry = y + (int)(sinf(a) * radius);
                c.box(rx - 2, ry - 2, 5, 5, Canvas::mix(0x4a2030, 0xe07090, pushShown));
            }
        }
        if (dashTimer > 0)
            for (int k = 1; k <= 3; k++) {
                const int tx = x - (int)(faceX * k * 9), ty = y - (int)(faceY * k * 9);
                c.box(tx - 2, ty - 2, 5, 5, Canvas::mix(0x203a60, 0x9ff2ff, 1 - k / 4.0f));
            }
        if (invuln > 0 && fmodf(time * 18, 2) < 1) {
            c.box(x - 7, y - 5, 14, 10, 0x24445a);
            c.box(x - 5, y - 7, 10, 14, 0x24445a);
            c.box(x - 3, y - 3, 6, 6, 0xbfefff);
        } else {
            c.box(x - 7, y - 5, 14, 10, 0x163a52);
            c.box(x - 5, y - 7, 10, 14, 0x163a52);
            c.box(x - 6, y - 4, 12, 8, 0x57c8e8);
            c.box(x - 4, y - 6, 8, 12, 0x57c8e8);
            c.box(x - 4, y - 3, 8, 6, 0x9ff2ff);
            c.box(x - 3, y - 4, 6, 8, 0x9ff2ff);
            c.box(x - 2, y - 2, 4, 4, 0xffffff);
        }
        const int fx = (int)(faceX * 6), fy = (int)(faceY * 6);
        c.box(x + fx - 1, y + fy - 1, 3, 3, 0xffe08a);
        const int ex = (int)(-faceX * 10), ey = (int)(-faceY * 10);
        const float flick = 0.5f + 0.5f * sinf(time * 22);
        c.box(x + ex - 2, y + ey - 2, 5, 5, Canvas::mix(0x7a3010, 0xffb040, flick));
    }

    void draw(Canvas &c) const
    {
        paint_stars(c);
        if (state == TITLE) {
            paint_sparks(c);
            char words[48];
            const int titleX = (W - ((int)strlen("SPARK TUG") * 4 - 1) * 6) / 2;
            c.text(titleX + 2, 42 + 2, 6, 0x3a2038, "SPARK TUG");
            c.text(titleX, 42, 6, 0xffd45a, "SPARK TUG");
            c.text(-1, 98, 3, 0x9fe8ff, "GATHER SPARKS  DODGE COMETS");
            c.text(-1, 132, 2, 0xb8c8e8, "MOVE: LEFT STICK   DASH: CROSS");
            c.text(-1, 148, 2, 0xb8c8e8, "PULL SPARKS: R2   PUSH COMETS: L2");
            snprintf(words, sizeof words, "BEST %d", best);
            c.text(-1, 176, 4, 0xa8c0e8, words);
            const float blink = 0.5f + 0.5f * sinf(time * 4);
            c.text(-1, 210, 4, Canvas::mix(0x806030, 0xffe08a, blink), "CROSS: START");
            c.text(-1, 250, 2, 0x707898, "HOLD OPTIONS: LEAVE");
            return;
        }
        if (state == PLAY) {
            paint_sparks(c);
            paint_comets(c);
            paint_tug(c);
            if (flash > 0) {
                const uint32_t edge = Canvas::mix(0x300814, 0xff5060, clampf(flash / 0.3f, 0, 1));
                c.box(0, 0, W, 4, edge); c.box(0, H - 4, W, 4, edge);
                c.box(0, 0, 4, H, edge); c.box(W - 4, 0, 4, H, edge);
            }
            c.box(0, 0, W, 24, 0x080a18);
            c.box(0, 24, W, 1, 0x2a3050);
            c.text(8, 6, 3, 0x8fa6cc, "SCORE");
            c.number(73, 6, 3, 0xffe08a, score);
            if (combo > 1) {
                c.text(150, 6, 3, 0xff9b4a, "X");
                c.number(165, 6, 3, 0xffb85a, combo);
            }
            c.text(300, 8, 2, 0x8fa6cc, "BEST");
            c.number(342, 8, 2, 0xa8c0e8, best);
            for (int i = 0; i < HULLS; i++)
                c.box(W - 16 - i * 16, 8, 10, 10, i < hull ? 0xff6a7a : 0x3a2230);
            c.box(0, 248, W, 22, 0x080a18);
            c.box(0, 247, W, 1, 0x2a3050);
            c.text(-1, 254, 2, 0x7a86a8, "MOVE STICK  CROSS DASH  R2 PULL  L2 PUSH");
            return;
        }
        paint_sparks(c);
        c.box(56, 34, 368, 202, 0x120d20);
        c.box(56, 34, 368, 2, 0x9a7430); c.box(56, 234, 368, 2, 0x9a7430);
        c.box(56, 34, 2, 202, 0x9a7430); c.box(422, 34, 2, 202, 0x9a7430);
        char words[48];
        c.text(-1, 52, 5, 0xff6a7a, "TUG LOST");
        snprintf(words, sizeof words, "SCORE %d", score);
        c.text(-1, 104, 4, 0xffe08a, words);
        snprintf(words, sizeof words, "BEST %d", best);
        c.text(-1, 138, 3, 0xa8c0e8, words);
        if (newBest && fmodf(time * 3, 2) < 1.4f)
            c.text(-1, 164, 2, 0xffb14a, "NEW BEST");
        const float blink = 0.5f + 0.5f * sinf(time * 4);
        c.text(-1, 190, 3, Canvas::mix(0x806030, 0xffe08a, blink), "CROSS: TITLE");
        c.text(-1, 214, 2, 0x8e88a8, "HOLD OPTIONS: LEAVE");
    }
};
