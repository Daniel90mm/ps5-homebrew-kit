// Zero-heap deterministic NPC gossip and rumor propagation for Island.
// Six villagers, six plus one directed trust/suspicion graph, physical witness and
// overhearing rules, bounded rumor distortion, epistemic isolation, and a one-line
// ASCII prompt memory emitter for small models such as Bonsai 9B.
// Pure C++17. All state lives in fixed arrays and an explicit 64-bit PRNG state.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace isle {

[[noreturn]] inline void gossipFail(const char *message)
{
    fprintf(stderr, "gossip_sim: %s\n", message ? message : "error");
    abort();
}

inline float gossipClampFinite(float value, float lo, float hi)
{
    if (!(value == value) || value > 3.402823466e38f || value < -3.402823466e38f)
        gossipFail("non-finite float");
    return value < lo ? lo : (value > hi ? hi : value);
}

inline int gossipClampInt(int value, int lo, int hi)
{
    return value < lo ? lo : (value > hi ? hi : value);
}

// SplitMix64 with an explicit public state. No global rand and no clock.
struct GossipRng {
    uint64_t state = 0;

    explicit GossipRng(uint64_t seed = 0) : state(seed) {}

    uint64_t next64()
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    uint32_t next32() { return (uint32_t)(next64() >> 32); }

    uint32_t below(uint32_t bound)
    {
        if (bound == 0) gossipFail("GossipRng::below with zero bound");
        return (uint32_t)(((uint64_t)next32() * (uint64_t)bound) >> 32);
    }

    float unit()
    {
        return (float)(next64() >> 40) * (1.0f / 16777216.0f);
    }

    bool chance(float probability)
    {
        if (!(probability == probability) || probability < 0.0f || probability > 1.0f)
            gossipFail("GossipRng::chance with bad probability");
        if (probability <= 0.0f) return false;
        if (probability >= 1.0f) return true;
        return unit() < probability;
    }
};

inline constexpr int GOSSIP_MIRA = 0;
inline constexpr int GOSSIP_OTTO = 1;
inline constexpr int GOSSIP_BEA = 2;
inline constexpr int GOSSIP_STEN = 3;
inline constexpr int GOSSIP_PIP = 4;
inline constexpr int GOSSIP_KIKO = 5;
inline constexpr int GOSSIP_VILLAGER_COUNT = 6;
inline constexpr int GOSSIP_PLAYER = 6;
inline constexpr int GOSSIP_NODE_COUNT = 7;
inline constexpr int GOSSIP_SOURCE_SELF = 7;

inline constexpr int GOSSIP_MAX_FACTS = 64;
inline constexpr int GOSSIP_MAX_KNOWLEDGE = 40;
inline constexpr int GOSSIP_FACT_TEXT_BYTES = 64;
inline constexpr int GOSSIP_PROMPT_BYTES = 192;
inline constexpr int GOSSIP_PROMPT_MAX_TOKENS = (GOSSIP_PROMPT_BYTES + 2) / 3;
inline constexpr int GOSSIP_MAX_HOPS = 12;
inline constexpr int GOSSIP_MAX_SEVERITY = 4;
inline constexpr int GOSSIP_MAX_MEET_TRANSFERS = 8;
inline constexpr int GOSSIP_CONFIDENCE_MAX = 1000;
inline constexpr int GOSSIP_CONFIDENCE_MIN = 40;

inline constexpr float GOSSIP_TRUST_MIN = 0.0f;
inline constexpr float GOSSIP_TRUST_MAX = 1.0f;
inline constexpr float GOSSIP_SUSPICION_MIN = 0.0f;
inline constexpr float GOSSIP_SUSPICION_MAX = 1.0f;
inline constexpr float GOSSIP_SIGHT_RANGE = 10.0f;
inline constexpr float GOSSIP_HEAR_RANGE = 14.0f;
inline constexpr float GOSSIP_WALL_HEAR_FACTOR = 0.5f;
inline constexpr float GOSSIP_POOR_HEAR_FACTOR = 0.5f;
inline constexpr float GOSSIP_RELIABILITY_DECAY = 0.86f;
inline constexpr float GOSSIP_ANXIETY_AMPLIFY = 0.60f;

inline constexpr const char *GOSSIP_NAMES[GOSSIP_NODE_COUNT] = {
    "Mira", "Otto", "Bea", "Sten", "Pip", "Kiko", "Player"
};

inline const char *gossipNodeName(int node)
{
    if (node < 0 || node >= GOSSIP_NODE_COUNT) gossipFail("invalid node id for name");
    return GOSSIP_NAMES[node];
}

enum GossipFactType : uint8_t {
    GOSSIP_FACT_ACTION = 0,   // something the player did
    GOSSIP_FACT_CLAIM = 1,    // a claim the player made
    GOSSIP_FACT_SECRET = 2,   // a fact that starts with one holder
    GOSSIP_FACT_THREAT = 3,   // an alarming claim that anxious people enlarge
    GOSSIP_FACT_TYPES = 4
};

enum GossipHearing : uint8_t {
    GOSSIP_HEAR_OFF = 0,
    GOSSIP_HEAR_POOR = 1,
    GOSSIP_HEAR_CLEAR = 2
};

enum GossipKnowledgeFlag : uint8_t {
    GOSSIP_KNOWN_WITNESSED = 1,
    GOSSIP_KNOWN_DIRECT_PLAYER = 2,
    GOSSIP_KNOWN_SEEDED = 4,
    GOSSIP_KNOWN_RUMOR = 8
};

struct GossipTraits {
    float anxiety;
    float skepticism;
    float gossip;
};

// Anxiety drives threat amplification, skepticism lowers received confidence,
// and gossip raises both transmission chance and the number of facts sent per meeting.
inline constexpr GossipTraits GOSSIP_TRAITS[GOSSIP_VILLAGER_COUNT] = {
    {0.25f, 0.40f, 0.55f},  // Mira: direct and steady
    {0.85f, 0.25f, 0.65f},  // Otto: warm and nervous
    {0.30f, 0.80f, 0.50f},  // Bea: careful and skeptical
    {0.15f, 0.55f, 0.25f},  // Sten: calm and slow to pass news
    {0.80f, 0.10f, 0.95f},  // Pip: excited and fast
    {0.65f, 0.20f, 0.75f}   // Kiko: anxious and repeats what he hears
};

struct GossipVillager {
    float x = 0.0f;
    float y = 0.0f;
    bool indoors = false;
    GossipHearing hearing = GOSSIP_HEAR_CLEAR;
};

struct GossipPerception {
    bool witnessed = false;
    bool overheard = false;
    bool occluded = false;
    float distance = 0.0f;
};

struct GossipFact {
    uint32_t id = 0;
    uint8_t type = 0;
    uint8_t subject = 0;
    uint8_t origin = 0;
    uint8_t baseSeverity = 1;
    char text[GOSSIP_FACT_TEXT_BYTES + 1] = {};
};

struct GossipKnowledge {
    uint32_t factId = 0;
    uint64_t learnedTick = 0;
    uint16_t confidence = 0;
    uint8_t hop = 0;
    uint8_t source = GOSSIP_SOURCE_SELF;
    uint8_t severity = 1;
    uint8_t flags = 0;
};

struct GossipTransfer {
    int from = -1;
    int to = -1;
    uint32_t factId = 0;
    uint8_t hop = 0;
    uint8_t severity = 0;
    uint8_t source = 0;
    uint16_t confidence = 0;
};

struct GossipMeetResult {
    int count = 0;
    GossipTransfer transfers[GOSSIP_MAX_MEET_TRANSFERS] = {};
};

struct GossipPrompt {
    char text[GOSSIP_PROMPT_BYTES + 1] = {};
    uint16_t bytes = 0;
    uint16_t tokenEstimate = 0;
};

// Strip control markers, newlines, control bytes and non-ASCII bytes.
// Output is plain printable ASCII, spaces collapsed, and always null terminated.
inline size_t gossipSanitizeAscii(const char *raw, char *out, size_t outCap)
{
    if (!raw || !out || outCap == 0) gossipFail("bad sanitize buffer");
    static const char *const BRACKET_MARKERS[] = {"[INST]", "[/INST]", "[SYSTEM]", "[/SYSTEM]"};
    size_t len = 0;
    bool pendingSpace = false;
    const auto markSpace = [&]() {
        if (len > 0) pendingSpace = true;
    };
    for (size_t i = 0; raw[i] != '\0';) {
        const unsigned char c = (unsigned char)raw[i];
        if (c == '<') {
            static const char *const ANGLE_MARKERS[] = {"<<SYS>>", "<</SYS>>", "<s>", "</s>"};
            bool angleMarked = false;
            for (const char *token : ANGLE_MARKERS) {
                const size_t n = strlen(token);
                bool same = true;
                for (size_t k = 0; k < n; k++) {
                    char a = raw[i + k];
                    if (a == '\0') {
                        same = false;
                        break;
                    }
                    if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
                    char b = token[k];
                    if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
                    if (a != b) {
                        same = false;
                        break;
                    }
                }
                if (same) {
                    i += n;
                    markSpace();
                    angleMarked = true;
                    break;
                }
            }
            if (angleMarked) continue;
            if (raw[i + 1] == '|') {
                size_t j = i + 2;
                while (raw[j] != '\0' && !(raw[j] == '|' && raw[j + 1] == '>')) j++;
                if (raw[j] != '\0') j += 2;
                i = j;
                markSpace();
                continue;
            }
            size_t j = i + 1;
            while (j < i + 25 && raw[j] != '\0' && raw[j] != '>') {
                const unsigned char d = (unsigned char)raw[j];
                const bool allowed = (d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z') ||
                                     (d >= '0' && d <= '9') || d == '/' || d == '_' ||
                                     d == '-' || d == ':' || d == '|' || d == '<';
                if (!allowed) break;
                j++;
            }
            if (j > i + 1 && raw[j] == '>') {
                i = j + 1;
                markSpace();
                continue;
            }
        }
        if (c == '[') {
            bool matched = false;
            for (const char *token : BRACKET_MARKERS) {
                const size_t n = strlen(token);
                bool same = true;
                for (size_t k = 0; k < n; k++) {
                    char a = raw[i + k];
                    if (a == '\0') {
                        same = false;
                        break;
                    }
                    if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
                    char b = token[k];
                    if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
                    if (a != b) {
                        same = false;
                        break;
                    }
                }
                if (same) {
                    i += n;
                    markSpace();
                    matched = true;
                    break;
                }
            }
            if (matched) continue;
        }
        if (c >= 32 && c <= 126) {
            if (c == ' ') {
                markSpace();
                i++;
                continue;
            }
            if (pendingSpace) {
                if (len + 1 < outCap) out[len++] = ' ';
                pendingSpace = false;
            }
            if (len + 1 < outCap) out[len++] = (char)c;
            i++;
            continue;
        }
        markSpace();
        i++;
    }
    out[len] = '\0';
    return len;
}

inline void gossipAppend(char *out, size_t cap, size_t &len, const char *text)
{
    if (!out || !text || cap == 0) gossipFail("bad append buffer");
    for (size_t i = 0; text[i] != '\0'; i++) {
        const unsigned char c = (unsigned char)text[i];
        if (c < 32 || c > 126) gossipFail("non-ASCII append");
        if (len + 1 < cap) out[len++] = (char)c;
    }
    out[len] = '\0';
}

struct GossipEngine {
    explicit GossipEngine(uint64_t seed = 0) { reset(seed); }

    void reset(uint64_t seed)
    {
        rng_.state = seed;
        static const float DEFAULT_X[GOSSIP_VILLAGER_COUNT] = {0.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f};
        for (int i = 0; i < GOSSIP_VILLAGER_COUNT; i++) {
            people_[i].x = DEFAULT_X[i];
            people_[i].y = 0.0f;
            people_[i].indoors = false;
            people_[i].hearing = GOSSIP_HEAR_CLEAR;
            mindCount_[i] = 0;
            for (int k = 0; k < GOSSIP_MAX_KNOWLEDGE; k++) mind_[i][k] = GossipKnowledge();
        }
        for (int i = 0; i < GOSSIP_NODE_COUNT; i++) {
            for (int j = 0; j < GOSSIP_NODE_COUNT; j++) {
                if (i == j) {
                    trust_[i][j] = 1.0f;
                    suspicion_[i][j] = 0.0f;
                } else {
                    trust_[i][j] = 0.5f;
                    const float baseSus = (i < GOSSIP_VILLAGER_COUNT)
                                              ? 0.05f + 0.15f * GOSSIP_TRAITS[i].skepticism
                                              : 0.07f;
                    suspicion_[i][j] = gossipClampFinite(baseSus, GOSSIP_SUSPICION_MIN, GOSSIP_SUSPICION_MAX);
                }
            }
        }
        factCount_ = 0;
        for (int i = 0; i < GOSSIP_MAX_FACTS; i++) facts_[i] = GossipFact();
    }

    void setVillager(int who, float x, float y, bool indoors, GossipHearing hearing)
    {
        checkVillager(who);
        if (!(x == x) || x > 3.402823466e38f || x < -3.402823466e38f)
            gossipFail("non-finite villager x");
        if (!(y == y) || y > 3.402823466e38f || y < -3.402823466e38f)
            gossipFail("non-finite villager y");
        if (hearing != GOSSIP_HEAR_OFF && hearing != GOSSIP_HEAR_POOR && hearing != GOSSIP_HEAR_CLEAR)
            gossipFail("invalid hearing state");
        people_[who].x = x;
        people_[who].y = y;
        people_[who].indoors = indoors;
        people_[who].hearing = hearing;
    }

    float trust(int from, int to) const
    {
        checkNode(from);
        checkNode(to);
        return trust_[from][to];
    }

    float suspicion(int from, int to) const
    {
        checkNode(from);
        checkNode(to);
        return suspicion_[from][to];
    }

    void setTrust(int from, int to, float value)
    {
        checkNode(from);
        checkNode(to);
        trust_[from][to] = gossipClampFinite(value, GOSSIP_TRUST_MIN, GOSSIP_TRUST_MAX);
    }

    void setSuspicion(int from, int to, float value)
    {
        checkNode(from);
        checkNode(to);
        suspicion_[from][to] = gossipClampFinite(value, GOSSIP_SUSPICION_MIN, GOSSIP_SUSPICION_MAX);
    }

    void adjustTrust(int from, int to, float delta)
    {
        checkNode(from);
        checkNode(to);
        if (!(delta == delta) || delta > 3.402823466e38f || delta < -3.402823466e38f)
            gossipFail("non-finite trust delta");
        trust_[from][to] = gossipClampFinite(trust_[from][to] + delta, GOSSIP_TRUST_MIN, GOSSIP_TRUST_MAX);
    }

    void adjustSuspicion(int from, int to, float delta)
    {
        checkNode(from);
        checkNode(to);
        if (!(delta == delta) || delta > 3.402823466e38f || delta < -3.402823466e38f)
            gossipFail("non-finite suspicion delta");
        suspicion_[from][to] = gossipClampFinite(suspicion_[from][to] + delta, GOSSIP_SUSPICION_MIN, GOSSIP_SUSPICION_MAX);
    }

    // A player claim or action at a position. Villagers who see it get hop 0 with
    // witnessed provenance; villagers who only hear it get hop 0 from the player.
    // Returns 0 without changing state if the sanitized text is empty or the
    // fixed fact catalog is full, so the caller can report that explicitly.
    uint32_t playerEvent(uint64_t tick, int subject, GossipFactType type, int severity,
                         const char *text, float x, float y, bool indoors,
                         GossipPerception *perceptions = nullptr)
    {
        if (subject < 0 || subject >= GOSSIP_NODE_COUNT) gossipFail("invalid event subject");
        if (type < GOSSIP_FACT_ACTION || type >= GOSSIP_FACT_TYPES) gossipFail("invalid fact type");
        if (severity < 1 || severity > GOSSIP_MAX_SEVERITY) gossipFail("invalid severity");
        if (!text) gossipFail("null event text");
        if (!(x == x) || x > 3.402823466e38f || x < -3.402823466e38f) gossipFail("non-finite event x");
        if (!(y == y) || y > 3.402823466e38f || y < -3.402823466e38f) gossipFail("non-finite event y");
        char clean[GOSSIP_FACT_TEXT_BYTES + 1];
        gossipSanitizeAscii(text, clean, sizeof clean);
        if (perceptions) {
            for (int v = 0; v < GOSSIP_VILLAGER_COUNT; v++) {
                const float dx = x - people_[v].x;
                const float dy = y - people_[v].y;
                const float dist = sqrtf(dx * dx + dy * dy);
                if (!(dist == dist) || dist > 3.402823466e38f) gossipFail("distance overflow");
                perceptions[v] = GossipPerception();
                perceptions[v].distance = dist;
                perceptions[v].occluded = people_[v].indoors != indoors;
            }
        }
        if (clean[0] == '\0') return 0;
        if (factCount_ >= GOSSIP_MAX_FACTS) return 0;
        const uint32_t factId = addFact(type, subject, GOSSIP_PLAYER, severity, clean);
        for (int v = 0; v < GOSSIP_VILLAGER_COUNT; v++) {
            const GossipVillager &p = people_[v];
            const float dx = x - p.x;
            const float dy = y - p.y;
            const float dist = sqrtf(dx * dx + dy * dy);
            if (!(dist == dist) || dist > 3.402823466e38f) gossipFail("distance overflow");
            const bool occluded = p.indoors != indoors;
            const bool saw = !occluded && dist <= GOSSIP_SIGHT_RANGE;
            float hearRange = 0.0f;
            if (p.hearing != GOSSIP_HEAR_OFF) {
                hearRange = GOSSIP_HEAR_RANGE;
                if (p.hearing == GOSSIP_HEAR_POOR) hearRange *= GOSSIP_POOR_HEAR_FACTOR;
                if (occluded) hearRange *= GOSSIP_WALL_HEAR_FACTOR;
            }
            const bool heard = p.hearing != GOSSIP_HEAR_OFF && dist <= hearRange;
            if (perceptions) {
                perceptions[v].witnessed = saw;
                perceptions[v].overheard = heard;
                perceptions[v].occluded = occluded;
            }
            if (!saw && !heard) continue;
            int conf = 0;
            if (saw) {
                const float frac = gossipClampFinite(dist / GOSSIP_SIGHT_RANGE, 0.0f, 1.0f);
                conf = (int)(860.0f + 200.0f * (1.0f - frac) + 0.5f);
            } else {
                const float frac = gossipClampFinite(dist / hearRange, 0.0f, 1.0f);
                conf = (int)(420.0f + 380.0f * (1.0f - frac) + 0.5f);
                if (p.hearing == GOSSIP_HEAR_POOR) conf = (int)((float)conf * 0.85f + 0.5f);
                if (occluded) conf = (int)((float)conf * 0.80f + 0.5f);
            }
            conf = gossipClampInt(conf, 1, GOSSIP_CONFIDENCE_MAX);
            const uint8_t flags = saw ? (uint8_t)GOSSIP_KNOWN_WITNESSED : (uint8_t)GOSSIP_KNOWN_DIRECT_PLAYER;
            adjustTrustInternal(v, GOSSIP_PLAYER, saw ? 0.010f : 0.005f);
            float susDelta = 0.001f * (float)severity;
            if (type == GOSSIP_FACT_THREAT) susDelta = 0.020f * (float)severity;
            else if (type == GOSSIP_FACT_SECRET) susDelta = 0.012f * (float)severity;
            else if (type == GOSSIP_FACT_CLAIM) susDelta = 0.004f * (float)severity;
            adjustSuspicionInternal(v, GOSSIP_PLAYER, susDelta);
            learnKnowledge(v, factId, tick, conf, 0, GOSSIP_PLAYER, severity, flags);
        }
        return factId;
    }

    // Give one villager a secret. Nobody else learns it until someone who knows it passes it on.
    // Returns 0 without changing state if the sanitized text is empty or the catalog is full.
    uint32_t seedSecret(int holder, int subject, int severity, const char *text, uint64_t tick)
    {
        checkVillager(holder);
        if (subject < 0 || subject >= GOSSIP_NODE_COUNT) gossipFail("invalid secret subject");
        if (severity < 1 || severity > GOSSIP_MAX_SEVERITY) gossipFail("invalid severity");
        if (!text) gossipFail("null secret text");
        char clean[GOSSIP_FACT_TEXT_BYTES + 1];
        gossipSanitizeAscii(text, clean, sizeof clean);
        if (clean[0] == '\0' || factCount_ >= GOSSIP_MAX_FACTS) return 0;
        const uint32_t factId = addFact(GOSSIP_FACT_SECRET, subject, holder, severity, clean);
        learnKnowledge(holder, factId, tick, 900, 0, GOSSIP_SOURCE_SELF, severity, GOSSIP_KNOWN_SEEDED);
        return factId;
    }

    // Two villagers meet and pass up to a personality-limited number of facts in each direction.
    int meet(int a, int b, uint64_t tick, GossipMeetResult *result = nullptr)
    {
        checkVillager(a);
        checkVillager(b);
        if (a == b) gossipFail("meeting needs two different villagers");
        if (result) *result = GossipMeetResult();
        int total = 0;
        total += spreadDirection(a, b, tick, result);
        total += spreadDirection(b, a, tick, result);
        return total;
    }

    bool knows(int who, uint32_t factId) const
    {
        checkVillager(who);
        return findKnowledgeIndex(who, factId) >= 0;
    }

    int knowledgeCount(int who) const
    {
        checkVillager(who);
        return mindCount_[who];
    }

    const GossipKnowledge *knowledgeAt(int who, int index) const
    {
        checkVillager(who);
        if (index < 0 || index >= mindCount_[who]) return nullptr;
        return &mind_[who][index];
    }

    int findKnowledge(int who, uint32_t factId) const
    {
        checkVillager(who);
        return findKnowledgeIndex(who, factId);
    }

    int factCount() const { return factCount_; }

    const GossipFact *fact(uint32_t factId) const
    {
        if (factId == 0 || factId > (uint32_t)factCount_) return nullptr;
        return &facts_[factId - 1];
    }

    float salience(int who, int index, uint64_t tick) const
    {
        checkVillager(who);
        if (index < 0 || index >= mindCount_[who]) gossipFail("knowledge index out of range");
        return knowledgeSalience(who, mind_[who][index], tick);
    }

    size_t renderKnowledgeText(int who, int index, char *out, size_t outCap) const
    {
        checkVillager(who);
        if (index < 0 || index >= mindCount_[who]) gossipFail("knowledge index out of range");
        if (!out || outCap == 0) gossipFail("bad render buffer");
        const GossipKnowledge &k = mind_[who][index];
        const GossipFact *f = fact(k.factId);
        if (!f) gossipFail("knowledge references missing fact");
        size_t len = 0;
        renderVariant(*f, k, out, outCap, len);
        return len;
    }

    // One line of plain ASCII memory for a small model prompt. Ordered by salience.
    void emitPromptMemory(int who, uint64_t tick, GossipPrompt &out) const
    {
        checkVillager(who);
        out = GossipPrompt();
        const int n = mindCount_[who];
        if (n == 0) {
            const char *empty = "You remember nothing.";
            size_t len = 0;
            gossipAppend(out.text, sizeof out.text, len, empty);
            finishPrompt(out, len);
            return;
        }
        int order[GOSSIP_MAX_KNOWLEDGE];
        float scores[GOSSIP_MAX_KNOWLEDGE];
        for (int i = 0; i < n; i++) {
            order[i] = i;
            scores[i] = knowledgeSalience(who, mind_[who][i], tick);
        }
        for (int i = 1; i < n; i++) {
            const int keep = order[i];
            const float keepScore = scores[i];
            int j = i;
            while (j > 0 && knowledgeBefore(mind_[who][keep], keepScore, mind_[who][order[j - 1]], scores[j - 1])) {
                order[j] = order[j - 1];
                scores[j] = scores[j - 1];
                j--;
            }
            order[j] = keep;
            scores[j] = keepScore;
        }
        char line[GOSSIP_PROMPT_BYTES + 1];
        size_t len = 0;
        gossipAppend(line, sizeof line, len, "You remember: ");
        int emitted = 0;
        for (int oi = 0; oi < n; oi++) {
            const GossipKnowledge &k = mind_[who][order[oi]];
            const GossipFact *f = fact(k.factId);
            if (!f) gossipFail("knowledge references missing fact");
            char item[GOSSIP_PROMPT_BYTES + 1];
            size_t itemLen = 0;
            if (k.flags & GOSSIP_KNOWN_WITNESSED) {
                gossipAppend(item, sizeof item, itemLen, "saw yourself: ");
            } else if (k.flags & GOSSIP_KNOWN_SEEDED) {
                gossipAppend(item, sizeof item, itemLen, "you know: ");
            } else if (k.source == GOSSIP_PLAYER) {
                gossipAppend(item, sizeof item, itemLen, "heard from Player: ");
            } else if (k.source < GOSSIP_VILLAGER_COUNT) {
                char head[64];
                const int wrote = snprintf(head, sizeof head, "heard from %s (hop %u): ",
                                           gossipNodeName(k.source), (unsigned)k.hop);
                if (wrote < 0 || (size_t)wrote >= sizeof head) gossipFail("attribution overflow");
                gossipAppend(item, sizeof item, itemLen, head);
            } else {
                gossipFail("invalid knowledge source");
            }
            renderVariant(*f, k, item, sizeof item, itemLen);
            const size_t sep = emitted > 0 ? 2 : 0;
            if (len + sep + itemLen > (size_t)GOSSIP_PROMPT_BYTES) continue;
            if (emitted > 0) gossipAppend(line, sizeof line, len, "; ");
            gossipAppend(line, sizeof line, len, item);
            emitted++;
        }
        if (emitted == 0) gossipFail("prompt memory cannot fit first fact");
        memcpy(out.text, line, len);
        out.text[len] = '\0';
        finishPrompt(out, len);
    }

    uint64_t rngState() const { return rng_.state; }

    uint64_t stateDigest() const
    {
        uint64_t h = 1469598103934665603ULL;
        digestU64(h, rng_.state);
        for (int i = 0; i < GOSSIP_VILLAGER_COUNT; i++) {
            digestFloat(h, people_[i].x);
            digestFloat(h, people_[i].y);
            digestU8(h, people_[i].indoors ? 1 : 0);
            digestU8(h, (uint8_t)people_[i].hearing);
        }
        for (int i = 0; i < GOSSIP_NODE_COUNT; i++) {
            for (int j = 0; j < GOSSIP_NODE_COUNT; j++) {
                digestFloat(h, trust_[i][j]);
                digestFloat(h, suspicion_[i][j]);
            }
        }
        digestU32(h, (uint32_t)factCount_);
        for (int i = 0; i < factCount_; i++) {
            const GossipFact &f = facts_[i];
            digestU32(h, f.id);
            digestU8(h, f.type);
            digestU8(h, f.subject);
            digestU8(h, f.origin);
            digestU8(h, f.baseSeverity);
            const size_t n = strlen(f.text);
            digestU32(h, (uint32_t)n);
            digestBytes(h, f.text, n);
        }
        for (int i = 0; i < GOSSIP_VILLAGER_COUNT; i++) {
            digestU32(h, (uint32_t)mindCount_[i]);
            for (int k = 0; k < mindCount_[i]; k++) {
                const GossipKnowledge &e = mind_[i][k];
                digestU32(h, e.factId);
                digestU64(h, e.learnedTick);
                digestU16(h, e.confidence);
                digestU8(h, e.hop);
                digestU8(h, e.source);
                digestU8(h, e.severity);
                digestU8(h, e.flags);
            }
        }
        return h;
    }

private:
    GossipVillager people_[GOSSIP_VILLAGER_COUNT];
    float trust_[GOSSIP_NODE_COUNT][GOSSIP_NODE_COUNT];
    float suspicion_[GOSSIP_NODE_COUNT][GOSSIP_NODE_COUNT];
    GossipFact facts_[GOSSIP_MAX_FACTS];
    int factCount_ = 0;
    GossipKnowledge mind_[GOSSIP_VILLAGER_COUNT][GOSSIP_MAX_KNOWLEDGE];
    int mindCount_[GOSSIP_VILLAGER_COUNT] = {};
    GossipRng rng_;

    static void checkNode(int node)
    {
        if (node < 0 || node >= GOSSIP_NODE_COUNT) gossipFail("invalid node id");
    }

    static void checkVillager(int who)
    {
        if (who < 0 || who >= GOSSIP_VILLAGER_COUNT) gossipFail("invalid villager id");
    }

    uint32_t addFact(int type, int subject, int origin, int severity, const char *text)
    {
        if (factCount_ >= GOSSIP_MAX_FACTS) return 0;
        if (severity < 1 || severity > GOSSIP_MAX_SEVERITY) gossipFail("invalid severity");
        GossipFact &f = facts_[factCount_];
        f = GossipFact();
        f.id = (uint32_t)(factCount_ + 1);
        f.type = (uint8_t)type;
        f.subject = (uint8_t)subject;
        f.origin = (uint8_t)origin;
        f.baseSeverity = (uint8_t)severity;
        const size_t n = strlen(text);
        if (n > (size_t)GOSSIP_FACT_TEXT_BYTES) gossipFail("fact text not sanitized to capacity");
        memcpy(f.text, text, n);
        f.text[n] = '\0';
        factCount_++;
        return f.id;
    }

    int findKnowledgeIndex(int who, uint32_t factId) const
    {
        for (int i = 0; i < mindCount_[who]; i++)
            if (mind_[who][i].factId == factId) return i;
        return -1;
    }

    bool learnKnowledge(int who, uint32_t factId, uint64_t tick, int confidence, int hop,
                        int source, int severity, uint8_t flags)
    {
        if (factId == 0 || factId > (uint32_t)factCount_) gossipFail("learning missing fact");
        if (findKnowledgeIndex(who, factId) >= 0) return false;
        if (source < 0 || source > GOSSIP_SOURCE_SELF) gossipFail("invalid knowledge source");
        if (hop < 0 || hop > GOSSIP_MAX_HOPS) gossipFail("invalid hop count");
        int slot = mindCount_[who];
        if (slot >= GOSSIP_MAX_KNOWLEDGE) {
            slot = 0;
            for (int i = 1; i < mindCount_[who]; i++) {
                const GossipKnowledge &a = mind_[who][i];
                const GossipKnowledge &b = mind_[who][slot];
                if (a.confidence < b.confidence ||
                    (a.confidence == b.confidence && a.learnedTick < b.learnedTick) ||
                    (a.confidence == b.confidence && a.learnedTick == b.learnedTick && a.factId > b.factId))
                    slot = i;
            }
        } else {
            mindCount_[who]++;
        }
        GossipKnowledge &k = mind_[who][slot];
        k.factId = factId;
        k.learnedTick = tick;
        k.confidence = (uint16_t)gossipClampInt(confidence, 0, GOSSIP_CONFIDENCE_MAX);
        k.hop = (uint8_t)gossipClampInt(hop, 0, GOSSIP_MAX_HOPS);
        k.source = (uint8_t)source;
        k.severity = (uint8_t)gossipClampInt(severity, 1, GOSSIP_MAX_SEVERITY);
        k.flags = flags;
        return true;
    }

    void adjustTrustInternal(int from, int to, float delta)
    {
        trust_[from][to] = gossipClampFinite(trust_[from][to] + delta, GOSSIP_TRUST_MIN, GOSSIP_TRUST_MAX);
    }

    void adjustSuspicionInternal(int from, int to, float delta)
    {
        suspicion_[from][to] = gossipClampFinite(suspicion_[from][to] + delta, GOSSIP_SUSPICION_MIN, GOSSIP_SUSPICION_MAX);
    }

    float knowledgeSalience(int who, const GossipKnowledge &k, uint64_t tick) const
    {
        uint64_t age = tick >= k.learnedTick ? tick - k.learnedTick : 0;
        if (age > 1000000ULL) age = 1000000ULL;
        const float recency = 1.0f / (1.0f + (float)age / 32.0f);
        float trustValue = 0.5f;
        if (k.flags & GOSSIP_KNOWN_WITNESSED) {
            trustValue = 1.0f;
        } else if (k.flags & GOSSIP_KNOWN_SEEDED) {
            trustValue = 0.9f;
        } else if (k.source < GOSSIP_NODE_COUNT) {
            trustValue = trust_[who][k.source];
        }
        trustValue = gossipClampFinite(trustValue, GOSSIP_TRUST_MIN, GOSSIP_TRUST_MAX);
        const GossipFact *f = fact(k.factId);
        if (!f) gossipFail("knowledge references missing fact");
        float emotion = 0.6f;
        if (f->type == GOSSIP_FACT_CLAIM) emotion = 0.8f;
        else if (f->type == GOSSIP_FACT_SECRET) emotion = 1.2f;
        else if (f->type == GOSSIP_FACT_THREAT) emotion = 1.4f;
        const float confFactor = 0.65f + 0.35f * (float)k.confidence / (float)GOSSIP_CONFIDENCE_MAX;
        const float sevFactor = 1.0f + 0.15f * (float)(k.severity - 1);
        const float sal = recency * trustValue * emotion * confFactor * sevFactor;
        return gossipClampFinite(sal, 0.0f, 4.0f);
    }

    static bool knowledgeBefore(const GossipKnowledge &a, float sa,
                                const GossipKnowledge &b, float sb)
    {
        if (sa != sb) return sa > sb;
        if (a.confidence != b.confidence) return a.confidence > b.confidence;
        if (a.hop != b.hop) return a.hop < b.hop;
        return a.factId < b.factId;
    }

    void renderVariant(const GossipFact &f, const GossipKnowledge &k,
                       char *out, size_t outCap, size_t &len) const
    {
        if (!out || outCap == 0) gossipFail("bad render buffer");
        if (len >= outCap) gossipFail("render buffer full");
        out[len] = '\0';
        if (k.severity <= 1) {
            gossipAppend(out, outCap, len, f.text);
        } else if (k.severity == 2) {
            gossipAppend(out, outCap, len, "they say ");
            gossipAppend(out, outCap, len, f.text);
        } else if (k.severity == 3) {
            gossipAppend(out, outCap, len, "people are saying ");
            gossipAppend(out, outCap, len, f.text);
        } else {
            gossipAppend(out, outCap, len, "everyone is saying ");
            gossipAppend(out, outCap, len, f.text);
            gossipAppend(out, outCap, len, " and it is much worse");
        }
        if (k.confidence < 350) gossipAppend(out, outCap, len, " (not sure)");
    }

    int spreadDirection(int from, int to, uint64_t tick, GossipMeetResult *result)
    {
        const int n = mindCount_[from];
        if (n == 0) return 0;
        int order[GOSSIP_MAX_KNOWLEDGE];
        float scores[GOSSIP_MAX_KNOWLEDGE];
        for (int i = 0; i < n; i++) {
            order[i] = i;
            scores[i] = knowledgeSalience(from, mind_[from][i], tick);
        }
        for (int i = 1; i < n; i++) {
            const int keep = order[i];
            const float keepScore = scores[i];
            int j = i;
            while (j > 0 && knowledgeBefore(mind_[from][keep], keepScore,
                                            mind_[from][order[j - 1]], scores[j - 1])) {
                order[j] = order[j - 1];
                scores[j] = scores[j - 1];
                j--;
            }
            order[j] = keep;
            scores[j] = keepScore;
        }
        const GossipTraits &st = GOSSIP_TRAITS[from];
        int limit = 1 + (int)floorf(st.gossip * 3.0f);
        limit = gossipClampInt(limit, 1, 3);
        float chance = 0.45f + 0.55f * st.gossip;
        chance = gossipClampFinite(chance, 0.0f, 1.0f);
        int sent = 0;
        for (int oi = 0; oi < n && sent < limit; oi++) {
            const GossipKnowledge &sk = mind_[from][order[oi]];
            if (sk.hop >= GOSSIP_MAX_HOPS) continue;
            if (findKnowledgeIndex(to, sk.factId) >= 0) continue;
            if (!rng_.chance(chance)) continue;
            const GossipFact *f = fact(sk.factId);
            if (!f) gossipFail("knowledge references missing fact");
            const float decayed = (float)sk.confidence * GOSSIP_RELIABILITY_DECAY;
            const float sourceTrust = 0.55f + 0.45f * trust_[to][from];
            const float sourceSuspicion = 1.0f - 0.25f * suspicion_[to][from];
            const float receiverSkepticism = 1.0f - 0.35f * GOSSIP_TRAITS[to].skepticism;
            const float raw = decayed * sourceTrust * sourceSuspicion * receiverSkepticism;
            const int conf = (int)(gossipClampFinite(raw, 0.0f, (float)GOSSIP_CONFIDENCE_MAX) + 0.5f);
            if (conf < GOSSIP_CONFIDENCE_MIN) continue;
            int severity = sk.severity;
            if (f->type == GOSSIP_FACT_THREAT && st.anxiety >= GOSSIP_ANXIETY_AMPLIFY &&
                severity < GOSSIP_MAX_SEVERITY) {
                severity++;
            }
            const int hop = sk.hop + 1;
            if (hop > GOSSIP_MAX_HOPS) continue;
            if (!learnKnowledge(to, sk.factId, tick, conf, hop, from, severity,
                                GOSSIP_KNOWN_RUMOR))
                continue;
            adjustTrustInternal(to, from, 0.004f * ((float)conf / (float)GOSSIP_CONFIDENCE_MAX));
            if ((f->type == GOSSIP_FACT_THREAT || f->type == GOSSIP_FACT_SECRET) &&
                f->subject != to && f->subject < GOSSIP_NODE_COUNT) {
                adjustSuspicionInternal(to, f->subject, 0.012f * (float)severity);
            }
            if (result) {
                if (result->count >= GOSSIP_MAX_MEET_TRANSFERS) gossipFail("meet result overflow");
                GossipTransfer &tr = result->transfers[result->count++];
                tr.from = from;
                tr.to = to;
                tr.factId = sk.factId;
                tr.hop = (uint8_t)hop;
                tr.severity = (uint8_t)severity;
                tr.source = (uint8_t)from;
                tr.confidence = (uint16_t)conf;
            }
            sent++;
        }
        return sent;
    }

    void finishPrompt(GossipPrompt &out, size_t len) const
    {
        if (len > (size_t)GOSSIP_PROMPT_BYTES) gossipFail("prompt exceeds byte budget");
        out.text[len] = '\0';
        for (size_t i = 0; i < len; i++) {
            const unsigned char c = (unsigned char)out.text[i];
            if (c < 32 || c > 126) gossipFail("prompt contains non-printable ASCII");
            if (c == '<' && i + 1 < len && out.text[i + 1] == '|')
                gossipFail("prompt contains control marker");
            if (c == '\n' || c == '\r') gossipFail("prompt contains newline");
        }
        out.bytes = (uint16_t)len;
        const size_t tokens = (len + 2) / 3;
        if (tokens > (size_t)GOSSIP_PROMPT_MAX_TOKENS) gossipFail("token estimate out of bounds");
        out.tokenEstimate = (uint16_t)tokens;
    }

    static void digestBytes(uint64_t &h, const void *data, size_t n)
    {
        const unsigned char *p = (const unsigned char *)data;
        for (size_t i = 0; i < n; i++) {
            h ^= (uint64_t)p[i];
            h *= 1099511628211ULL;
        }
    }

    static void digestU8(uint64_t &h, uint8_t v) { digestBytes(h, &v, 1); }

    static void digestU16(uint64_t &h, uint16_t v)
    {
        const unsigned char b[2] = {(unsigned char)(v & 0xFFu), (unsigned char)((v >> 8) & 0xFFu)};
        digestBytes(h, b, 2);
    }

    static void digestU32(uint64_t &h, uint32_t v)
    {
        const unsigned char b[4] = {
            (unsigned char)(v & 0xFFu), (unsigned char)((v >> 8) & 0xFFu),
            (unsigned char)((v >> 16) & 0xFFu), (unsigned char)((v >> 24) & 0xFFu)
        };
        digestBytes(h, b, 4);
    }

    static void digestU64(uint64_t &h, uint64_t v)
    {
        for (int i = 0; i < 8; i++) {
            const uint8_t b = (uint8_t)((v >> (i * 8)) & 0xFFu);
            digestBytes(h, &b, 1);
        }
    }

    static void digestFloat(uint64_t &h, float v)
    {
        uint32_t bits = 0;
        memcpy(&bits, &v, sizeof bits);
        digestU32(h, bits);
    }
};

}  // namespace isle
