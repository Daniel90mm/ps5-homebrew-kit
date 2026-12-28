// Emergent tension-pacing Story Director for Island.
// Tracks bounded [0, 1] pacing signals (tension, curiosity, mysteryDepth, socialHeat),
// a 60-sample rolling sparkline ring buffer, a compact ring buffer of short ASCII events
// (<= 48 chars), and non-lethal micro-event flags (Harbor Gatherings, Suspicion Avoidance,
// Uncanny Night Cues). Zero heap allocations, pure portable C++17 (host g++ and PS4 clang).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include "world.h"

namespace isle {

enum DirectorEventKind : uint8_t {
    DE_INFO = 0,
    DE_GATHER = 1,
    DE_AVOID = 2,
    DE_FLICKER = 3,
    DE_ECHO = 4,
    DE_RUFFLE = 5,
    DE_SHIFT = 6,
    DE_RUMOR = 7,
    DE_NIGHT = 8,
    DE_FIND = 9,
};

enum WavePhase : uint8_t {
    WAVE_BUILD = 0,
    WAVE_PEAK = 1,
    WAVE_RELEASE = 2,
};

struct DirectorEvent {
    int day = 0;
    float hour = 0.0f;
    uint8_t kind = DE_INFO;
    char tag[49] = {};  // null-terminated ASCII, strlen <= 48
};

struct DirectorInput {
    int day = 0;
    float hour = 9.0f;
    int mode = 0;
    bool dark = false;
    bool late = false;
    bool dead = false;
    bool won = false;
    bool indoors = false;
    bool walking = false;
    bool running = false;
    bool thingOn = false;
    bool thingWatched = false;
    float thingDist = 999.0f;
    float stareFrac = 0.0f;
    bool decoyActive = false;
    float weatherLevel = 0.0f;
    float nearLampDist = 999.0f;
    bool dramaActive = false;
    bool dramaFrozen = false;
    int partsFound = 0;
    int shellsFound = 0;
    int seenPages = 0;
    int nights = 0;
    int belowSaid = 0;
    int gone = -1;
    int blamed = -1;
    int brave = -1;
    bool sixth = false;
    int activeBeliefs = 0;
    int hotBeliefs = 0;
    int maxMoodAbs = 0;
    bool echoOn = false;
    bool radioOpen = false;
    bool bottleOpen = false;
    float micNoise = 0.0f;
    int follower = -1;
};

struct Director {
    static constexpr int SPARK_N = 60;
    static constexpr int EVENT_N = 12;
    static constexpr int EVENT_LEN = 48;
    static constexpr float SAMPLE_INTERVAL = 0.5f;  // 60 samples = 30s rolling window

    // Continuous pacing metrics, strictly bounded [0, 1].
    float tension = 0.08f;
    float curiosity = 0.35f;
    float mysteryDepth = 0.0f;
    float socialHeat = 0.05f;

    // Smoothed targets exposed for diagnostics and tests.
    float targetTension = 0.08f;
    float targetCuriosity = 0.35f;
    float targetMystery = 0.0f;
    float targetSocial = 0.05f;

    // 60-sample rolling sparkline ring buffer (tension history).
    float spark[SPARK_N] = {};
    float sparkHeat[SPARK_N] = {};
    int sparkHead = 0;
    int sparkCount = 0;
    float sampleTimer = 0.0f;

    // Compact ring buffer of recent emergent director events.
    DirectorEvent events[EVENT_N] = {};
    int eventHead = 0;
    int eventCount = 0;
    uint32_t eventSeq = 0;

    // Emergent micro-event states (strictly non-lethal, zero stalker speed/nerve changes).
    static constexpr float RELEASE_SECONDS = 7.0f;    // earned 6-8 s breather window
    static constexpr float RELEASE_COOLDOWN = 28.0f;  // anti-cheese cooldown
    static constexpr float PEAK_ENTER = 0.72f;
    static constexpr float PEAK_EXIT = 0.54f;
    WavePhase wavePhase = WAVE_BUILD;
    float releaseTimer = 0.0f;
    float releaseCooldown = 0.0f;
    uint32_t releaseCount = 0;

    bool gatheringActive = false;
    float gatheringTimer = 0.0f;
    float gatheringCooldown = 8.0f;
    uint32_t gatherCount = 0;

    bool avoidingActive = false;
    int avoidTarget = -1;
    float avoidLogCooldown = 0.0f;
    uint32_t avoidCount = 0;

    float lampFlicker = 0.0f;
    float stepEcho = 0.0f;
    float kikoRuffle = 0.0f;
    float cueCooldown = 4.0f;
    uint32_t flickerCount = 0;
    uint32_t echoCount = 0;
    uint32_t ruffleCount = 0;

    // Internal edge-detection state for emergent event logging.
    bool primed = false;
    int prevDay = 0;
    bool prevDead = false;
    bool prevDrama = false;
    int prevGone = -2;
    int prevBlamed = -2;
    int prevBrave = -2;
    bool prevSixth = false;
    int prevParts = 0;
    int prevSeen = 0;
    int prevHotBeliefs = 0;
    int prevAvoidWho = -2;
    float rumorLogCooldown = 0.0f;

    // Rolling summary statistics for stress arena and HUD.
    uint64_t ticks = 0;
    double tensionSum = 0.0;
    float tensionMax = 0.0f;
    double curiositySum = 0.0;
    float mysteryMax = 0.0f;
    float socialMax = 0.0f;

    static inline float clamp01(float v)
    {
        if (!(v == v)) return 0.0f;  // NaN guard
        return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    }

    static inline float approach(float cur, float target, float rate, float dt)
    {
        const float k = 1.0f - expf(-std::max(0.0f, rate) * std::max(0.0f, dt));
        return clamp01(cur + (target - cur) * k);
    }

    static inline const char *folkName(int id)
    {
        static const char *const N[FOLK] = {"Mira", "Otto", "Bea", "Sten", "Pip"};
        if (id >= 0 && id < FOLK) return N[id];
        if (id == FOLK) return "You";
        return "someone";
    }

    void reset()
    {
        *this = Director();
        spark[0] = tension;
        sparkHeat[0] = socialHeat;
        sparkHead = 1;
        sparkCount = 1;
    }

    // Clear transient night cue pulses without losing the island's pacing history.
    void clearPulses()
    {
        lampFlicker = 0.0f;
        stepEcho = 0.0f;
        kikoRuffle = 0.0f;
        gatheringActive = false;
        gatheringTimer = 0.0f;
        avoidingActive = false;
        avoidTarget = -1;
        wavePhase = WAVE_BUILD;
        releaseTimer = 0.0f;
        releaseCooldown = 0.0f;
    }

    // Trigger an earned Release Valley if not already releasing and off cooldown.
    bool triggerRelease(int day, float hour, const char *reason = NULL)
    {
        if (wavePhase == WAVE_RELEASE || releaseCooldown > 0.0f) return false;
        wavePhase = WAVE_RELEASE;
        releaseTimer = RELEASE_SECONDS;
        releaseCooldown = RELEASE_COOLDOWN;
        releaseCount++;
        logEvent(day, hour, DE_NIGHT, reason ? reason : "PACE: release valley");
        return true;
    }

    const char *waveName() const
    {
        if (wavePhase == WAVE_PEAK) return "PEAK";
        if (wavePhase == WAVE_RELEASE) return "RELEASE";
        return "BUILD";
    }

    void logEvent(int day, float hour, uint8_t kind, const char *text)
    {
        DirectorEvent &e = events[eventHead];
        e.day = day;
        e.hour = (hour >= 0.0f && hour < 24.0f) ? hour : 0.0f;
        e.kind = kind;
        int n = 0;
        if (text) {
            while (n < EVENT_LEN && text[n]) {
                const unsigned char c = (unsigned char)text[n];
                e.tag[n] = (c >= 32 && c < 127) ? (char)c : '?';
                n++;
            }
        }
        e.tag[n] = '\0';
        eventHead = (eventHead + 1) % EVENT_N;
        if (eventCount < EVENT_N) eventCount++;
        eventSeq++;
    }

    // age=0 is most recent event, age=eventCount-1 is oldest retained event.
    const DirectorEvent *eventAt(int age) const
    {
        if (age < 0 || age >= eventCount) return NULL;
        const int idx = (eventHead - 1 - age + EVENT_N * 2) % EVENT_N;
        return &events[idx];
    }

    // age=0 is newest sparkline sample; or sampleFromOldest(0) is oldest shown sample.
    float sparkFromOldest(int i) const
    {
        if (sparkCount <= 0 || i < 0 || i >= sparkCount) return 0.0f;
        const int start = (sparkHead - sparkCount + SPARK_N * 2) % SPARK_N;
        return spark[(start + i) % SPARK_N];
    }

    float heatFromOldest(int i) const
    {
        if (sparkCount <= 0 || i < 0 || i >= sparkCount) return 0.0f;
        const int start = (sparkHead - sparkCount + SPARK_N * 2) % SPARK_N;
        return sparkHeat[(start + i) % SPARK_N];
    }

    const char *phase(bool cozyMode = false, bool won = false) const
    {
        if (won) return "LIT";
        if (cozyMode) return "COZY";
        if (wavePhase == WAVE_RELEASE) return "RELEASE";
        if (tension >= 0.78f) return "PEAK";
        if (tension >= 0.56f) return "DREAD";
        if (tension >= 0.34f) return "UNEASY";
        if (curiosity >= 0.55f) return "CURIOUS";
        return "CALM";
    }

    float cuePulse() const
    {
        return std::max(lampFlicker, std::max(stepEcho, kikoRuffle));
    }

    void pushSpark(float t, float h)
    {
        spark[sparkHead] = clamp01(t);
        sparkHeat[sparkHead] = clamp01(h);
        sparkHead = (sparkHead + 1) % SPARK_N;
        if (sparkCount < SPARK_N) sparkCount++;
    }

    // Walkable dusk cluster spots near the east edge of the square facing the quay road.
    static Spot harborSpot(int who, const World &world)
    {
        static const Spot CLUSTER[FOLK] = {
            {34, 24}, {32, 24}, {33, 23}, {31, 24}, {34, 23}
        };
        if (who < 0 || who >= FOLK) return {32, 24};
        const Spot s = CLUSTER[who];
        if (world.walkable(s.x, s.y)) return s;
        if (world.walkable(MEET[who].x, MEET[who].y)) return MEET[who];
        return WORK[who];
    }

    // Safe alternate tile for villagers avoiding the blamed villager's doorstep.
    static Spot avoidSpot(int who, int blamed, const World &world)
    {
        static const Spot ALT[FOLK] = {
            {33, 20}, {27, 22}, {29, 19}, {27, 24}, {32, 20}
        };
        const Spot bd = (blamed >= 0 && blamed < FOLK) ? doorstep(blamed) : Spot{0, 0};
        const float bx = bd.x * TILE + TILE * 0.5f, by = bd.y * TILE + TILE * 0.5f;
        // Prefer the villager's own MEET tile if it is far enough from the accused door.
        if (who >= 0 && who < FOLK) {
            const Spot m = MEET[who];
            const float mx = m.x * TILE + TILE * 0.5f, my = m.y * TILE + TILE * 0.5f;
            if (world.walkable(m.x, m.y) && hypotf(mx - bx, my - by) >= 64.0f) return m;
            const Spot a = ALT[who];
            const float ax = a.x * TILE + TILE * 0.5f, ay = a.y * TILE + TILE * 0.5f;
            if (world.walkable(a.x, a.y) && hypotf(ax - bx, ay - by) >= 64.0f) return a;
        }
        // Fallback: pick whichever square corner is farthest from the accused door.
        static const Spot CORNERS[4] = {{26, 18}, {35, 18}, {26, 26}, {35, 26}};
        Spot best = {30, 23};
        float bestD = -1.0f;
        for (const Spot &c : CORNERS) {
            if (!world.walkable(c.x, c.y)) continue;
            const float d = hypotf((c.x - bd.x) * (float)TILE, (c.y - bd.y) * (float)TILE);
            if (d > bestD) bestD = d, best = c;
        }
        return best;
    }

    void tick(const DirectorInput &in, float dt, uint32_t randBits)
    {
        if (!(dt > 0.0f) || !(dt == dt)) return;
        const float stepDt = std::min(dt, 0.25f);
        const bool cozy = (in.mode == 2);     // MODE_COZY
        const bool ironman = (in.mode == 1);  // MODE_IRONMAN3D

        // Decay transient timers.
        if (lampFlicker > 0.0f) lampFlicker = std::max(0.0f, lampFlicker - stepDt * 1.15f);
        if (stepEcho > 0.0f) stepEcho = std::max(0.0f, stepEcho - stepDt * 0.90f);
        if (kikoRuffle > 0.0f) kikoRuffle = std::max(0.0f, kikoRuffle - stepDt * 1.25f);
        if (cueCooldown > 0.0f) cueCooldown = std::max(0.0f, cueCooldown - stepDt);
        if (gatheringCooldown > 0.0f) gatheringCooldown = std::max(0.0f, gatheringCooldown - stepDt);
        if (avoidLogCooldown > 0.0f) avoidLogCooldown = std::max(0.0f, avoidLogCooldown - stepDt);
        if (rumorLogCooldown > 0.0f) rumorLogCooldown = std::max(0.0f, rumorLogCooldown - stepDt);
        if (releaseCooldown > 0.0f) releaseCooldown = std::max(0.0f, releaseCooldown - stepDt);

        // Update Alien: Isolation / Left 4 Dead horror pacing wave state.
        if (cozy || in.won || !in.dead) {
            wavePhase = WAVE_BUILD;
            releaseTimer = 0.0f;
        } else if (wavePhase == WAVE_RELEASE) {
            releaseTimer -= stepDt;
            if (releaseTimer <= 0.0f) {
                releaseTimer = 0.0f;
                wavePhase = WAVE_BUILD;
                logEvent(in.day, in.hour, DE_NIGHT, "PACE: build resumes");
            }
        } else if (wavePhase == WAVE_BUILD) {
            if (tension >= PEAK_ENTER || (in.thingOn && in.thingDist < 120.0f && tension >= 0.62f))
                wavePhase = WAVE_PEAK;
        } else if (wavePhase == WAVE_PEAK) {
            if (tension <= PEAK_EXIT) wavePhase = WAVE_BUILD;
        }

        // Compute bounded targets from live game telemetry.
        float tGoal = 0.04f;
        if (!in.won) {
            if (in.dark) tGoal += 0.20f;
            if (in.late) tGoal += 0.14f;
            if (in.dead && !cozy) tGoal += 0.24f;
            tGoal += in.weatherLevel * 0.14f;
            if (in.gone >= 0) tGoal += 0.12f;
            if (in.blamed >= 0) tGoal += 0.09f;
            if (in.thingOn && !cozy) {
                const float prox = 1.0f - clamp01(in.thingDist / 240.0f);
                tGoal += 0.18f + prox * 0.28f;
                if (in.thingWatched) tGoal += clamp01(in.stareFrac) * 0.12f;
            }
            if (in.running && (in.dead || in.dark)) tGoal += 0.06f;
            if (in.decoyActive) tGoal -= 0.08f;
            if (in.brave >= 0 && in.brave < FOLK) tGoal -= 0.04f;
            if (in.micNoise > 0.4f && in.dead && !cozy) tGoal += 0.08f;
            if (ironman && in.dark) tGoal += 0.05f;
            if (wavePhase == WAVE_RELEASE) tGoal = std::min(tGoal, 0.42f) - 0.14f;
            if (cozy) tGoal = std::min(tGoal * 0.42f, 0.32f);
        } else {
            tGoal = 0.03f;
        }
        targetTension = clamp01(tGoal);

        float cGoal = 0.15f;
        const int missingParts = std::max(0, 3 - in.partsFound);
        cGoal += missingParts * 0.12f;
        if (in.shellsFound < 5) cGoal += 0.08f * (1.0f - in.shellsFound / 5.0f);
        if (in.dramaActive) cGoal += 0.18f;
        if (in.hotBeliefs > 0) cGoal += std::min(0.20f, in.hotBeliefs * 0.06f);
        if (in.echoOn) cGoal += 0.16f;
        if (in.radioOpen || in.bottleOpen) cGoal += 0.22f;
        if (in.hour >= 17.5f && in.hour < 21.0f) cGoal += 0.10f;
        if (in.hour >= 5.5f && in.hour < 8.5f) cGoal += 0.08f;
        if (in.follower >= 0) cGoal += 0.06f;
        targetCuriosity = clamp01(cGoal);

        float mGoal = 0.0f;
        mGoal += std::min(0.28f, in.activeBeliefs * 0.03f);
        mGoal += std::min(0.22f, in.seenPages * 0.055f);
        mGoal += std::min(0.18f, in.nights * 0.05f);
        mGoal += std::min(0.14f, in.belowSaid * 0.035f);
        if (in.gone >= 0) mGoal += 0.10f;
        if (in.blamed >= 0) mGoal += 0.07f;
        if (in.brave >= 0) mGoal += 0.05f;
        if (in.sixth) mGoal += 0.14f;
        targetMystery = clamp01(mGoal);

        float sGoal = 0.04f;
        if (in.dramaActive) sGoal += 0.28f;
        if (in.dramaFrozen) sGoal += 0.16f;
        sGoal += std::min(0.32f, in.hotBeliefs * 0.10f);
        sGoal += std::min(0.16f, in.maxMoodAbs / 5.0f * 0.16f);
        if (in.blamed >= 0) sGoal += 0.18f;
        if (in.gone >= 0) sGoal += 0.12f;
        if (gatheringActive) sGoal += 0.10f;
        targetSocial = clamp01(sGoal);

        // Smooth evolution with asymmetric tension (rises briskly, settles gently).
        const float tRate = targetTension > tension ? 1.8f : (wavePhase == WAVE_RELEASE ? 0.55f : 0.65f);
        tension = approach(tension, targetTension, tRate, stepDt);
        curiosity = approach(curiosity, targetCuriosity, 0.9f, stepDt);
        mysteryDepth = approach(mysteryDepth, targetMystery, 0.5f, stepDt);
        socialHeat = approach(socialHeat, targetSocial, 1.1f, stepDt);

        // Update summary stats.
        ticks++;
        tensionSum += tension;
        if (tension > tensionMax) tensionMax = tension;
        curiositySum += curiosity;
        if (mysteryDepth > mysteryMax) mysteryMax = mysteryDepth;
        if (socialHeat > socialMax) socialMax = socialHeat;

        // First-tick edge priming avoids spurious events on load/newGame.
        char buf[64];
        if (!primed) {
            primed = true;
            prevDay = in.day;
            prevDead = in.dead;
            prevDrama = in.dramaActive;
            prevGone = in.gone;
            prevBlamed = in.blamed;
            prevBrave = in.brave;
            prevSixth = in.sixth;
            prevParts = in.partsFound;
            prevSeen = in.seenPages;
            prevHotBeliefs = in.hotBeliefs;
            prevAvoidWho = in.blamed;
            if (sparkCount == 0) pushSpark(tension, socialHeat);
            logEvent(in.day, in.hour, DE_INFO, cozy ? "MODE: cozy calm tide" : ironman ? "MODE: 3D ironman watch" : "DIR: island watch started");
        } else {
            if (in.day != prevDay) {
                snprintf(buf, sizeof buf, "NIGHT: day %d begins", in.day + 1);
                logEvent(in.day, in.hour, DE_NIGHT, buf);
                prevDay = in.day;
            }
            if (in.dead != prevDead) {
                logEvent(in.day, in.hour, DE_NIGHT, in.dead ? "NIGHT: sea goes quiet" : "NIGHT: dawn returns");
                prevDead = in.dead;
            }
            if (in.gone != prevGone) {
                if (in.gone >= 0) snprintf(buf, sizeof buf, "SHIFT: %s vanished", folkName(in.gone));
                else snprintf(buf, sizeof buf, "SHIFT: village whole again");
                logEvent(in.day, in.hour, DE_SHIFT, buf);
                prevGone = in.gone;
            }
            if (in.blamed != prevBlamed) {
                if (in.blamed >= 0) snprintf(buf, sizeof buf, "SHIFT: %s blamed", folkName(in.blamed));
                else snprintf(buf, sizeof buf, "SHIFT: blame lifted");
                logEvent(in.day, in.hour, DE_SHIFT, buf);
                prevBlamed = in.blamed;
            }
            if (in.brave != prevBrave) {
                if (in.brave >= 0) snprintf(buf, sizeof buf, "SHIFT: %s bears lantern", folkName(in.brave));
                else snprintf(buf, sizeof buf, "SHIFT: lantern unclaimed");
                logEvent(in.day, in.hour, DE_SHIFT, buf);
                prevBrave = in.brave;
            }
            if (in.sixth && !prevSixth) logEvent(in.day, in.hour, DE_SHIFT, "SHIFT: sixth house recalled");
            prevSixth = in.sixth;  // the village can forget it again
            if (in.partsFound > prevParts) {
                snprintf(buf, sizeof buf, "FIND: tower part %d/3", in.partsFound);
                logEvent(in.day, in.hour, DE_FIND, buf);
                prevParts = in.partsFound;
            }
            if (in.seenPages > prevSeen) {
                snprintf(buf, sizeof buf, "FIND: torn page %d read", in.seenPages);
                logEvent(in.day, in.hour, DE_FIND, buf);
                prevSeen = in.seenPages;
            }
            if (in.dramaActive && !prevDrama && rumorLogCooldown <= 0.0f) {
                logEvent(in.day, in.hour, DE_RUMOR, in.dramaFrozen ? "RUMOR: caught whispering" : "RUMOR: gossip cluster active");
                rumorLogCooldown = 20.0f;
            }
            prevDrama = in.dramaActive;
            if (in.hotBeliefs > prevHotBeliefs && rumorLogCooldown <= 0.0f) {
                snprintf(buf, sizeof buf, "RUMOR: %d hot beliefs", in.hotBeliefs);
                logEvent(in.day, in.hour, DE_RUMOR, buf);
                rumorLogCooldown = 22.0f;
            }
            prevHotBeliefs = in.hotBeliefs;
        }

        // Emergent micro-event 1: Harbor Gatherings at dusk under calm-to-moderate tension.
        const bool duskWindow = (in.hour >= 17.5f && in.hour < 21.0f) && !in.dead && !in.indoors && !in.won;
        const bool moderateTension = cozy ? (tension >= 0.02f && tension <= 0.40f)
                                          : (tension >= 0.03f && tension <= 0.72f);
        if (gatheringActive) {
            gatheringTimer -= stepDt;
            if (!duskWindow || !moderateTension || gatheringTimer <= 0.0f) {
                gatheringActive = false;
                gatheringTimer = 0.0f;
                gatheringCooldown = 24.0f;
            }
        } else if (duskWindow && moderateTension && gatheringCooldown <= 0.0f) {
            gatheringActive = true;
            gatheringTimer = 34.0f;
            gatherCount++;
            logEvent(in.day, in.hour, DE_GATHER, "GATHER: dusk quay cluster");
        }

        // Emergent micro-event 2: Suspicion Avoidance when a villager is blamed.
        const bool blameActive = (in.blamed >= 0 && in.blamed < FOLK && !in.won);
        avoidingActive = blameActive;
        avoidTarget = blameActive ? in.blamed : -1;
        if (blameActive && (prevAvoidWho != in.blamed || avoidLogCooldown <= 0.0f)) {
            snprintf(buf, sizeof buf, "AVOID: clearing %s door", folkName(in.blamed));
            logEvent(in.day, in.hour, DE_AVOID, buf);
            avoidCount++;
            avoidLogCooldown = 36.0f;
            prevAvoidWho = in.blamed;
        } else if (!blameActive) {
            prevAvoidWho = -1;
        }

        // Emergent micro-event 3: Uncanny Night Cues (strictly non-lethal, atmospheric only).
        const bool nightWindow = !cozy && !in.won && (in.dead || in.hour >= 21.0f || in.hour < 5.0f);
        if (nightWindow && cueCooldown <= 0.0f) {
            if (in.thingOn && !in.thingWatched && in.thingDist < 230.0f && kikoRuffle <= 0.01f) {
                kikoRuffle = 1.0f;
                ruffleCount++;
                cueCooldown = 7.5f;
                logEvent(in.day, in.hour, DE_RUFFLE, "CUE: Kiko flanks alert");
            } else if (tension >= 0.42f && in.nearLampDist < 140.0f && (randBits & 1u) == 0u) {
                lampFlicker = 1.0f;
                flickerCount++;
                cueCooldown = 9.0f;
                logEvent(in.day, in.hour, DE_FLICKER, "CUE: streetlamp flicker");
            } else if (in.walking && !in.thingOn && tension >= 0.30f) {
                stepEcho = 1.0f;
                echoCount++;
                cueCooldown = 10.5f;
                logEvent(in.day, in.hour, DE_ECHO, "CUE: distant step echo");
            } else if (tension >= 0.48f) {
                lampFlicker = 0.85f;
                flickerCount++;
                cueCooldown = 11.0f;
                logEvent(in.day, in.hour, DE_FLICKER, "CUE: harbor lamp pulse");
            }
        }

        // Sample rolling 60-point sparkline.
        sampleTimer += stepDt;
        if (sampleTimer >= SAMPLE_INTERVAL) {
            sampleTimer -= SAMPLE_INTERVAL;
            if (sampleTimer > SAMPLE_INTERVAL) sampleTimer = 0.0f;
            pushSpark(tension, socialHeat);
        }
    }

    bool valid() const
    {
        auto ok01 = [](float v) { return v == v && v >= 0.0f && v <= 1.0f; };
        if (!ok01(tension) || !ok01(curiosity) || !ok01(mysteryDepth) || !ok01(socialHeat)) return false;
        if (!ok01(lampFlicker) || !ok01(stepEcho) || !ok01(kikoRuffle)) return false;
        if (wavePhase > WAVE_RELEASE) return false;
        if (!(releaseTimer == releaseTimer) || releaseTimer < 0.0f || releaseTimer > RELEASE_SECONDS) return false;
        if (!(releaseCooldown == releaseCooldown) || releaseCooldown < 0.0f || releaseCooldown > RELEASE_COOLDOWN) return false;
        if (sparkCount < 0 || sparkCount > SPARK_N || sparkHead < 0 || sparkHead >= SPARK_N) return false;
        if (eventCount < 0 || eventCount > EVENT_N || eventHead < 0 || eventHead >= EVENT_N) return false;
        for (int i = 0; i < sparkCount; i++) {
            if (!ok01(sparkFromOldest(i)) || !ok01(heatFromOldest(i))) return false;
        }
        for (int i = 0; i < eventCount; i++) {
            const DirectorEvent *e = eventAt(i);
            if (!e) return false;
            const size_t len = strnlen(e->tag, sizeof e->tag);
            if (len > EVENT_LEN) return false;
            for (size_t k = 0; k < len; k++) {
                const unsigned char c = (unsigned char)e->tag[k];
                if (c < 32 || c >= 127) return false;
            }
        }
        return true;
    }

    float avgTension() const { return ticks > 0 ? (float)(tensionSum / (double)ticks) : tension; }
    float avgCuriosity() const { return ticks > 0 ? (float)(curiositySum / (double)ticks) : curiosity; }
};

}  // namespace isle
