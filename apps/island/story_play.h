// The parts of Game that play the story (story.h has the rules of belief). Included at the end of game.h.
#pragma once

namespace isle {

inline void Game::card(const std::string &text) 
{
    if (s.t.gone >= 0 && s.t.gone < FOLK) learn(1 << s.t.gone);  // you have to be able to say the name
    cards.push_back(plainly(text));
    learn(teaches(-1, cards.back()));
}

// ---- The steps of each story ----
inline bool Game::allowedStory(int who, int d) const
{
    const Story &t = s.t;
    const bool next = s.days > t.since[who], hurt = t.broken & 1 << who;
    if (d == SORRY) return hurt;
    if (hurt) return false;
    switch (d) {
    case LETTER_TRUE: case LETTER_SOFT: case LETTER_SHUT: return t.step[MIRA] == 1 && next && !(s.parts & LENS);
    case GEAR_KEPT: return t.step[OTTO] == 1 && next && !(s.parts & GEAR);
    case GEAR_TOLD: return allowedStory(who, GEAR_KEPT) && s.mood[OTTO] >= 2;
    case GEAR_BLAMED: return allowedStory(who, GEAR_KEPT) && t.flags & SLEPT && t.gone != STEN;
    case STEN_COFFEE: return t.step[BEA] == 1 && !(t.flags & ASKED_STEN) && t.gone != BEA;
    case OIL_TRUTH: return t.step[BEA] == 1 && t.flags & ASKED_STEN && !(s.parts & OIL) && t.gone != STEN;
    case OIL_TACT: return t.step[BEA] == 1 && (next || t.flags & ASKED_STEN) && !(s.parts & OIL);
    case STEN_NIGHT: return s.mood[STEN] >= 2 && !(t.flags & SLEPT);
    case STEN_KEPT: case STEN_EASED: return t.step[STEN] == 1;
    case STEN_GEAR: return t.step[STEN] == 1 && t.gone != OTTO && (s.facts & F_SPANNER || t.flags & (GEAR_QUIET | GEAR_OWNED | GEAR_STEN));
    case PIP_GULL: return s.facts & F_DEPUTY && s.mood[PIP] >= 1 && !(t.flags & GULL);
    case PIP_KEPT: return t.step[PIP] == 1;
    case PIP_TOLD: return t.step[PIP] == 1 && t.gone != BEA;
    }
    return false;
}

inline void Game::applyStory(int who, int d)
{
    Story &t = s.t;
    const auto done = [&](int flag) { t.flags |= flag, t.step[who] = 2; };
    const auto informed = [&](int by, int about, int grade) {  // a story you handed over, and whoever it belonged to
        t.mind[by][BLAME][about] = Belief{grade, YOU, s.days, YOURS | KNOWN};
        if (t.promised & 1 << about) t.broken |= 1 << about;
    };
    const auto confessed = [&] {                               // said by the person themselves, it cannot grow
        for (int i = 0; i < FOLK; i++)
            if (i != who && i != t.gone) t.mind[i][BLAME][who] = Belief{1, who, s.days, PLAIN | KNOWN};
    };
    switch (d) {
    case LETTER_TRUE: done(READ_TRUE | KNOWS_IDA), s.parts |= LENS; break;
    case LETTER_SOFT: done(READ_SOFT), s.parts |= LENS; break;
    case LETTER_SHUT: done(READ_NOT), s.parts |= LENS; break;
    case GEAR_KEPT: done(GEAR_QUIET), s.parts |= GEAR, t.promised |= 1 << OTTO; break;
    case GEAR_TOLD: done(GEAR_OWNED), s.parts |= GEAR, confessed(); break;
    case GEAR_BLAMED: done(GEAR_STEN), s.parts |= GEAR, informed(OTTO, STEN, 2); break;
    case STEN_COFFEE: t.flags |= ASKED_STEN; break;
    case OIL_TRUTH: done(TOLD_BEA), s.parts |= OIL, mood(BEA, 1); break;
    case OIL_TACT: done(SPARED_BEA), s.parts |= OIL; break;
    case STEN_NIGHT: t.flags |= SLEPT, t.step[STEN] = 1, t.since[STEN] = s.days; break;
    case STEN_KEPT: done(SLEPT_QUIET), t.promised |= 1 << STEN, mood(STEN, 1); break;
    case STEN_EASED: done(SLEPT_FORGIVEN), mood(STEN, 1); break;
    case STEN_GEAR: done(SLEPT_GEAR), mood(STEN, 1), informed(STEN, OTTO, 2); break;
    case PIP_GULL: t.flags |= GULL, t.step[PIP] = 1, t.since[PIP] = s.days; break;
    case PIP_KEPT: done(GULL_QUIET), t.promised |= 1 << PIP, mood(PIP, 1); break;
    case PIP_TOLD: done(GULL_OWNED), confessed(); break;
    case SORRY: t.broken &= ~(1 << who), t.promised &= ~(1 << who), t.since[who] = s.days; break;
    }
}

// ---- What they say about each other, and what you tell them ----
static int faceOf(int kind, int about)  // what a piece of news does to a face
{
    return hope(kind, about) ? HAPPY : kind == DROWN ? SAD : kind == BLAME ? ANGRY : kind == BRAVE ? SURPRISED : AFRAID;
}

inline int Game::helloFace(int who) const
{
    const Story &t = s.t;
    if (who == PARROT_ID) return t.gone >= 0 ? SAD : AFRAID;
    if (t.gone == YOU) return CALM;                              // they look straight through you
    return late() && t.brave == who ? AFRAID : (t.ask[who].by >= 0 && t.ask[who].by != t.gone) ? ANGRY : t.broken & 1 << who ? (who == PIP ? ANGRY : SAD) : who == OTTO ? AFRAID : c.feel;
}

inline std::string Game::hello(int who) const
{
    const Story &t = s.t;
    if (who == PARROT_ID) {
        if (t.gone == YOU) return "Kiko can see you! Kiko has been telling everybody all morning, but they think he's just singing.";
        if (t.gone >= 0) return std::string("There was a house there yesterday, and only Kiko remembers it. You have to tell the others. Say the name ") + NAME[t.gone] + " to three of them.";
        if (s.parts == ALL_PARTS && !s.won && !agreed(t, HERE, YOU))
            return "We have all the parts, but it won't light. Kiko thinks the others have to believe in it first. Can you tell three of them that it will burn?";
        if (t.sixth && !(t.flags & MET_IDA)) return "There's a light in a house that wasn't there before. Kiko wants to see it, but you have to go first.";
        if (t.flags & KNOWS_IDA && !(t.flags & MET_IDA))
            return "Ida. Kiko knows that name! He used to live with her. How could Kiko forget that? Tell three of them her name, please.";
        if (t.flags & TAUGHT && talks % 2) return "Did you notice? When three of them believe something at midnight, it comes true. Kiko doesn't like that at all.";
        return "";
    }
    if (t.gone == YOU) return UNSEEN[who];
    if (late() && t.brave == who) return LANTERN[who];
    if (t.ask[who].by >= 0 && t.ask[who].by != t.gone) {
        if (who == PIP)
            return std::string(NAME[t.ask[who].by]) + " says " + claim(t.ask[who].kind, t.ask[who].grade, YOU, "I")
                   + "! I asked everybody where it came from, and they ALL said you!";
        return std::string(NAME[t.ask[who].by]) + " says " + claim(t.ask[who].kind, t.ask[who].grade, YOU, "I")
               + ". I asked where that came from, and people say it came from you. Is that true?";
    }
    if (t.broken & 1 << who) return BETRAYED[who];
    if (t.step[who] == 1) return who == BEA ? (t.flags & ASKED_STEN ? READY : NOT_YET)[BEA] : (s.days > t.since[who] ? READY : NOT_YET)[who];
    return "";
}

inline bool Game::newsLeft(int who) const  // have they something to say that you haven't heard from them?
{
    for (const auto &kind : s.t.mind[who]) for (const Belief &b : kind) if (b.grade && !(b.flags & KNOWN)) return true;
    return false;
}

// The marks are those of the topics: 2 when they are certain of it already, or when there is nothing to take back.
inline std::vector<Choice> Game::storyChoices() const
{
    std::vector<Choice> list;
    const Story &t = s.t;
    if (t.gone == YOU) return {{I_BYE, "Nobody hears you"}};
    if (c.tell == 1) {
        if (s.parts == ALL_PARTS && !s.won) list.push_back({I_CLAIM + HERE, "The light: \"" + capital(claim(HERE, std::min(3, t.mind[c.who][HERE][YOU].grade + 1), YOU)) + ".\"", t.mind[c.who][HERE][YOU].grade == 3 ? 2 : 0});
        for (int a = 0; a < FOLK; a++) if (a != c.who && heardOf(1 << a)) list.push_back({I_ABOUT + a, NAME[a]});  // only names you have heard
        if (t.flags & KNOWS_IDA) list.push_back({I_ABOUT + IDA, "Ida, from the sixth house"});
        list.push_back({I_ABOUT + YOU, "Myself"});
        list.push_back({I_NEVER, "Never mind"});
    } else if (c.tell == 2) {
        const auto offer = [&](int k) {
            const auto &m = t.mind[c.who];
            const int g = k == CLEAR ? 1 : std::min(3, m[k][c.about].grade + 1);
            const bool done = k == CLEAR ? !m[DROWN][c.about].grade && !m[BLAME][c.about].grade : m[k][c.about].grade == 3;
            list.push_back({I_CLAIM + k, "\"" + capital(claim(k, g, c.about, "I")) + ".\"", done ? 2 : 0});
        };
        if (forgotten(t, c.about)) offer(HERE);
        else for (int k : {BLAME, DROWN, BRAVE, CLEAR}) offer(k);
        list.push_back({I_NEVER, "Never mind"});
    } else if (t.ask[c.who].by >= 0 && t.ask[c.who].by != t.gone) {
        list = {{I_OWNED, "\"Yes, that was me. I'm sorry.\""}, {I_DENIED, "\"I never said a word about you.\""},
                {I_NAMED, std::string("\"Ask ") + NAME[t.ask[c.who].by] + " who made it up.\""}};
    }
    return list;
}

inline bool Game::storyChoose(int id)
{
    Story &t = s.t;
    const int who = c.who;
    if (id == I_NEVER) c.tell = 0, c.cursor = 0;
    else if (id == I_TELL) c.tell = 1, c.cursor = 0;
    else if (id >= I_ABOUT && id < I_ABOUT + SUBJECTS) c.about = id - I_ABOUT, c.tell = 2, c.cursor = 0;
    else if (id >= I_CLAIM && id <= I_CLAIM + CLEAR) {
        if (c.tell == 1) c.about = YOU;                          // the light has a line of its own among the people
        const int k = id - I_CLAIM, g = k == CLEAR ? 1 : std::min(3, t.mind[who][k][c.about].grade + 1);
        c.tell = 0, c.news = false;
        c.judge = 0;
        const Heard h = hearClaim(k, c.about, g);
        const std::string words = capital(claim(k, g, c.about, "I")) + ".";
        say(words, reaction(h, who), std::string("The player has just told you that. ") + HOW_TAKEN[h]);
    } else if (id == I_NEWS) {
        int most = 0;
        for (int k = 0; k < KINDS; k++)
            for (int a = 0; a < SUBJECTS; a++) {  // the strongest thing you have not heard from them
                const Belief &b = t.mind[who][k][a];
                const int weight = b.grade ? b.grade + (b.flags & KNOWN ? 0 : 4) : 0;
                if (weight > most) most = weight, c.newsKind = k, c.about = a;
            }
        c.news = most > 0, c.judge = 0;
        if (!most) { say("What are people saying?", NO_NEWS[who], "You have heard no news about anybody. Say so."); return true; }
        Belief &b = t.mind[who][c.newsKind][c.about];
        b.flags |= KNOWN;
        if (c.newsKind == HERE && c.about == IDA) t.flags |= KNOWS_IDA;  // hearing about the extra cup unlocks Ida too
        const std::string what = claim(c.newsKind, b.grade, c.about, "you");
        c.feel = faceOf(c.newsKind, c.about);
        say("What are people saying?", filled(PASSES[who], what), "Pass on exactly this one piece of news now, in your own words: " + what + ".");
    } else if (id == I_WHO) {
        const Belief &b = t.mind[who][c.newsKind][c.about];
        const std::string from = (b.from < FOLK && b.from != t.gone) ? NAME[b.from] : "";
        c.judge = 0, c.news = false;
        t.traced |= (b.from < FOLK && b.from != t.gone) ? 1u << (who * FOLK + b.from) : 0;
        say("Who told you that?", b.from == YOU ? "You did. Don't you remember?" : from.empty() ? SAW_MYSELF[who] : filled(HAD_IT_FROM[who], from),
            b.from == YOU ? "The player told you that themselves. Say so." : from.empty() ? "Nobody told you, you noticed it yourself or everybody just knows it. Say so."
                                                                                       : "You heard it from " + from + ". Say so.");
    } else if (id == I_UNTRUE) {
        c.news = false, c.judge = 0;
        const Heard h = hearClaim(CLEAR, c.about, 1);
        say("That isn't true.", reaction(h, who), std::string("The player says that what you heard isn't true. ") + HOW_TAKEN[h]);
    } else if (id == I_OWNED || id == I_DENIED || id == I_NAMED) {
        const Confront a = t.ask[who];
        t.ask[who] = Confront();
        const bool believed = id != I_OWNED && s.mood[who] >= 2;
        c.judge = id == I_OWNED || believed ? 0 : -1;
        const bool okBy = a.by >= 0 && a.by != t.gone;
        if (id == I_OWNED && okBy) t.mind[a.by][a.kind][who] = Belief();  // you put it right with the one who carried it
        if (id == I_NAMED && okBy) grow(t, who, BLAME, a.by, s.days, YOU), t.mind[who][BLAME][a.by].flags = YOURS | KNOWN;
        if (id == I_NAMED && okBy) mood(a.by, -1);
        static const char *const SAID[FOLK][3] = {
            {"All right. Thanks for being honest. I'll tell the others to stop talking about it.",
             "Okay, I believe you. People talk too much on this island.",
             "Please don't lie to me. I know it was you."},
            {"Oh! Well, thank you for telling me. Everybody makes mistakes. I make a lot of them.",
             "It wasn't you? Oh no, I'm so sorry. I must have misunderstood.",
             "I don't think that's right. Everybody on the square says it was you."},
            {"Thank you for being honest, dear. Then we won't say any more about it.",
             "Then I'm sorry I asked, dear. I should know better than to listen to gossip.",
             "I'm sorry, dear, but that isn't what I heard. I heard it from several people."},
            {"It takes courage to say that. Thank you. Let's forget about it.",
             "I see. Then I must have heard wrong. I'm glad it wasn't you.",
             "I'd like to believe you, but everybody else says it was you."},
            {"Wow, you just told me! Usually nobody does that. Okay, the case is closed!",
             "Oh! Then I have to tear up my whole report. Sorry!",
             "That's a lie! I've got evidence! I'm going to keep an eye on you!"},
        };
        const int n = id == I_OWNED ? 0 : believed ? 1 : 2;
        c.feel = n == 2 ? ANGRY : n ? SURPRISED : CALM;
        say(id == I_OWNED ? "Yes, that was me. I'm sorry." : id == I_DENIED ? "I never said a word about you." : std::string("Ask ") + NAME[std::max(0, a.by)] + " who made it up.",
            SAID[who][n], n == 0 ? "The player has owned up to starting a rumour about you. You respect that, a little." : n == 1 ? "You believe the player." : "You do not believe the player.");
    } else return false;
    return true;
}

// A claim reaches somebody's ears, from a menu, typed, or understood by a model. The rules say how much of it stays.
inline Heard Game::hearClaim(int kind, int about, int grade)
{
    static const char *const SHOWN[] = {"believes you", "believes about half of it", "doesn't believe you", "has had enough news for today",
                                        "was there, and knows better", "has never heard that name", "will stop saying it"};
    if (hope(kind, about) && s.parts != ALL_PARTS) { c.result = SHOWN[REFUSED]; return REFUSED; }  // not on your word alone
    if (kind != CLEAR && kind != HERE && about == c.who) { c.result = SHOWN[ABOUT_THEM]; return ABOUT_THEM; }
    const Heard h = isle::tell(s.t, c.who, kind, about, grade, s.mood[c.who], s.days);
    c.result = SHOWN[h];
    if (!c.model) c.feel = h == TOOK_IT || h == TOOK_HALF ? faceOf(kind, about) : h == ABOUT_THEM ? SURPRISED : h == NOBODY_SUCH ? AFRAID : h == STRUCK_OUT ? HAPPY : CALM;
    if (h == TOOK_IT || h == TOOK_HALF || h == STRUCK_OUT) save();
    return h;
}

// Your own words, when nobody but the game listens to them. Returns the answer, or "" when they hold no claim.
inline std::string Game::storyAnswer(const std::string &words)
{
    if (c.who >= FOLK) return "";
    if (s.t.gone == YOU) return UNSEEN[c.who];
    std::string low = words;
    for (char &ch : low) ch = tolower((unsigned char)ch);
    if (low.find("promise") != std::string::npos || low.find("won't tell") != std::string::npos || low.find("wont tell") != std::string::npos)
        for (int d : {(int)GEAR_KEPT, (int)STEN_KEPT, (int)PIP_KEPT})
            if (DEAL[d].who == c.who && allowed(c.who, d)) { c.guessDeal = d; return DEAL[d].line; }
    if (!understood(words, c.who, c.guessKind, c.guessAbout, c.guessGrade)) { c.guessKind = -1; return ""; }
    if (c.guessAbout == IDA && !(s.t.flags & KNOWS_IDA)) c.guessGrade = 1;
    if (hope(c.guessKind, c.guessAbout) && s.parts != ALL_PARTS) { c.guessKind = -1; return ""; }
    Story copy = s.t;
    return reaction(isle::tell(copy, c.who, c.guessKind, c.guessAbout, c.guessGrade, s.mood[c.who], s.days), c.who);
}

// The answer to your own words has ended. A model may have heard a claim in them; without one the plain words decide.
inline void Game::storyHeard()
{
    int k = -1, a = 0, g = 0;
    if (c.model) {
        if (!proposed(c.heard, k, a, g)) k = -1;
    } else {
        if (c.guessDeal) apply(c.who, c.guessDeal);
        k = c.guessKind, a = c.guessAbout, g = c.guessGrade;
    }
    c.heard.clear(), c.guessKind = -1, c.guessDeal = 0;
    if (k >= 0 && c.who < FOLK && s.t.gone != YOU) hearClaim(k, a, g);
}

// What a character knows of all this, for the model.
inline void Game::storyKnows(int who, std::vector<std::string> &k) const
{
    const Story &t = s.t;
    if (who == PARROT_ID) {
        if (t.flags & TAUGHT) k.push_back("You have worked out that whatever three villagers believe at midnight becomes true. You think it's bad manners.");
        if (t.gone >= 0 && t.gone < FOLK) k.push_back(std::string(NAME[t.gone]) + " and the whole house vanished at midnight. Only you and the player remember. If three villagers are told the name until they believe it, it can be undone.");
        if (t.flags & KNOWS_IDA) k.push_back("The name Ida, a girl from a sixth house, makes you feel you have forgotten something of your own.");
        if (t.flags & MET_IDA) k.push_back("You were Ida's parrot. You saw her house again. You had forgotten her, and it shames you.");
        return;
    }
    static const char *const SURE[4] = {"", "you half believe it", "you believe it", "you are certain of it"};
    if (t.gone == who || t.gone == YOU) return;
    if (t.gone >= 0) k.push_back(std::string("There are four houses. You have never known anybody called ") + NAME[t.gone] + ". If you hear that name you feel cold and lose your thread.");
    int told = 0;
    for (int grade = 3; grade; grade--)
        for (int kind = 0; kind < KINDS; kind++)
            for (int a = 0; a < SUBJECTS && told < 4; a++) {
                const Belief &b = t.mind[who][kind][a];
                if (b.grade != grade || a == t.gone) continue;
                const std::string from = (b.from < FOLK && b.from != t.gone) ? std::string(NAME[b.from]) + " told you" : b.from == YOU ? "The player told you" : b.from == EVERYBODY ? "Everybody says" : "You noticed yourself";
                k.push_back(from + " that " + claim(kind, grade, a, "the player") + ", and " + SURE[grade] + "."), told++;
            }
    if (t.broken & 1 << who) k.push_back("The player promised to keep your secret and told somebody. You are hurt and will not help until they say sorry.");
    else if (t.promised & 1 << who) k.push_back("The player has promised to keep your secret.");
    if (t.ask[who].by >= 0 && t.ask[who].by != t.gone) k.push_back(std::string(NAME[t.ask[who].by]) + " says " + claim(t.ask[who].kind, t.ask[who].grade, who) + ", and it seems the player started it. You want to know why.");
    if (late() && t.brave == who) k.push_back("It is after midnight and you stand outside with a lantern, because everybody says you would. You do not remember deciding it, and you are frightened.");
    else if (shunned(t, who)) k.push_back("The others have stopped talking to you, and you do not know what you did.");
    switch (who) {
    case MIRA:
        if (t.step[MIRA] == 1) k.push_back("You have agreed to give the player the lens once they have looked at your brother's letter with you, by daylight, the day after you agreed.");
        if (t.flags & READ_TRUE) k.push_back("The player read you the letter. Your brother wrote of a girl, Ida, from a sixth house, calling her parrot on the rocks. You cannot place her and it troubles you.");
        if (t.flags & READ_SOFT) k.push_back("The player read you the letter. It said to keep the lamp on and not wait supper. You suspect they left something out.");
        break;
    case OTTO:
        if (t.step[OTTO] == 1) k.push_back("You have promised the player the gear for tomorrow, and want to confess that you loosened it the week before the storm.");
        if (t.flags & GEAR_OWNED) k.push_back("You told everybody yourself that you loosened the gear, and you feel lighter.");
        if ((t.flags & GEAR_STEN) && t.gone != STEN) k.push_back("You let Sten take the blame. You avoid the subject.");
        break;
    case BEA:
        if (t.step[BEA] == 1 && t.gone != STEN) k.push_back(t.flags & ASKED_STEN ? "The player has asked Sten whether he would still come in. You are dying to know the answer." : "You asked the player to find out whether Sten would still come in if he owed you nothing.");
        if ((t.flags & TOLD_BEA) && t.gone != STEN) k.push_back("The player told you that Sten comes in for you and not for the coffee. You are happy and pretend to be busy.");
        break;
    case STEN:
        if (t.flags & SLEPT) k.push_back("You have admitted to the player that you were asleep that night, and that you woke to somebody calling a name in the dark.");
        if ((t.flags & ASKED_STEN) && t.gone != BEA) k.push_back("The player asked whether you would go to Bea's if you owed nothing. You would. It is for her.");
        break;
    case PIP:
        if ((t.flags & GULL_OWNED) && t.gone != BEA) k.push_back("You told Bea yourself about the window, and she wasn't even that cross.");
        else if (t.flags & GULL) k.push_back("You have admitted to the player that you broke the window.");
        if (t.flags & GULL_QUIET) k.push_back("You have decided to stop exaggerating, because the player kept your secret.");
        break;
    }
    const int trusted = trust(t, who, s.mood[who]);
    k.push_back(t.told[who] == s.days ? "If the player gives you more news about somebody now, you have had enough news for one day and do not take it in."
                : trusted == 2 ? "If the player gives you news about somebody now, you believe it." : trusted ? "If the player gives you news about somebody now, you believe only the mild half of it."
                                                                                                               : "If the player gives you news about somebody now, you do not believe it.");
}

inline void Game::storyClaims(Request &r) const
{
    if (r.said.empty() || !c.own || c.who >= FOLK) return;
    for (int a = 0; a < SUBJECTS; a++)
        if (a != IDA || s.t.flags & KNOWS_IDA) r.about.push_back(std::string(SUBJECT_ID[a]) + " " + (a < FOLK ? NAME[a] : a == YOU ? "the player, when they talk about themselves" : "Ida, a girl from a forgotten house"));
    for (int k = 0; k < KINDS; k++)
        for (int g = 0; g < 3; g++) r.claims.push_back(std::string(CLAIM_WORD[k][g]) + " " + CLAIM_MEANS[k][g]);
    if (s.parts == ALL_PARTS) r.about.push_back("light the lighthouse itself, only ever with will_burn"), r.claims.push_back("will_burn will burn again; only for the lighthouse");
    r.claims.push_back("innocent did none of what people say");
}

// ---- The days ----
inline void Game::storyTick(float dt)
{
    Story &t = s.t;
    if (cards.empty()) cardTime = 0;
    else if ((cardTime += dt) > 3.5f + cards[0].size() / 24.0f) cards.erase(cards.begin()), cardTime = 0;
    if (s.won) return;
    if (hour() >= 6.4 && t.morning < s.days) t.morning = s.days, dawn();
    if (hour() < 19) return;
    if (t.evening < s.days) {
        t.evening = s.days, t.round = 0;
        if (!s.days) card("In the evening, people meet on the square and talk about the day. Stand close to them if you want to listen.");
    }
    if (t.round < FOLK && hour() >= 19.1 + t.round * 0.3) gossip(true);
}

inline void Game::gossip(bool heard)
{
    Telling x;
    Story &t = s.t;
    if (!pass(t, t.round++, s.days, x) || !heard || !near_(tile(folk[x.from].x, folk[x.from].y), 110)) return;  // anywhere on the square
    if (x.about == YOU && x.kind != HERE) { card(std::string(NAME[x.from]) + " and " + NAME[x.to] + " were talking, and stopped when they saw you."); return; }
    if (x.about != x.to) t.mind[x.to][x.kind][x.about].flags |= KNOWN, t.traced |= 1u << (x.to * FOLK + x.from);
    card(std::string("You overhear ") + NAME[x.from] + ", to " + NAME[x.to] + ": \"" + capital(claim(x.kind, x.grade, x.about == x.to ? YOU : x.about, "you")) + ".\"");
}

inline void Game::endDay()
{
    if (s.won) return;
    Story &t = s.t;
    if (t.evening < s.days) t.evening = s.days, t.round = 0;
    while (t.round < FOLK) gossip(false);
    fade(t, s.days);
    for (const std::string &one : midnight(t, s.days)) card(one);
    if (s.follower >= 0 && (s.follower == t.gone || t.gone == YOU)) s.follower = -1;
    if (t.gone >= 0 && last == t.gone) last = (last + 1) % FOLK;  // nobody has that voice any more
    if (t.sixth && Game::far(s.x, s.y, centre(SIXTH.x + 2), centre(SIXTH.y + 1)) < 50) s.x = centre(SIXTH.x + 1), s.y = centre(SIXTH.y + 4);
}

inline void Game::dawn()
{
    Story &t = s.t;
    const Dawn &d = DAWN[s.days < DAWNS ? s.days : 1 + (s.days - 1) % (DAWNS - 1)];
    if (t.gone < 0 || (d.about != t.gone && !(d.seen & 1 << t.gone))) {
        for (int i = 0; i < FOLK * d.grade; i++)
            if (d.seen & 1 << i % FOLK) grow(t, i % FOLK, d.kind, d.about, s.days, SAW_IT, 2);
        card(d.text);
    } else if (t.gone < FOLK && t.gone >= 0) card(filled("%s is gone, and so is the house. There are only four people left, and none of them has noticed.", NAME[t.gone]));
    if (t.gone == BEA) cards.back() = "Bea is gone, and there's only grass where her shop was. The others are hungry, but they can't remember where they used to buy food.";
    if (wasOut && t.gone != BEA) grow(t, BEA, BLAME, YOU, s.days), card("Bea heard somebody walking around outside all night. This morning she looks at your shoes, and they're dirty.");
    else if (wasOut) card("Everybody heard somebody walking around outside last night. This morning they don't want to look at you.");
    wasOut = false;
    if (t.blamed >= 0 && t.blamed < FOLK)
        card(filled("There are long scratches on %s's door, much higher up than anybody can reach. ", NAME[t.blamed]) + NAME[t.blamed] + " says it was the wind.");
    for (int i = 0; i < FOLK; i++)
        if (t.broken & ~t.hurt & 1 << i) t.hurt |= 1 << i, mood(i, -3), card(filled("%s walked past you this morning without a word. You told somebody the secret, and now they know.", NAME[i]));
}

inline void Game::sleep()
{
    if (dead() && thing.on && far(s.x, s.y, thing.x, thing.y) < 140) { note("You can't sleep while that thing is standing there."); return; }
    const bool night = hour() >= 18 || hour() < 6.4;
    if (hour() >= 18) endDay(), s.day = 0, s.days++;
    if (night && !s.won) card(s.heard.empty() ? "Something knocked on the boat three times last night." : "Something knocked on the boat last night. It said, in your voice, \"" + s.heard + "\".");
    for (int &u : s.used) if (night) u &= ~8;
    s.day = (night ? 6.5 : 18.6) / 24;
    place();
    note(night ? "You didn't sleep much under the old boat, but it's morning." : "You take a nap under the old boat, and when you wake up it's evening.");
    save();
}

// The old boat, the sixth door, and where a house was: what they had is lying in the grass, and nobody will miss it.
inline void Game::storyInteract(int thing_)
{
    Story &t = s.t;
    if (thing_ == T_HULL) { sleep(); return; }
    if (thing_ == T_SIXTH) {
        t.flags |= MET_IDA | KNOWS_IDA, thing.on = false, screen = DOOR, page = 0;
        save();
        return;
    }
    static const int HAD[FOLK] = {LENS, GEAR, OIL, 0, 0};
    if (HAD[t.gone] & ~s.parts) {
        s.parts |= HAD[t.gone];
        if (t.gone == MIRA) t.flags |= KNOWS_IDA;
        card(t.gone == MIRA ? "The lens is lying in the grass, and a tin with a letter in it. \"Ida from the sixth house is out on the rocks, calling her parrot. Don't forget her name.\""
                            : filled(t.gone == OTTO ? "The gear is lying in the grass where %s used to work. You can hear an egg timer ringing, but you can't see it."
                                                    : "There's a can of oil in the grass, wrapped in brown paper. %s wrote your name on it.", NAME[t.gone]));
        save();
    } else note("There's only grass here, and a flat stone that used to be a doorstep.");
}

inline std::vector<Choice> Game::keepers() const
{
    std::vector<Choice> list = {{I_KEEP, "\"I'll mind it.\""}};
    if (s.t.step[STEN] == 2 && s.t.gone != STEN && !(s.t.broken & 1 << STEN)) list.push_back({I_KEEP + 1, "\"Sten will. He's halfway up already.\""});
    list.push_back({I_KEEP + 2, "\"Nobody. Let it turn by itself.\""});
    return list;
}

// The pages of the ending that only you could have written.
inline std::vector<std::pair<std::string, std::string>> Game::tale() const
{
    const Story &t = s.t;
    std::vector<std::pair<std::string, std::string>> p;
    const auto on = [&](int f) { return (t.flags & f) != 0; };
    const auto here = [&](int i) { return t.gone != i; };
    if (here(MIRA)) {
        if (on(READ_TRUE)) p.push_back({"Every morning Mira says Ida's name out loud on the quay.", "She still can't remember her, but she promised not to forget the name."});
        else if (on(READ_SOFT)) p.push_back({"Mira knows the letter by heart now, just as you read it to her.", "You never told her that her brother wrote something else."});
        else if (on(READ_NOT)) p.push_back({"Mira still hasn't opened the letter, but it's on her table now.", "She says she'll ask you to read it when she's ready."});
    }
    if (here(OTTO) && here(STEN) && on(GEAR_STEN)) p.push_back({"Everybody thinks it was Sten's fault, and nobody sits with him.", "You and Otto know that it wasn't, but neither of you has said so."});
    else if (here(OTTO) && on(GEAR_OWNED)) p.push_back({"Otto told everybody that he took the gear.", "They were angry for a day, and then Bea brought him a cake."});
    else if (here(OTTO) && on(GEAR_QUIET))
        p.push_back(t.hurt & 1 << OTTO ? std::make_pair<std::string, std::string>("Otto closes the door of his shed when you walk past.", "You promised not to tell anyone, and he hasn't forgotten that.")
                                       : std::make_pair<std::string, std::string>("Nobody ever finds out about the gear.", "Otto names his next machine after you, and it almost works."));
    if (here(BEA) && here(STEN) && on(TOLD_BEA)) p.push_back({"There are two chairs by the window in Bea's shop now.", "She has stopped writing down how many coffees Sten drinks."});
    else if (here(BEA) && here(STEN) && on(SPARED_BEA)) p.push_back({"One evening Bea asks Sten if he'd still come if he owed nothing.", "He says yes, and he stays for another cup."});
    if (here(PIP)) {
        if (on(GULL_OWNED)) p.push_back({"Pip sweeps Bea's floor on Saturdays, to pay for a window.", "The window is paid for by now, but Pip still comes."});
        else if (on(GULL_QUIET) && !(t.hurt & 1 << PIP)) p.push_back({"Pip never told Bea about the window, and neither did you.", "But Pip only writes down true things in the notebook now."});
        else if (t.hurt & 1 << PIP) p.push_back({"Pip has a new deputy. It's a seagull.", "Pip says that a seagull can keep a secret."});
    }
    if (t.gone >= 0 && t.gone < FOLK) p.push_back({std::string("There are four houses on the island. Everybody says there were always four."), std::string("You're the only one who remembers ") + NAME[t.gone] + "."});
    else if (on(CAME_BACK)) p.push_back({"One of them still dreams about drowning, and wakes up coughing.", "The others say it was only a dream, and you don't tell them more."});
    if (on(MET_IDA)) p.push_back({"Kiko sleeps east of the shop now, in the long grass.", "He says he's waiting for Ida, in case she comes home."});
    if (on(KEEPER_STEN)) p.push_back({"Sten looks after the lighthouse again.", "He hasn't fallen asleep once since you came."});
    else if (on(KEEPER_YOU)) p.push_back({"A ship came for you, but you stayed. You're the new keeper.", "In the evening the others come up and drink coffee with you."});
    else p.push_back({"Nobody looks after the light. It turns by itself, for now.", "Somebody has moved the chair at the top. It faces the door."});
    return p;
}

}  // namespace isle
