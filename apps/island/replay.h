// Deterministic RLE Pad input flight recorder and 600-frame (10 s) instant replay ring buffer.
// Zero external assets, strictly ASCII, portable C++17 (host g++ and OpenOrbis PS4 clang).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "game.h"

namespace isle {

static const char REPLAY_MAGIC[8] = {'I', 'S', 'R', 'E', 'C', '1', '\0', '\0'};
static const uint32_t REPLAY_VERSION = 1;
static const size_t REPLAY_HEADER_BYTES = 44;
static const size_t REPLAY_TRAILER_BYTES = 4;
static const size_t INSTANT_REPLAY_FRAMES = 600;  // 10 seconds at 60 fps

enum ReplayFlag : uint32_t {
    RF_START_NEW = 1u << 0,
    RF_START_3D  = 1u << 1,
    RF_NEURAL    = 1u << 2,
    RF_KEYBOARD  = 1u << 3,
};

enum ReplayRunMask : uint8_t {
    RM_BUTTONS = 1u << 0,
    RM_X       = 1u << 1,
    RM_Y       = 1u << 2,
    RM_LOOK_X  = 1u << 3,
    RM_DT      = 1u << 4,
};

struct ReplayHeader {
    uint32_t version = REPLAY_VERSION;
    uint32_t seed = 0;
    int32_t mode = MODE_STANDARD;
    int32_t dailyDate = 0;
    uint32_t flags = RF_START_NEW;
    uint32_t defaultDtBits = 0;
    uint32_t frameCount = 0;
    uint32_t runCount = 0;
    uint32_t payloadBytes = 0;
};

struct ReplayRun {
    uint32_t count = 0;
    uint32_t buttons = 0;
    uint32_t xBits = 0;
    uint32_t yBits = 0;
    uint32_t lookXBits = 0;
    uint32_t dtBits = 0;

    bool sameInput(const ReplayRun &o) const
    {
        return buttons == o.buttons && xBits == o.xBits && yBits == o.yBits
               && lookXBits == o.lookXBits && dtBits == o.dtBits;
    }
};

static inline uint32_t floatToBits(float v)
{
    uint32_t bits = 0;
    memcpy(&bits, &v, sizeof bits);
    return bits;
}

static inline float bitsToFloat(uint32_t bits)
{
    float v = 0.0f;
    memcpy(&v, &bits, sizeof v);
    return v;
}

// FNV-1a 32-bit checksum matching Game::sum constants.
static inline uint32_t replayChecksum(const uint8_t *data, size_t len)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) h = (h ^ data[i]) * 16777619u;
    return h;
}

// Button bit layout matches apps/island/window.cc exactly.
static inline uint32_t packButtons(const Pad &p)
{
    uint32_t b = 0;
    if (p.up)       b |= 1u << 0;
    if (p.down)     b |= 1u << 1;
    if (p.left)     b |= 1u << 2;
    if (p.right)    b |= 1u << 3;
    if (p.cross)    b |= 1u << 4;
    if (p.circle)   b |= 1u << 5;
    if (p.square)   b |= 1u << 6;
    if (p.triangle) b |= 1u << 7;
    if (p.options)  b |= 1u << 8;
    if (p.run)      b |= 1u << 9;
    if (p.kiko)     b |= 1u << 10;
    if (p.toggle3d) b |= 1u << 11;
    if (p.strafeL)  b |= 1u << 12;
    if (p.strafeR)  b |= 1u << 13;
    b |= ((uint32_t)(p.note & 7u)) << 14;
    return b;
}

static inline Pad unpackPad(uint32_t buttons, uint32_t xBits, uint32_t yBits, uint32_t lookXBits)
{
    const auto on = [&](int bit) { return ((buttons >> bit) & 1u) != 0; };
    Pad p = {};
    p.up       = on(0);
    p.down     = on(1);
    p.left     = on(2);
    p.right    = on(3);
    p.cross    = on(4);
    p.circle   = on(5);
    p.square   = on(6);
    p.triangle = on(7);
    p.options  = on(8);
    p.x        = bitsToFloat(xBits);
    p.y        = bitsToFloat(yBits);
    p.run      = on(9);
    p.kiko     = on(10);
    p.toggle3d = on(11);
    p.strafeL  = on(12);
    p.strafeR  = on(13);
    p.note     = (uint8_t)((buttons >> 14) & 7u);
    p.lookX    = bitsToFloat(lookXBits);
    return p;
}

namespace replay_io {

static inline void putU32LE(std::vector<uint8_t> &out, uint32_t v)
{
    out.push_back((uint8_t)(v & 0xFFu));
    out.push_back((uint8_t)((v >> 8) & 0xFFu));
    out.push_back((uint8_t)((v >> 16) & 0xFFu));
    out.push_back((uint8_t)((v >> 24) & 0xFFu));
}

static inline bool getU32LE(const uint8_t *data, size_t len, size_t &pos, uint32_t &out)
{
    if (pos + 4 > len) return false;
    out = (uint32_t)data[pos]
          | ((uint32_t)data[pos + 1] << 8)
          | ((uint32_t)data[pos + 2] << 16)
          | ((uint32_t)data[pos + 3] << 24);
    pos += 4;
    return true;
}

static inline void putVarU32(std::vector<uint8_t> &out, uint32_t v)
{
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        out.push_back(b);
    } while (v);
}

static inline bool getVarU32(const uint8_t *data, size_t len, size_t &pos, uint32_t &out)
{
    uint32_t result = 0;
    uint32_t shift = 0;
    for (int i = 0; i < 5; i++) {
        if (pos >= len) return false;
        const uint8_t b = data[pos++];
        if (shift == 28 && (b & 0xF0u)) return false;
        result |= ((uint32_t)(b & 0x7Fu)) << shift;
        if ((b & 0x80u) == 0) {
            out = result;
            return true;
        }
        shift += 7;
    }
    return false;
}

}  // namespace replay_io

struct ReplayTape {
    ReplayHeader header;
    std::vector<ReplayRun> runs;

    void clear()
    {
        header = ReplayHeader();
        runs.clear();
    }

    void reset(uint32_t seed, int32_t mode, int32_t dailyDate, float defaultDt, uint32_t flags = RF_START_NEW)
    {
        header = ReplayHeader();
        header.version = REPLAY_VERSION;
        header.seed = seed;
        header.mode = mode;
        header.dailyDate = dailyDate;
        header.flags = flags;
        header.defaultDtBits = floatToBits(defaultDt);
        runs.clear();
    }

    static size_t varU32Size(uint32_t v)
    {
        size_t n = 1;
        while (v >= 0x80u) { v >>= 7; n++; }
        return n;
    }

    size_t runByteSize(const ReplayRun &r) const
    {
        size_t n = varU32Size(r.count) + 1u;
        if (r.buttons != 0)                   n += varU32Size(r.buttons);
        if (r.xBits != 0)                     n += 4u;
        if (r.yBits != 0)                     n += 4u;
        if (r.lookXBits != 0)                 n += 4u;
        if (r.dtBits != header.defaultDtBits) n += 4u;
        return n;
    }

    static bool validDtBits(uint32_t bits)
    {
        float dt = 0.0f;
        memcpy(&dt, &bits, sizeof dt);
        return std::isfinite(dt) && dt > 0.0f;
    }

    void pushFrame(const Pad &p, float dt)
    {
        ReplayRun r;
        r.count = 1;
        r.buttons = packButtons(p);
        r.xBits = floatToBits(p.x);
        r.yBits = floatToBits(p.y);
        r.lookXBits = floatToBits(p.lookX);
        r.dtBits = floatToBits(dt);
        if (!runs.empty() && runs.back().sameInput(r) && runs.back().count < 0xFFFFFFFFu) {
            header.payloadBytes -= (uint32_t)runByteSize(runs.back());
            runs.back().count++;
            header.payloadBytes += (uint32_t)runByteSize(runs.back());
        } else {
            runs.push_back(r);
            header.runCount = (uint32_t)runs.size();
            header.payloadBytes += (uint32_t)runByteSize(r);
        }
        header.frameCount++;
    }

    size_t rawBytes() const { return (size_t)header.frameCount * 20u; }

    size_t encodedBytes() const { return REPLAY_HEADER_BYTES + (size_t)header.payloadBytes + REPLAY_TRAILER_BYTES; }

    double rleRatio() const
    {
        const size_t raw = rawBytes();
        const size_t enc = header.payloadBytes;
        return enc > 0 ? (double)raw / (double)enc : 0.0;
    }

    bool encode(std::vector<uint8_t> &out) const
    {
        if (runs.size() > 0xFFFFFFFFu) return false;
        std::vector<uint8_t> payload;
        payload.reserve(runs.size() * 4u);
        uint32_t totalFrames = 0;
        for (const ReplayRun &r : runs) {
            if (r.count == 0) return false;
            if (0xFFFFFFFFu - totalFrames < r.count) return false;
            totalFrames += r.count;
            replay_io::putVarU32(payload, r.count);
            uint8_t mask = 0;
            if (r.buttons != 0)                   mask |= RM_BUTTONS;
            if (r.xBits != 0)                     mask |= RM_X;
            if (r.yBits != 0)                     mask |= RM_Y;
            if (r.lookXBits != 0)                 mask |= RM_LOOK_X;
            if (r.dtBits != header.defaultDtBits) mask |= RM_DT;
            payload.push_back(mask);
            if (mask & RM_BUTTONS) replay_io::putVarU32(payload, r.buttons);
            if (mask & RM_X)       replay_io::putU32LE(payload, r.xBits);
            if (mask & RM_Y)       replay_io::putU32LE(payload, r.yBits);
            if (mask & RM_LOOK_X)  replay_io::putU32LE(payload, r.lookXBits);
            if (mask & RM_DT)      replay_io::putU32LE(payload, r.dtBits);
        }

        out.clear();
        out.reserve(REPLAY_HEADER_BYTES + payload.size() + REPLAY_TRAILER_BYTES);
        for (int i = 0; i < 8; i++) out.push_back((uint8_t)REPLAY_MAGIC[i]);
        replay_io::putU32LE(out, REPLAY_VERSION);
        replay_io::putU32LE(out, header.seed);
        replay_io::putU32LE(out, (uint32_t)header.mode);
        replay_io::putU32LE(out, (uint32_t)header.dailyDate);
        replay_io::putU32LE(out, header.flags);
        replay_io::putU32LE(out, header.defaultDtBits);
        replay_io::putU32LE(out, totalFrames);
        replay_io::putU32LE(out, (uint32_t)runs.size());
        replay_io::putU32LE(out, (uint32_t)payload.size());
        out.insert(out.end(), payload.begin(), payload.end());
        const uint32_t sum = replayChecksum(out.data(), out.size());
        replay_io::putU32LE(out, sum);
        return true;
    }

    bool decode(const uint8_t *data, size_t len)
    {
        if (!data || len < REPLAY_HEADER_BYTES + REPLAY_TRAILER_BYTES) return false;
        if (memcmp(data, REPLAY_MAGIC, 8) != 0) return false;

        const size_t bodyLen = len - REPLAY_TRAILER_BYTES;
        size_t sumPos = bodyLen;
        uint32_t storedSum = 0;
        if (!replay_io::getU32LE(data, len, sumPos, storedSum)) return false;
        if (storedSum != replayChecksum(data, bodyLen)) return false;

        size_t pos = 8;
        ReplayHeader h;
        uint32_t modeRaw = 0, dateRaw = 0;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.version)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.seed)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, modeRaw)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, dateRaw)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.flags)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.defaultDtBits)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.frameCount)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.runCount)) return false;
        if (!replay_io::getU32LE(data, bodyLen, pos, h.payloadBytes)) return false;

        h.mode = (int32_t)modeRaw;
        h.dailyDate = (int32_t)dateRaw;
        if (h.version != REPLAY_VERSION) return false;
        if (h.mode < 0 || h.mode >= MODE_COUNT) return false;
        if (h.dailyDate < 0) return false;
        if (REPLAY_HEADER_BYTES + (size_t)h.payloadBytes != bodyLen) return false;
        if (h.runCount > h.payloadBytes) return false;
        if (!validDtBits(h.defaultDtBits)) return false;

        std::vector<ReplayRun> parsed;
        parsed.reserve(std::min<uint32_t>(h.runCount, 65536u));
        uint32_t totalFrames = 0;
        for (uint32_t i = 0; i < h.runCount; i++) {
            ReplayRun r;
            if (!replay_io::getVarU32(data, bodyLen, pos, r.count) || r.count == 0) return false;
            if (pos >= bodyLen) return false;
            const uint8_t mask = data[pos++];
            if (mask & ~0x1Fu) return false;
            if (mask & RM_BUTTONS) {
                if (!replay_io::getVarU32(data, bodyLen, pos, r.buttons)) return false;
            }
            if ((mask & RM_X) && !replay_io::getU32LE(data, bodyLen, pos, r.xBits)) return false;
            if ((mask & RM_Y) && !replay_io::getU32LE(data, bodyLen, pos, r.yBits)) return false;
            if ((mask & RM_LOOK_X) && !replay_io::getU32LE(data, bodyLen, pos, r.lookXBits)) return false;
            if (mask & RM_DT) {
                if (!replay_io::getU32LE(data, bodyLen, pos, r.dtBits)) return false;
            } else {
                r.dtBits = h.defaultDtBits;
            }
            if (!validDtBits(r.dtBits)) return false;
            if (0xFFFFFFFFu - totalFrames < r.count) return false;
            totalFrames += r.count;
            parsed.push_back(r);
        }

        if (pos != bodyLen || totalFrames != h.frameCount) return false;
        header = h;
        runs.swap(parsed);
        return true;
    }

    bool saveFile(const std::string &path) const
    {
        std::vector<uint8_t> bytes;
        if (!encode(bytes)) return false;
        const std::string tmp = path + ".tmp";
        FILE *f = fopen(tmp.c_str(), "wb");
        if (!f) return false;
        bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && fflush(f) == 0;
        fsync(fileno(f));
        ok = fclose(f) == 0 && ok;
        if (ok) ok = rename(tmp.c_str(), path.c_str()) == 0;
        if (!ok) unlink(tmp.c_str());
        return ok;
    }

    bool loadFile(const std::string &path)
    {
        FILE *f = fopen(path.c_str(), "rb");
        if (!f) return false;
        if (fseek(f, 0, SEEK_END) != 0) {
            fclose(f);
            return false;
        }
        const long sz = ftell(f);
        if (sz < (long)(REPLAY_HEADER_BYTES + REPLAY_TRAILER_BYTES) || sz > 64L * 1024L * 1024L) {
            fclose(f);
            return false;
        }
        rewind(f);
        std::vector<uint8_t> bytes((size_t)sz);
        const size_t n = fread(bytes.data(), 1, bytes.size(), f);
        fclose(f);
        if (n != bytes.size()) return false;
        return decode(bytes.data(), bytes.size());
    }
};

struct ReplayRecorder {
    ReplayTape tape;
    bool recording = false;

    void startNew(Game &g, uint32_t seed, int32_t mode = MODE_STANDARD, int32_t dailyDate = 0, float defaultDt = 1.0f / 30.0f)
    {
        g.selectedMode = (mode >= 0 && mode < MODE_COUNT) ? mode : MODE_STANDARD;
        g.dailyOverride = (g.selectedMode == MODE_DAILY && dailyDate > 0) ? dailyDate : 0;
        g.dice = 2463534242u;
        g.newGame(seed);
        uint32_t flags = RF_START_NEW;
        if (g.view3d)    flags |= RF_START_3D;
        if (g.useNeural) flags |= RF_NEURAL;
        if (g.keyboard)  flags |= RF_KEYBOARD;
        tape.reset(seed, g.s.mode, g.s.dailyDate, defaultDt, flags);
        recording = true;
    }

    void record(const Pad &p, float dt)
    {
        if (!recording) return;
        tape.pushFrame(p, dt);
    }

    void stop() { recording = false; }

    bool save(const std::string &path) const { return tape.saveFile(path); }

    bool saveLastRun(const std::string &dir) const { return tape.saveFile(dir + "/last_run.rec"); }
};

struct ReplayPlayer {
    ReplayTape tape;
    size_t runIdx = 0;
    uint32_t runOff = 0;
    uint32_t frameIdx = 0;

    bool load(const ReplayTape &t)
    {
        tape = t;
        reset();
        return true;
    }

    bool loadFile(const std::string &path)
    {
        ReplayTape t;
        if (!t.loadFile(path)) return false;
        tape = std::move(t);
        reset();
        return true;
    }

    void reset()
    {
        runIdx = 0;
        runOff = 0;
        frameIdx = 0;
    }

    bool done() const { return frameIdx >= tape.header.frameCount; }

    uint32_t frame() const { return frameIdx; }

    uint32_t totalFrames() const { return tape.header.frameCount; }

    void prepareGame(Game &g) const
    {
        g.selectedMode = (tape.header.mode >= 0 && tape.header.mode < MODE_COUNT) ? tape.header.mode : MODE_STANDARD;
        g.dailyOverride = (g.selectedMode == MODE_DAILY && tape.header.dailyDate > 0) ? tape.header.dailyDate : 0;
        g.useNeural = (tape.header.flags & RF_NEURAL) != 0;
        g.keyboard = (tape.header.flags & RF_KEYBOARD) != 0;
        if (tape.header.flags & RF_START_NEW) {
            g.dice = 2463534242u;
            g.newGame(tape.header.seed);
        }
        const bool want3d = (tape.header.flags & RF_START_3D) != 0;
        if (g.view3d != want3d) g.setView3d(want3d);
        g.view3dBlend = want3d ? 1.0f : 0.0f;
    }

    bool next(Pad &outPad, float &outDt)
    {
        while (runIdx < tape.runs.size() && runOff >= tape.runs[runIdx].count) {
            runIdx++;
            runOff = 0;
        }
        if (runIdx >= tape.runs.size()) return false;
        const ReplayRun &r = tape.runs[runIdx];
        outPad = unpackPad(r.buttons, r.xBits, r.yBits, r.lookXBits);
        outDt = bitsToFloat(r.dtBits);
        runOff++;
        frameIdx++;
        return true;
    }
};

// Fixed 600-frame (10 s at 60 fps) live ring buffer for Instant Replay / Death Cam.
// Zero heap allocation during capture.
struct DeathCamFrame {
    float x = 0.0f, y = 0.0f;
    float thingX = 0.0f, thingY = 0.0f;
    float kikoX = 0.0f, kikoY = 0.0f;
    float decoyX = 0.0f, decoyY = 0.0f;
    float yaw = -1.5707963f;
    float view3dBlend = 0.0f;
    float bob = 0.0f;
    float stride = 0.0f;
    float time = 0.0f;
    float caught = 0.0f;
    float stare = 0.0f;
    float listens = 0.0f;
    double day = 9.0 / 24.0;
    int32_t days = 0;
    uint32_t padButtons = 0;
    uint32_t padXBits = 0, padYBits = 0, padLookXBits = 0, dtBits = 0;
    uint8_t screen = PLAY;
    int8_t face = 0;
    uint8_t kikoMode = 0;
    uint8_t flags = 0;
};

struct InstantReplayBuffer {
    static const uint8_t DF_WALKING   = 1u << 0;
    static const uint8_t DF_RUNNING   = 1u << 1;
    static const uint8_t DF_FACE_LEFT = 1u << 2;
    static const uint8_t DF_VIEW3D    = 1u << 3;
    static const uint8_t DF_THING_ON  = 1u << 4;
    static const uint8_t DF_THING_WLK = 1u << 5;
    static const uint8_t DF_DECOY     = 1u << 6;
    static const uint8_t DF_KIKO_LEFT = 1u << 7;

    DeathCamFrame frames[INSTANT_REPLAY_FRAMES];
    size_t writePos = 0;
    size_t filled = 0;

    void clear()
    {
        writePos = 0;
        filled = 0;
    }

    size_t count() const { return filled; }

    void capture(const Game &g, const Pad &p, float dt)
    {
        DeathCamFrame &f = frames[writePos];
        f.x = g.s.x;
        f.y = g.s.y;
        f.thingX = g.thing.x;
        f.thingY = g.thing.y;
        f.kikoX = g.kiko.x;
        f.kikoY = g.kiko.y;
        f.decoyX = g.decoyX;
        f.decoyY = g.decoyY;
        f.yaw = g.yaw;
        f.view3dBlend = g.view3dBlend;
        f.bob = g.bob;
        f.stride = g.stride;
        f.time = g.time;
        f.caught = g.caught;
        f.stare = g.stare;
        f.listens = g.listens;
        f.day = g.s.day;
        f.days = g.s.days;
        f.padButtons = packButtons(p);
        f.padXBits = floatToBits(p.x);
        f.padYBits = floatToBits(p.y);
        f.padLookXBits = floatToBits(p.lookX);
        f.dtBits = floatToBits(dt);
        f.screen = (uint8_t)g.screen;
        f.face = (int8_t)g.face;
        f.kikoMode = (uint8_t)g.kiko.mode;
        uint8_t fl = 0;
        if (g.walking)     fl |= DF_WALKING;
        if (g.running)     fl |= DF_RUNNING;
        if (g.faceLeft)    fl |= DF_FACE_LEFT;
        if (g.view3d)      fl |= DF_VIEW3D;
        if (g.thing.on)    fl |= DF_THING_ON;
        if (g.thing.walks) fl |= DF_THING_WLK;
        if (g.decoyActive) fl |= DF_DECOY;
        if (g.kiko.left)   fl |= DF_KIKO_LEFT;
        f.flags = fl;
        writePos = (writePos + 1) % INSTANT_REPLAY_FRAMES;
        if (filled < INSTANT_REPLAY_FRAMES) filled++;
    }

    // Index 0 is oldest captured frame, count()-1 is newest.
    const DeathCamFrame *at(size_t idx) const
    {
        if (idx >= filled) return nullptr;
        const size_t start = filled < INSTANT_REPLAY_FRAMES ? 0 : writePos;
        return &frames[(start + idx) % INSTANT_REPLAY_FRAMES];
    }

    void applyFrame(Game &dst, const DeathCamFrame &f) const
    {
        dst.s.x = f.x;
        dst.s.y = f.y;
        dst.s.day = f.day;
        dst.s.days = f.days;
        dst.thing.x = f.thingX;
        dst.thing.y = f.thingY;
        dst.thing.on = (f.flags & DF_THING_ON) != 0;
        dst.thing.walks = (f.flags & DF_THING_WLK) != 0;
        dst.kiko.x = f.kikoX;
        dst.kiko.y = f.kikoY;
        dst.kiko.mode = f.kikoMode;
        dst.kiko.left = (f.flags & DF_KIKO_LEFT) != 0;
        dst.decoyX = f.decoyX;
        dst.decoyY = f.decoyY;
        dst.decoyActive = (f.flags & DF_DECOY) != 0;
        dst.yaw = f.yaw;
        dst.view3d = (f.flags & DF_VIEW3D) != 0;
        dst.view3dBlend = f.view3dBlend;
        dst.bob = f.bob;
        dst.stride = f.stride;
        dst.time = f.time;
        dst.caught = f.caught;
        dst.stare = f.stare;
        dst.listens = f.listens;
        dst.face = f.face;
        dst.walking = (f.flags & DF_WALKING) != 0;
        dst.running = (f.flags & DF_RUNNING) != 0;
        dst.faceLeft = (f.flags & DF_FACE_LEFT) != 0;
        dst.screen = (Screen)f.screen;
    }

    bool toTape(ReplayTape &out, uint32_t seed, int32_t mode, int32_t dailyDate,
                float defaultDt = 1.0f / 60.0f, uint32_t flags = 0) const
    {
        out.reset(seed, mode, dailyDate, defaultDt, flags);
        for (size_t i = 0; i < filled; i++) {
            const DeathCamFrame *f = at(i);
            if (!f) return false;
            const Pad p = unpackPad(f->padButtons, f->padXBits, f->padYBits, f->padLookXBits);
            out.pushFrame(p, bitsToFloat(f->dtBits));
        }
        return true;
    }

    bool saveLastRun(const std::string &dir, uint32_t seed, int32_t mode, int32_t dailyDate,
                     float defaultDt = 1.0f / 60.0f, uint32_t flags = 0) const
    {
        ReplayTape t;
        if (!toTape(t, seed, mode, dailyDate, defaultDt, flags)) return false;
        return t.saveFile(dir + "/last_run.rec");
    }
};

}  // namespace isle
