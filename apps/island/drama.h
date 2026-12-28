// Live theatrical village drama: floating speech-bubble gossip, stealth eavesdropping,
// guilty freezes, dynamic belief whispers, and physical consensus-reality mutations.
// Pure portable C++17 with zero external assets and no dynamic allocations in render loops.
#pragma once
#include <math.h>
#include <algorithm>
#include <string>
#include <vector>
#include "story.h"

namespace isle {

struct GossipChat {
    int a, b;
    const char *lines[3];
    const char *freezeA, *freezeB;
};

static const int GOSSIP_COUNT = 8;
static const GossipChat GOSSIP_CHATS[GOSSIP_COUNT] = {
    {MIRA, OTTO,
     {"Your light was on until three again.", "Sorry, I couldn't get the kettle to stop.", "Pip says you had a spanner with you, Otto."},
     "We're only talking about my nets.", "Oh, hello! Nice weather today!"},
    {BEA, STEN,
     {"That's thirty-one coffees now, Sten.", "I know. I'll pay you next week.", "There's no hurry. See you tomorrow?"},
     "Can I help you with something, dear?", "Hello there. I was just leaving."},
    {PIP, MIRA,
     {"Who do you talk to at night?", "Nobody, Pip. You should be in bed then.", "But I heard you! You said a name!"},
     "Nothing! I'm on patrol!", "Pip was just going home."},
    {BEA, OTTO,
     {"I put out six cups by mistake today.", "Six? But there are only five of us.", "I know. I don't know who it was for."},
     "I'm just wiping the counter, dear.", "Oh! We were talking about cups."},
    {PIP, STEN,
     {"Did you hear it too, that night?", "I heard somebody calling a name.", "Whose name was it?"},
     "This is police business! Move along!", "Hello there. Come and sit down."},
    {MIRA, BEA,
     {"The light went out, and then the new one came.", "Do you think that means something?", "I don't know. It's strange, that's all."},
     "Oh. We were just talking about you.", "Hello, dear! Lovely day, isn't it?"},
    {PIP, OTTO,
     {"Those scratches are higher than your head.", "Maybe it was an owl. A big one.", "Owls don't knock on the door, Otto."},
     "We weren't talking about anything!", "Owls! We were talking about owls!"},
    {BEA, MIRA,
     {"There's a page missing from my book.", "Maybe you lost it?", "No, somebody tore it out."},
     "I'm just doing my accounts, dear.", "I only came to sell my fish."},
};

static const float GOSSIP_BEAT_SEC = 2.9f;
static const float GOSSIP_FREEZE_SEC = 2.8f;
static const float GOSSIP_PAIR_COOLDOWN = 45.0f;
static const float GOSSIP_CAUGHT_WINDOW = 60.0f;
static const float GOSSIP_FREEZE_DIST = 42.0f;
static const float GOSSIP_EAR_MIN = 44.0f;
static const float GOSSIP_EAR_MAX = 105.0f;
static const float GOSSIP_TRIGGER_DIST = 45.0f;

struct Drama {
    bool active = false;
    int a = -1, b = -1;
    int beat = 0, count = 3;
    float beatTimer = 0, cooldown = 3.0f;
    float pairCooldown[FOLK][FOLK] = {};
    int chatIdx = 0;
    std::string lines[3];
    std::string freezeA, freezeB;
    bool secret = false, eavesdropped = false, frozen = false;
    float freezeTimer = 0;
    int caughtA = -1, caughtB = -1;
    float caughtTimer = 0;
    bool hasBelief = false;
    int bKind = 0, bAbout = 0, bGrade = 0;
    int seenDay = -1, seenRound = 0;
    // Live overhear banter (Protocol v1 additive endpoint)
    int banterId = 0;
    bool banterPending = false;
    int banterA = -1, banterB = -1;
    bool banterSecret = false;
    float banterWait = 0, banterCooldown = 10.0f;

    void clearActive()
    {
        active = false;
        a = b = -1;
        beat = 0;
        beatTimer = 0;
        secret = eavesdropped = frozen = false;
        freezeTimer = 0;
        hasBelief = false;
        banterPending = false;
        banterWait = 0;
    }

    bool isCaught(int who) const
    {
        return caughtTimer > 0 && (who == caughtA || who == caughtB);
    }

    int consumeCaught(int who)
    {
        if (caughtTimer <= 0) return 0;
        if (who == caughtA) { caughtA = -1; return 1; }
        if (who == caughtB) { caughtB = -1; return 2; }
        return 0;
    }
};

static std::string trimBubble(const std::string &src, size_t maxLen)
{
    std::string s = plain(src);
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.size() <= maxLen) return s;
    const size_t cut = maxLen > 3 ? maxLen - 3 : maxLen;
    size_t sp = s.rfind(' ', cut);
    if (sp == std::string::npos || sp < cut / 2) sp = cut;
    return s.substr(0, sp) + "...";
}

static void startGossipChat(Drama &d, int index)
{
    const GossipChat &c = GOSSIP_CHATS[(index % GOSSIP_COUNT + GOSSIP_COUNT) % GOSSIP_COUNT];
    d.active = true;
    d.a = c.a;
    d.b = c.b;
    d.beat = 0;
    d.count = 3;
    d.beatTimer = GOSSIP_BEAT_SEC;
    for (int i = 0; i < 3; i++) d.lines[i] = c.lines[i];
    d.freezeA = c.freezeA;
    d.freezeB = c.freezeB;
    d.secret = true;
    d.eavesdropped = false;
    d.frozen = false;
    d.freezeTimer = 0;
    d.hasBelief = false;
    d.pairCooldown[c.a][c.b] = d.pairCooldown[c.b][c.a] = GOSSIP_PAIR_COOLDOWN;
    d.cooldown = 14.0f;
}

static inline bool dramaHasName(const std::string &text, const char *name)
{
    if (!name || !name[0]) return false;
    const size_t nLen = strlen(name);
    for (size_t i = 0; i + nLen <= text.size(); i++) {
        if (i > 0 && isalpha((unsigned char)text[i - 1])) continue;
        if (i + nLen < text.size() && isalpha((unsigned char)text[i + nLen])) continue;
        bool match = true;
        for (size_t j = 0; j < nLen; j++) {
            if (tolower((unsigned char)text[i + j]) != tolower((unsigned char)name[j])) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

static const char *const DRAMA_FREEZE_A[FOLK] = {
    "Oh, hi. We were just talking.",
    "Oh! Hello! I didn't see you there!",
    "Hello, dear. Can I help you?",
    "Hello there. Nice evening.",
    "Nothing! We weren't talking about anything!",
};
static const char *const DRAMA_FREEZE_B[FOLK] = {
    "Hi. I was just going home.",
    "We were talking about, um, the weather!",
    "Good evening, dear.",
    "Hello. Do you want to join us?",
    "You can't listen to that! It's secret!",
};

static void startBeliefChat(Drama &d, int from, int to, int kind, int about, int grade)
{
    if (from < 0 || from >= FOLK || to < 0 || to >= FOLK || from == to) return;
    static const char *const REPLY[FOLK] = {
        "Really? Who told you that?",
        "Oh no. Are you sure?",
        "Oh dear. I hope that's not true.",
        "I heard that too.",
        "I have to write that down!",
    };
    d.active = true;
    d.a = from;
    d.b = to;
    d.beat = 0;
    d.count = 3;
    d.beatTimer = GOSSIP_BEAT_SEC;
    d.lines[0] = trimBubble(capital(claim(kind, grade, about, "the new one")) + ".", 50);
    d.lines[1] = about == YOU ? "Shh! They might hear you." : REPLY[to];
    d.secret = (about == YOU || about == IDA || kind == BLAME || kind == DROWN);
    d.lines[2] = d.secret ? "Don't say you heard it from me." : "I thought you should know.";
    d.freezeA = DRAMA_FREEZE_A[from];
    d.freezeB = DRAMA_FREEZE_B[to];
    d.eavesdropped = false;
    d.frozen = false;
    d.freezeTimer = 0;
    d.hasBelief = true;
    d.bKind = kind;
    d.bAbout = about;
    d.bGrade = grade;
    d.pairCooldown[from][to] = d.pairCooldown[to][from] = GOSSIP_PAIR_COOLDOWN;
    d.cooldown = 12.0f;
}

static void startBanterChat(Drama &d, int a, int b, const std::string &lineA, const std::string &lineB, bool secret)
{
    if (a < 0 || a >= FOLK || b < 0 || b >= FOLK || a == b) return;
    d.active = true;
    d.a = a;
    d.b = b;
    d.beat = 0;
    d.count = 2;
    d.beatTimer = GOSSIP_BEAT_SEC;
    d.lines[0] = trimBubble(lineA, 50);
    d.lines[1] = trimBubble(lineB, 50);
    d.lines[2].clear();
    d.freezeA = DRAMA_FREEZE_A[a];
    d.freezeB = DRAMA_FREEZE_B[b];
    d.secret = secret;
    d.eavesdropped = false;
    d.frozen = false;
    d.freezeTimer = 0;
    d.hasBelief = false;
    d.pairCooldown[a][b] = d.pairCooldown[b][a] = GOSSIP_PAIR_COOLDOWN;
    d.cooldown = 14.0f;
}

static std::string dramaCaughtLine(int who, int slot)
{
    static const char *const A_LINES[FOLK] = {
        "Were you listening? It's not important, we were just talking.",
        "Oh! We weren't talking about you, if that's what you think.",
        "Oh, we were just chatting, dear. It was nothing.",
        "It's nothing to worry about. We were just talking.",
        "Were you spying on us? Only the police can do that!",
    };
    static const char *const B_LINES[FOLK] = {
        "It's between the two of us. Please don't ask.",
        "It wasn't about you! Why would it be about you?",
        "It wasn't anything important, dear. Really.",
        "You walk very quietly. I didn't hear you coming.",
        "I didn't say your name! I promise!",
    };
    if (who < 0 || who >= FOLK) return "";
    return slot == 1 ? A_LINES[who] : B_LINES[who];
}

template <class ActorT> static void dramaFaceToward(ActorT &actor, float tx, float ty)
{
    const float dx = tx - actor.x, dy = ty - actor.y;
    if (fabsf(dx) > fabsf(dy)) actor.face = dx < 0 ? 2 : 3;
    else actor.face = dy < 0 ? 1 : 0;
}

static int findGossipForPair(const Drama &d, int i, int j, int gone = -1)
{
    if (gone >= 0 && gone < FOLK && (i == gone || j == gone)) return -1;
    int first = -1;
    for (int step = 0; step < GOSSIP_COUNT; step++) {
        const int idx = (d.chatIdx + step) % GOSSIP_COUNT;
        const GossipChat &c = GOSSIP_CHATS[idx];
        if (!((c.a == i && c.b == j) || (c.a == j && c.b == i))) continue;
        if (gone >= 0 && gone < FOLK) {
            bool leaks = false;
            for (int l = 0; l < 3; l++)
                if (dramaHasName(c.lines[l], NAME[gone])) leaks = true;
            if (leaks) continue;
        }
        first = idx;
        break;
    }
    return first;
}

template <class G> static bool findActiveBelief(const G &g, int from, int to, int &kind, int &about, int &grade)
{
    const Story &t = g.s.t;
    if (t.gone >= 0 && t.gone < FOLK && (from == t.gone || to == t.gone)) return false;
    int best = 0;
    for (int k = 0; k < KINDS; k++)
        for (int a = 0; a < SUBJECTS; a++) {
            if (t.gone >= 0 && t.gone < FOLK && a == t.gone) continue;
            const Belief &b = t.mind[to][k][a];
            if (b.grade && b.from == from && b.day >= g.s.days) {
                const int w = b.grade * 4 + (a == YOU ? 3 : 0);
                if (w > best) best = w, kind = k, about = a, grade = b.grade;
            }
        }
    if (best) return true;
    for (int k = 0; k < KINDS; k++)
        for (int a = 0; a < SUBJECTS; a++) {
            if (t.gone >= 0 && t.gone < FOLK && a == t.gone) continue;
            const Belief &b = t.mind[from][k][a];
            if (!b.grade || a == from) continue;
            const int w = b.grade * 2 + (b.day >= g.s.days ? 4 : 0) + (a == YOU ? 2 : 0);
            if (w > best) best = w, kind = k, about = a, grade = b.grade;
        }
    return best > 0;
}

template <class G> static void dramaRequestBanter(Drama &d, G &g, int a, int b, const std::string &topic, bool secret)
{
    if (!g.voice || d.banterPending || d.banterCooldown > 0) return;
    BanterRequest r;
    r.id = ++d.banterId;
    r.a = ID[a];
    r.b = ID[b];
    r.save = g.s.id;
    r.moodA = g.s.mood[a];
    r.moodB = g.s.mood[b];
    r.topic = topic;
    r.secret = secret;
    d.banterPending = true;
    d.banterA = a;
    d.banterB = b;
    d.banterSecret = secret;
    d.banterWait = 0;
    d.banterCooldown = 30.0f;
    g.voice->sendBanter(r);
}

template <class G> static void dramaTick(Drama &d, G &g, float dt)
{
    for (int i = 0; i < FOLK; i++)
        for (int j = 0; j < FOLK; j++)
            if (d.pairCooldown[i][j] > 0) d.pairCooldown[i][j] = std::max(0.0f, d.pairCooldown[i][j] - dt);
    if (d.cooldown > 0) d.cooldown = std::max(0.0f, d.cooldown - dt);
    if (d.banterCooldown > 0) d.banterCooldown = std::max(0.0f, d.banterCooldown - dt);
    if (d.caughtTimer > 0) {
        d.caughtTimer = std::max(0.0f, d.caughtTimer - dt);
        if (d.caughtTimer <= 0) d.caughtA = d.caughtB = -1;
    }

    if (g.s.t.gone == YOU) {
        d.caughtA = d.caughtB = -1;
        d.caughtTimer = 0;
    } else if (g.s.t.gone >= 0 && g.s.t.gone < FOLK) {
        if (d.caughtA == g.s.t.gone) d.caughtA = -1;
        if (d.caughtB == g.s.t.gone) d.caughtB = -1;
    }

    // Track day rollover for evening gossip sync.
    if (d.seenDay != g.s.days) d.seenDay = g.s.days, d.seenRound = 0;

    // Poll async overhear banter replies.
    if (g.voice && d.banterPending) {
        std::vector<Banter> got;
        g.voice->takeBanter(got);
        for (const Banter &bn : got) {
            if (bn.id != d.banterId) continue;
            if (bn.end) {
                d.banterPending = false;
                const int gone = g.s.t.gone;
                const bool okGone = gone != YOU && (gone < 0 || (d.banterA != gone && d.banterB != gone));
                const bool okText = gone < 0 || gone >= FOLK || (!dramaHasName(bn.lineA, NAME[gone]) && !dramaHasName(bn.lineB, NAME[gone]));
                if (bn.model && okGone && okText && !g.s.won && !g.dead() && !d.active && !g.late()
                    && d.banterA >= 0 && d.banterB >= 0 && !bn.lineA.empty() && !bn.lineB.empty()
                    && !g.inside(d.banterA) && !g.inside(d.banterB)) {
                    startBanterChat(d, d.banterA, d.banterB, bn.lineA, bn.lineB, d.banterSecret);
                }
            }
        }
        if (d.banterPending && (d.banterWait += dt) > 3.5f) {
            d.banterPending = false;
            const int gone = g.s.t.gone;
            const bool okGone = gone != YOU && (gone < 0 || (d.banterA != gone && d.banterB != gone));
            if (okGone && !g.s.won && !g.dead() && !d.active && !g.late()
                && d.banterA >= 0 && d.banterB >= 0 && !g.inside(d.banterA) && !g.inside(d.banterB)) {
                const int idx = findGossipForPair(d, d.banterA, d.banterB, gone);
                if (idx >= 0) startGossipChat(d, idx), d.chatIdx = (idx + 1) % GOSSIP_COUNT;
            }
        }
    }

    // Clear active chat if either villager vanished, belief target vanished, or night locked down.
    if (d.active && (g.dead() || g.late() || g.s.t.gone == YOU
                     || d.a == g.s.t.gone || d.b == g.s.t.gone
                     || (d.hasBelief && g.s.t.gone >= 0 && g.s.t.gone < FOLK && d.bAbout == g.s.t.gone)
                     || g.inside(d.a) || g.inside(d.b))) {
        d.clearActive();
        return;
    }

    // Advance active speech-bubble gossip or guilty freeze.
    if (d.active) {
        const float mx = (g.folk[d.a].x + g.folk[d.b].x) * 0.5f;
        const float my = (g.folk[d.a].y + g.folk[d.b].y) * 0.5f;
        const float dMid = G::far(g.s.x, g.s.y, mx, my);
        const float dMin = std::min(G::far(g.s.x, g.s.y, g.folk[d.a].x, g.folk[d.a].y),
                                    G::far(g.s.x, g.s.y, g.folk[d.b].x, g.folk[d.b].y));

        if (d.frozen) {
            dramaFaceToward(g.folk[d.a], g.s.x, g.s.y);
            dramaFaceToward(g.folk[d.b], g.s.x, g.s.y);
            if ((d.freezeTimer -= dt) <= 0) d.clearActive();
            return;
        }

        // Face each other while gossiping.
        if (!g.folk[d.a].moving) dramaFaceToward(g.folk[d.a], g.folk[d.b].x, g.folk[d.b].y);
        if (!g.folk[d.b].moving) dramaFaceToward(g.folk[d.b], g.folk[d.a].x, g.folk[d.a].y);

        // Stealth eavesdropping check vs guilty freeze trigger.
        if (d.secret && dMin < GOSSIP_FREEZE_DIST) {
            d.frozen = true;
            d.freezeTimer = GOSSIP_FREEZE_SEC;
            d.caughtA = d.a;
            d.caughtB = d.b;
            d.caughtTimer = GOSSIP_CAUGHT_WINDOW;
            dramaFaceToward(g.folk[d.a], g.s.x, g.s.y);
            dramaFaceToward(g.folk[d.b], g.s.x, g.s.y);
            g.note(std::string(NAME[d.a]) + " and " + NAME[d.b] + " stopped talking when you came closer.");
            return;
        }
        if (dMid >= GOSSIP_EAR_MIN && dMid <= GOSSIP_EAR_MAX && dMin >= GOSSIP_FREEZE_DIST) {
            d.eavesdropped = true;
        }

        if ((d.beatTimer -= dt) <= 0) {
            if (++d.beat >= d.count) {
                if (d.eavesdropped) {
                    if (d.hasBelief && d.bAbout != d.b) {
                        g.s.t.mind[d.b][d.bKind][d.bAbout].flags |= KNOWN;
                        g.s.t.traced |= 1u << (d.b * FOLK + d.a);
                        if (d.bKind == HERE && d.bAbout == IDA) g.s.t.flags |= KNOWS_IDA;
                        g.note(std::string("Overheard ") + NAME[d.a] + " telling " + NAME[d.b] + " about "
                               + (d.bAbout == YOU ? "you" : d.bAbout == IDA ? "Ida" : NAME[d.bAbout]) + ".");
                    } else {
                        g.note(std::string("You overheard ") + NAME[d.a] + " and " + NAME[d.b] + ".");
                    }
                }
                d.clearActive();
            } else {
                d.beatTimer = GOSSIP_BEAT_SEC;
            }
        }
        return;
    }

    if (g.s.won || g.dead() || g.late() || g.s.t.gone == YOU) return;

    // Trigger live bubble conversation when evening gossip round advances.
    const Story &t = g.s.t;
    if (t.evening == g.s.days && t.round > d.seenRound && g.hour() >= 19.0) {
        const int from = d.seenRound;
        d.seenRound = t.round;
        const int to = listener(from, g.s.days);
        if (from >= 0 && from < FOLK && to >= 0 && to < FOLK && from != to
            && from != t.gone && to != t.gone && !g.inside(from) && !g.inside(to)) {
            int k = 0, ab = 0, gr = 0;
            if (findActiveBelief(g, from, to, k, ab, gr)) {
                startBeliefChat(d, from, to, k, ab, gr);
                return;
            }
            const int idx = findGossipForPair(d, from, to, t.gone);
            if (idx >= 0) {
                startGossipChat(d, idx);
                d.chatIdx = (idx + 1) % GOSSIP_COUNT;
                return;
            }
        }
    }

    // Ambient daytime & evening proximity gossip when two villagers pass within ~45px.
    if (d.cooldown > 0 || d.banterPending) return;
    for (int i = 0; i < FOLK; i++) {
        if (i == t.gone || g.inside(i) || shunned(t, i)) continue;
        for (int j = i + 1; j < FOLK; j++) {
            if (j == t.gone || g.inside(j) || shunned(t, j) || d.pairCooldown[i][j] > 0) continue;
            if (G::far(g.folk[i].x, g.folk[i].y, g.folk[j].x, g.folk[j].y) >= GOSSIP_TRIGGER_DIST) continue;
            const float mx = (g.folk[i].x + g.folk[j].x) * 0.5f, my = (g.folk[i].y + g.folk[j].y) * 0.5f;
            if (G::far(g.s.x, g.s.y, mx, my) > 150.0f) continue;

            // Ask relay for fresh banter if connected and off cooldown.
            int k = 0, ab = 0, gr = 0;
            const bool hasB = findActiveBelief(g, i, j, k, ab, gr);
            if (g.voice && d.banterCooldown <= 0) {
                const std::string topic = hasB ? claim(k, gr, ab, "the newcomer") : "";
                dramaRequestBanter(d, g, i, j, topic, hasB && (ab == YOU || k == BLAME));
                if (d.banterPending) return;
            }
            if (hasB && g.hour() >= 18.0) {
                startBeliefChat(d, i, j, k, ab, gr);
                return;
            }
            const int idx = findGossipForPair(d, i, j, t.gone);
            if (idx >= 0) {
                startGossipChat(d, idx);
                d.chatIdx = (idx + 1) % GOSSIP_COUNT;
                return;
            }
            if (hasB) {
                startBeliefChat(d, i, j, k, ab, gr);
                return;
            }
        }
    }
}

// ---- Rendering: floating pixel speech bubbles ----
template <class V> static void drawSpeechBubble(V &v, int ax, int ay, const std::string &text, float time, bool accent, int beat, int count, bool frozen)
{
    if (text.empty()) return;
    // Stack-only word wrap into at most 2 lines of max 26 chars (no heap allocation).
    const size_t MAX_COLS = 26;
    size_t start[2] = {0, 0}, len[2] = {0, 0};
    int lines = 0;
    size_t at = 0;
    while (at < text.size() && lines < 2) {
        while (at < text.size() && text[at] == ' ') at++;
        if (at >= text.size()) break;
        size_t end = std::min(text.size(), at + MAX_COLS);
        if (end < text.size()) {
            const size_t sp = text.rfind(' ', end);
            if (sp != std::string::npos && sp > at) end = sp;
        }
        start[lines] = at;
        len[lines] = end - at;
        lines++;
        at = end;
    }
    if (!lines) return;

    size_t widest = len[0];
    if (lines > 1 && len[1] > widest) widest = len[1];
    const int bob = frozen ? 0 : (int)lroundf(sinf(time * 5.5f) * 1.0f);
    const int pipRow = count > 1 && !frozen ? 5 : 0;
    const int bw = std::max(34, (int)widest * 6 + (accent ? 14 : 10));
    const int bh = lines * 10 + 7 + pipRow;
    const int bx = std::max(4, std::min(480 - bw - 4, ax - bw / 2));
    const int by = std::max(24, std::min(270 - bh - 34, ay - 24 - bh + bob));

    // Dark pixel outline, cream parchment rounded body, bottom shadow edge.
    v.box(bx + 1, by, bw - 2, bh, 'N');
    v.box(bx, by + 1, bw, bh - 2, 'N');
    v.box(bx + 2, by + 1, bw - 4, bh - 2, 'C');
    v.box(bx + 1, by + 2, bw - 2, bh - 4, 'C');
    v.box(bx + 2, by + bh - 2, bw - 4, 1, 'w');
    if (accent) v.box(bx + 2, by + 3, 2, bh - 6, frozen ? 'R' : 'B');

    // Pointer tail down toward speaker head.
    const int tx = std::max(bx + 4, std::min(bx + bw - 6, ax - 1));
    v.box(tx - 1, by + bh - 1, 5, 1, 'N');
    v.box(tx, by + bh - 1, 3, 2, 'C');
    v.box(tx - 1, by + bh, 1, 1, 'N');
    v.box(tx + 3, by + bh, 1, 1, 'N');
    v.box(tx, by + bh + 1, 1, 1, 'N');
    v.box(tx + 2, by + bh + 1, 1, 1, 'N');
    v.box(tx + 1, by + bh + 1, 1, 1, 'C');
    v.box(tx + 1, by + bh + 2, 1, 1, 'N');

    // Text.
    const int textX = bx + (accent ? 7 : 5);
    for (int i = 0; i < lines; i++)
        v.text(text.c_str() + start[i], (int)len[i], textX, by + 4 + i * 10, 'N');

    // Tiny beat progress pips in bottom-right corner (e.g. 1/3, 2/3, 3/3).
    if (pipRow) {
        const int px0 = bx + bw - count * 5 - 3;
        const int py0 = by + bh - 6;
        for (int i = 0; i < count; i++)
            v.box(px0 + i * 5, py0, 3, 2, i <= beat ? (accent ? 'B' : 'g') : 's');
    }
}

template <class V> static void drawAlertPuff(V &v, int ax, int ay, float age)
{
    const int pop = age < 0.3f ? (int)((0.3f - age) * 10) : 0;
    const int x = ax - 4, y = ay - 33 - pop;
    v.box(x + 1, y, 7, 10, 'N');
    v.box(x, y + 1, 9, 8, 'N');
    v.box(x + 1, y + 1, 7, 8, 'W');
    v.box(x + 4, y + 2, 1, 4, 'R');
    v.box(x + 4, y + 7, 1, 1, 'R');
}

template <class V, class G> static void drawDrama(V &v, const G &g)
{
    const Drama &d = g.drama;
    if (!d.active) return;
    if (g.inside(d.a) || g.inside(d.b)) return;
    const int ax = (int)g.folk[d.a].x - v.camX, ay = (int)g.folk[d.a].y - v.camY;
    const int bx = (int)g.folk[d.b].x - v.camX, by = (int)g.folk[d.b].y - v.camY;

    if (d.frozen) {
        const float age = GOSSIP_FREEZE_SEC - d.freezeTimer;
        drawAlertPuff(v, ax, ay, age);
        drawAlertPuff(v, bx, by, age);
        if (d.freezeTimer > GOSSIP_FREEZE_SEC * 0.5f)
            drawSpeechBubble(v, ax, ay - 14, d.freezeA, g.time, true, 0, 1, true);
        else
            drawSpeechBubble(v, bx, by - 14, d.freezeB, g.time, true, 0, 1, true);
        return;
    }

    const bool aSpeaks = (d.beat % 2) == 0;
    const int sx = aSpeaks ? ax : bx, sy = aSpeaks ? ay : by;
    const int idx = std::max(0, std::min(2, d.beat));
    drawSpeechBubble(v, sx, sy, d.lines[idx], g.time, d.secret || d.hasBelief, d.beat, d.count, false);
}

// ---- Physical consensus-reality world mutations ----
// Blamed villager's house door: dark vertical claw scratches running down the wood.
template <class V> static void doorScratches(V &v, int x, int y)
{
    static const int OFF[3] = {2, 6, 9};
    for (int k = 0; k < 3; k++) {
        const int sx = x + OFF[k];
        const int top = y - 3 + (k == 1 ? -2 : k);
        const int bot = y + 16 - (k == 0 ? 1 : k == 2 ? 2 : 0);
        for (int py = top; py <= bot; py++) {
            const int jag = ((py + k * 3) / 5) % 2;
            v.box(sx + jag, py, 1, 1, 'N');
            if (py % 3 == 0) v.box(sx + jag + 1, py, 1, 1, 'V');
        }
    }
}

// Brave villager at night: pulsing warm golden lantern safe-zone ring where the Entity pauses (70px).
template <class V> static void braveLanternRing(V &v, int ax, int ay, float time)
{
    const float pulse = 0.85f + 0.15f * sinf(time * 2.8f);
    const int r = 68;
    const int steps = 96;
    for (int i = 0; i < steps; i++) {
        const float ang = i * (6.2831853f / steps) + time * 0.12f;
        const int px = ax + (int)lroundf(cosf(ang) * r);
        const int py = ay - 4 + (int)lroundf(sinf(ang) * (r * 0.56f));
        if (i % 2 == 0) v.shine(px, py, 0.9f * pulse);
        if (i % 3 == 0) {
            v.box(px, py, 1, 1, i % 6 == 0 ? 'Y' : 'y');
            v.shine(px + 1, py, 0.55f * pulse);
            v.shine(px - 1, py, 0.55f * pulse);
        }
    }
}

// Vanished villager's empty plot: tiny pale whisper specks drifting up from the nettles.
template <class V> static void vanishedSpecks(V &v, int tx, int ty, float time)
{
    const int x = tx * TILE - v.camX, y = ty * TILE - v.camY;
    for (int i = 0; i < 10; i++) {
        const float cycle = fmodf(time * 0.22f + i * 0.37f, 1.0f);
        const int sx = x + 10 + (V::mix(i, tx + 17) % 44) + (int)lroundf(sinf(time * 1.4f + i * 2.1f) * 3.0f);
        const int sy = y + 36 - (int)(cycle * 34.0f);
        if (cycle < 0.85f && V::dither(sx, sy) < (1.0f - cycle) * 1.15f)
            v.box(sx, sy, 1, 1, cycle < 0.45f ? 'c' : 's');
    }
}

}  // namespace isle
