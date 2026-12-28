// The pictures of the introduction: a harbour, the ship, the lighthouse and its island, the skipper, you and Kiko, all modelled
// from solids (paint.h) and lit by the lamps and the sky of their scene. intro.h puts the words on them. No game here.
#pragma once
#include "paint.h"

namespace isle {
namespace paint {

enum Scene { S_QUAY, S_KIKO, S_NIGHT, S_BRIDGE, S_STORM, S_ROCK, S_DECK, S_BOAT, SCENES };

// ---- Who and what ----
enum Mind { EASY, GLAD, STARTLED, SCARED, STRAINED };
struct Face { V3 skin, hair; int mind = EASY; float open = 0, lids = 0, gazeX = 0, gazeY = 0; bool cap = false, beard = false, fringe = false, wet = false; };

// A head, 0.3 m from chin to crown, its middle at the origin of the frame, looking along z.
static void head(Model &m, const Face &a)
{
    const V3 flush = mix(a.skin, rgb(0xC4553F), 0.45f);
    const float shine = a.wet ? 0.55f : 0.16f;
    const int skin = m.mat(a.skin, shine, PLAIN, {}, 0, 0.9f), cheek = m.mat(flush, shine, PLAIN, {}, 0, 0.9f), hair = m.mat(a.hair, 0.10f, HAIR, a.hair * (a.beard ? 0.30f : 0.45f));
    const float young = a.beard ? 0 : 1, big = 0.0225f + 0.0035f * young;  // larger eyes and a smaller nose
    const int white = m.mat(rgb(0xEDE8DC), 0.9f, PLAIN, {}, 0, 0.3f), iris = m.mat(rgb(a.beard ? 0x4C7F93 : 0x5A3A22), 0.95f), black = m.mat(rgb(0x0A0808), 1.0f), mouth = m.mat(rgb(0x3A1013), 0.4f), teeth = m.mat(rgb(0xE8DFCB), 0.5f);
    m.melt = 0;
    m.egg({0, 0.025f, -0.008f}, {0.103f, 0.128f, 0.118f}, skin);
    m.melt = 0.035f;
    m.egg({0, -0.075f, 0.022f}, {0.072f, 0.068f, 0.078f}, skin);
    for (int s : {-1, 1}) m.egg({s * 0.052f, -0.030f, 0.068f}, {0.034f, 0.030f, 0.034f}, cheek);
    m.melt = 0.010f;
    if (young > 0) m.pill({0, 0.024f, 0.104f}, {0, -0.020f, 0.120f}, 0.010f, 0.0145f, skin);
    else m.pill({0, 0.030f, 0.108f}, {0, -0.018f, 0.136f}, 0.013f, 0.020f, skin);
    for (int s : {-1, 1}) m.egg({s * (0.018f - 0.005f * young), -0.022f, 0.122f - 0.012f * young}, {0.011f, 0.009f, 0.011f}, skin);
    m.melt = 0.006f;
    for (int s : {-1, 1}) m.egg({s * 0.104f, 0.002f, -0.012f}, {0.016f, 0.034f, 0.022f}, cheek);
    // The eyes sit in sockets; the lids come down with 'lids', and stand far open when somebody is scared.
    const float wide = a.mind == SCARED ? 1.32f : a.mind == STARTLED ? 1.22f : a.mind == STRAINED ? 0.95f : 1;
    const float shut = a.mind == GLAD ? std::max(0.34f, a.lids) : a.mind == STRAINED ? std::max(0.12f, a.lids) : a.lids;
    m.melt = 0;
    for (int s : {-1, 1}) {
        const V3 c = {s * 0.043f, 0.018f, 0.088f};
        const float r = big * (0.86f + 0.14f * wide);
        m.egg(c, {r * 1.12f, r * wide, r}, white);
        const float gx = a.gazeX * 0.011f, gy = a.gazeY * 0.009f;
        m.egg({c.x + gx, c.y + gy, c.z + r * 0.86f}, {0.0112f + 0.002f * young, 0.0118f + 0.002f * young, 0.0062f}, iris);
        m.egg({c.x + gx, c.y + gy, c.z + r * 0.90f + 0.0024f}, {0.0058f, 0.0062f, 0.0050f}, black);
        m.ball({c.x + gx - 0.0045f, c.y + gy + 0.0055f, c.z + r * 0.90f + 0.0066f}, 0.0026f, m.mat(rgb(0xFFFFFF), 1, PLAIN, {}, 0.12f));
        const float up = big * wide * (1 - shut) * 0.98f;
        m.egg({c.x, c.y + up + 0.0125f, c.z - 0.0025f}, {0.0285f, 0.0205f, 0.0275f}, skin);          // the upper lid
        m.egg({c.x, c.y - big * wide * (1 - shut * 0.55f) - 0.0125f, c.z - 0.004f}, {0.0270f, 0.0170f, 0.0225f}, skin);
        // Brows: up in the middle when scared, all the way up when startled, down and together when straining.
        const float lift = 0.006f * young, in = lift + (a.mind == SCARED ? 0.024f : a.mind == STARTLED ? 0.022f : a.mind == STRAINED ? 0.012f : a.mind == GLAD ? 0.013f : 0);
        const float out = lift + (a.mind == SCARED ? 0.002f : a.mind == STARTLED ? 0.010f : a.mind == STRAINED ? -0.004f : a.mind == GLAD ? -0.002f : 0);
        const float bushy = a.beard ? 0.0105f : 0.0058f;
        m.pill({s * 0.019f, 0.052f + in, 0.112f}, {s * 0.045f, 0.057f + (in + out) * 0.6f, 0.108f}, bushy, bushy, hair);
        m.pill({s * 0.045f, 0.057f + (in + out) * 0.6f, 0.108f}, {s * 0.073f, 0.050f + out, 0.088f}, bushy, bushy * 0.6f, hair);
        if (a.mind == SCARED || a.mind == STRAINED) m.melt = 0.004f, m.pill({s * 0.007f, 0.060f, 0.112f}, {s * 0.009f, 0.082f, 0.110f}, 0.0035f, 0.002f, cheek), m.melt = 0;
    }
    // The mouth: a line, a smile, or open with the teeth to be seen and its corners drawn down.
    const float my = a.beard ? -0.072f : -0.070f, mz = 0.096f;
    const float gape = a.open + (a.mind == SCARED ? 0.42f : a.mind == STARTLED ? 0.30f : 0);
    if (gape > 0.05f) {
        const float half = a.mind == SCARED || a.mind == STRAINED ? 0.031f : 0.024f, tall = 0.007f + 0.019f * std::min(1.0f, gape);
        m.melt = 0.006f, m.egg({0, my, mz - 0.002f}, {half + 0.008f, tall + 0.008f, 0.012f}, cheek), m.melt = 0;
        m.egg({0, my, mz + 0.007f}, {half, tall, 0.0085f}, mouth);
        m.block({0, my + tall * 0.62f, mz + 0.0105f}, {half * 0.62f, tall * 0.18f, 0.002f}, 0.002f, teeth);
        if (a.mind == SCARED || a.mind == STRAINED) {
            m.block({0, my - tall * 0.66f, mz + 0.009f}, {half * 0.50f, tall * 0.13f, 0.002f}, 0.002f, teeth);
            for (int s : {-1, 1}) m.pill({s * half * 0.92f, my - 0.002f, mz + 0.003f}, {s * (half + 0.005f), my - 0.011f, mz - 0.003f}, 0.0030f, 0.002f, mouth);
        }
    } else for (int s : {-1, 1}) {
        const float up = a.mind == GLAD ? 0.012f : a.mind == STRAINED || a.mind == SCARED ? -0.008f : 0.001f;
        m.pill({0, my, mz + 0.007f}, {s * 0.016f, my + up * 0.25f, mz + 0.004f}, 0.0032f, 0.0032f, mouth), m.pill({s * 0.016f, my + up * 0.25f, mz + 0.004f}, {s * 0.031f, my + up, mz - 0.007f}, 0.0032f, 0.0024f, mouth);
    }
    // Hair, beard and cap.
    if (a.beard) {
        m.melt = 0.022f;
        for (int s : {-1, 1}) {
            m.pill({s * 0.093f, 0.000f, 0.022f}, {s * 0.080f, -0.085f, 0.038f}, 0.022f, 0.034f, hair);
            m.pill({s * 0.080f, -0.085f, 0.038f}, {s * 0.022f, -0.130f, 0.072f}, 0.034f, 0.036f, hair);
        }
        m.pill({0, -0.108f, 0.090f}, {0, -0.165f, 0.078f}, 0.032f, 0.022f, hair);
        m.melt = 0.004f;
        for (int s : {-1, 1}) m.pill({s * 0.006f, my + 0.028f, 0.121f}, {s * 0.050f, my + 0.010f, 0.098f}, 0.0125f, 0.0075f, hair);
    }
    m.melt = 0.012f;
    if (a.cap) {
        const int wool = m.mat(rgb(0x1D2C3E), 0.12f, CANVAS_, rgb(0x121B28)), band = m.mat(rgb(0x0D1219), 0.35f), peak = m.mat(rgb(0x0B0D11), 0.95f), badge = m.mat(rgb(0xE0B24A), 0.9f);
        m.egg({0, 0.010f, -0.030f}, {0.108f, 0.095f, 0.102f}, hair);
        m.melt = 0;
        m.drum({0, 0.072f, -0.002f}, {0, 0.110f, -0.010f}, 0.117f, 0.119f, band);
        m.melt = 0.015f;
        m.egg({0, 0.132f, -0.010f}, {0.142f, 0.038f, 0.140f}, wool);
        m.melt = 0;
        const Frame was = m.f;
        m.f = m.at({0, 0.070f, 0.105f}, 0, -0.35f);
        m.egg({0, 0, 0.012f}, {0.088f, 0.008f, 0.050f}, peak);
        m.f = was;
        m.egg({0, 0.096f, 0.110f}, {0.017f, 0.014f, 0.008f}, badge);
    } else {
        m.egg({0, 0.062f, -0.022f}, {0.114f, 0.112f, 0.118f}, hair);
        m.egg({0, 0.010f, -0.045f}, {0.110f, 0.100f, 0.090f}, hair);
        if (a.fringe) {                                                    // locks over the brow, blown to one side
            m.melt = 0.024f;
            for (int i = 0; i < 5; i++) m.pill({-0.045f + i * 0.030f, 0.140f, 0.050f - fabsf(i - 1.5f) * 0.008f}, {-0.082f + i * 0.036f, 0.098f - (i % 2) * 0.007f, 0.092f - fabsf(i - 2.2f) * 0.012f}, 0.030f, 0.011f, hair);
            for (int s : {-1, 1}) m.pill({s * 0.098f, 0.070f, 0.030f}, {s * 0.103f, 0.012f, 0.022f}, 0.022f, 0.008f, hair);
        }
        // the face stays free of it
    }
    m.melt = 0;
}

// From the hips up to the neck. The hands go where they are told; places are in the frame of the body, its feet at 0.
struct Body { uint32_t coat, trim; V3 skin; V3 left, right; bool buttons = false, scarf = false, legs = false, wet = false; float hip = 0.92f; };
static void body(Model &m, const Body &b)
{
    const float shine = b.wet ? 0.6f : 0.10f, up = b.hip - 0.92f;
    const int coat = m.mat(rgb(b.coat), shine * 0.5f, b.buttons ? CANVAS_ : KNIT, rgb(b.coat, 0.55f)), trim = m.mat(rgb(b.trim), 0.2f, KNIT, rgb(b.trim, 0.55f)), skin = m.mat(b.skin, 0.2f, PLAIN, {}, 0, 0.8f), brass = m.mat(rgb(0xDDB04E), 0.9f);
    m.melt = 0, m.rough = 0.020f, m.fine = 13;                             // folds in the cloth
    m.egg({0, 1.18f + up, 0}, {0.205f, 0.270f, 0.140f}, coat);
    m.melt = 0.05f;
    m.egg({0, 1.365f + up, -0.010f}, {0.225f, 0.085f, 0.120f}, coat);
    m.egg({0, 0.94f + up, 0}, {0.195f, 0.150f, 0.145f}, coat);
    m.melt = 0, m.rough = 0;
    m.pill({0, 1.38f + up, -0.005f}, {0, 1.50f + up, 0.005f}, 0.058f, 0.052f, skin);
    m.melt = 0.012f;
    if (b.scarf) m.egg({0, 1.435f + up, 0.005f}, {0.098f, 0.048f, 0.094f}, trim);
    else for (int s : {-1, 1}) {                                           // a collar, standing up
        const Frame was = m.f;
        m.f = m.at({s * 0.062f, 1.435f + up, 0.030f}, s * 0.75f, 0, s * -0.30f);
        m.block({0, 0, 0.012f}, {0.050f, 0.050f, 0.004f}, 0.008f, coat);
        m.f = was;
    }
    for (int s : {-1, 1}) {
        const V3 shoulder = {s * 0.205f, 1.355f + up, -0.005f}, hand = s < 0 ? b.left : b.right, mid = (shoulder + hand) * 0.5f;
        const float l = len(hand - shoulder), bend = sqrtf(std::max(0.0f, 0.30f * 0.30f - l * l / 4));
        const V3 elbow = mid + unit(V3{s * 0.55f, -0.75f, -0.35f}) * bend;
        m.melt = 0.03f, m.rough = 0.016f, m.fine = 15;
        m.pill(shoulder, elbow, 0.070f, 0.056f, coat), m.pill(elbow, hand, 0.056f, 0.044f, coat);
        m.melt = 0.004f, m.rough = m.fine = 0;
        const V3 on = unit(hand - elbow);
        m.drum(hand - on * 0.035f, hand + on * 0.005f, 0.050f, 0.052f, trim);
        const V3 over = unit(cross(on, V3{0, 1, 0.2f})), top = cross(over, on);   // a loose fist: a palm, four fingers, a thumb
        m.melt = 0.010f, m.egg(hand + on * 0.038f, {0.034f, 0.034f, 0.034f}, skin), m.melt = 0.003f;
        for (int i = 0; i < 4; i++) {
            const V3 root = hand + on * 0.062f + over * ((i - 1.5f) * 0.0185f) + top * 0.012f;
            m.pill(root, root + on * 0.024f - top * 0.012f, 0.0115f, 0.0110f, skin), m.pill(root + on * 0.024f - top * 0.012f, root + on * 0.010f - top * 0.036f, 0.0110f, 0.0095f, skin);
        }
        m.pill(hand + on * 0.035f - over * (s * 0.030f), hand + on * 0.072f - over * (s * 0.042f) + top * 0.004f, 0.0130f, 0.0105f, skin);
    }
    m.melt = 0;
    if (b.buttons)
        for (int i = 0; i < 4; i++) for (int s : {-1, 1}) m.ball({s * 0.060f, 1.31f - i * 0.085f + up, 0.128f + (i > 1 ? 0.008f : 0) - (i == 0 ? 0.012f : 0)}, 0.0125f, brass);
    if (b.legs) {
        const int cloth = m.mat(rgb(0x3A3F4A), shine, CANVAS_, rgb(0x23262E)), boot = m.mat(rgb(0x2A1C14), 0.5f);
        for (int s : {-1, 1}) {
            m.pill({s * 0.090f, 0.88f + up, 0}, {s * 0.105f, 0.48f, 0.015f}, 0.092f, 0.070f, cloth), m.pill({s * 0.105f, 0.48f, 0.015f}, {s * 0.110f, 0.12f, 0}, 0.070f, 0.060f, cloth);
            m.melt = 0.02f, m.pill({s * 0.110f, 0.16f, 0}, {s * 0.112f, 0.05f, 0}, 0.066f, 0.052f, boot), m.pill({s * 0.112f, 0.045f, 0}, {s * 0.125f, 0.040f, 0.110f}, 0.050f, 0.042f, boot), m.melt = 0;
        }
    }
}

static Face skipperFace(int mind) { Face f; f.skin = rgb(0xC98A62), f.hair = rgb(0xAFA99C), f.mind = mind, f.cap = f.beard = true; return f; }
static Face yourFace(int mind) { Face f; f.skin = rgb(0xDDA077), f.hair = rgb(0x4A2D1B), f.mind = mind, f.fringe = true; return f; }

// Kiko, 0.36 m from his feet to his crown, looking along z. beak: how far it is open; wings: 0 folded, 1 thrown up.
static void parrot(Model &m, float headYaw, float headRoll, float beak, float wings, bool scared, float lids = 0)
{
    const int red = m.mat(rgb(0xD8302B), 0.25f, FEATHERS, rgb(0x8E1720)), yellow = m.mat(rgb(0xF2B632), 0.25f, FEATHERS, rgb(0xB97A1C)), blue = m.mat(rgb(0x2C68C4), 0.3f, FEATHERS, rgb(0x163A7E));
    const int bare = m.mat(rgb(0xF1E7D8), 0.2f, MOTTLE, rgb(0xDCCAB8), 0, 0.5f), horn = m.mat(rgb(0xF08A36), 0.7f), under = m.mat(rgb(0x3A2A24), 0.6f), black = m.mat(rgb(0x070607), 1), eye = m.mat(rgb(0xF4E6A8), 0.9f), foot = m.mat(rgb(0x6E6A66), 0.3f), tongue = m.mat(rgb(0x5A2026), 0.4f);
    const int glint = m.mat(rgb(0xFFFFFF), 1, PLAIN, {}, 0.15f);
    const Frame was = m.f;
    m.melt = 0, m.size = 0.86f;
    m.f = m.at({0, 0.150f, 0}, 0, 0.32f);                                  // the body leans back a little
    m.egg({0, 0, 0}, {0.072f, 0.115f, 0.072f}, red);
    m.melt = 0.04f, m.egg({0, 0.080f, 0.020f}, {0.060f, 0.070f, 0.060f}, red), m.melt = 0;
    for (int s : {-1, 1}) {                                                // red shoulder, a yellow band, blue flight feathers
        const Frame trunk = m.f;
        m.f = m.at({s * 0.058f, 0.060f, -0.012f}, 0, -0.12f - wings * 0.3f, s * (0.10f + wings * 2.15f));
        const float l = 1 + wings * 0.45f, flat = 1 - wings * 0.35f;
        m.egg({s * 0.012f, -0.040f * l, 0}, {0.024f * flat, 0.062f * l, 0.052f}, red);
        m.egg({s * 0.015f, -0.085f * l, -0.010f}, {0.023f * flat, 0.050f * l, 0.050f}, yellow);
        m.egg({s * 0.014f, -0.135f * l, -0.020f}, {0.021f * flat, 0.070f * l, 0.044f}, blue);
        for (int i = 0; i < 3; i++) m.pill({s * 0.014f, -0.13f * l, -0.045f + i * 0.020f}, {s * 0.010f, (-0.215f + i * 0.016f) * l, -0.048f + i * 0.018f}, 0.013f, 0.006f, blue);
        m.f = trunk;
    }
    m.f = was;
    for (int i = 0; i < 3; i++) m.pill({(i - 1) * 0.016f, 0.085f, -0.062f}, {(i - 1) * 0.026f, -0.120f + fabsf(i - 1) * 0.05f, -0.150f}, 0.017f, 0.007f, i == 1 ? red : blue);
    for (int s : {-1, 1}) {
        m.melt = 0.015f, m.pill({s * 0.030f, 0.075f, 0.014f}, {s * 0.030f, 0.028f, 0.020f}, 0.024f, 0.012f, red), m.melt = 0;
        for (int i = -1; i <= 1; i++) m.pill({s * 0.030f, 0.012f, 0.020f}, {s * 0.030f + i * 0.015f, 0.005f, 0.050f}, 0.0085f, 0.006f, foot);
    }
    m.f = m.at({0, 0.292f, 0.036f}, headYaw, 0, headRoll);
    m.egg({0, 0.006f, -0.006f}, {0.060f, 0.062f, 0.068f}, red);
    if (wings > 0.3f || scared) for (int i = -1; i <= 1; i++) m.pill({i * 0.012f, 0.050f, -0.012f}, {i * 0.022f, 0.090f, -0.040f}, 0.012f, 0.004f, red);   // feathers on end
    m.melt = 0.006f;
    for (int s : {-1, 1}) m.egg({s * 0.034f, -0.002f, 0.026f}, {0.024f, 0.034f, 0.032f}, bare);
    m.melt = 0;
    for (int s : {-1, 1}) {
        const V3 c = {s * 0.0465f, 0.012f, 0.032f};
        const float r = scared ? 0.0155f : 0.0135f;
        m.ball(c, r, eye);
        const V3 o = unit(V3{s * 0.80f, 0.05f, 0.60f});
        m.ball(c + o * (r * 0.52f), r * (scared ? 0.60f : 0.76f), black);
        m.ball(c + o * (r * 1.10f) + V3{-0.001f, 0.0045f, 0.0015f}, 0.0024f, glint);
        if (lids > 0) m.ball(c + V3{0, 0.016f * (1 - lids), 0}, r + 0.0022f, bare);
    }
    // The beak: the upper half hooks over the lower one, which drops when he speaks.
    m.pill({0, 0.012f, 0.048f}, {0, 0.004f, 0.086f}, 0.029f, 0.023f, horn);
    m.melt = 0.006f, m.pill({0, 0.004f, 0.086f}, {0, -0.034f, 0.102f}, 0.023f, 0.0065f, horn), m.melt = 0;
    const float drop = beak * 0.030f;
    m.pill({0, -0.020f, 0.048f}, {0, -0.028f - drop, 0.074f - drop * 0.35f}, 0.0165f, 0.0095f, under);
    if (beak > 0.2f) m.pill({0, -0.012f, 0.052f}, {0, -0.016f - drop * 0.55f, 0.074f}, 0.009f, 0.007f, tongue);
    m.f = was, m.size = 1;
}

// The supply ship, 24 m long. Frame: z towards the bow, y up from the keel; she floats at 1.6.
static const float AFLOAT = 1.6f;
static void supplyShip(Model &m)
{
    const V3 rust = rgb(0x7A4326);
    const int side = m.mat(rgb(0x24405A), 0.35f, SHIPSIDE, rust), house = m.mat(rgb(0xE6DCC4), 0.2f, PAINTED, rgb(0xA9805C)), roof = m.mat(rgb(0x7E8B84), 0.25f, PAINTED, rust), wood = m.mat(rgb(0x8A5A34), 0.3f, PLANKS, rgb(0x4B2D1A));
    const int lit = m.mat(rgb(0xFFC766), 0.4f, PLAIN, {}, 1.5f), brass = m.mat(rgb(0xD0A24C), 0.8f), red = m.mat(rgb(0xB9372E), 0.3f, PAINTED, rgb(0x6A2A22)), black = m.mat(rgb(0x15181B), 0.3f), rope = m.mat(rgb(0xB59B6C), 0.05f), wire = m.mat(rgb(0x2B2E31), 0.3f), white = m.mat(rgb(0xF0EADB), 0.3f), green = m.mat(rgb(0x2D5B4A), 0.3f), dark = m.mat(rgb(0x1A2126), 0.8f);
    m.put(HULL, {0, 0, 0}, {2.9f, 3.45f, 12}, 0.13f, 0.95f, side);
    const float deck = 2.5f;
    // The house aft: a room below, the bridge on top of it, and the funnel behind.
    m.block({0, deck + 1.05f, -6.6f}, {1.75f, 1.05f, 2.9f}, 0.06f, house), m.block({0, deck + 2.17f, -6.5f}, {2.05f, 0.05f, 3.25f}, 0.03f, roof);
    m.block({0, deck + 3.25f, -5.2f}, {1.45f, 1.03f, 1.45f}, 0.06f, house), m.block({0, deck + 4.36f, -5.15f}, {1.75f, 0.05f, 1.75f}, 0.04f, roof);
    for (int i = -1; i <= 1; i++) m.block({i * 0.90f, deck + 3.55f, -3.70f}, {0.36f, 0.34f, 0.04f}, 0.02f, lit);
    for (int s : {-1, 1}) {
        for (int i = 0; i < 2; i++) m.block({s * 1.47f, deck + 3.55f, -4.65f - i * 1.05f}, {0.05f, 0.34f, 0.40f}, 0.02f, lit);
        const Frame was = m.f;                                             // portholes and a door in the side
        for (int i = 0; i < 3; i++) {
            m.f = was, m.f = m.at({s * 1.81f, deck + 1.35f, -5.0f - i * 1.55f}, s * 1.5708f);
            if (i == 1) m.block({0, -0.33f, 0}, {0.40f, 0.95f, 0.03f}, 0.03f, wood), m.block({0, -0.33f, -0.01f}, {0.47f, 1.02f, 0.02f}, 0.02f, green), m.ball({0.28f, -0.35f, 0.07f}, 0.05f, brass), m.block({0, 0.22f, 0.045f}, {0.17f, 0.17f, 0.01f}, 0.02f, lit);
            else m.drum({0, 0, -0.06f}, {0, 0, 0.03f}, 0.20f, 0.20f, lit), m.hoop({0, 0, 0.03f}, 0.22f, 0.045f, brass);
        }
        m.f = was;
        for (float z = -9.6f; z <= -3.4f; z += 0.98f) m.pill({s * 2.0f, deck + 2.2f, z}, {s * 2.0f, deck + 3.1f, z}, 0.022f, 0.022f, white);
        m.pill({s * 2.0f, deck + 3.1f, -9.6f}, {s * 2.0f, deck + 3.1f, -3.4f}, 0.026f, 0.026f, white), m.pill({s * 2.0f, deck + 2.7f, -9.6f}, {s * 2.0f, deck + 2.7f, -3.4f}, 0.018f, 0.018f, white);
        // Fenders of old rope along the side.
        for (int i = 0; i < 4; i++) m.pill({s * (2.95f - 0.06f * i), 2.55f, -6.0f + i * 3.6f}, {s * (2.93f - 0.06f * i), 1.95f, -6.0f + i * 3.6f}, 0.17f, 0.17f, rope), m.pill({s * 2.9f, 3.45f, -6.0f + i * 3.6f}, {s * 2.93f, 2.6f, -6.0f + i * 3.6f}, 0.02f, 0.02f, rope);
    }
    m.pill({-2.0f, deck + 3.1f, -9.6f}, {2.0f, deck + 3.1f, -9.6f}, 0.026f, 0.026f, white);
    m.drum({0, deck + 2.1f, -8.1f}, {0, deck + 4.4f, -8.35f}, 0.62f, 0.56f, red), m.drum({0, deck + 4.35f, -8.345f}, {0, deck + 4.95f, -8.41f}, 0.585f, 0.575f, black), m.drum({0, deck + 3.4f, -8.24f}, {0, deck + 3.85f, -8.29f}, 0.625f, 0.61f, white);
    m.hoop(V3{0, deck + 4.3f, -8.35f}, 0.05f, 0.03f, brass);
    for (int s : {-1, 1}) m.melt = 0.05f, m.pill({s * 1.2f, deck + 2.2f, -7.4f}, {s * 1.2f, deck + 2.95f, -7.4f}, 0.13f, 0.13f, roof), m.pill({s * 1.2f, deck + 2.98f, -7.4f}, {s * 1.2f, deck + 3.05f, -7.12f}, 0.16f, 0.22f, roof), m.melt = 0;
    // The small boat, hung up beside the funnel.
    {
        const Frame was = m.f;
        m.f = m.at({1.55f, deck + 2.42f, -8.6f}, 3.1416f);
        m.put(HULL, {0, 0, 0}, {0.62f, 0.62f, 1.75f}, 0.05f, 0.35f, m.mat(rgb(0xB4552F), 0.3f, PLANKS, rgb(0x5E2A18)));
        m.f = was;
        for (float z : {-9.7f, -7.5f}) m.pill({1.2f, deck + 2.2f, z}, {1.75f, deck + 3.6f, z}, 0.04f, 0.04f, white), m.pill({1.75f, deck + 3.6f, z}, {1.95f, deck + 3.5f, z}, 0.04f, 0.035f, white);
    }
    // The hold with what the island needs: crates, sacks, barrels and the post.
    m.block({0, deck + 0.35f, 1.1f}, {1.35f, 0.35f, 2.3f}, 0.05f, wood), m.block({0, deck + 0.74f, 1.1f}, {1.45f, 0.04f, 2.4f}, 0.03f, green);
    m.block({-0.55f, deck + 1.15f, 0.2f}, {0.42f, 0.36f, 0.45f}, 0.02f, wood), m.block({0.50f, deck + 1.06f, 0.5f}, {0.36f, 0.28f, 0.36f}, 0.02f, wood), m.block({-0.35f, deck + 1.05f, 1.5f}, {0.45f, 0.27f, 0.40f}, 0.02f, wood);
    for (int i = 0; i < 3; i++) m.egg({0.35f - i * 0.45f, deck + 1.02f, 2.6f}, {0.30f, 0.26f, 0.40f}, rope);
    for (int s : {-1, 1}) m.drum({s * 1.75f, deck, -2.6f}, {s * 1.75f, deck + 0.85f, -2.6f}, 0.30f, 0.30f, s < 0 ? red : wood);
    // Mast, boom, stays and the lamp at the top.
    m.pill({0, deck, 4.7f}, {0, deck + 7.6f, 4.55f}, 0.14f, 0.07f, wood), m.pill({0, deck + 1.6f, 4.5f}, {0, deck + 4.6f, -0.9f}, 0.085f, 0.055f, wood);
    m.pill({0, deck + 5.6f, 4.6f}, {0, deck + 4.6f, -0.9f}, 0.018f, 0.018f, wire), m.pill({0, deck + 4.6f, -0.9f}, {0, deck + 2.0f, 0.1f}, 0.018f, 0.018f, wire);
    m.pill({0, deck + 7.2f, 4.56f}, {0, deck + 1.9f, 11.4f}, 0.022f, 0.022f, wire), m.pill({0, deck + 7.2f, 4.56f}, {0, deck + 4.6f, -5.0f}, 0.022f, 0.022f, wire);
    for (int s : {-1, 1}) for (int i = 0; i < 2; i++) m.pill({0, deck + 6.4f, 4.58f}, {s * 2.45f, 3.3f, 3.6f + i * 1.3f}, 0.020f, 0.020f, wire);
    m.block({0, deck + 5.9f, 4.58f}, {0.75f, 0.03f, 0.05f}, 0.02f, wood);
    m.ball({0, deck + 7.75f, 4.55f}, 0.13f, lit), m.ball({0, deck + 5.2f, 4.85f}, 0.14f, lit);
    m.pill({0, deck + 4.4f, -5.6f}, {0, deck + 6.3f, -5.7f}, 0.05f, 0.03f, white), m.hoop({0, deck + 5.7f, -5.65f}, 0.32f, 0.03f, white);
    // At the bow: a winch, the anchor and the flagstaff.
    m.drum({-0.55f, deck + 0.75f, 8.0f}, {0.55f, deck + 0.75f, 8.0f}, 0.26f, 0.26f, dark), m.block({0, deck + 0.35f, 8.0f}, {0.75f, 0.35f, 0.30f}, 0.05f, green);
    m.pill({0, 4.3f, 11.5f}, {0, 5.9f, 11.9f}, 0.035f, 0.025f, white);
    for (int s : {-1, 1}) m.pill({s * 1.05f, 3.2f, 9.9f}, {s * 0.92f, 2.4f, 9.95f}, 0.06f, 0.06f, dark), m.pill({s * 1.12f, 2.42f, 9.55f}, {s * 0.68f, 2.42f, 10.35f}, 0.06f, 0.06f, dark);
}

// The island from the sea, 150 m wide, and its lighthouse, 26 m high, on the highest rock. Frame: water at 0.
static const V3 LANTERN = {16, 40.5f, 0};
static void farShore(Model &m)
{
    const int rock = m.mat(rgb(0x6B6F70), 0.12f, ROCKY, rgb(0x3E4347), 0, 1), low = m.mat(rgb(0x50565A), 0.35f, ROCKY, rgb(0x2B3033)), tower = m.mat(rgb(0xEDE6D6), 0.15f, PAINTED, rgb(0xB8AC98)), red = m.mat(rgb(0xB23A30), 0.2f), iron = m.mat(rgb(0x23282C), 0.4f), lamp = m.mat(rgb(0xFFE2A0), 0.3f, PLAIN, {}, 7), wall = m.mat(rgb(0xD8CBB0), 0.1f), roof = m.mat(rgb(0x6D3B2E), 0.1f), tree = m.mat(rgb(0x2C5238), 0.05f, MOTTLE, rgb(0x1B3626));
    m.melt = 9, m.rough = 3.2f;
    m.egg({12, -4, 6}, {46, 20, 34}, rock), m.egg({-34, -5, 10}, {36, 14, 26}, rock), m.egg({50, -6, 4}, {24, 14, 20}, rock);
    m.melt = 3;
    for (int i = 0; i < 16; i++) {                                         // cliffs and stacks of rock along the shore
        const float x = -66 + i * 9.0f, h = 4 + 7 * chance(i, 71), d = 1 - x * x / 6400;
        const Frame was = m.f;
        m.f = m.at({x, h * 0.35f * d, -12 - 8 * d + 6 * chance(i, 72)}, chance(i, 73) * 3, 0.2f * chance(i, 74), 0.35f * (chance(i, 75) - 0.5f));
        m.block({0, 0, 0}, {3.2f + 2.6f * chance(i, 76), h * (0.55f + 0.5f * d), 4}, 1.2f, i % 3 ? rock : low);
        m.f = was;
    }
    m.melt = 0, m.rough = 1.6f;
    for (int i = 0; i < 9; i++) m.egg({-82 + i * 20.0f + 7 * chance(i, 77), 0, -26 + 8 * chance(i, 78)}, {3 + 3 * chance(i, 79), 1.6f + 1.6f * chance(i, 80), 3}, low);
    m.rough = 2.4f;
    for (int i = 0; i < 9; i++) m.egg({-56 + i * 4.9f, 9.0f + 3.6f * chance(i, 81) + i * 0.5f, 6}, {3.6f, 4.6f, 4}, tree);
    m.rough = 0;
    const V3 t = {LANTERN.x, 14.5f, LANTERN.z};
    m.drum(t, t + V3{0, 3, 0}, 4.9f, 4.2f, wall);
    m.drum(t + V3{0, 2, 0}, t + V3{0, 23.0f, 0}, 3.7f, 2.45f, tower), m.drum(t + V3{0, 9.5f, 0}, t + V3{0, 14.0f, 0}, 3.33f, 3.05f, red);
    m.drum(t + V3{0, 23.0f, 0}, t + V3{0, 23.8f, 0}, 3.6f, 3.6f, iron), m.hoop(t + V3{0, 24.8f, 0}, 0.01f, 0.01f, iron);
    m.drum(t + V3{0, 23.8f, 0}, t + V3{0, 24.5f, 0}, 2.2f, 2.2f, tower);
    m.drum(t + V3{0, 24.5f, 0}, t + V3{0, 27.6f, 0}, 1.75f, 1.75f, lamp);
    for (int i = 0; i < 6; i++) { const float a = i * 1.047f; m.pill(t + V3{1.95f * cosf(a), 24.4f, 1.95f * sinf(a)}, t + V3{1.95f * cosf(a), 27.8f, 1.95f * sinf(a)}, 0.16f, 0.16f, iron); }
    m.drum(t + V3{0, 27.6f, 0}, t + V3{0, 29.8f, 0}, 2.6f, 0.4f, red), m.ball(t + V3{0, 30.1f, 0}, 0.45f, iron);
    // The keeper's house and trees behind it: a few roofs, no more is seen from here.
    m.block(t + V3{-11, 0.6f, 1}, {4.2f, 2.4f, 3}, 0.1f, wall), m.drum(t + V3{-15.4f, 3.0f, 1}, t + V3{-6.6f, 3.0f, 1}, 2.9f, 2.9f, roof), m.block(t + V3{-9, 6.0f, 1}, {0.6f, 1.6f, 0.6f}, 0, wall);
}

// ---- The stage: the figures of one scene, made a little at a time ----
struct Piece { Study s; Plate p; };
struct Stage {
    int scene = -1, k = 0;
    std::vector<Piece> piece;
    void clear() { scene = -1; piece.clear(); }
    bool ready() const { for (const Piece &q : piece) if (!q.s.done(q.p)) return false; return scene >= 0; }
    void work(long budget)
    {
        for (Piece &q : piece) {
            if (!q.p.k) q.s.start(q.p, k);
            while (!q.s.done(q.p)) {
                const long before = q.s.spent;
                q.s.work(q.p, budget);
                budget -= q.s.spent - before + 2000;
                if (budget <= 0) return;
            }
            q.s.m.parts.clear(), q.s.m.parts.shrink_to_fit();
        }
    }
};

// What the page tells the picture: seconds since the page began, seconds since the scene began, the game's own clock, who talks.
struct Now { float page, scene, clock; int part; bool talking; };          // part: which page of this scene

static const V3 WARM = rgb(0xFFC27E), MOONLIGHT = rgb(0x9DB9E8), FLASH = rgb(0xC9D8FF);
static float bump(float s, float at, float width) { const float d = (s - at) / width; return d < -1 || d > 1 ? 0 : (1 - d * d) * (1 - d * d); }
static float bolt(float t, float every, int seed)                          // lightning: a flash, a gap, a second flash
{
    const float lap = floorf(t / every), age = t - lap * every - 0.8f * chance((int)lap, seed) * (every - 1);
    return age < 0 || age > 0.7f ? 0 : clamp01(1 - age * 9) + 0.75f * clamp01(1 - fabsf(age - 0.24f) * 11) + 0.25f * clamp01(1 - age * 1.6f);
}
static void strike(Canvas &c, float x, float from, float to, int seed, float much)
{
    float px = x, py = from;
    for (int i = 0; py < to; i++) {
        const float nx = px + (chance(i, seed) - 0.5f) * 22, ny = py + 6 + 9 * chance(i, seed + 1);
        c.line(px, py, nx, ny, 1.1f, V3{1.6f, 1.8f, 2.4f} * much, much);
        if (chance(i, seed + 2) > 0.72f) c.line(nx, ny, nx + (chance(i, seed + 3) - 0.5f) * 46, ny + 16, 0.5f, V3{0.9f, 1.1f, 1.8f} * much, much * 0.7f);
        px = nx, py = ny;
    }
}
static bool speaks(const Now &n) { return n.talking && sinf(n.page * 17) + 0.7f * sinf(n.page * 11.3f + 1) > -0.1f; }
static bool blinks(float t, float shift) { return fmodf(t + shift, 3.7f) < 0.13f; }

static const Eye QUAY = {{0, 2.1f, 0}, 250, 112}, CLOSE = {{0, 0.98f, 0}, 430, 97}, OPEN_SEA = {{0, 4.6f, 0}, 430, 128}, BRIDGE = {{0, 1.62f, 0}, 430, 104}, DECK = {{0, 1.56f, 0}, 400, 98}, ROWING = {{0, 1.70f, 0}, 360, 82};
static constexpr float ISLE_FAR = 430, DIES = 5;       // DIES: seconds into the storm until the light is gone

static void stage(Stage &a, int scene, int k)
{
    a.clear();
    a.scene = scene, a.k = k, a.piece.reserve(12);
    std::vector<Lamp> lamps;
    V3 above, below;
    float room = 0;
    const auto put = [&](const Eye &eye) -> Model & {
        a.piece.emplace_back();
        Study &s = a.piece.back().s;
        s.eye = eye, s.lamps = lamps, s.above = above, s.below = below, s.edge = room;
        return s.m;
    };
    const auto dry = [](Model &m, float level) { m.f = Frame(), m.cut = true, m.block({0, level - 50, 0}, {900, 50, 900}, 0, 0), m.cut = false; };   // only what stands above the water
    const auto shore = [&](float x, float z, float turn) { Model &m = put(OPEN_SEA); m.f = m.at({x, 0, z}, turn); farShore(m); dry(m, 0); };
    const auto shipAt = [&](const Eye &eye, V3 at, float yaw) {
        Model &m = put(eye);
        m.f = m.at(at, yaw);
        const Frame f = m.f;
        supplyShip(m);
        Study &s = a.piece.back().s;
        const auto lamp = [&](V3 p, float much, float soft) { m.f = f; s.lamps.push_back({m.to(p), WARM * much, false, 1, soft, true}); };
        lamp({0, 7.45f, 5.15f}, 3.2f, 3.4f), lamp({0, 6.1f, -3.1f}, 1.8f, 2.6f), lamp({3.2f, 5.0f, -6.6f}, 1.3f, 2.0f), lamp({-3.2f, 5.0f, -6.6f}, 1.3f, 2.0f);
        dry(m, at.y + AFLOAT);
    };
    switch (scene) {
    case S_QUAY: {
        above = rgb(0x6F86B8, 0.42f), below = rgb(0x6B4A45, 0.25f);
        lamps = {{{0.75f, 0.30f, 0.62f}, rgb(0xFF9A5C, 1.5f), true, 2, 0, true}};
        {                                                                  // the town over the water
            Model &m = put(QUAY);
            const uint32_t walls[5] = {0xB9584A, 0xD9A35C, 0xD9CDB2, 0x6F8894, 0xA8694C};
            const int roof = m.mat(rgb(0x4A2E2B), 0.1f), lit = m.mat(rgb(0xFFC766), 0.3f, PLAIN, {}, 1.8f), hill = m.mat(rgb(0x3B4A3C), 0.05f, MOTTLE, rgb(0x2A3630)), wall = m.mat(rgb(0x4C4A4A), 0.1f, ROCKY, rgb(0x2E2E31));
            m.rough = 4, m.egg({-70, -8, 175}, {95, 27, 40}, hill), m.egg({75, -12, 190}, {80, 25, 40}, hill), m.rough = 0;
            m.block({-30, -1.2f, 121}, {80, 1.4f, 4}, 0.2f, wall);
            for (int i = 0; i < 15; i++) {
                const float x = -100 + i * 9.4f + chance(i, 31) * 2, h = 3.2f + 2.8f * chance(i, 32), w = 3.4f + chance(i, 33);
                const int c = m.mat(rgb(walls[hash(i, 34) % 5]), 0.1f, PAINTED, rgb(0x5E5048));
                m.block({x, h - 0.5f, 126}, {w, h, 4}, 0.1f, c);
                const Frame was = m.f;
                m.f = m.at({x, h * 2 - 0.6f, 126}, 0, 0, 0.7854f);
                m.block({0, 0, 0}, {w * 0.72f, w * 0.72f, 4.3f}, 0.05f, roof);
                m.f = was;
                m.block({x + w * 0.4f, h * 2 + w + 0.2f, 126}, {0.45f, 1.2f, 0.45f}, 0, wall);
                for (int j = 0; j < 4; j++) if (chance(i, 35 + j) > 0.35f) m.block({x + (j % 2 ? 1 : -1) * w * 0.45f, 1.4f + (j / 2) * 3.0f, 121.8f}, {0.55f, 0.75f, 0.1f}, 0, lit);
            }
        }
        shipAt(QUAY, {4.2f, -1.7f - AFLOAT, 17.5f}, 1.5708f);
        {                                                                  // the quay, its lamp, and you with your bag
            lamps.push_back({{-3.55f, 3.45f, 6.75f}, WARM * 5.0f, false, 1, 2.0f, true});
            Model &m = put(QUAY);
            const int stone = m.mat(rgb(0x8A8178), 0.30f, STONEWORK, rgb(0x3E3936)), edge = m.mat(rgb(0x6A6158), 0.35f, STONEWORK, rgb(0x2E2A28)), iron = m.mat(rgb(0x20262A), 0.5f), lit = m.mat(rgb(0xFFD58A), 0.3f, PLAIN, {}, 4), wood = m.mat(rgb(0x8F6238), 0.2f, PLANKS, rgb(0x4B2D1A)), rope = m.mat(rgb(0xB59B6C), 0.05f, KNIT, rgb(0x6E5A3A));
            const Frame flat = m.f;
            m.f = m.at({0, 0, 0}, 0, 1.5708f);                             // the paving is a wall that lies down
            m.block({0, -6, -0.35f}, {30, 5.2f, 0.35f}, 0.02f, stone);
            m.f = flat;
            m.block({0, -0.08f, 11.35f}, {30, 0.20f, 0.35f}, 0.05f, edge);
            m.pill({-3.9f, 0, 6.8f}, {-3.9f, 3.3f, 6.8f}, 0.075f, 0.05f, iron), m.pill({-3.9f, 3.3f, 6.8f}, {-3.55f, 3.72f, 6.8f}, 0.04f, 0.04f, iron), m.drum({-3.9f, 0, 6.8f}, {-3.9f, 0.4f, 6.8f}, 0.15f, 0.10f, iron);
            m.drum({-3.55f, 3.58f, 6.8f}, {-3.55f, 3.78f, 6.8f}, 0.30f, 0.05f, iron), m.ball({-3.55f, 3.50f, 6.8f}, 0.13f, lit);
            for (float x : {-1.2f, 6.2f}) m.drum({x, 0, 10.7f}, {x, 0.45f, 10.7f}, 0.18f, 0.15f, iron), m.egg({x, 0.50f, 10.7f}, {0.24f, 0.10f, 0.24f}, iron), m.hoop({x, 0.28f, 10.55f}, 0.05f, 0.05f, rope);
            m.block({3.0f, 0.42f, 8.9f}, {0.55f, 0.42f, 0.45f}, 0.02f, wood), m.block({4.15f, 0.36f, 9.1f}, {0.45f, 0.36f, 0.40f}, 0.02f, wood), m.block({3.2f, 1.14f, 8.95f}, {0.40f, 0.28f, 0.36f}, 0.02f, wood), m.drum({5.2f, 0, 9.0f}, {5.2f, 0.85f, 9.0f}, 0.30f, 0.30f, wood);
            for (int i = 0; i < 3; i++) m.f = m.at({-0.1f, 0.06f + i * 0.09f, 9.6f}, 0, 1.5708f), m.hoop({0, 0, 0}, 0.34f - i * 0.03f, 0.05f, rope), m.f = flat;
            m.f = m.at({-2.35f, 0, 6.5f}, 0.55f);
            Body b;
            b.coat = 0x2F62A0, b.trim = 0xC9503C, b.skin = yourFace(EASY).skin, b.left = {-0.27f, 0.86f, 0.05f}, b.right = {0.27f, 0.86f, 0.06f}, b.scarf = true, b.legs = true;
            const Frame me = m.f;
            body(m, b);
            m.f = me, m.f = m.at({0, 1.62f, 0.02f}, 0.25f);
            head(m, yourFace(EASY));
            m.f = flat, m.f = m.at({-1.45f, 0, 6.45f}, 0.3f);
            const int leather = m.mat(rgb(0x7B4A2A), 0.45f, MOTTLE, rgb(0x55301A)), strap = m.mat(rgb(0x3A2216), 0.4f);
            m.block({0, 0.23f, 0}, {0.30f, 0.12f, 0.10f}, 0.09f, leather);
            for (int s : {-1, 1}) m.block({s * 0.17f, 0.23f, 0}, {0.022f, 0.135f, 0.115f}, 0.08f, strap);
            m.f = m.at({0, 0.42f, 0}), m.hoop({0, 0, 0}, 0.10f, 0.014f, strap);
            m.f = flat;
        }
        for (int i = 0; i < 3; i++) {                                      // Kiko on the wing
            Model &m = put({{0, 0, 0}, 250, 135});
            m.f = m.at({0, -0.15f, 6.2f}, 2.4f, 0.1f);
            parrot(m, 0, 0, 0, i == 0 ? 1.05f : i == 1 ? 0.72f : 0.40f, false);
        }
        break;
    }
    case S_KIKO: {
        above = rgb(0x6F86B8, 0.40f), below = rgb(0x6B4A45, 0.30f);
        lamps = {{{0.7f, 0.35f, 0.65f}, rgb(0xFF8A52, 1.7f), true, 2, 0, true}, {{-0.55f, 2.0f, 0.55f}, WARM * 1.7f, false, 1, 1.0f, true}};
        {
            Model &m = put(CLOSE);
            const int leather = m.mat(rgb(0x8A5230), 0.45f, MOTTLE, rgb(0x5E361E)), strap = m.mat(rgb(0x3A2216), 0.4f), brass = m.mat(rgb(0xDDB04E), 0.9f), wood = m.mat(rgb(0x8F6238), 0.2f, PLANKS, rgb(0x4B2D1A)), tag = m.mat(rgb(0xE9DFC4), 0.1f);
            m.f = m.at({0.40f, 0.545f, 1.45f}, 0.12f);
            m.block({0, 0, 0}, {0.30f, 0.105f, 0.10f}, 0.075f, leather);
            for (int s : {-1, 1}) m.block({s * 0.185f, 0, 0}, {0.022f, 0.118f, 0.115f}, 0.068f, strap), m.block({s * 0.185f, 0.05f, -0.186f}, {0.020f, 0.018f, 0.004f}, 0.004f, brass);
            m.pill({-0.30f, 0.155f, -0.09f}, {0.30f, 0.155f, -0.09f}, 0.009f, 0.009f, brass);
            m.block({0.28f, 0.02f, -0.185f}, {0.030f, 0.045f, 0.003f}, 0.003f, tag), m.pill({0.27f, 0.12f, -0.17f}, {0.28f, 0.06f, -0.185f}, 0.004f, 0.004f, strap);
            m.f = Frame(), m.f = m.at({0.40f, 0.11f, 1.50f});
            m.block({0, 0, 0}, {0.52f, 0.25f, 0.30f}, 0.01f, wood);
        }
        for (int i = 0; i < 4; i++) {                                      // he looks at us, tilts his head, speaks, blinks
            Model &m = put(CLOSE);
            m.f = m.at({0.36f, 0.722f, 1.40f}, i == 0 ? 4.05f : 3.90f);
            parrot(m, i == 0 ? 0.30f : -0.15f, i == 0 ? 0 : 0.30f, i == 2 ? 1 : 0, 0, false, i == 3 ? 1 : 0);
        }
        {
            Model &m = put(CLOSE);
            m.f = m.at({-0.46f, -0.62f, 1.62f}, 2.45f);
            Body b;
            b.coat = 0x2F62A0, b.trim = 0xC9503C, b.skin = yourFace(EASY).skin, b.left = {-0.20f, 0.92f, 0.22f}, b.right = {0.24f, 0.95f, 0.18f}, b.scarf = true;
            body(m, b);
        }
        for (int i = 0; i < 3; i++) {
            Model &m = put(CLOSE);
            m.f = m.at({-0.46f, -0.62f, 1.62f}, 2.45f), m.f = m.at({0, 1.62f, 0.02f}, -0.18f, -0.06f);
            Face f = yourFace(i == 1 ? GLAD : STARTLED);
            f.gazeX = -0.6f, f.gazeY = -0.2f, f.lids = i == 2 ? 1 : 0;
            head(m, f);
        }
        break;
    }
    case S_NIGHT: case S_STORM: {
        const bool storm = scene == S_STORM;
        above = storm ? rgb(0x4A5C78, 0.34f) : rgb(0x5877B0, 0.34f), below = rgb(0x1C2C3E, 0.30f), room = 40;
        lamps = {{storm ? V3{0.35f, 0.75f, -0.45f} : V3{-0.62f, 0.62f, 0.10f}, storm ? FLASH * 2.4f : MOONLIGHT * 0.95f, true, 2, 0, true}};
        shore(storm ? 105 : 118, ISLE_FAR, 0);
        a.piece.back().s.lamps.push_back({V3{(storm ? 105 : 118) + LANTERN.x - 9, LANTERN.y - 3, ISLE_FAR - 9}, WARM * 0.9f, false, 1, 14, false});
        shipAt(OPEN_SEA, storm ? V3{-6.5f, -AFLOAT, 36} : V3{-7.0f, -AFLOAT, 41}, 1.12f);
        break;
    }
    case S_BRIDGE: {
        above = rgb(0x4A5670, 0.16f), below = rgb(0x3A2A20, 0.20f);
        lamps = {{{0.35f, 1.75f, 0.60f}, WARM * 0.9f, false, 1, 1.0f, false}, {{0.30f, 2.12f, 2.25f}, WARM * 3.4f, false, 1, 1.0f, true}, {{0.75f, 0.30f, 0.65f}, MOONLIGHT * 0.55f, true, 2, 0, true}};
        const V3 c = {-0.40f, 0, 2.45f};
        const float ahead = 0.873f;                                        // the bow is to the right and away from us
        {
            Model &m = put(BRIDGE);
            m.f = m.at(c, ahead);
            const Frame r = m.f;
            const int wall = m.mat(rgb(0x7A5232), 0.25f, PLANKS, rgb(0x432716)), frame = m.mat(rgb(0x5A3820), 0.4f), brass = m.mat(rgb(0xDDB04E), 0.9f), ceiling = m.mat(rgb(0xBFB294), 0.1f, PLANKS, rgb(0x7C7058)), paper = m.mat(rgb(0xE4D8B4), 0.05f, MOTTLE, rgb(0xC6B587)), ink = m.mat(rgb(0x3F6B7A), 0.05f), red = m.mat(rgb(0xC2402F), 0.3f), white = m.mat(rgb(0xEEE6D2), 0.3f), lit = m.mat(rgb(0xFFD58A), 0.3f, PLAIN, {}, 4), iron = m.mat(rgb(0x23282C), 0.6f), glass = m.mat(rgb(0xF3E9C9), 0.9f, PLAIN, {}, 0.12f);
            m.block({0, 0.52f, 1.42f}, {1.95f, 0.52f, 0.05f}, 0.01f, wall), m.block({0, 2.30f, 1.42f}, {1.95f, 0.20f, 0.05f}, 0.01f, wall);
            for (int i = -2; i <= 2; i++) m.block({i * 0.93f, 1.55f, 1.42f}, {0.045f, 0.56f, 0.045f}, 0.012f, frame);
            m.block({0, 1.06f, 1.38f}, {1.95f, 0.030f, 0.10f}, 0.012f, frame), m.block({0, 2.09f, 1.40f}, {1.95f, 0.030f, 0.06f}, 0.012f, frame);
            m.block({-1.90f, 1.25f, -0.6f}, {0.05f, 1.25f, 2.0f}, 0.01f, wall), m.block({0, -0.05f, -0.2f}, {2.0f, 0.05f, 2.2f}, 0.01f, wall), m.block({0, 2.46f, -0.2f}, {2.0f, 0.03f, 2.2f}, 0.01f, ceiling);
            for (float z : {-1.2f, -0.2f, 0.8f}) m.block({0, 2.38f, z}, {1.95f, 0.05f, 0.04f}, 0.01f, frame);
            // On the wall behind him: a chart, a lifebuoy and a clock.
            m.f = r, m.f = m.at({-1.84f, 1.72f, -0.55f}, 1.5708f);
            m.block({0, 0, 0}, {0.42f, 0.29f, 0.004f}, 0.004f, paper), m.egg({0.10f, 0.03f, 0.006f}, {0.13f, 0.08f, 0.006f}, ink), m.egg({-0.18f, -0.10f, 0.006f}, {0.07f, 0.05f, 0.006f}, ink);
            m.f = r, m.f = m.at({-1.82f, 1.62f, 0.62f}, 1.5708f);
            m.hoop({0, 0, 0}, 0.22f, 0.052f, white);
            for (int i = 0; i < 4; i++) { const float a = 0.785f + i * 1.571f; m.ball({0.22f * cosf(a), 0.22f * sinf(a), 0}, 0.066f, red); }
            m.f = r;
            // The wheel stands before him, its axle along the ship; behind it the compass and the lever to the engine.
            m.block({0, 0.50f, 0.98f}, {0.13f, 0.50f, 0.10f}, 0.02f, frame);
            m.f = r, m.f = m.at({0, 1.05f, 0.72f}, 0, 0.18f);
            m.hoop({0, 0, 0}, 0.31f, 0.024f, frame), m.ball({0, 0, 0}, 0.055f, brass), m.hoop({0, 0, -0.012f}, 0.31f, 0.010f, brass), m.pill({0, 0, 0}, {0, 0, 0.25f}, 0.03f, 0.03f, brass);
            for (int i = 0; i < 8; i++) { const float a = i * 0.7854f + 0.2f; m.pill({0.05f * cosf(a), 0.05f * sinf(a), 0}, {0.40f * cosf(a), 0.40f * sinf(a), 0}, 0.013f, 0.017f, frame); }
            m.f = r;
            m.drum({0.66f, 1.04f, 1.24f}, {0.66f, 1.13f, 1.24f}, 0.095f, 0.085f, brass), m.egg({0.66f, 1.13f, 1.24f}, {0.080f, 0.045f, 0.080f}, glass);
            m.drum({-0.75f, 0.9f, 1.10f}, {-0.75f, 1.12f, 1.10f}, 0.05f, 0.05f, brass), m.f = m.at({-0.75f, 1.24f, 1.10f}, 1.2f), m.drum({0, 0, -0.04f}, {0, 0, 0.04f}, 0.14f, 0.14f, brass), m.drum({0, 0, 0.03f}, {0, 0, 0.045f}, 0.12f, 0.12f, paper), m.pill({0, 0, 0.05f}, {0.09f, 0.18f, 0.05f}, 0.013f, 0.018f, red);
            m.f = Frame();
            m.drum({0.30f, 2.23f, 2.25f}, {0.30f, 2.36f, 2.25f}, 0.13f, 0.03f, iron), m.ball({0.30f, 2.21f, 2.25f}, 0.055f, lit), m.pill({0.30f, 2.36f, 2.25f}, {0.30f, 2.50f, 2.25f}, 0.008f, 0.008f, iron);
        }
        for (int i = 0; i < 2; i++) {                                      // his eyes on the sea; then he turns to us
            Model &m = put(BRIDGE);
            m.f = m.at(c, ahead + i * 0.50f);
            Body b;
            b.coat = 0x22384E, b.trim = 0x16212C, b.skin = skipperFace(EASY).skin, b.buttons = b.legs = true, b.hip = 1.0f;
            if (!i) b.left = {-0.22f, 1.27f, 0.50f}, b.right = {0.22f, 1.27f, 0.50f};
            else b.left = {-0.05f, 1.33f, 0.52f}, b.right = {0.27f, 1.12f, 0.40f};
            body(m, b);
        }
        for (int i = 0; i < 4; i++) {
            Model &m = put(BRIDGE);
            m.f = m.at(c, ahead + (i ? 0.50f : 0)), m.f = m.at({0, 1.70f, 0.03f}, i ? 0.95f : 0.10f, -0.03f);
            Face f = skipperFace(EASY);
            f.open = i == 2 ? 0.55f : 0, f.lids = i == 3 ? 1 : 0.10f, f.gazeX = i ? 0.35f : 0;
            head(m, f);
        }
        break;
    }
    case S_ROCK: {
        above = rgb(0x4A5C78, 0.34f), below = rgb(0x1C2C3E, 0.30f), room = 40;
        lamps = {{{-0.40f, 0.70f, -0.55f}, FLASH * 2.4f, true, 2, 0, true}};
        shipAt(OPEN_SEA, {-2.5f, -AFLOAT + 0.7f, 33}, 2.02f);
        a.piece.back().s.m.parts.back().a.y -= 0.7f;
        for (int i = 0; i < 2; i++) {                                      // the rock behind her, and the teeth in front
            Model &m = put(OPEN_SEA);
            const int wet = m.mat(rgb(0x50565A), 0.75f, ROCKY, rgb(0x24292D));
            m.melt = 0.8f, m.rough = 1.1f;
            if (i == 0) m.egg({12.0f, 0.2f, 32}, {4.4f, 4.4f, 3.5f}, wet), m.egg({16.2f, -0.4f, 33}, {4.2f, 3.0f, 3}, wet), m.egg({9.0f, -0.6f, 33}, {4, 2.4f, 3}, wet);
            else m.egg({8.6f, -0.4f, 23.5f}, {2.5f, 2.5f, 1.8f}, wet), m.egg({11.6f, -0.3f, 24}, {2.0f, 1.7f, 1.6f}, wet), m.egg({4.9f, -0.4f, 23.0f}, {1.7f, 1.1f, 1.2f}, wet), m.egg({-11, -0.5f, 22}, {1.7f, 1.2f, 1.3f}, wet);
            dry(m, 0);
        }
        break;
    }
    case S_DECK: {
        above = rgb(0x4A5C78, 0.30f), below = rgb(0x1C2430, 0.35f), room = 30;
        lamps = {{{0.02f, 1.86f, 0.95f}, mix(WARM, rgb(0xFFF0DC), 0.35f) * 1.25f, false, 1, 1.0f, true}, {{0.25f, 0.55f, 0.75f}, FLASH * 2.2f, true, 2, 0, true}};
        const V3 skipper = {-0.47f, 0, 1.62f}, you = {0.46f, 0, 1.62f};
        {
            Model &m = put(DECK);
            const int wood = m.mat(rgb(0x7A5232), 0.5f, PLANKS, rgb(0x3E2415)), white = m.mat(rgb(0xD9CDB2), 0.5f, PAINTED, rgb(0x7A4326)), rope = m.mat(rgb(0x8F7A52), 0.15f, KNIT, rgb(0x54452C)), iron = m.mat(rgb(0x23282C), 0.7f), green = m.mat(rgb(0x2D5B4A), 0.4f, CANVAS_, rgb(0x1B382E));
            m.f = m.at({0, 0, 0}, 0, 0, -0.10f);                           // she lies over
            for (float x = -4.4f; x <= 4.4f; x += 1.1f) m.pill({x, 0.2f, 5.4f}, {x, 1.10f, 5.4f}, 0.035f, 0.035f, white);
            for (float y : {0.70f, 1.10f}) m.pill({-6, y, 5.4f}, {6, y, 5.4f}, 0.032f, 0.032f, white);
            m.block({0, 0.16f, 5.4f}, {6, 0.22f, 0.06f}, 0.01f, white);
            m.pill({0.25f, 0, 4.4f}, {0.32f, 6, 4.4f}, 0.115f, 0.10f, wood);
            for (int i = 0; i < 3; i++) m.hoop({0, 0, 0}, 0.01f, 0.01f, rope), m.pill({0.12f, 1.25f + i * 0.055f, 4.32f}, {0.42f, 1.23f + i * 0.055f, 4.32f}, 0.034f, 0.034f, rope);
            m.pill({0.32f, 5.6f, 4.4f}, {-3.3f, 0.9f, 5.3f}, 0.022f, 0.022f, iron), m.pill({0.32f, 5.6f, 4.4f}, {3.6f, 0.9f, 5.3f}, 0.022f, 0.022f, iron), m.pill({0.32f, 5.6f, 4.4f}, {2.6f, 0.9f, 5.3f}, 0.022f, 0.022f, iron), m.pill({0.32f, 5.6f, 4.4f}, {-2.4f, 0.9f, 5.3f}, 0.022f, 0.022f, iron);
            m.block({-1.9f, 0.45f, 4.6f}, {0.55f, 0.45f, 0.40f}, 0.03f, green), m.block({2.2f, 0.36f, 4.5f}, {0.40f, 0.36f, 0.35f}, 0.02f, wood);
        }
        {
            Model &m = put(DECK);                                          // the lantern over their heads
            const int iron = m.mat(rgb(0x2B2621), 0.7f), lit = m.mat(rgb(0xFFD58A), 0.3f, PLAIN, {}, 4);
            m.drum({0.02f, 1.975f, 1.62f}, {0.02f, 2.03f, 1.62f}, 0.062f, 0.018f, iron), m.drum({0.02f, 1.835f, 1.62f}, {0.02f, 1.855f, 1.62f}, 0.055f, 0.055f, iron), m.drum({0.02f, 1.855f, 1.62f}, {0.02f, 1.975f, 1.62f}, 0.036f, 0.030f, lit);
            for (int i = 0; i < 4; i++) { const float a = 0.5f + i * 1.571f; m.pill({0.02f + 0.050f * cosf(a), 1.85f, 1.62f + 0.050f * sinf(a)}, {0.02f + 0.050f * cosf(a), 1.98f, 1.62f + 0.050f * sinf(a)}, 0.0045f, 0.0045f, iron); }
            m.pill({0.02f, 2.03f, 1.62f}, {0.02f, 2.5f, 1.62f}, 0.006f, 0.006f, iron);
        }
        {
            Model &m = put(DECK);
            m.f = m.at(skipper, 2.62f);
            Body b;
            b.coat = 0x22384E, b.trim = 0x16212C, b.skin = skipperFace(EASY).skin, b.buttons = true, b.wet = true, b.left = {-0.17f, 1.17f, 0.30f}, b.right = {0.38f, 1.05f, 0.12f};
            body(m, b);
        }
        {
            Model &m = put(DECK);
            m.f = m.at(you, 3.66f);
            Body b;
            b.coat = 0x2F62A0, b.trim = 0xC9503C, b.skin = yourFace(EASY).skin, b.scarf = true, b.wet = true, b.left = {-0.12f, 1.20f, 0.27f}, b.right = {0.10f, 1.16f, 0.28f};
            body(m, b);
        }
        for (int i = 0; i < 3; i++) {
            Model &m = put(DECK);
            m.f = m.at(skipper, 2.62f), m.f = m.at({0, 1.64f, 0.03f}, 0.12f, 0, 0.04f);
            Face f = skipperFace(SCARED);
            f.wet = true, f.open = i == 1 ? 0.35f : -0.30f, f.lids = i == 2 ? 1 : 0.08f, f.gazeX = 0.35f;
            head(m, f);
        }
        for (int i = 0; i < 2; i++) {
            Model &m = put(DECK);
            m.f = m.at(you, 3.66f), m.f = m.at({0, 1.60f, 0.03f}, -0.10f, 0.04f, -0.05f);
            Face f = yourFace(SCARED);
            f.wet = true, f.open = -0.12f, f.lids = i ? 1 : 0, f.gazeX = -0.45f, f.gazeY = 0.1f;
            head(m, f);
        }
        for (int i = 0; i < 2; i++) {
            Model &m = put(DECK);
            m.f = m.at({you.x + 0.200f, 1.395f, 1.63f}, 3.75f);
            parrot(m, i ? 0.35f : -0.1f, i ? 0.12f : 0, i ? 0.8f : 0, i ? 0.30f : 0.05f, true);
        }
        break;
    }
    case S_BOAT: {
        above = rgb(0x4A5C78, 0.36f), below = rgb(0x1C2C3E, 0.32f), room = 40;
        lamps = {{{-0.45f, 0.70f, -0.40f}, FLASH * 2.2f, true, 2, 0, true}, {{-0.62f, 0.95f, 3.95f}, WARM * 2.4f, false, 1, 0.9f, true}};
        {
            Model &m = put(ROWING);
            m.f = m.at({-90, 0, 285}, 0);
            farShore(m);
            dry(m, 0);
        }
        const float z = 5.0f;
        const auto hull = [&](Model &m) { m.f = Frame(), m.f = m.at({0, -0.20f, z}, 0.10f); };
        {
            Model &m = put(ROWING);
            hull(m);
            const int wood = m.mat(rgb(0xA8532F), 0.5f, PLANKS, rgb(0x5E2A18)), bench = m.mat(rgb(0x8F6238), 0.4f, PLANKS, rgb(0x4B2D1A)), iron = m.mat(rgb(0x2B2621), 0.6f), lit = m.mat(rgb(0xFFD58A), 0.3f, PLAIN, {}, 4), leather = m.mat(rgb(0x7B4A2A), 0.6f, MOTTLE, rgb(0x55301A));
            m.put(HULL, {0, 0, 0}, {0.80f, 0.74f, 1.95f}, 0.045f, 0.60f, wood);
            m.block({0, 0.46f, 0.05f}, {0.70f, 0.020f, 0.13f}, 0.01f, bench), m.block({0, 0.46f, -1.30f}, {0.60f, 0.020f, 0.16f}, 0.01f, bench);
            m.block({0.12f, 0.36f, -0.95f}, {0.19f, 0.09f, 0.10f}, 0.06f, leather);
            m.pill({-0.56f, 0.72f, -0.98f}, {-0.56f, 1.02f, -0.98f}, 0.012f, 0.012f, iron), m.ball({-0.56f, 1.12f, -0.98f}, 0.055f, lit), m.drum({-0.56f, 1.17f, -0.98f}, {-0.56f, 1.23f, -0.98f}, 0.075f, 0.02f, iron), m.drum({-0.56f, 1.03f, -0.98f}, {-0.56f, 1.05f, -0.98f}, 0.06f, 0.06f, iron);
            for (int s : {-1, 1}) m.pill({s * 0.72f, 0.72f, -0.32f}, {s * 0.72f, 0.82f, -0.32f}, 0.02f, 0.02f, iron);
        }
        for (int i = 0; i < 4; i++) {                                      // the stroke: he leans towards us, and back
            const float lean = i / 3.0f;
            Model &m = put(ROWING);
            hull(m);
            const Frame boat = m.f;
            m.f = m.at({0, -0.42f, 0.10f - 0.0f}, 3.1416f, 0.30f - lean * 0.52f);
            Body b;
            b.coat = 0x2F62A0, b.trim = 0xC9503C, b.skin = yourFace(EASY).skin, b.scarf = true, b.wet = true;
            b.left = {-0.24f, 1.24f, 0.50f - lean * 0.22f}, b.right = {0.24f, 1.24f, 0.50f - lean * 0.22f};
            const Frame me = m.f;
            body(m, b);
            m.f = me, m.f = m.at({0, 1.61f, 0.03f}, i % 2 ? 0.12f : -0.06f, -0.12f + lean * 0.35f);
            Face f = yourFace(i > 1 ? STRAINED : SCARED);
            f.wet = true, f.open = i == 3 ? 0.45f : -0.1f, f.gazeX = 0.2f, f.gazeY = -0.25f;
            head(m, f);
            m.f = boat;
            const int bench = m.mat(rgb(0x9C6E40), 0.4f, PLANKS, rgb(0x5B3A20)), pants = m.mat(rgb(0x3A3F4A), 0.5f, CANVAS_, rgb(0x23262E));
            const float dip = i == 0 || i == 3 ? 0.02f : -0.08f;
            for (int s : {-1, 1}) {                                        // oars from the hands through the rowlocks into the water
                const V3 lock = {s * 0.74f, 0.80f, -0.32f}, far2 = me.o + me.x * (s < 0 ? b.right : b.left).x + me.y * (b.left.y + 0.02f) + me.z * (b.left.z + 0.05f) - boat.o;
                const V3 hand = {dot(far2, boat.x), dot(far2, boat.y), dot(far2, boat.z)};
                const V3 way = unit(lock - hand + V3{0, dip, 0}), tip = lock + way * 1.35f;
                m.pill(hand - way * 0.10f, tip, 0.022f, 0.020f, bench), m.pill(tip, tip + way * 0.42f, 0.030f, 0.060f, bench);
                m.pill({s * 0.10f, 0.52f, 0.02f}, {s * 0.17f, 0.50f, -0.45f}, 0.080f, 0.062f, pants), m.pill({s * 0.17f, 0.50f, -0.45f}, {s * 0.18f, 0.14f, -0.60f}, 0.062f, 0.05f, pants);
            }
        }
        for (int i = 0; i < 3; i++) {
            Model &m = put(ROWING);
            hull(m);
            m.f = m.at({0.46f, 0.765f, -1.72f}, 3.75f);
            parrot(m, i ? 0.15f : -0.25f, i ? 0.10f : 0, i == 1 ? 1 : i == 2 ? 0.45f : 0, i == 1 ? 0.80f : i == 2 ? 0.55f : 0.08f, true);
        }
        break;
    }
    }
    for (Piece &q : a.piece) q.s.fit();
}

// ---- The scenes ----
static void rough(Sea &s, float much)                                      // from a night breeze (0) to the storm (1)
{
    s.waves = 0;
    s.add(46 - 6 * much, 200, 0.22f + 1.10f * much), s.add(27, 162, 0.12f + 0.50f * much), s.add(14.5f, 228, 0.09f + 0.24f * much), s.add(8.2f, 186, 0.06f + 0.12f * much), s.add(4.4f, 150, 0.035f + 0.05f * much), s.add(2.5f, 214, 0.02f + 0.022f * much);
    s.ripple = 0.30f + 0.25f * much, s.white = -0.10f + 0.27f * much;
}
static float smoke(Canvas &c, float x, float y, float t, V3 color, float wind)
{
    for (int i = 0; i < 9; i++) {
        const float age = fmodf(t * 0.35f + i / 9.0f, 1), r = 2 + 10 * age, px = x + wind * age * age * 60 + 3 * sinf(i * 2.1f + t * 0.6f), py = y - 38 * age;
        for (int j = (int)((py - r) * c.k); j < (py + r) * c.k; j++)
            for (int k = (int)((px - r) * c.k); k < (px + r) * c.k; k++) {
                const float dx = (k / (float)c.k - px) / r, dy = (j / (float)c.k - py) / r, d = 1 - dx * dx - dy * dy;
                if (d > 0) c.over(k, j, color, d * (1 - age) * 0.26f);
            }
    }
    return 0;
}

struct Painter {
    Skin skin;
    Finish finish;
    Canvas c;

    void draw(const Stage &a, const Now &n, uint32_t *out, float fade)
    {
        skin.make(), c.size(a.k);
        exposure = 1, bloom = 0.55f;
        switch (a.scene) {
        case S_QUAY: quay(a, n); break;
        case S_KIKO: kiko(a, n); break;
        case S_NIGHT: open(a, n, false); break;
        case S_STORM: open(a, n, true); break;
        case S_BRIDGE: bridge(a, n); break;
        case S_ROCK: rock(a, n); break;
        case S_DECK: deck(a, n); break;
        case S_BOAT: boat(a, n); break;
        }
        finish(c, out, exposure, bloom, fade);
    }

private:
    float exposure, bloom;

    Sky evening() const
    {
        Sky s;
        s.low = rgb(0xF08A55, 0.95f), s.high = rgb(0x2B3F74, 0.62f), s.cloud = rgb(0x6B4F78, 0.55f), s.rim = rgb(0xFFA061, 1.1f);
        s.cover = 0.47f, s.drift = 0.010f, s.stars = 0.16f, s.lx = 398, s.ly = 104, s.reach = 270, s.light = rgb(0xFFB070, 1.7f);
        return s;
    }
    Sky night(bool storm, float flash) const
    {
        Sky s;
        if (!storm) {
            s.low = rgb(0x33507C, 0.62f), s.high = rgb(0x0B1730, 0.62f), s.cloud = rgb(0x243B60, 0.42f), s.rim = rgb(0xB4CCF4, 0.42f);
            s.cover = 0.46f, s.drift = 0.012f, s.stars = 0.75f, s.lx = 92, s.ly = 42, s.reach = 190, s.light = rgb(0xAFC8F2, 0.75f);
        } else {
            s.low = rgb(0x33465A, 0.42f) + FLASH * (0.22f * flash), s.high = rgb(0x0C131E, 0.6f) + FLASH * (0.05f * flash), s.cloud = rgb(0x141D29, 0.55f) + FLASH * (0.10f * flash), s.rim = FLASH * (0.05f + 0.75f * flash);
            s.cover = 0.80f, s.drift = 0.07f, s.lx = 330, s.ly = 60, s.reach = 240, s.light = FLASH * (0.8f * flash);
        }
        return s;
    }
    Sea waters(const Sky &sky, float much) const
    {
        Sea s;
        rough(s, much);
        s.deep = mix(rgb(0x0C2236, 0.5f), rgb(0x12262E, 0.6f), much), s.crest = mix(rgb(0x2B6A78, 0.30f), rgb(0x3C7F7C, 0.40f), much);
        s.low = sky.low * 0.95f, s.high = sky.high * 1.1f, s.foam = mix(rgb(0x9FB8D0, 0.42f), rgb(0xA9BCC6, 0.42f), much), s.mist = sky.low, s.clear = 900 - 500 * much;
        return s;
    }

    void quay(const Stage &a, const Now &n)
    {
        const float t = n.clock;
        const Sky up = evening();
        sky(c, up, skin, QUAY.horizon, t);
        Sea s = waters(up, 0);
        s.waves = 0, s.add(9, 190, 0.030f, 0.7f), s.add(5.2f, 160, 0.022f, 0.7f), s.add(2.6f, 215, 0.012f, 0.7f), s.ripple = 0.20f, s.white = -0.3f, s.clear = 4000;
        s.deep = rgb(0x2A3350, 0.35f), s.high = rgb(0x5C5480, 0.6f), s.low = rgb(0xE98A5C, 0.85f);
        s.glint[s.glints++] = {unit({0.62f, 0.10f, 1}), rgb(0xFFA060, 2.2f), true, 60};
        Eye e = QUAY;
        e.at.y = 2.1f + 1.7f;
        water(c, e, s, skin, t, 3000, 117);
        Show w;
        w.mist = rgb(0xC07A66, 0.5f), w.misty = 0.30f, w.much[1] = 0.9f;
        show(c, a.piece[0].p, w);
        water(c, e, s, skin, t, 120, 11.5f);
        mirrored(c, a.piece[0].p, w, t, 0.42f, 1.3f, 1.2f);
        Show ship;
        ship.dy = 0.7f * sinf(t * 0.9f), ship.turn = 0.004f * sinf(t * 0.7f), ship.cx = 300, ship.cy = 150;
        mirrored(c, a.piece[1].p, ship, t, 0.55f, 1.15f, 1.0f);
        show(c, a.piece[1].p, ship);
        wash(c, a.piece[1].p, ship, t * 0.4f, 1.3f, rgb(0xE9B9A0, 0.45f), 0.6f);
        smoke(c, 178, 47, t, rgb(0x8D7480, 0.55f), 0.7f);
        for (int i = 0; i < 6; i++) {                                      // gulls
            const float x = fmodf(i * 97 + t * (7 + i), UW + 60) - 30, y = 34 + 9 * (i % 3) + 4 * sinf(t * 0.5f + i), f = 1.6f + 2.2f * sinf(t * (5 + i * 0.4f) + i);
            c.line(x - 4.2f, y - f, x, y, 0.8f, rgb(0x2B2B44, 0.4f)), c.line(x, y, x + 4.2f, y - f, 0.8f, rgb(0x2B2B44, 0.4f));
        }
        show(c, a.piece[2].p, Show());
        for (float x : {-1.2f, 6.2f}) {                                    // her ropes hang from the rail to the quay
            const float bx = QUAY.x({x, 0.32f, 10.6f}), by = QUAY.y({x, 0.32f, 10.6f}), sx = bx + (x < 0 ? -26 : 46), sy = by - (x < 0 ? 9 : 22) + ship.dy;
            for (int i = 0; i < 12; i++) {
                const auto at = [&](float u, float &px, float &py) { px = bx + (sx - bx) * u, py = by + (sy - by) * u + 9 * u * (1 - u) * 4 * 0.6f; };
                float x0, y0, x1, y1;
                at(i / 12.0f, x0, y0), at((i + 1) / 12.0f, x1, y1), c.line(x0, y0, x1, y1, 0.9f, rgb(0x6E5236, 0.5f));
            }
        }
        const float lx = QUAY.x({-3.55f, 3.5f, 6.8f}), ly = QUAY.y({-3.55f, 3.5f, 6.8f});
        c.glow(lx, ly, 42, WARM * 0.22f);
        for (int i = 0; i < 5; i++) c.line(lx + 9 * sinf(t * (2.1f + i * 0.3f) + i * 2), ly + 7 * cosf(t * (2.7f - i * 0.2f) + i), lx + 9 * sinf(t * (2.1f + i * 0.3f) + i * 2) + 0.5f, ly + 7 * cosf(t * (2.7f - i * 0.2f) + i), 0.8f, rgb(0xFFE9C0, 0.9f), 0.8f);
        // He comes in from the sea, in a curve, and lands on the bag.
        const float fly = clamp01((n.scene - 2.2f) / 3.6f);
        if (fly > 0) {
            const float u = 1 - (1 - fly) * (1 - fly), bagX = QUAY.x({-1.45f, 0.38f, 6.4f}), bagY = QUAY.y({-1.45f, 0.38f, 6.4f});
            Show k;
            k.dx = 330 * (1 - u) + (bagX - UW / 2) * u, k.dy = -96 * (1 - u) + (bagY - 136) * u - 26 * sinf(u * 3.14f) + (fly < 1 ? 2 * sinf(t * 15) : 0);
            const int beat = fly >= 1 ? 2 : (int)(t * 13) % 4;
            show(c, a.piece[3 + (beat == 3 ? 1 : beat)].p, k);
        }
        exposure = 1.05f;
    }

    void kiko(const Stage &a, const Now &n)
    {
        const float t = n.clock;
        const Sky up = evening();
        sky(c, up, skin, 150, t);
        for (int y = (int)(120 * c.k); y < c.h; y++)                       // the harbour behind them, out of focus
            for (int x = 0; x < c.w; x++) {
                const float uy = (y + 0.5f) / c.k, v = clamp01((uy - 132) / 60);
                c.over(x, y, mix(rgb(0xB56E5E, 0.6f), rgb(0x3A3550, 0.45f), v) * (0.86f + 0.28f * noise(V3{x * 0.022f / c.k + t * 0.1f, uy * 0.16f - t * 0.3f, 4})), clamp01((uy - 126) / 9));
            }
        for (int i = 0; i < 26; i++) {
            const float x = chance(i, 91) * UW, y = 112 + 18 * chance(i, 92), r = 4 + 7 * chance(i, 93);
            c.glow(x, y, r, mix(WARM, rgb(0xFFE2B0), chance(i, 94)) * (0.30f + 0.25f * chance(i, 95)), 1), c.glow(x, 150 + (150 - y) * 0.8f, r * 0.9f, WARM * 0.10f, 1);
        }
        show(c, a.piece[0].p, Show());
        const float s = n.page;
        const bool tilt = n.part > 0 || s > 1.1f;
        Show k;
        k.dy = n.talking && speaks(n) ? -1.0f : 0.4f * sinf(t * 2.2f);
        show(c, a.piece[!tilt ? 1 : n.talking && speaks(n) ? 3 : blinks(t, 0) ? 4 : 2].p, k);
        Show me;
        me.dy = 0.8f * sinf(t * 1.6f);
        show(c, a.piece[5].p, me);
        show(c, a.piece[blinks(t, 1.4f) ? 8 : n.part > 0 && s > 0.8f ? 7 : 6].p, me);
        bloom = 0.5f;
    }

    // The ship from outside: the quiet night, and later the storm in which the light goes out.
    void open(const Stage &a, const Now &n, bool storm)
    {
        const float t = n.clock, much = storm ? 0.9f : 0.05f, dies = DIES;
        const float flash = storm ? bolt(t, 4.6f, 7) : 0;
        const float lit = !storm ? 1 : n.scene < dies - 1.5f ? 1 : n.scene < dies ? (sinf(n.scene * 31) + sinf(n.scene * 47) > 0 ? 0.9f : 0.15f) : 0;
        Eye e = OPEN_SEA;
        const Sky up = night(storm, flash);
        sky(c, up, skin, e.horizon, t);
        if (!storm) moon(c, up.lx, up.ly, 13, V3{0.95f, 1.0f, 1.1f});
        if (flash > 0.35f) strike(c, 90 + 120 * chance((int)(t / 4.6f), 3), 0, 104, (int)(t / 4.6f) * 5 + 11, clamp01(flash));
        const float ix = storm ? 105 : 118, lx = e.x({ix + LANTERN.x, LANTERN.y, ISLE_FAR}), ly = e.y({ix + LANTERN.x, LANTERN.y, ISLE_FAR});
        const float turn = t * 0.145f - floorf(t * 0.145f), near_ = powf(std::max(0.0f, cosf(turn * 6.2832f)), 14) * lit;
        Sea s = waters(up, much);
        if (!storm) s.glint[s.glints++] = {unit({(up.lx - UW / 2) / e.far_, 0.20f, 1}), rgb(0xBFD4FA, 1.15f), true, 34};
        if (lit > 0) s.glint[s.glints++] = {unit({(lx - UW / 2) / e.far_, 0.055f, 1}), WARM * ((0.35f + 2.2f * near_) * lit), true, 170};
        const V3 ship = storm ? V3{-6.5f, 0, 36} : V3{-7.0f, 0, 41};
        s.glint[s.glints++] = {ship + V3{3, 5.5f, -2}, WARM * 1.5f, false, 9};
        water(c, e, s, skin, t, 6000, ISLE_FAR);
        Show isle;
        isle.mist = up.low, isle.misty = storm ? 0.42f : 0.30f, isle.much[1] = lit, isle.much[2] = storm ? flash : 1;
        show(c, a.piece[0].p, isle);
        if (lit <= 0) for (float d : {0.0f, 2.0f}) c.line(lx - 1.6f, ly + d - 1, lx + 1.6f, ly + d - 1, 2.4f, rgb(0x1A222C, 0.4f), 0.9f);   // dark glass
        water(c, e, s, skin, t, ISLE_FAR * 1.03f, ship.z - (storm ? 7.0f : 9.0f));
        wash(c, a.piece[0].p, isle, t * 0.5f, storm ? 3.4f : 1.5f, s.foam * (storm ? 1.2f : 0.9f), 0.8f);
        if (!storm) mirrored(c, a.piece[0].p, isle, t, 0.22f, 2.2f, 1.6f);
        if (lit > 0) beam(c, lx, ly, turn, storm ? 170 : 215, mix(rgb(0xFFD9A0), rgb(0xFFF1D8), 0.4f) * (0.50f * lit));
        // She climbs the waves: the sea under her bow and her stern tells how she lies.
        const float fore = s.height(ship.x + 9, ship.z + 4, t), aft = s.height(ship.x - 9, ship.z - 4, t), mid = s.height(ship.x, ship.z, t);
        Show b;
        b.cx = e.x(ship), b.cy = e.y(ship), b.turn = -(fore - aft) / 20 * 0.75f + 0.010f * sinf(t * 0.8f), b.dy = -(mid * 0.7f + (fore + aft) * 0.15f) / ship.z * e.far_ + (storm ? 3 : 0);
        b.much[1] = 1.1f, b.much[2] = storm ? 0.10f + 1.1f * flash : 1;
        if (!storm) mirrored(c, a.piece[1].p, b, t, 0.40f, 1.5f, 1.8f);
        show(c, a.piece[1].p, b);
        smoke(c, b.cx - 74, b.cy - 74 + b.dy, t, storm ? rgb(0x2A333E, 0.4f) : rgb(0x3E4C64, 0.45f), storm ? -2.6f : -1.0f);
        wash(c, a.piece[1].p, b, t, storm ? 9 : 3.6f, s.foam * (storm ? 1.35f : 1.4f), 0.95f);
        if (storm) spray(c, b.cx + 86, b.cy + 2 + b.dy, t, 2.9f, 54, 70, 170, s.foam * 1.5f, 3), spray(c, b.cx + 20, b.cy + 14 + b.dy, t + 1.3f, 3.7f, 26, 60, 90, s.foam * 1.4f, 4);
        water(c, e, s, skin, t, (ship.z - (storm ? 7.0f : 9.0f)) * 1.03f, 6);
        if (storm) rainfall(c, t, 330, 0.42f, rgb(0x9FB4C8, 0.55f) + FLASH * (0.3f * flash));
        exposure = storm ? 1.45f : 1.35f, bloom = 0.7f;
    }

    void bridge(const Stage &a, const Now &n)
    {
        const float t = n.clock, roll = 2.4f * sinf(t * 0.8f);
        const Sky up = night(false, 0);
        Eye e = OPEN_SEA;
        e.horizon = BRIDGE.horizon + roll;
        Sky s2 = up;
        s2.lx = 430, s2.ly = 30;
        sky(c, s2, skin, e.horizon, t);
        Sea s = waters(up, 0.05f);
        const float lx = 366, ly = e.horizon - 17, turn = t * 0.145f - floorf(t * 0.145f), near_ = powf(std::max(0.0f, cosf(turn * 6.2832f)), 14);
        s.glint[s.glints++] = {unit({(lx - UW / 2) / e.far_, 0.045f, 1}), WARM * (0.5f + 2.4f * near_), true, 170};
        s.glint[s.glints++] = {unit({0.5f, 0.3f, 1}), rgb(0xBFD4FA, 0.8f), true, 26};
        water(c, e, s, skin, t, 6000, 12);
        far(lx, e.horizon + 2, 0.46f, up.low, 1);
        beam(c, lx, ly, turn, 120, rgb(0xFFE5BC, 0.55f));
        show(c, a.piece[0].p, Show());
        const bool turned = n.part > 0 || n.page > 1.6f;                   // first the light, then you
        Show m;
        m.dy = 0.7f * sinf(t * 1.5f), m.dx = 0.8f * sinf(t * 0.8f + 0.5f);
        show(c, a.piece[turned ? 2 : 1].p, m);
        show(c, a.piece[!turned ? 3 : blinks(t, 0.7f) ? 6 : speaks(n) ? 5 : 4].p, m);
        const float gx = BRIDGE.x({0.30f, 2.21f, 2.25f}), gy = BRIDGE.y({0.30f, 2.21f, 2.25f});
        c.glow(gx, gy, 60, WARM * 0.16f);
        exposure = 1.35f, bloom = 0.6f;
    }
    // The island so far away that a few strokes are enough. x: its tower; level: the water.
    void far(float x, float level, float size, V3 mist, float lit)
    {
        const V3 land = mix(rgb(0x1B2A33, 0.5f), mist, 0.35f), wall = mix(rgb(0xB8B4A8, 0.32f), mist, 0.3f);
        for (int i = (int)((x - 95 * size) * c.k); i < (x + 62 * size) * c.k; i++) {
            const float u = ((i + 0.5f) / c.k - x) / size, d = u < -10 ? 1 - (u + 10) * (u + 10) / 7225 : 1 - (u + 10) * (u + 10) / 5184;
            const float high = (15 * sqrtf(std::max(0.0f, d)) + 5 * (noise(V3{u * 0.13f, 1, 2}) - 0.4f) + (u < -22 && u > -66 ? 6 * noise(V3{u * 0.35f, 5, 2}) : 0)) * size;
            for (int j = (int)((level - high) * c.k); j < level * c.k; j++) c.over(i, j, land * (0.75f + 0.5f * noise(V3{u * 0.3f, j * 0.4f / c.k, 7})), d > 0 ? 1 : 0);
        }
        c.line(x, level - 13 * size, x, level - 38 * size, 6.2f * size, wall), c.line(x, level - 24 * size, x, level - 29 * size, 6.0f * size, mix(rgb(0xA0382E, 0.3f), mist, 0.3f));
        c.line(x, level - 39 * size, x, level - 42 * size, 4 * size, mix(land, WARM * 3, lit)), c.line(x, level - 43.5f * size, x, level - 45 * size, 4.4f * size, land);
    }

    void rock(const Stage &a, const Now &n)
    {
        const float t = n.clock, hit = n.scene, flash = std::max(bolt(t, 3.4f, 9), 1.2f * bump(hit, 0.45f, 0.35f));
        const float shake = 5 * expf(-hit * 1.7f) * sinf(hit * 34);
        Eye e = OPEN_SEA;
        e.horizon += shake * 0.6f;
        const Sky up = night(true, flash);
        sky(c, up, skin, e.horizon, t);
        if (flash > 0.35f) strike(c, 70 + 90 * chance((int)(t / 3.4f), 3), 0, 106, (int)(t / 3.4f) * 7 + 5, clamp01(flash));
        Sea s = waters(up, 0.8f);
        s.glint[s.glints++] = {{0, 6, 30}, WARM * 1.5f, false, 9};
        water(c, e, s, skin, t, 6000, 28);
        Show r;
        r.much[2] = 0.14f + 1.1f * flash, r.dy = shake * 0.6f;
        show(c, a.piece[1].p, r);
        wash(c, a.piece[1].p, r, t, 10, s.foam * 1.4f);
        Show b;
        b.cx = 300, b.cy = 170, b.turn = -0.085f + 0.018f * sinf(t * 1.1f) - 0.05f * bump(hit, 0.5f, 0.5f), b.dx = shake, b.dy = shake * 0.6f + 1.5f * sinf(t * 1.3f);
        b.much[1] = (hit < 1.4f && sinf(hit * 40) > 0.3f) ? 0.25f : 1.1f, b.much[2] = 0.12f + 1.1f * flash;
        show(c, a.piece[0].p, b);
        wash(c, a.piece[0].p, b, t, 9, s.foam * 1.35f);
        spray(c, 372, 176, t, 2.3f, 95, 95, 240, s.foam * 1.6f, 1), spray(c, 330, 186, t + 1.1f, 3.1f, 60, 70, 160, s.foam * 1.5f, 2);
        water(c, e, s, skin, t, 28.8f, 22.0f);
        show(c, a.piece[2].p, r);
        wash(c, a.piece[2].p, r, t + 4, 9, s.foam * 1.4f);
        water(c, e, s, skin, t, 22.7f, 6);
        rainfall(c, t, 330, 0.42f, rgb(0x9FB4C8, 0.55f) + FLASH * (0.3f * flash));
        exposure = 1.5f, bloom = 0.7f;
    }

    void deck(const Stage &a, const Now &n)
    {
        const float t = n.clock, flash = bolt(t, 5.2f, 13), sway = 0.020f * sinf(t * 1.1f);
        Eye e = OPEN_SEA;
        e.horizon = 106 + 5 * sinf(t * 1.1f), e.far_ = 300;
        const Sky up = night(true, flash);
        sky(c, up, skin, e.horizon, t);
        if (flash > 0.35f) strike(c, 236 + 30 * chance((int)(t / 5.2f), 3), 0, 96, (int)(t / 5.2f) * 5 + 2, clamp01(flash));
        Sea s = waters(up, 1.0f);
        water(c, e, s, skin, t, 6000, 5);
        Show d;
        d.turn = sway * 0.7f, d.cx = 240, d.cy = 200, d.much[2] = 0.12f + 1.0f * flash, d.much[1] = 0.8f;
        show(c, a.piece[0].p, d);
        rainfall(c, t, 170, 0.30f, rgb(0x9FB4C8, 0.45f) + FLASH * (0.3f * flash));
        const float flicker = 0.92f + 0.08f * sinf(t * 13) * sinf(t * 7.7f), shiver = 0.45f * sinf(t * 41);
        Show m, y;
        m.much[1] = y.much[1] = flicker, m.much[2] = y.much[2] = 0.14f + 1.0f * flash;
        m.dy = 1.4f * sinf(t * 2.3f), m.dx = 1.2f * sinf(t * 1.1f), y.dy = 1.2f * sinf(t * 2.7f + 1), y.dx = 1.2f * sinf(t * 1.1f + 0.4f) + shiver;
        show(c, a.piece[2].p, m);
        show(c, a.piece[blinks(t, 0.4f) ? 6 : speaks(n) ? 5 : 4].p, m);
        const bool squawk = fmodf(t, 2.6f) < 0.7f;
        show(c, a.piece[3].p, y);
        Show k = y;
        k.dy += squawk ? -1 : 0, k.dx += shiver;
        show(c, a.piece[squawk ? 10 : 9].p, k);
        show(c, a.piece[blinks(t, 2.2f) ? 8 : 7].p, y);
        Show l;
        l.cx = 244, l.cy = -30, l.turn = 0.10f * sinf(t * 1.9f), l.much[1] = flicker;
        show(c, a.piece[1].p, l);
        c.glow(244 + 122 * -sinf(l.turn), 8, 75, WARM * (0.16f * flicker));
        rainfall(c, t + 9, 70, 0.30f, rgb(0xB9CADA, 0.5f) + WARM * 0.12f);
        exposure = 1.4f;
    }

    void boat(const Stage &a, const Now &n)
    {
        const float t = n.clock, flash = bolt(t, 4.2f, 17);
        Eye e = ROWING;
        const Sky up = night(true, flash);
        sky(c, up, skin, e.horizon, t);
        if (flash > 0.35f) strike(c, 380 + 60 * chance((int)(t / 4.2f), 3), 0, 82, (int)(t / 4.2f) * 5 + 3, clamp01(flash));
        Sea s = waters(up, 0.45f);
        s.white = 0, s.foam = s.foam * 0.7f;
        s.glint[s.glints++] = {{-0.6f, 0.9f, 4.0f}, WARM * 0.9f, false, 5};
        water(c, e, s, skin, t, 6000, 300);
        Show isle;
        isle.mist = up.low, isle.misty = 0.34f, isle.much[1] = 0, isle.much[2] = 0.16f + 1.2f * flash;
        show(c, a.piece[0].p, isle);
        wash(c, a.piece[0].p, isle, t * 0.6f, 5, s.foam * 1.3f);
        water(c, e, s, skin, t, 309, 1.0f);
        const float fore = s.height(0, 7, t), aft = s.height(0, 4, t), side = s.height(1.5f, 5, t) - s.height(-1.5f, 5, t);
        Show b;
        b.cx = 240, b.cy = e.y({0, 0, 5}), b.dy = -(fore + aft) * 0.12f / 5 * e.far_ + 2, b.turn = -side * 0.10f + 0.03f * sinf(t * 1.3f), b.much[2] = 0.16f + 1.1f * flash;
        b.much[1] = 0.95f + 0.05f * sinf(t * 12);
        show(c, a.piece[1].p, b);
        const float stroke = 0.5f - 0.5f * cosf(t * 2.6f);
        const int pose = std::min(3, (int)(stroke * 4));
        show(c, a.piece[2 + pose].p, b);
        const bool shout = n.talking ? speaks(n) : fmodf(t, 1.5f) < 0.75f;
        Show k = b;
        k.dy -= shout ? 2 : 0;
        show(c, a.piece[shout ? 7 : fmodf(t, 1.5f) < 1.1f ? 8 : 6].p, k);
        wash(c, a.piece[1].p, b, t, 6, s.foam * 1.35f);
        for (int side2 : {-1, 1}) spray(c, 240 + side2 * 158, b.cy + 6 + b.dy, t, 2.4166f, 16, 34, 40, s.foam * 1.5f, 5 + side2);
        rainfall(c, t, 300, 0.42f, rgb(0x9FB4C8, 0.5f) + FLASH * (0.3f * flash));
        exposure = 1.5f, bloom = 0.65f;
    }
};

}  // namespace paint
}  // namespace isle
