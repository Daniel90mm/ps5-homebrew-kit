// What the island believes. Every villager holds beliefs about the others, about you and about somebody they have
// forgotten, each with a grade and the one they had it from. In the evening they pass one on, and nobody passes it
// on quite as they got it. What three of them believe at midnight is true from then on.
// Rules and words only: game.h calls them, story_view.h draws them, and a model may only propose (guides/island.md).
#pragma once
#include <stdlib.h>
#include <string>
#include <vector>
#include "talk.h"

namespace isle {

enum Kind { DROWN, BLAME, BRAVE, HERE, KINDS, CLEAR = KINDS };  // CLEAR is only ever said: it takes a belief down again
enum { YOU = FOLK, IDA, SUBJECTS };                           // the villagers come first
enum { SAW_IT = 8, EVERYBODY = 9 };                           // who a belief came from, when it was neither a villager nor you
enum { YOURS = 1, PLAIN = 2, KNOWN = 4 };                     // started by you; said by the person it is about; you have heard it
enum StoryFlag {
    READ_TRUE = 1, READ_SOFT = 2, READ_NOT = 4, GEAR_QUIET = 8, GEAR_OWNED = 16, GEAR_STEN = 32, ASKED_STEN = 64, TOLD_BEA = 128,
    SPARED_BEA = 256, SLEPT = 512, SLEPT_QUIET = 1024, SLEPT_FORGIVEN = 2048, SLEPT_GEAR = 4096, GULL = 8192, GULL_QUIET = 1 << 14,
    GULL_OWNED = 1 << 15, KNOWS_IDA = 1 << 16, MET_IDA = 1 << 17, TAUGHT = 1 << 18, KEEPER_YOU = 1 << 19, KEEPER_STEN = 1 << 20,
    CAME_BACK = 1 << 21, FLAGS_END = 1 << 22
};
// HERE about YOU has no use of its own, so that place holds the one belief everybody needs: that the light will burn.
static bool hope(int kind, int about) { return kind == HERE && about == YOU; }
static const int MANY = 3;                                    // so many make it true
static const int NEED[KINDS] = {3, 2, 2, 2};                  // and at least this sure
static const Spot SIXTH = {46, 19}, HULL = {38, 39}, ASHORE = {29, 39};  // the empty plot, the old boat you sleep under, and where the sea left you

struct Belief { int grade = 0, from = SAW_IT, day = 0, flags = 0; };
struct Telling { int from = -1, to = -1, kind = 0, about = 0, grade = 0; };  // one thing passed on in the evening
struct Confront { int by = -1, kind = 0, grade = 0; };        // what somebody wants to hear from you about

struct Story {
    Belief mind[FOLK][KINDS][SUBJECTS];
    int gone = -1, blamed = -1, brave = -1, sixth = 0;        // what is true since midnight; gone may be YOU
    int evening = -1, round = 0, morning = -1;                // the day last done, and how many have spoken this evening
    int promised = 0, broken = 0, hurt = 0, lost = 0;         // bits by villager
    int step[FOLK] = {}, since[FOLK] = {}, told[FOLK] = {-1, -1, -1, -1, -1};
    int flags = 0;
    unsigned traced = 0;                                      // who had something from whom, as far as you know: bit to * FOLK + from
    Confront ask[FOLK];
};

// ---- The words of a belief. The name comes first and the verb never changes, so it fits anybody. ----
static const char *const CLAIMS[KINDS][3] = {
    {"%s went down to the water in the middle of the night", "%s nearly drowned that night", "%s drowned"},
    {"%s held something back about the storm", "%s took something from the lighthouse", "%s broke the light on purpose"},
    {"%s would walk out after dark with a lantern", "%s stood outside one night and nothing came near", "%s frightened the thing outside"},
    {"there was somebody called %s", "%s had a house here, with a door and a chimney", "%s belongs here and is missing"},
};
static const char *const OF_LIGHT[3] = {"the light might burn again", "the light is going to burn again", "the light will burn, and soon"};
static const char *const OF_IDA[3] = {"there used to be a sixth house", "a family lived in the sixth house", "a girl called Ida lived in the sixth house"};
// The same for a model: one word for each, sent with its meaning.
static const char *const CLAIM_WORD[KINDS][3] = {{"water", "nearly_drowned", "drowned"}, {"hides_something", "stole", "guilty"},
                                                 {"brave", "stood_outside", "feared"}, {"existed", "lived_here", "missing"}};
static const char *const CLAIM_MEANS[KINDS][3] = {
    {"goes near the water at night", "nearly drowned, is ill, or was almost lost", "drowned, is dead or is gone for good"},
    {"hides something, slept, lied or knows more", "took or stole something", "broke the lighthouse or is to blame"},
    {"is not afraid of the dark", "stood outside at night and was safe", "scares the thing outside"},
    {"there was such a person or house", "lived here", "belongs here and is missing"},
};
static const char *const SUBJECT_ID[SUBJECTS] = {"mira", "otto", "bea", "sten", "pip", "player", "ida"};

static std::string filled(const std::string &form, const std::string &name)
{
    const size_t at = form.find("%s");
    return at == std::string::npos ? form : form.substr(0, at) + name + form.substr(at + 2);
}
static std::string claim(int kind, int grade, int about, const char *you = "the new one")
{
    const int g = grade < 1 ? 0 : grade > 3 ? 2 : grade - 1;
    if (kind == CLEAR) return filled("what they say about %s isn't true", about == YOU ? you[0] == 'I' ? "me" : you : about == IDA ? "Ida" : NAME[about]);
    if (kind == HERE && about == IDA) return OF_IDA[g];
    if (hope(kind, about)) return OF_LIGHT[g];
    return filled(CLAIMS[kind][g], about == YOU ? you : about == IDA ? "Ida" : NAME[about]);
}
static std::string capital(std::string s) { if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32; return s; }

// How each of them passes something on, and what they say to what you bring them.
static const char *const PASSES[FOLK] = {
    "I was busy with the nets, but I heard that %s.",
    "I might have got this wrong, but I heard that %s.",
    "I don't like to gossip, dear, but I heard that %s.",
    "People are saying that %s. I can't remember who told me.",
    "This is a secret, so you can't tell anyone, but %s!"};
static const char *const NO_NEWS[FOLK] = {
    "No, nothing new. It's been a quiet day.",
    "Nothing, really. The toaster broke again, but that's not news.",
    "Nothing today, dear. If something had happened, I'd have heard about it.",
    "No, it's been quiet. I don't mind that.",
    "Nothing! Nobody's done anything bad all day. It's so boring."};
static const char *const HAD_IT_FROM[FOLK] = {
    "%s told me, down by the nets.",
    "I think it was %s who told me.",
    "%s told me. But please don't say you heard it from me.",
    "It might have been %s. I'm not sure any more.",
    "%s told me, but that's secret, so don't tell anyone!"};
static const char *const SAW_MYSELF[FOLK] = {
    "Nobody told me. I saw it myself.",
    "Nobody told me. I worked it out on my own, so I could be wrong.",
    "Nobody had to tell me, dear. You see a lot from behind this counter.",
    "I can't remember. I think everybody knows.",
    "I saw it myself! I was hiding behind a barrel!"};
static const char *const BELIEVED[FOLK] = {
    "Really? Thanks for telling me. I'll keep my eyes open.",
    "Oh no, really? That explains a lot. Thank you for telling me.",
    "Oh dear. Well, I'm glad you told me.",
    "I had a feeling that something like that was going on.",
    "I KNEW it! I'm writing that down right now!"};
static const char *const HALF_BELIEVED[FOLK] = {
    "There might be something in that, but I don't think it's that simple.",
    "Are you sure? I can believe some of it, but not all of it.",
    "I'm sure you mean well, dear, but people do exaggerate.",
    "Could be. But people say a lot of things, so I'd be a bit careful with that.",
    "Hmm, I need more witnesses for that. But I'm writing some of it down!"};
static const char *const NOT_BELIEVED[FOLK] = {
    "No, I don't believe that. And I don't really know you yet.",
    "No, that can't be right. Who told you that?",
    "I'm sorry, dear, but I don't think that's true.",
    "I don't think so. Let's talk about something else.",
    "That's not true! You don't have any evidence!"};
static const char *const HAD_ENOUGH[FOLK] = {
    "You already told me something today. That's enough gossip for me.",
    "Wait, I'm still worrying about the last thing you told me!",
    "Not more news, dear. One thing a day is enough for me.",
    "Let me think about the last thing you told me first.",
    "My page for today is full! You have to tell me tomorrow."};
static const char *const ABOUT_THEMSELVES[FOLK] = {
    "Me? I think I'd remember that.",
    "Me? No, I didn't. I'm almost sure I didn't.",
    "But that's about me, dear, and it isn't true.",
    "Did I? That's not how I remember it.",
    "That's me! You can't tell on somebody to their own face!"};
static const char *const NEVER_HEARD[FOLK] = {
    "Who? There's nobody here with that name.",
    "I don't know who that is. It's odd, though. I put out two cups this morning, and I live alone.",
    "I don't have a customer with that name, dear. But there's a page missing from my book, and I don't know why.",
    "No, there's never been anybody... Is it cold here, or is it just me?",
    "Who's that? I know everybody, and I've never heard of them. Why does it make me sad?"};
static const char *const TAKEN_BACK[FOLK] = {
    "Good. I'm glad it isn't true.",
    "Oh, thank goodness! I didn't know how to talk to them any more.",
    "Thank you for telling me, dear. Then I'll stop saying it.",
    "I'm glad to hear that. It didn't sound right to me.",
    "So the case is closed? But I'd only just started!"};

// ---- The mornings: something new, and somebody who draws a conclusion from it ----
struct Dawn { int seen, kind, about, grade; const char *text; };  // seen: who saw it, bits by villager; grade: how sure it leaves them
static const int DAWNS = 8;
// How you come here (intro.h draws it): the scene, who speaks, and two lines of at most 62 letters. The player sees how Kiko came and
// hears what he is called; the skipper says why he leaves you, and how he will know that it is safe to come back.
enum ComingScene : uint8_t { AT_QUAY, AT_KIKO, AT_NIGHT, AT_BRIDGE, AT_STORM, AT_ROCK, AT_DECK, AT_BOAT };
enum ComingVoice : uint8_t { TELLS, SKIPPER, KIKO_SAYS };
struct Coming { uint8_t scene, voice; const char *one, *two; };
static constexpr float LIGHT_DIES = 5;                 // seconds into the storm: opening.h and the music agree on it
static const int INTROS = 13;
static const Coming COMING[INTROS] = {
    {AT_QUAY, TELLS, "You've worked away from home all summer. This evening a small", "supply ship is taking you back, with a few stops on the way."},
    {AT_KIKO, TELLS, "While you wait, a parrot lands on your bag. He tilts his head", "and has a good look at you."},
    {AT_KIKO, KIKO_SAYS, "\"Kiko! Kiko wants a cracker!\"", ""},
    {AT_NIGHT, TELLS, "You gave him your last biscuit, so of course he came along.", "Now it's night, and there's one stop left before home."},
    {AT_BRIDGE, SKIPPER, "\"See that light? It's our last stop before your harbour.", "Only five people live out there.\""},
    {AT_BRIDGE, SKIPPER, "\"We only have to unload their food and their post, so we'll", "be on our way again within the hour.\""},
    {AT_STORM, TELLS, "The storm gets there before you do. The waves climb over the", "bow, and then the light on the island goes out."},
    {AT_ROCK, TELLS, "Without it, nobody on board can see the rocks.", ""},
    {AT_DECK, SKIPPER, "\"She's leaking! I have to get her back to deep water and into", "a harbour while she still floats. You're safer on the island!\""},
    {AT_DECK, SKIPPER, "\"Take the small boat and row! I can't come in here for you", "as long as it's dark, or I'll lose the ship.\""},
    {AT_DECK, SKIPPER, "\"But I sail past here every week. When that light burns again", "I'll see it from the sea, and then I'll come and get you!\""},
    {AT_BOAT, KIKO_SAYS, "\"Ida! Ida! Ida!\"", ""},
    {AT_BOAT, TELLS, "You don't know anybody called Ida, but Kiko won't stop", "shouting for her. You row towards the beach."},
};

static const Dawn DAWN[DAWNS] = {
    {1 << PIP, DROWN, YOU, 1, "You made it to the beach, but your boat is in pieces. No ship can come for you until the lighthouse works again. Go and find somebody who can help."},
    // Three are sure at once, so the first thing that comes true at midnight is a kind one.
    {1 << PIP | 1 << MIRA | 1 << BEA, BRAVE, STEN, 2, "There's a lantern by the well this morning, and it's still warm. It belongs to Sten. Pip, Mira and Bea all think he was out in the dark with it."},
    {1 << BEA | 1 << MIRA, BLAME, OTTO, 1, "The light was on in Otto's shed all night, and he kept saying sorry to somebody. Bea and Mira both heard him."},
    {1 << STEN, DROWN, MIRA, 1, "Mira came in with her boat before sunrise, and she was soaking wet. She wouldn't tell anyone where she'd been. Sten saw it."},
    {1 << MIRA, BLAME, BEA, 1, "Bea opened the shop an hour late, with ink all over her hands. Mira was waiting outside, and now she thinks Bea is hiding something."},
    {1 << OTTO, DROWN, PIP, 1, "There are wet footprints across the square this morning. They're much too big for Pip, but Otto thinks Pip was down by the water last night."},
    {1 << BEA, HERE, IDA, 1, "Bea put out a cup for everybody on the island, and there was one left over. She's sure that somebody is missing, but she can't think who."},
    {1 << STEN, BLAME, YOU, 1, "Sten asked when you came to the island. It was the same night the light went out, and now he wonders if you had something to do with it."},
};

// ---- The rules ----
struct Rumour {  // what somebody says when they tell it, after their own habit has been at it
    int kind = 0, about = 0, grade = 0, from = SAW_IT, flags = 0;
};

static bool forgotten(const Story &t, int about) { return about == IDA || (about < FOLK && about == t.gone); }
static int believers(const Story &t, int kind, int about, int grade)
{
    int n = 0;
    for (int i = 0; i < FOLK; i++) n += i != about && i != t.gone && t.mind[i][kind][about].grade >= grade;
    return n;
}
static bool agreed(const Story &t, int kind, int about) { return believers(t, kind, about, NEED[kind]) >= MANY; }
static bool shunned(const Story &t, int who) { return believers(t, BLAME, who, 2) >= 2; }  // stays at home in the evening
static int listener(int who, int day) { return (who + 1 + day % 4) % FOLK; }  // everybody talks, everybody listens, and in four days to everybody

// Pip makes it bigger until you have settled the window with him, Bea makes it smaller, Otto keeps the story and swaps the name
// for whoever told him, Sten forgets who said it, and Mira says what she heard.
static Rumour retold(const Story &t, int who, int to, int kind, int about)
{
    const Belief &b = t.mind[who][kind][about];
    Rumour r;
    r.kind = kind, r.about = about, r.grade = b.grade, r.from = who, r.flags = b.flags & (YOURS | PLAIN);
    if (r.flags & PLAIN) return r;
    if (who == PIP && !(t.flags & (GULL_QUIET | GULL_OWNED)) && r.grade < 3) r.grade++;
    if (who == BEA && r.grade > 1) r.grade--;
    if (who == OTTO && kind != HERE && b.from <= YOU && b.from != about && b.from != to && b.from != t.gone) r.about = b.from;
    if (who == STEN) r.from = EVERYBODY, r.flags &= ~YOURS;
    return r;
}

// What one of them tells another this evening: the strongest and newest thing the other has not heard.
static bool pass(Story &t, int who, int day, Telling &out)
{
    const int to = listener(who, day);
    if (t.gone == who || t.gone == to || shunned(t, who) || shunned(t, to)) return false;
    Rumour best;
    int most = 0;
    for (int k = 0; k < KINDS; k++)
        for (int a = 0; a < SUBJECTS; a++) {
            const Belief &b = t.mind[who][k][a];
            if (!b.grade || a == who || (who == BEA && a == STEN && k == BLAME)) continue;
            const Rumour r = retold(t, who, to, k, a);
            const bool toTheirFace = r.about == to;
            if (r.about == who || (toTheirFace && (k != BLAME || (who != PIP && who != OTTO)))) continue;
            const Belief &has = t.mind[to][k][r.about];
            if (!toTheirFace && (has.grade >= r.grade || has.flags & PLAIN)) continue;
            const int weight = r.grade * 2 + (b.day >= day ? 5 : b.day >= day - 1 ? 2 : 0) + (r.flags & PLAIN ? 4 : 0);
            if (weight > most) most = weight, best = r;
        }
    if (!most) return false;
    out = Telling{who, to, best.kind, best.about, best.grade};
    if (best.about == to) {
        if (best.flags & YOURS) t.ask[to] = Confront{who, best.kind, best.grade};
        return true;
    }
    t.mind[to][best.kind][best.about] = Belief{best.grade, best.from, day, best.flags};
    return true;
}

// Nobody can keep everything in mind: what has not come up for two days gets smaller.
static void fade(Story &t, int day)
{
    for (auto &m : t.mind)
        for (int k = 0; k < KINDS; k++)
            for (Belief &b : m[k])
                if (b.grade && b.day <= day - 2 && !(b.flags & PLAIN) && &b != &m[HERE][YOU]) {
                    b.day = day;
                    if (!--b.grade) b = Belief();
                }
}

static void grow(Story &t, int who, int kind, int about, int day, int from = SAW_IT, int most = 3)
{
    if (who == about || who == t.gone || about == t.gone) return;
    Belief &b = t.mind[who][kind][about];
    if (b.flags & PLAIN) return;
    b.grade = b.grade >= most ? b.grade : b.grade + 1, b.from = from, b.day = day, b.flags = 0;
}

static void forgetAll(Story &t, int about)
{
    for (auto &m : t.mind)
        for (int k = 0; k < KINDS; k++) if (!hope(k, about)) m[k][about] = Belief();
}

// Midnight. The night looks at what most of them believe, and arranges itself accordingly.
static std::vector<std::string> midnight(Story &t, int day)
{
    std::vector<std::string> said;
    if (t.gone == YOU) t.gone = -1, forgetAll(t, YOU);  // one day of that is enough for anybody
    else if (t.gone >= 0 && agreed(t, HERE, t.gone)) {
        said.push_back(filled("Three people remember %s now. Somebody is coughing down on the beach.", NAME[t.gone]));
        const int back = t.gone;
        t.gone = -1, t.flags |= CAME_BACK, forgetAll(t, back);
    } else if (t.gone < 0)
        for (int a = 0; a <= YOU && t.gone < 0; a++)
            if (agreed(t, DROWN, a)) {
                said.push_back(a == YOU ? "Three people believe that you drowned. It's midnight, and you can't feel the ground under your feet."
                                        : filled("Three people believe that %s drowned. It's midnight, and now it's true.", NAME[a]));
                forgetAll(t, a);
                t.gone = a;
                if (a < FOLK) {
                    t.lost |= 1 << a;
                    for (auto &k : t.mind[a]) for (Belief &b : k) b = Belief();
                    t.ask[a] = Confront();
                }
            }
    t.blamed = t.brave = -1;
    for (int a = 0; a <= YOU; a++) {
        if (a == t.gone) continue;
        if (t.blamed < 0 && agreed(t, BLAME, a)) t.blamed = a;
        if (t.brave < 0 && agreed(t, BRAVE, a)) t.brave = a;
    }
    if (t.brave >= 0) for (auto &m : t.mind) m[BRAVE][t.brave] = Belief();  // one night of it, and then it has to be said again
    if (t.blamed >= 0)
        said.push_back(t.blamed == YOU ? "Three people think it was you. Something outside heard them, and it's coming this way."
                                       : filled("Three people think it was %s. Something very tall is standing outside that door now.", NAME[t.blamed]));
    if (t.brave >= 0)
        said.push_back(t.brave == YOU ? "Three people say you're not afraid of the dark. Tonight the thing outside stays away from you."
                                      : filled("Three people say that %s isn't afraid of the dark. Now somebody is standing on the square with a lantern.", NAME[t.brave]));
    const bool was = t.sixth;
    t.sixth = agreed(t, HERE, IDA);
    if (t.sixth && !was) said.push_back("Three people remember a sixth house. There's a light in a window east of the shop, where there was only grass before.");
    if (t.blamed >= 0 && t.blamed < FOLK)               // the neighbours lie awake and listen
        for (int i : {(t.blamed + 1) % FOLK, (t.blamed + 3) % FOLK}) grow(t, i, DROWN, t.blamed, day);
    if (!said.empty()) t.flags |= TAUGHT;
    return said;
}

enum Heard { TOOK_IT, TOOK_HALF, REFUSED, ENOUGH, ABOUT_THEM, NOBODY_SUCH, STRUCK_OUT };

static int trust(const Story &t, int who, int mood)
{
    if (t.broken & 1 << who || mood < 0) return 0;
    if (t.mind[who][BLAME][YOU].grade >= 2 && mood < 4) return 0;
    return mood >= 3 ? 2 : 1;
}

// You tell somebody something. How much of it they take depends on what they think of you and what they had heard already.
static Heard tell(Story &t, int who, int kind, int about, int grade, int mood, int day)
{
    if (about == who) return ABOUT_THEM;
    if (kind != HERE && forgotten(t, about)) return NOBODY_SUCH;
    if (t.told[who] == day) return ENOUGH;
    const int trusted = trust(t, who, mood);
    if (kind == CLEAR || (kind == HERE && !hope(kind, about) && !forgotten(t, about))) {  // "I saw him this morning" is an answer to a rumour too
        bool any = false;
        for (int k : {DROWN, BLAME, BRAVE}) {
            Belief &b = t.mind[who][k][about];
            if (!b.grade || (b.flags & PLAIN)) continue;
            if (!trusted && (about != YOU || mood < 0)) return REFUSED;  // but anybody may speak for themselves
            b.grade -= 1 + trusted, b.day = day, any = true;
            if (b.grade <= 0) b = Belief();
        }
        if (any) t.told[who] = day;
        return any ? STRUCK_OUT : TOOK_IT;
    }
    if (kind == BLAME && about < FOLK && t.promised & 1 << about) t.broken |= 1 << about;  // whether they believe it or not
    Belief &b = t.mind[who][kind][about];
    const bool loyal = kind == BLAME && b.grade == 0 && ((who == BEA && about == STEN) || (who == STEN && about == BEA));
    if (!trusted || loyal || b.flags & PLAIN) return kind == HERE && !hope(kind, about) ? NOBODY_SUCH : REFUSED;
    t.told[who] = day;
    const int now = std::min(grade, b.grade + trusted);
    if (now <= b.grade) { b.day = day; return TOOK_IT; }  // heard already, and fresh in the mind again
    b = Belief{now, YOU, day, YOURS | KNOWN};
    return now < grade ? TOOK_HALF : TOOK_IT;
}

// The same for a model, which then finds the words.
static const char *const HOW_TAKEN[] = {"You believe it.", "You believe only the mild half of it.", "You do not believe it.", "You have had enough news for one day and do not take it in.",
                                        "It is about you, and you were there and know better.", "You have never heard of any such person or house, and that makes you feel cold.",
                                        "You take it back, and are glad to."};

static const char *reaction(Heard h, int who)
{
    const char *const *of[] = {BELIEVED, HALF_BELIEVED, NOT_BELIEVED, HAD_ENOUGH, ABOUT_THEMSELVES, NEVER_HEARD, TAKEN_BACK};
    return of[h][who];
}

// Free words to one claim, for when no model listens. A question is never a claim.
static bool understood(const std::string &words, int who, int &kind, int &about, int &grade)
{
    std::vector<std::string> w;
    std::string one;
    for (char ch : words + " ") {
        if (isalpha((unsigned char)ch)) one += tolower((unsigned char)ch);
        else if (ch != '\'' && !one.empty()) w.push_back(one), one.clear();
    }
    if (words.find('?') != std::string::npos || w.empty()) return false;
    for (const char *q : {"who", "what", "where", "why", "when", "how", "do", "did", "does", "is", "are", "can", "could", "would", "will"})
        if (w[0] == q) return false;
    const auto starts = [](const std::string &a, const char *b) { return a.rfind(b, 0) == 0; };
    static const struct { const char *start; int kind, grade; } SIGNS[] = {
        {"drown", DROWN, 3}, {"dead", DROWN, 3}, {"died", DROWN, 3}, {"swim", DROWN, 1}, {"swam", DROWN, 1}, {"water", DROWN, 1}, {"sea", DROWN, 2},
        {"broke", BLAME, 3}, {"fault", BLAME, 3}, {"guilty", BLAME, 3}, {"loosen", BLAME, 3}, {"stole", BLAME, 2}, {"steal", BLAME, 2}, {"thief", BLAME, 2},
        {"took", BLAME, 2}, {"lied", BLAME, 1}, {"liar", BLAME, 1}, {"lying", BLAME, 1}, {"hid", BLAME, 1}, {"secret", BLAME, 1}, {"asleep", BLAME, 1},
        {"slept", BLAME, 1}, {"brave", BRAVE, 1}, {"lantern", BRAVE, 1}, {"afraid", BRAVE, 1}, {"scared", BRAVE, 1},
        {"remember", HERE, 2}, {"exist", HERE, 1}, {"lived", HERE, 2}, {"house", HERE, 2}, {"missing", HERE, 3}, {"belong", HERE, 3},
    };
    about = kind = -1;
    bool no = false;
    int them = -1;
    for (const std::string &x : w) {
        for (int i = 0; i < FOLK; i++)
            if (x == ID[i]) { if (i == who) them = i; else if (about < 0) about = i; }
        if (about < 0 && (x == "ida" || x == "sixth" || x == "girl")) about = IDA;
        if (x == "not" || x == "never" || x == "didnt" || x == "isnt" || x == "wasnt" || x == "no" || x == "innocent" || x == "untrue") no = true;
        if (kind < 0)
            for (const auto &s : SIGNS)
                if (starts(x, s.start)) { kind = s.kind, grade = s.grade; break; }
        if (x == "innocent" || x == "untrue") kind = kind < 0 ? BLAME : kind;
    }
    bool light = false, burns = false;
    for (const std::string &x : w) light = light || x == "light" || x == "lamp" || x == "lighthouse", burns = burns || x == "burn" || x == "again" || x == "back" || x == "work" || x == "shine" || x == "lit";
    if (light && burns && !no) { kind = HERE, about = YOU, grade = 3; return true; }
    if (about < 0 && them >= 0) about = them;
    for (const std::string &x : w) if (about < 0 && (x == "i" || x == "me" || x == "im" || x == "ive")) about = YOU;
    if (about < 0 || kind < 0) return false;
    if (kind == BRAVE && !no && (words.find("afraid") != std::string::npos || words.find("scared") != std::string::npos)) return false;
    if (no && kind != BRAVE) kind = CLEAR, grade = 1;
    return true;
}

// The word a model answered with, "otto drowned". False when there is no such thing.
static bool proposed(const std::string &heard, int &kind, int &about, int &grade)
{
    const size_t space = heard.find(' ');
    if (space == std::string::npos) return false;
    const std::string who = heard.substr(0, space), what = heard.substr(space + 1);
    about = kind = -1;
    if (who == "light") { kind = HERE, about = YOU, grade = 3; return what == "will_burn"; }
    for (int i = 0; i < SUBJECTS; i++) if (who == SUBJECT_ID[i]) about = i;
    if (what == "innocent") kind = CLEAR, grade = 1;
    for (int k = 0; k < KINDS; k++) for (int g = 0; g < 3; g++) if (what == CLAIM_WORD[k][g]) kind = k, grade = g + 1;
    return about >= 0 && kind >= 0 && !hope(kind, about);
}

// ---- Saving: one line in the save file, after everything older versions know ----
static std::string storyText(const Story &t)
{
    std::string s = "story 1";
    const auto put = [&](int v) { s += " " + std::to_string(v); };
    for (int v : {t.gone, t.blamed, t.brave, t.sixth, t.evening, t.round, t.morning, t.promised, t.broken, t.hurt, t.lost, t.flags, (int)t.traced}) put(v);
    for (int i = 0; i < FOLK; i++) put(t.step[i]), put(t.since[i]), put(t.told[i]), put(t.ask[i].by), put(t.ask[i].kind), put(t.ask[i].grade);
    for (int i = 0; i < FOLK; i++)
        for (int k = 0; k < KINDS; k++)
            for (int a = 0; a < SUBJECTS; a++) {
                const Belief &b = t.mind[i][k][a];
                if (b.grade) put(i * 100 + k * 10 + a), put(b.grade), put(b.from), put(b.day), put(b.flags);
            }
    return s + " -1\n";
}

static bool storyRead(const char *p, Story &to)  // p: just after "story 1"
{
    Story t;
    bool good = true;
    const auto get = [&](int low, int high) {
        char *end;
        const long v = strtol(p, &end, 10);
        if (end == p || v < low || v > high) good = false;
        p = end;
        return good ? (int)v : low;
    };
    const int LONG = 1000000, EACH = (1 << FOLK) - 1;
    t.gone = get(-1, YOU), t.blamed = get(-1, YOU), t.brave = get(-1, YOU), t.sixth = get(0, 1), t.evening = get(-1, LONG), t.round = get(0, FOLK);
    t.morning = get(-1, LONG), t.promised = get(0, EACH), t.broken = get(0, EACH), t.hurt = get(0, EACH), t.lost = get(0, EACH), t.flags = get(0, FLAGS_END - 1);
    t.traced = get(0, (1 << FOLK * FOLK) - 1);
    for (int i = 0; i < FOLK; i++)
        t.step[i] = get(0, 2), t.since[i] = get(0, LONG), t.told[i] = get(-1, LONG), t.ask[i].by = get(-1, FOLK - 1), t.ask[i].kind = get(0, KINDS - 1),
        t.ask[i].grade = get(0, 3);
    for (int n = 0; good && n <= FOLK * KINDS * SUBJECTS; n++) {
        const int at = get(-1, 999);
        if (at < 0 || !good) break;
        const int i = at / 100, k = at / 10 % 10, a = at % 10;
        if (i >= FOLK || k >= KINDS || a >= SUBJECTS) return false;
        Belief &b = t.mind[i][k][a];
        b.grade = get(1, 3), b.from = get(0, EVERYBODY), b.day = get(0, LONG), b.flags = get(0, 7);
        if (b.from > YOU && b.from < SAW_IT) return false;
    }
    if (good) to = t;
    return good;
}

}  // namespace isle
