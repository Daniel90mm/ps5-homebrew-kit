// What makes the island feel alive, drawn on top of view.h's pictures: weather, hands at work, faces that show a
// mood, and words that sing. Included by view.h, which owns the picture (View).
#pragma once

namespace isle {

// ---- Weather ----
static void mist(View &v, const Game &g, float much)                      // the top 2 bits of the light: 0 to 3
{
    if (much < 0.02f) return;
    const int px_ = (int)g.s.x - v.camX, py = (int)g.s.y - v.camY - 8, drift = (int)(g.time * 5);
    for (int y = 0; y < LOW_H; y++)
        for (int x = 0; x < LOW_W; x++) {
            const float d = std::min(1.0f, ((x - px_) * (x - px_) + (y - py) * (y - py) * 2) / 30000.0f);  // thinner around you
            const int thick = v.cloud[(y + v.camY + drift / 4) >> 2 & 127][(x + v.camX + drift) >> 2 & 127];
            const int deep = std::min(3, (int)(much * (0.35f + 0.65f * d) * (0.7f + thick / 160.0f) * 2.6f + View::dither(x + v.camX, y + v.camY) * 0.95f));
            if (deep > 0) v.light[y][x] = (v.light[y][x] & 63) | deep << 6;
        }
}

static void rain(View &v, const Game &g, const Weather &w)
{
    const int count = (int)(260 * w.rain);
    for (int i = 0; i < count; i++) {
        const float t = g.time * 2.1f + i * 0.37f;
        const int turn_ = (int)t, fall = (int)((t - turn_) * 330);
        const int x = (int)(View::mix(i, turn_) % 620) - 60 + fall / 5, y = fall - 40;
        for (int k = 0; k < 9; k++) if (x + k / 4 >= 0 && y + k >= 0 && x + k / 4 < LOW_W && y + k < LOW_H) v.px[y + k][x + k / 4] = ink(k < 3 ? '7' : k < 8 ? 'f' : 'c');
        const int sx = View::mix(turn_, i) % LOW_W, sy = View::mix(i, turn_ + 9) % LOW_H;    // and where one lands
        if ((t - turn_) < 0.35f) v.dot(sx - 1, sy, ink('f')), v.dot(sx + 1, sy, ink('f')), v.dot(sx, sy - 1, ink('f'));
    }
}

// Rain puddles strictly on walkable, non-dock, non-sand land tiles, with soft expanding ripples.
static void puddles(View &v, const Game &g, const Weather &w)
{
    if (w.rain < 0.08f) return;
    const uint8_t rim = ink('Q'), pool = ink('i'), ring = ink('7');
    const int tx0 = std::max(0, v.camX / TILE), tx1 = std::min(MAP_W - 1, (v.camX + LOW_W) / TILE);
    const int ty0 = std::max(0, v.camY / TILE), ty1 = std::min(MAP_H - 1, (v.camY + LOW_H) / TILE);
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            const uint8_t t = g.world.ground[ty][tx];
            if (!g.world.walkable(tx, ty) || t == DOCK || t == SAND) continue;
            const uint32_t h = View::mix(tx * 13, ty * 7);
            if (h % 11 != 0) continue;
            const int cx = tx * TILE + 4 + (h >> 4) % 8 - v.camX;
            const int cy = ty * TILE + 5 + (h >> 8) % 6 - v.camY;
            const int wx = cx + v.camX, wy = cy + v.camY;
            if (wx < 7 || wy < 3 || wx >= LAND_W_ - 7 || wy >= LAND_H_ - 3 || v.sea[wy][wx] > 0) continue;
            const int rx = 5 + (int)((h >> 12) % 3), ry = 2;
            for (int j = -ry; j <= ry; j++)
                for (int i = -rx; i <= rx; i++) {
                    if (i * i * ry * ry + j * j * rx * rx > rx * rx * ry * ry) continue;
                    const int px_ = cx + i, py = cy + j;
                    if (px_ < 0 || py < 0 || px_ >= LOW_W || py >= LOW_H) continue;
                    if (v.sea[py + v.camY][px_ + v.camX] > 0) continue;
                    const bool edge = (abs(i) == rx || abs(j) == ry);
                    const float d = View::dither(px_ + v.camX, py + v.camY);
                    if (edge ? d < 0.62f : d < 0.18f) continue;
                    v.px[py][px_] = edge ? rim : pool;
                }
            const float ph = fmodf(g.time * 1.4f + (h & 63) / 17.0f, 1.0f);
            const int rr = (int)(ph * rx);
            if (rr > 0 && ph < 0.8f) {
                if (cx - rr >= 0 && cy >= 0 && cx - rr < LOW_W && cy < LOW_H) v.px[cy][cx - rr] = ring;
                if (cx + rr >= 0 && cy >= 0 && cx + rr < LOW_W && cy < LOW_H) v.px[cy][cx + rr] = ring;
                if (rr > 1 && cx >= 0 && cy - 1 >= 0 && cx < LOW_W && cy - 1 < LOW_H) v.px[cy - 1][cx] = ring;
            }
        }
}

// ---- Water reflections & horror surf silhouette ----
static void drawWaterDot(View &v, const Game &g, int sx, int sy, uint8_t c, bool dithered = true)
{
    if (sx < 0 || sy < 0 || sx >= LOW_W || sy >= LOW_H) return;
    const int wx = sx + v.camX, wy = sy + v.camY;
    if (wx < 0 || wy < 0 || wx >= LAND_W_ || wy >= LAND_H_ || v.sea[wy][wx] == 0) return;
    if (g.world.ground[wy / TILE][wx / TILE] == DOCK) return;
    if (dithered && View::dither(wx, wy) > 0.52f) return;
    v.px[sy][sx] = c;
}

static void reflectRect(View &v, const Game &g, int baseX, int baseY, int w, int h, uint8_t c, float amp, float phase, bool skipDither = false)
{
    const int y0 = std::max(0, baseY), y1 = std::min(LOW_H, baseY + h);
    if (y0 >= y1 || baseX + w < -4 || baseX - 4 >= LOW_W) return;
    for (int sy = y0; sy < y1; sy++) {
        const int row = sy - baseY;
        const int wave = (int)lroundf(sinf(g.time * 3.1f + row * 0.55f + phase) * amp);
        const int fade = (row * 3 < h * 2) ? 0 : 1;
        for (int i = 0; i < w; i++) {
            if (fade && ((i + sy) & 1)) continue;
            drawWaterDot(v, g, baseX + i + wave, sy, c, !skipDither);
        }
    }
}

static void reflections(View &v, const Game &g)
{
    const bool night = g.hour() >= 19 || g.hour() < 6.5;
    // Moon / sun shimmer band on deep open water (skip during dead() silence)
    if (!g.dead() && (night || g.hour() < 8.5 || g.hour() > 17)) {
        const uint8_t disk = ink(night ? 'c' : 'Y'), edge = ink(night ? '7' : 'J');
        const int mx = LOW_W * 3 / 4, my = 48 + (night ? 8 : 0);
        for (int j = -14; j <= 14; j += 2) {
            const int sy = my + j;
            if (sy < 0 || sy >= LOW_H) continue;
            const int span = 14 - abs(j) * 3 / 4 + (int)(sinf(g.time * 2.1f + j * 0.6f) * 3);
            const int wave = (int)(sinf(g.time * 1.8f + j * 0.45f) * 4);
            for (int i = -span; i <= span; i++) {
                const int sx = mx + i + wave;
                if (sx < 0 || sx >= LOW_W) continue;
                const int wx = sx + v.camX, wy = sy + v.camY;
                if (wx < 0 || wy < 0 || wx >= LAND_W_ || wy >= LAND_H_ || v.sea[wy][wx] < 16) continue;
                if (View::dither(wx, wy) < (abs(i) < span / 2 ? 0.48f : 0.22f))
                    v.px[sy][sx] = abs(i) < span / 2 ? disk : edge;
            }
        }
    }
    // Houses (lower wall + roof tint when shoreline lies below them)
    static const char ROOF_C[FOLK] = {'Q', 'Z', 'r', 'F', 'D'};
    for (int i = 0; i < FOLK; i++) {
        if (g.s.t.gone == i) continue;
        const int hx = HOUSES[i].x * TILE - v.camX + 2, hy = (HOUSES[i].y + 3) * TILE - v.camY;
        if (hx + 60 < 0 || hx >= LOW_W || hy >= LOW_H || hy + 30 < 0) continue;
        reflectRect(v, g, hx, hy, 60, 12, ink(night ? 'Q' : 'V'), 1.2f, i * 1.7f);
        reflectRect(v, g, hx + 4, hy + 12, 52, 10, ink(ROOF_C[i]), 1.6f, i * 1.7f + 1.0f);
    }
    // Lighthouse tower reflection (red/white stripes + warm lantern glow when lit)
    {
        const int tx = TOWER_AT.x * TILE - v.camX + 16, ty = (TOWER_AT.y + 3) * TILE - v.camY;
        if (tx + 28 >= 0 && tx - 28 < LOW_W && ty < LOW_H && ty + 48 >= 0) {
            for (int r = 0; r < 42; r++) {
                const int sy = ty + r;
                if (sy < 0 || sy >= LOW_H) continue;
                const int half = std::max(8, 22 - r / 5);
                const int wave = (int)lroundf(sinf(g.time * 2.8f + r * 0.4f) * (1.0f + r * 0.04f));
                const uint8_t c = ink((r / 8) % 2 ? 'r' : night ? 's' : 'w');
                for (int k = -half; k <= half; k++) drawWaterDot(v, g, tx + k + wave, sy, c, true);
            }
            if (g.s.won) reflectRect(v, g, tx - 8, ty + 34, 16, 12, ink('Y'), 2.0f, 0.5f, false);
        }
    }
    // Nearby actors (compact flipped silhouettes right under feet)
    const auto reflectActor = [&](float ax, float ay, char shirt, char hair, float phase) {
        const int sx = (int)ax - v.camX - 4, sy = (int)ay - v.camY + 1;
        if (sx + 10 < 0 || sx >= LOW_W || sy >= LOW_H || sy + 14 < 0) return;
        const int wx = std::max(0, std::min(LAND_W_ - 1, (int)ax));
        const int wy = std::max(0, std::min(LAND_H_ - 1, (int)ay + 6));
        const bool nearWater = v.sea[wy][wx] > 0 || (wy + 12 < LAND_H_ && v.sea[wy + 12][wx] > 0) || (wx + 12 < LAND_W_ && v.sea[wy][wx + 12] > 0);
        if (!nearWater) return;
        reflectRect(v, g, sx, sy, 8, 7, ink(shirt), 1.0f, phase, true);
        reflectRect(v, g, sx + 1, sy + 7, 6, 5, ink(hair), 1.4f, phase + 0.9f, true);
    };
    reflectActor(g.s.x, g.s.y, LOOKS[FOLK].shirt, LOOKS[FOLK].hair, 0.0f);
    for (int i = 0; i < FOLK; i++)
        if (!g.inside(i)) reflectActor(g.folk[i].x, g.folk[i].y, LOOKS[i].shirt, LOOKS[i].hair, i * 1.1f);
    if (g.otherWho >= 0) reflectActor(g.other.x, g.other.y, LOOKS[g.otherWho].shirt, LOOKS[g.otherWho].hair, 2.7f);
    // Horror gem: at night (dead()), if the Entity is within 140px of water, draw its tall stretched
    // rippled silhouette in the surf even while its body is veiled in fog.
    if (g.dead() && g.thing.on) {
        int bestX = -1, bestY = -1;
        float bestD2 = 140.0f * 140.0f;
        const int gx = (int)g.thing.x, gy = (int)g.thing.y;
        const int minX = std::max(0, gx - 140), maxX = std::min(LAND_W_ - 1, gx + 140);
        const int minY = std::max(0, gy - 140), maxY = std::min(LAND_H_ - 1, gy + 140);
        for (int wy = minY; wy <= maxY; wy += 12)
            for (int wx = minX; wx <= maxX; wx += 12) {
                const uint8_t d = v.sea[wy][wx];
                if (d < 6 || d > 44) continue;
                const float dx = wx - gx, dy = wy - gy, d2 = dx * dx + dy * dy;
                if (d2 < bestD2) bestD2 = d2, bestX = wx, bestY = wy;
            }
        if (bestX >= 0) {
            const int sx = bestX - v.camX, sy = bestY - v.camY;
            const uint8_t darkInk = ink('N'), halo = ink('3');
            for (int r = 0; r < 54; r++) {
                const int py = sy + r - 12;
                if (py < 0 || py >= LOW_H) continue;
                const int wave = (int)lroundf(sinf(g.time * 4.2f + r * 0.35f) * (1.2f + r * 0.05f));
                const int half = r < 10 ? 4 : r < 30 ? 3 + (r < 18 ? 2 : 0) : 2;
                for (int k = -half - 1; k <= half + 1; k++)
                    drawWaterDot(v, g, sx + k + wave, py, abs(k) <= half ? darkInk : halo, false);
                if ((r % 12 == 0) && (r > 6)) {
                    drawWaterDot(v, g, sx - half - 2 + wave, py, ink('7'), false);
                    drawWaterDot(v, g, sx + half + 2 + wave, py, ink('7'), false);
                }
                if (r == 5 && fmodf(g.time, 4.7f) > 0.25f) {
                    drawWaterDot(v, g, sx - 2 + wave, py, ink('W'), false);
                    drawWaterDot(v, g, sx + 2 + wave, py, ink('W'), false);
                }
            }
        }
    }
}

// Player footprint ring buffer (sand or wet ground, fading over 18s) + morning monster tracks.
static void playerPrints(View &v, const Game &g)
{
    const uint8_t sandFresh = ink('0'), sandWorn = ink('8'), wetFresh = ink('d'), wetWorn = ink('v');
    for (const Print &p : g.prints) {
        if (p.age >= 18.0f) continue;
        const float fade = 1.0f - p.age / 18.0f;
        const int off = p.left ? -2 : 2;
        const int ox = p.dir <= 1 ? off : 0, oy = p.dir >= 2 ? off : 0;
        const int sx = (int)p.x + ox - v.camX, sy = (int)p.y + oy - v.camY;
        if (sx < 1 || sy < 1 || sx >= LOW_W - 1 || sy >= LOW_H - 1) continue;
        if (View::dither(sx + v.camX, sy + v.camY) > fade) continue;
        const int tx = std::max(0, std::min(MAP_W - 1, (int)p.x / TILE));
        const int ty = std::max(0, std::min(MAP_H - 1, (int)p.y / TILE));
        const bool sand = g.world.ground[ty][tx] == SAND;
        const uint8_t c = sand ? (fade > 0.45f ? sandFresh : sandWorn) : (fade > 0.45f ? wetFresh : wetWorn);
        v.px[sy][sx] = c;
        v.px[sy][sx + (p.dir >= 2 ? 1 : 0)] = c;
        v.px[sy + (p.dir <= 1 ? 1 : 0)][sx] = c;
    }
    // Morning monster tracks toward the hull or blamed villager doorstep.
    if (!g.dead() && g.hour() < 12 && (g.s.nights > 0 || (g.s.t.blamed >= 0 && g.s.t.blamed < FOLK))) {
        const Spot start = {31, 40};
        const Spot goal = (g.s.t.blamed >= 0 && g.s.t.blamed < FOLK) ? doorstep(g.s.t.blamed) : HULL;
        const float x0 = Game::centre(start.x), y0 = Game::centre(start.y);
        const float x1 = Game::centre(goal.x), y1 = Game::centre(goal.y);
        const float dx = x1 - x0, dy = y1 - y0, dist = std::max(1.0f, hypotf(dx, dy));
        const int steps = std::min(42, (int)(dist / 9.0f));
        const float nx = -dy / dist, ny = dx / dist;
        const uint8_t sole = ink('b'), toe = ink('d');
        for (int i = 0; i <= steps; i++) {
            const float f = i / (float)std::max(1, steps), side = (i & 1) ? 3.0f : -3.0f;
            const int wx = (int)(x0 + dx * f + nx * side), wy = (int)(y0 + dy * f + ny * side);
            const int tx = wx / TILE, ty = wy / TILE;
            if (!g.world.walkable(tx, ty) || g.world.ground[ty][tx] == DOCK) continue;
            if (wx < 0 || wy < 0 || wx >= LAND_W_ || wy >= LAND_H_ || v.sea[wy][wx] > 0) continue;
            const int sx = wx - v.camX, sy = wy - v.camY;
            if (sx < 2 || sy < 3 || sx >= LOW_W - 2 || sy >= LOW_H - 2) continue;
            v.box(sx - 1, sy - 2, 2, 5, 'b');
            v.px[sy - 3][sx - 1] = toe;
            v.px[sy - 3][sx + 1] = toe;
            v.px[sy - 2][sx] = sole;
        }
    }
}

// Volumetric rotating lighthouse beam painted into v.light[][], casting soft shadow streaks behind
// houses/trees and glittering on water. Sputters dimly in amber before repair (!s.won).
static void lighthouseBeam(View &v, const Game &g)
{
    const float ox = TOWER_AT.x * TILE - v.camX + 16, oy = (TOWER_AT.y + 3) * TILE - v.camY - 104;
    if (!g.s.won) {
        if (!g.dark() && !g.dead() && g.hour() < 18) return;
        const uint32_t stutter = View::mix((int)(g.time * 7), 19) % 10;
        const float pulse = stutter < 2 ? 0.14f : (0.28f + 0.12f * sinf(g.time * 5.3f));
        const float a = g.time * 0.45f + sinf(g.time * 1.9f) * 0.2f;
        const float ux = cosf(a), uy = sinf(a) * 0.6f, n = std::max(0.001f, hypotf(ux, uy));
        const float dx = ux / n, dy = uy / n;
        v.glow((int)ox, (int)oy, 18, pulse + 0.12f);
        for (int r = 10; r < 96; r += 2) {
            const int half = r / 8;
            for (int w = -half; w <= half; w++) {
                const int px_ = (int)(ox + dx * r - dy * w), py = (int)(oy + dy * r + dx * w);
                if (px_ >= 0 && py >= 0 && px_ < LOW_W && py < LOW_H)
                    v.shine(px_, py, (1.0f - r / 96.0f) * pulse * (1.0f - abs(w) / (float)(half + 1)));
            }
        }
        return;
    }
    const float a = g.time * 0.85f;
    const float gain = g.dark() ? 1.15f : 0.32f;
    const int MAX_R = 420;
    const float HALF_CONE = 0.21f;  // wide golden cone (~24 deg full width)
    const int SLICES = 40;
    const uint8_t spark = ink(g.dark() ? 'Y' : 'f');
    for (int side = 0; side < 2; side++) {
        const float baseA = a + side * 3.14159265f;
        float occ[SLICES];
        float occSoft[SLICES];
        for (int s = 0; s < SLICES; s++) {
            const float rel = -HALF_CONE + (2.0f * HALF_CONE) * s / (SLICES - 1);
            const float ra = baseA + rel;
            const float ux = cosf(ra), uy = sinf(ra) * 0.6f, n = std::max(0.001f, hypotf(ux, uy));
            const float rdx = ux / n, rdy = uy / n;
            occ[s] = MAX_R;
            occSoft[s] = 1.0f;
            for (int r = 34; r < MAX_R; r += 10) {
                const int wx = (int)(ox + v.camX + rdx * r), wy = (int)(oy + v.camY + rdy * r);
                const int tx = wx / TILE, ty = wy / TILE;
                if (!g.world.inside(tx, ty)) break;
                const uint8_t t = g.world.ground[ty][tx];
                if (t == HOUSE) { occ[s] = (float)r; occSoft[s] = 0.22f; break; }
                if (t == TREETILE) { occ[s] = (float)r; occSoft[s] = 0.45f; break; }
            }
        }
        // Compute tight screen-space triangle bbox
        const float lA = baseA - HALF_CONE, rA = baseA + HALF_CONE;
        const float ldx = cosf(lA), ldy = sinf(lA) * 0.6f, ln = std::max(0.001f, hypotf(ldx, ldy));
        const float rdx = cosf(rA), rdy = sinf(rA) * 0.6f, rn = std::max(0.001f, hypotf(rdx, rdy));
        const float cdx = cosf(baseA), cdy = sinf(baseA) * 0.6f, cn = std::max(0.001f, hypotf(cdx, cdy));
        const float ex = cdx / cn, ey = cdy / cn;
        const float pxv = -ey, pyv = ex;
        const float x1 = ox + ldx / ln * MAX_R, y1 = oy + ldy / ln * MAX_R;
        const float x2 = ox + rdx / rn * MAX_R, y2 = oy + rdy / rn * MAX_R;
        const int bx0 = std::max(0, (int)std::min({ox, x1, x2}));
        const int bx1 = std::min(LOW_W - 1, (int)std::max({ox, x1, x2}));
        const int by0 = std::max(0, (int)std::min({oy, y1, y2}));
        const int by1 = std::min(LOW_H - 1, (int)std::max({oy, y1, y2}));
        const float slope = tanf(HALF_CONE) * 0.85f;
        for (int sy = by0; sy <= by1; sy++) {
            const float vy = sy - oy;
            for (int sx = bx0; sx <= bx1; sx++) {
                const float vx = sx - ox;
                const float along = vx * ex + vy * ey;
                if (along < 12 || along > MAX_R) continue;
                const float across = vx * pxv + vy * pyv;
                const float maxW = along * slope;
                if (fabsf(across) > maxW) continue;
                const float u = (across / maxW) * 0.5f + 0.5f;
                const int si = std::max(0, std::min(SLICES - 1, (int)(u * SLICES)));
                float att = along > occ[si] ? occSoft[si] : 1.0f;
                const float lvl = (1.0f - along / MAX_R) * (1.0f - fabsf(across) / maxW * 0.85f) * gain * att;
                if (lvl > 0.04f) {
                    v.shine(sx, sy, lvl);
                    if (att > 0.7f && lvl > 0.25f && (View::mix(sx + v.camX, sy + v.camY + (int)(g.time * 5)) & 31) == 0) {
                        const int wx = sx + v.camX, wy = sy + v.camY;
                        if (wx >= 0 && wy >= 0 && wx < LAND_W_ && wy < LAND_H_ && v.sea[wy][wx] > 4)
                            v.px[sy][sx] = spark;
                    }
                }
            }
        }
    }
}

static void gusts(View &v, const Game &g, const Weather &w)                // leaves on the wind
{
    for (int i = 0; i < (int)(26 * (w.wind - 0.3f)); i++) {
        const float t = g.time * (150 + i % 5 * 26) + i * 97;
        const int x = (int)t % (LOW_W + 40) - 20, y = (int)(View::mix(i, (int)t / (LOW_W + 40)) % LOW_H + sinf(g.time * 3 + i) * 9);
        const uint8_t c = ink("1JqH"[i % 4]);
        v.dot(x, y, c), v.dot(x + 1, y + ((int)(g.time * 12 + i) & 1), c);
        if (i % 2) for (int k = 4; k < 22; k++) if ((k + i) % 3) v.dot(x - k, y + 5, ink('f'));
    }
}

static void glitter(View &v, const Game &g)                                // the sun, or the moon, on the water
{
    const double h = g.hour();
    if (g.dead()) return;
    const char c = h < 6 || h > 20 ? 's' : h > 17 || h < 7.5 ? 'J' : 'f';
    for (int i = 0; i < 120; i++) {
        const float t = g.time * 0.8f + i * 0.619f;
        const int k = (int)t, wide = LOW_W + 200;                     // a place on the sea, repeated every wide by LOW_H: walking doesn't move it
        const int x = v.camX + ((int)(View::mix(i, k) % 1021 * 7 + i) % wide + wide - v.camX % wide) % wide;
        const int y = v.camY + ((int)(View::mix(k, i) % LOW_H) + LOW_H - v.camY % LOW_H) % LOW_H;
        if (x >= v.camX + LOW_W || v.sea[y][x] < 9) continue;
        const int half = (int)(3 * sinf((t - k) * 3.14159f));
        for (int j = -half; j <= half; j++) if (x + j >= v.camX && x + j < v.camX + LOW_W && v.sea[y][x + j] > 8) v.dot(x + j - v.camX, y - v.camY, ink(c));
    }
}

// ---- Hands at work ----
static void bench_(View &v, int x, int y)
{
    v.box(x - 13, y - 8, 26, 2, '0'), v.box(x - 13, y - 5, 26, 2, 'b'), v.box(x - 13, y - 3, 26, 1, 'd');
    for (int k : {-12, 10}) v.box(x + k, y - 2, 2, 4, 'd');
}
static void work(View &v, const Game &g, int who, int x, int y)
{
    const Actor &a = g.folk[who];
    if (a.act != B_WORK || a.moving || g.screen == ENDING) return;
    const float t = g.time / WORK_BEAT[who], part = t - floorf(t);
    const int beat = (int)t;
    if (who == MIRA) {                                                     // a net over her knees, and the needle
        for (int j = 0; j < 8; j++)
            for (int i = 0; i < 17; i++) if ((i + j) % 4 == 0 || (i - j + 32) % 4 == 0) v.dot(x - 8 + i, y - 5 + j + (i > 12 ? (i - 12) / 2 : 0), ink('f'));
        const int in = (int)(sinf(part * 6.283f) * 4);
        v.box(x + in - 1, y - 6 - abs(in) / 2, 2, 2, 'k'), v.dot(x + in + 2, y - 7 - abs(in) / 2, ink('c'));
    } else if (who == OTTO) {                                              // three blows, and a look at it
        const bool strikes = beat % 5 < 3, down = strikes && part < 0.35f;
        const int hx = x + 7, hy = y - (down ? 9 : strikes ? 19 : 12);
        v.box(x + 5, hy + 3, 2, 2, 'j'), v.box(hx, hy, 2, 5, 'b'), v.box(hx - 1, hy - 2, 5, 3, 'v'), v.box(hx - 1, hy - 2, 5, 1, 't');
        if (down) for (int k = 0; k < 6; k++) v.dot(hx + 4 + (int)(View::mix(k, beat) % 11 * (0.4f + part * 2)) - 3, hy - (int)(View::mix(beat, k) % 8 * (0.5f + part * 2)), ink('Y'));
    } else if (who == BEA) {                                               // sweeping what the wind brought
        const int s = beat % 6 < 4 ? (int)(sinf(part * 6.283f) * 5) : 0;
        for (int k = 0; k < 14; k++) v.dot(x - 4 + s * k / 14 - k / 4, y - 13 + k, ink('b')), v.dot(x - 3 + s * k / 14 - k / 4, y - 13 + k, ink('d'));
        v.box(x - 10 + s, y, 6, 3, 'y'), v.box(x - 10 + s, y + 2, 6, 1, 'o');
        if (s > 3) v.dot(x - 13, y + 1, ink('0')), v.dot(x - 15, y - 1, ink('T'));
    } else if (who == STEN) {                                              // coffee, and the horizon
        const bool drinks = beat % 4 == 1;
        const int cy = drinks ? y - 12 : y - 6;
        v.box(x + 2, cy, 4, 3, 'c'), v.dot(x + 6, cy + 1, ink('c')), v.box(x + 1, cy + 2, 2, 2, 'k');
        if (!drinks) for (int k = 0; k < 5; k++) if (k % 2 == (int)(g.time * 3) % 2) v.dot(x + 3 + (int)lroundf(sinf(g.time * 2 + k) * 1.2f), cy - 2 - k, ink('w'));
    } else if (who == PIP) {                                               // a look through the spyglass, a salute
        if (beat % 6 < 3) v.box(x + (a.face == 2 ? -13 : 3), y - 11, 10, 2, 'd'), v.box(x + (a.face == 2 ? -14 : 12), y - 12, 2, 4, 'y');
        else if (beat % 6 == 4) v.box(x + 4, y - 13, 3, 2, 'j'), v.box(x + 6, y - 11, 2, 4, 'y');
    }
}

// ---- Words that sing ----
// Letters before 'now' have been sung; those after wait.
static void sung(View &v, const std::string &s, int x, int y, float now, char color, char lit, int columns)
{
    Read r;
    read(s, r);
    size_t from = 0, end = 0;
    for (int i = 0, line = -1; i < r.n; i++) {
        if ((size_t)i == end) {                                            // the next line, broken where View::wrap breaks it
            while (s[i] == ' ' && i + 1 < r.n) i++;
            from = i, end = std::min(s.size(), from + columns), line++;
            const size_t space = end < s.size() ? s.rfind(' ', end) : std::string::npos;
            if (space != std::string::npos && space > from) end = space;
        }
        if (line > 1) return;
        const bool done = now < 0 || i <= now, here = now >= 0 && i <= now && i > now - 4;
        v.text(&s[i], 1, x + (int)(i - from) * 6, y + line * 12 + 1, here ? lit : done ? color : 'E');
    }
}

// A word that hangs in the dark, thinner the older it is.
static void ghost(View &v, const char *s, int n, int x, int y, char color, float solid)
{
    for (int i = 0; i < n; i++, x += 6) {
        const int c = (unsigned char)s[i];
        const char *glyph = FONT[c >= 32 && c < 127 ? c - 32 : 0];
        for (int k = 0; k < 35; k++)
            if (glyph[k / 5 * 6 + k % 5] == '#' && View::dither(x + k % 5, y + k / 5) < solid) v.dot(x + k % 5, y + k / 5, ink(color));
    }
}

// What you said comes out of the dark, syllable by syllable, from where it is sung.
static void singing(View &v, const Game &g)
{
    if (g.singing.beat < 0 || g.screen != PLAY || !g.dead()) return;
    const bool square = g.otherWho >= 0;
    const float dx = (square ? g.other.x : g.thing.x) - g.s.x, dy = (square ? g.other.y : g.thing.y) - g.s.y;
    const float cx = g.s.x - v.camX, cy = g.s.y - v.camY, far = std::max(1.0f, hypotf(dx, dy));
    const std::string &words = g.tuneWords();
    const Tune t = tune(words);
    float began = 0;
    for (int i = 0; i < t.n; began += t.note[i++].beats) {
        const float age = g.singing.beat - began;
        if (age < 0 || age > 5) continue;
        const float from = std::max(24.0f, far - age * 13);                // it drifts to you
        float x = cx + dx / far * from + sinf(age * 1.4f + i * 2) * 5, y = cy + dy / far * from - 30 - t.note[i].degree * 3 - age * 2;
        x = std::max(8.0f, std::min(LOW_W - 40.0f, x)) + i % 3 * 9, y = std::max(30.0f, std::min(LOW_H - 34.0f, y));
        const bool slip = (i * 5 + 2) % t.n < g.slips();
        int a = t.note[i].from, n = t.note[i].to - a;
        ghost(v, &words[a], n, (int)x + (slip ? (int)(g.time * 13) % 3 : 0), (int)y, slip ? 'B' : age < 1 ? 'C' : 'M', (5 - age) / 3);  // orange: not quite right
    }
}

static void whistled(View &v, const Game &g)                               // Kiko's notes
{
    if (g.whistling.beat < 0 || g.screen != PLAY) return;
    const Tune t = tune(g.tuneWords());
    float began = 0;
    for (int i = 0; i < t.n; began += t.note[i++].beats) {
        const float age = g.whistling.beat - began;
        if (age < 0 || age > 4) continue;
        const int x = (int)g.kiko.x - v.camX + (g.kiko.left ? -1 : 1) * (int)(9 + age * 9), y = (int)g.kiko.y - v.camY - t.note[i].degree * 2 - (int)(age * 3);
        if (View::dither(i, i / 2) > (4 - age) / 2) continue;
        v.box(x, y, 3, 2, 'Y'), v.box(x + 2, y - 5, 1, 5, 'Y');
        if (t.note[i].beats == 1) v.dot(x + 3, y - 4, ink('Y')), v.dot(x + 4, y - 3, ink('Y'));
    }
}

// ---- The right page of the journal: the island, and your tune ----
static void map(View &v, const Game &g, int x, int y)
{
    v.box(x - 2, y - 2, LAND_W_ / 8 + 4, LAND_H_ / 8 + 4, 'd');
    for (int j = 0; j < LAND_H_ / 8; j++)
        for (int i = 0; i < LAND_W_ / 8; i++) v.dot(x + i, y + j, v.land[j * 8 + 4][i * 8 + 4]), v.light[y + j][x + i] = 13;
    const auto spot = [&](float wx, float wy, char c, int size) { v.box(x + (int)wx / 8 - size / 2, y + (int)wy / 8 - size / 2, size, size, c); };
    for (int i = 0; i < FOLK; i++) spot(HOUSES[i].x * TILE + 32, HOUSES[i].y * TILE + 24, 'N', 6), spot(HOUSES[i].x * TILE + 32, HOUSES[i].y * TILE + 24, 'B', 4);
    spot(TOWER_AT.x * TILE + 16, TOWER_AT.y * TILE + 16, 'N', 8), spot(TOWER_AT.x * TILE + 16, TOWER_AT.y * TILE + 16, g.s.won ? 'Y' : 'W', 6);
    for (int i = 0; i < FOLK; i++)
        if (g.s.facts & F_MET << i && !g.late()) {                         // people you know, by their first letter
            const int px_ = x + (int)g.folk[i].x / 8, py = y + (int)g.folk[i].y / 8;
            v.box(px_ - 3, py - 4, 7, 9, 'N'), v.text(g.heardOf(1 << i) ? NAME[i] : "?", 1, px_ - 2, py - 3, 'C');
        }
    if ((int)(g.time * 3) % 3) spot(g.s.x, g.s.y, 'N', 5), spot(g.s.x, g.s.y, 'Y', 3);
}
static void staff(View &v, const Game &g, int x, int y)
{
    v.text("What you said last", 18, x, y, 'M');
    const std::string words = g.tuneWords();
    if (g.s.heard.empty()) { v.wrap("Nothing yet. Talk to somebody.", x, y + 14, 21, 'E'); return; }
    for (int i = 0; i < 5; i++) v.box(x, y + 17 + i * 5, 128, 1, 'E');
    const Tune t = tune(words);
    int at = 0;
    for (int i = 0; i < t.n; at += t.note[i++].beats) {
        const int nx = x + 5 + at * 118 / std::max(8, t.beats), ny = y + 37 - t.note[i].degree * 5 / 2;
        v.box(nx, ny - 1, 4, 3, 'Y'), v.box(nx + 3, ny - 9, 1, 9, 'Y');
        if (t.note[i].beats == 1) v.box(nx + 4, ny - 9, 2, 1, 'Y'), v.dot(nx + 5, ny - 8, ink('Y'));
    }
    v.wrap(words, x, y + 47, 21, 'C', 1 << 30, 3);
}

}  // namespace isle
