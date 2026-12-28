// Island on the laptop: the same game, played by scripts through the controller's buttons.
//
//   play_island route favour|trade|talk|charm DIR   finishes the game one way, with saves in DIR
//   play_island sound DIR                         how loud it is where it is loudest: nothing clips
//   play_island nights DIR                        how seven kinds of player get through a night: is it fair?
//   play_island random SEED FRAMES DIR              presses anything, and checks that the rules hold
//   play_island rumour DIR                          a lie that comes true, and is taken back again
//   play_island typed DIR                           the same lie in typed words, with or without a model
//   play_island chatter DIR                         several sentences in one talk, one of them a lie
//   play_island story DIR                           a whole game with the sixth house in it, and how long it takes
//   play_island below lie|truth|silent|spoken|forgot paper|name|left DIR [PICTURES]   the chapter under the lighthouse
//   play_island wild SEED FRAMES DIR                presses anything under the lighthouse, over and over to an end
//   play_island hostile FRAMES DIR                  talks to everybody over and over, checking the rules
//   play_island status DIR                          what the save in DIR holds
//   play_island shots OUTDIR                        writes pictures (.ppm)
//   play_island tour OUTDIR                      a minute of the game for a trailer: tour.mp4, tour.wav, stills
//   play_island bench                               milliseconds a picture takes here
//   play_island icon OUT.ppm                        the menu icon, 512 x 512
// Add --relay HOST:PORT to route, random or hostile to let a relay speak.
//
// Build: g++ -O2 -std=c++17 tests/play_island.cpp -o play_island -pthread (tests/test_island.py builds it).
#include <signal.h>
#include <chrono>
#include <set>
#include <thread>
#include "../apps/island/sound.h"
#include "../apps/island/view.h"

using namespace isle;

static const float DT = 1 / 30.0f;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "broken at line %d, frame %ld: %s\n", __LINE__, frames, #x); exit(1); } } while (0)

static long frames;
static Relay relay;
static std::thread thread;

struct Bot {
    Game g;
    int wait = 4000;  // microseconds for a frame while somebody thinks of an answer
    Saved was;
    long replies = 0, modelReplies = 0;
    float stuck[FOLK] = {}, atX[FOLK] = {}, atY[FOLK] = {};

    Bot(const std::string &dir, bool speak) : g(dir)
    {
        if (speak) g.voice = &relay;
        was = g.s;
    }

    // Nothing may happen that the rules do not allow, whoever asked for it.
    void verify()
    {
        const Saved &s = g.s;
        if (strcmp(was.id, s.id)) { was = s; return; }
        CHECK((s.parts & was.parts) == was.parts);
        const int got = s.parts & ~was.parts;
        // A part is the end of a story that began on an earlier day, or it lies in the grass where its keeper's house was.
        if (got & LENS) CHECK((was.t.step[MIRA] == 1 && s.days > was.t.since[MIRA]) || was.t.gone == MIRA);
        if (got & GEAR) CHECK((was.t.step[OTTO] == 1 && s.days > was.t.since[OTTO]) || was.t.gone == OTTO);
        if (got & OIL) CHECK((was.t.step[BEA] == 1 && (s.days > was.t.since[BEA] || was.t.flags & ASKED_STEN)) || was.t.gone == BEA);
        if (!was.t.step[MIRA] && s.t.step[MIRA]) CHECK(was.twine || was.facts & F_LETTER || was.mood[MIRA] >= 3);
        if (!was.t.step[OTTO] && s.t.step[OTTO]) CHECK(was.cog || was.facts & F_SPANNER || was.mood[OTTO] >= 3);
        if (!was.t.step[BEA] && s.t.step[BEA]) CHECK(was.fish || was.facts & (F_TAB | F_SECRET) || was.mood[BEA] >= 3);
        // Nobody vanishes unless enough of them believed it at midnight, and only at midnight.
        if (s.t.gone != was.t.gone) CHECK(s.days == was.days + 1 && !s.won);
        for (int i = 0; i < FOLK; i++) {
            CHECK(s.t.step[i] >= was.t.step[i] && s.t.step[i] <= 2);
            for (int k = 0; k < KINDS; k++) {
                CHECK(!s.t.mind[i][k][i].grade && (s.t.gone < 0 || k == HERE || !s.t.mind[i][k][s.t.gone].grade));
                for (int a = 0; a < SUBJECTS; a++) CHECK(s.t.mind[i][k][a].grade >= 0 && s.t.mind[i][k][a].grade <= 3);
            }
        }
        for (const std::string &one : g.cards) for (char ch : one) CHECK(ch >= 32 && ch < 127);
        CHECK(s.shells >= 0 && s.shells <= FINDS && s.follower >= -1 && s.follower < FOLK);
        for (int i = 0; i < SPEAKERS; i++) CHECK(s.mood[i] >= -5 && s.mood[i] <= 5);
        CHECK(g.c.line.size() <= MOST_WORDS + 100);
        for (char ch : g.c.line) CHECK(ch >= 32 && ch < 127);
        was = s;
    }

    // THE RULE (guides/island.md): no choice names a person or a thing before the player has seen the word somewhere.
    // This keeps its own record of what was on the screen, so it does not trust apps/island/known.h.
    bool strict = false;
    std::string read_;
    static bool names(const std::string &text, const std::string &word)
    {
        for (size_t at = 0; (at = text.find(word, at)) != std::string::npos; at++)
            if ((!at || !isalpha((unsigned char)text[at - 1])) && !isalpha((unsigned char)text[at + word.size()])) return true;
        return false;
    }
    void remember(const std::string &shown)
    {
        std::string low_ = shown;
        for (char &ch : low_) ch = tolower((unsigned char)ch);
        if (!low_.empty() && read_.find(low_) == std::string::npos) read_ += low_ + " | ";
    }
    void onlyWhatWasTold()
    {
        remember(g.notice);
        for (const std::string &one : g.cards) remember(one);
        if (g.secrets.bottleOpen) remember(g.secrets.bottleText);
        if (g.screen != TALK || g.c.waiting || g.c.shown < g.c.line.size() || g.low.mode) return;
        remember(g.c.line);
        if (g.c.own) remember(g.c.you);
        for (const Choice &one : g.choices()) {
            std::string label = one.label;
            for (char &ch : label) ch = tolower((unsigned char)ch);
            for (const char *word : {"mira", "otto", "bea", "sten", "pip", "window", "seagull", "nine", "deputy", "the fine", "twine", "cog", "parts", "lens",
                                     "gear", "oil", "letter", "spanner", "tab", "coffee"}) {
                if (!names(label, word) || names(read_, word) || (!strcmp(word, "tab") && names(read_, "coffee"))) continue;
                fprintf(stderr, "%s hears \"%s\", but nobody has told the player about \"%s\"\n", NAME[g.c.who], one.label.c_str(), word);
                CHECK(!"a choice names something the player cannot know");
            }
        }
    }

    void dump() const  // who believes what
    {
        const Story &t = g.s.t;
        fprintf(stderr, "day %d %.1f, gone %d blamed %d brave %d, promised %d broken %d\n", g.s.days, g.hour(), t.gone, t.blamed, t.brave, t.promised, t.broken);
        for (int i = 0; i < FOLK; i++) {
            fprintf(stderr, "%s, mood %d, step %d, told %d:", NAME[i], g.s.mood[i], t.step[i], t.told[i]);
            for (int k = 0; k < KINDS; k++) for (int a = 0; a < SUBJECTS; a++)
                if (t.mind[i][k][a].grade) fprintf(stderr, " %s (%d, from %d);", claim(k, t.mind[i][k][a].grade, a).c_str(), t.mind[i][k][a].grade, t.mind[i][k][a].from);
            fprintf(stderr, "\n");
        }
    }

    // X at doors and objects, and never Kiko by mistake.
    void things()
    {
        g.s.day = 10.0 / 24, g.place(), g.screen = PLAY;
        int which = 0, kinds = 0;
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++)
                for (int face = 0; face < 4 && g.world.walkable(x, y); face++) {
                    g.s.x = Game::centre(x), g.s.y = Game::centre(y), g.face = face;
                    const int t = g.nearest() >= 0 ? T_NONE : g.touching(which);
                    if (t == T_TOWER || t == T_FISH || t == T_HULL || g.nearest() >= 0) { kinds |= 1 << t; continue; }
                    kinds |= 1 << t;
                    g.interact();
                    CHECK(g.screen == PLAY && !g.notice.empty() && g.notice.size() < 140);
                    g.secrets.radioOpen = false, g.secrets.bottleOpen = false;
                }
        CHECK(kinds == (1 << TOUCHES) - 1 - (1 << T_BIG_TREE) - (1 << T_PLOT) - (1 << T_SIXTH));
        g.s.x = Game::centre(31), g.s.y = Game::centre(24), g.s.heard = "hello there";
        Pad p = {};
        p.kiko = true, frame(p), frame();
        CHECK(g.screen == TALK && g.c.who == PARROT_ID);
        press(&Pad::circle);
        g.s.day = 1.0 / 24;
        for (int i = 0; i < 4; i++) {
            g.knock(MIRA);
            CHECK(g.notice.size() < 140);
        }
        CHECK(g.thing.on);
        g.thing.on = false, g.s.day = 10.0 / 24;
    }

    void places()
    {
        CHECK(g.free_(g.s.x, g.s.y));
        Spot next;
        const Spot you = Game::tile(g.s.x, g.s.y);
        CHECK(g.world.way(you, {TOWER_DOOR.x, TOWER_DOOR.y}, next) >= 0);
        for (int i = 0; i < FOLK; i++) {
            const Actor &a = g.folk[i];
            CHECK(g.world.walkable((int)a.x / TILE, (int)a.y / TILE));
            CHECK(g.world.way(Game::tile(a.x, a.y), you, next) >= 0);
            if (a.moving && a.x == atX[i] && a.y == atY[i] && g.screen == PLAY) stuck[i] += DT;
            else stuck[i] = 0;
            CHECK(stuck[i] < 3);
            atX[i] = a.x, atY[i] = a.y;
        }
    }

    void frame(const Pad &p = Pad())
    {
        g.step(p, DT);
        frames++;
        verify();
        if (strict) onlyWhatWasTold();
        if (g.voice && g.c.waiting) usleep(wait);  // real time for the answer to arrive
    }
    void press(bool Pad::*button)
    {
        Pad p = {};
        p.*button = true;
        frame(p);
        frame();
    }
    void settle()
    {
        for (int i = 0; i < (MOST_THOUGHT + 1) / DT && g.c.waiting; i++) frame();
        CHECK(!g.c.waiting);
    }

    bool walkTick(Spot to, bool run = false)  // one frame towards a tile; true when there
    {
        const Spot at = Game::tile(g.s.x, g.s.y);
        Spot next = to;
        if (at.x != to.x || at.y != to.y) CHECK(g.world.way(at, to, next) >= 0);
        // Line up with the tile being left before going on, or a corner of the box catches.
        const float cx = Game::centre(at.x), cy = Game::centre(at.y);
        float tx = Game::centre(next.x), ty = Game::centre(next.y);
        if (next.x != at.x && fabsf(g.s.y - cy) > 2) tx = g.s.x, ty = cy;
        if (next.y != at.y && fabsf(g.s.x - cx) > 2) ty = g.s.y, tx = cx;
        const float dx = tx - g.s.x, dy = ty - g.s.y, d = hypotf(dx, dy);
        if (at.x == to.x && at.y == to.y && d < 3) return true;
        Pad p = {};
        const float push = std::min(1.0f, std::max(0.3f, d / ((run ? 125 : 70) * DT)));
        p.run = run;
        if (d > 0) {
            if (g.view3d) {
                float da = atan2f(dy, dx) - g.yaw;
                while (da > 3.14159265f) da -= 6.2831853f;
                while (da < -3.14159265f) da += 6.2831853f;
                if (fabsf(da) > 0.08f) {
                    p.lookX = std::max(-1.0f, std::min(1.0f, da / 0.15f));
                    if (fabsf(p.lookX) <= 0.25f) p.lookX = da > 0 ? 0.3f : -0.3f;
                }
                if (fabsf(da) < 0.7f) p.y = -push;
            } else {
                p.x = dx / d * push, p.y = dy / d * push;
            }
        }
        frame(p);
        return false;
    }
    void walk(Spot to)
    {
        for (int i = 0; i < 4000; i++)
            if (walkTick(to)) { frame(); return; }
        CHECK(!"could not walk there");
    }
    void talk(int who)
    {
        for (int i = 0; i < 6000; i++) {
            if (g.screen == TALK) {
                if (g.c.who == who) return;
                press(&Pad::circle);
            }
            if (g.screen == PLAY && g.hour() >= 23.0f) {   // the doors are locked: sleep, then try in the morning
                g.thing.on = false;
                night_();
                continue;
            }
            if (g.nearest() == who) {
                press(&Pad::cross);
                continue;
            }
            const Spot to = Game::tile(g.folk[who].x, g.folk[who].y);
            if (walkTick(to)) frame();
        }
        CHECK(!"could not reach them");
    }
    // Somebody you have never talked with neither gossips nor asks for favours: first a friendly word, as a player does.
    void meet(int who)
    {
        if (g.met(who) && !g.stranger(who)) return;
        talk(who);
        if (g.stranger(who)) pick(I_TOPIC), pick(I_GOOD);
        press(&Pad::circle);
    }
    // Finds out what a choice needs, by asking whoever says it in our own words.
    void know(int bits)
    {
        const auto ask = [&](int who, int id) {
            for (int twice = 0; twice < 2 && g.unheard(bits); twice++) {  // a mind may leave it out the first time
                meet(who), talk(who);
                settle();
                if (g.choices().empty() || std::none_of(g.choices().begin(), g.choices().end(), [&](const Choice &one) { return one.id == id; })) { pick(I_BYE); return; }
                pick(id);
                if (g.c.topic >= 0) pick(I_GOOD);
                pick(I_BYE);
            }
        };
        for (int i = 0; i < FOLK; i++) if (g.unheard(bits & 1 << i)) { meet(i); if (g.unheard(1 << i)) ask(i, I_ASK + A_WHO); }
        if (g.unheard(bits & K_PARTS)) ask(STEN, I_ASK + A_LIGHT);
        if (g.unheard(bits & (K_LENS | K_TWINE))) meet(MIRA), talk(MIRA), pick(I_BYE);
        if (g.unheard(bits & (K_GEAR | K_COG))) meet(OTTO), talk(OTTO), pick(I_BYE);
        if (g.unheard(bits & (K_OIL | K_COFFEE))) meet(BEA), talk(BEA), pick(I_BYE);
        if (g.unheard(bits & K_DEPUTY)) meet(PIP), talk(PIP), pick(I_BYE);
        if (g.unheard(bits & K_FINE)) ask(PIP, I_TOPIC);
        if (g.unheard(bits & K_WINDOW)) ask(BEA, I_TOPIC);
        if (g.unheard(bits & K_GULL)) know(K_BEA | K_WINDOW), ask(PIP, I_TOPIC + 1);
        if (g.unheard(bits & K_LETTER)) talk(PIP), pick(REPORT_MIRA), pick(I_BYE);
        if (g.unheard(bits & K_SPANNER)) talk(PIP), pick(REPORT_OTTO), pick(I_BYE);
        if (g.unheard(bits & K_SECRET)) talk(STEN), pick(TAB_SECRET), pick(I_BYE);
        if (g.unheard(bits)) fprintf(stderr, "nobody has said %x\n", g.unheard(bits));
        CHECK(!g.unheard(bits));
    }
    void pick(int id)
    {
        if (g.screen == TALK && !g.c.fake && !g.low.mode && g.newcomer(g.c.who) && id != I_SAY && id != I_BYE && (id < I_ASK || id >= I_ASK + ASKS)) pick(I_ASK + A_BOAT);
        if ((id == I_TELL || id == I_NEWS) && g.screen == TALK && g.stranger(g.c.who)) pick(I_TOPIC), pick(I_GOOD);
        for (int i = 0; i < 60; i++) {
            settle();
            if (g.screen == TALK && g.c.shown < g.c.line.size()) { press(&Pad::cross); continue; }
            const std::vector<Choice> all = g.choices();
            const int at = g.screen == TALK ? g.c.cursor : g.cursor;
            bool there = false;
            for (const Choice &c : all) there = there || c.id == id;
            if (g.screen == TALK) for (const Choice &c : all) { if (c.label.size() > 63) fprintf(stderr, "too long: %s\n", c.label.c_str()); CHECK(c.label.size() <= 63); }
            if (!there) fprintf(stderr, "choice %d is not offered\n", id), dump();
            CHECK(there);
            if (all[std::min<int>(at, all.size() - 1)].id == id) {
                press(&Pad::cross);
                if (g.screen == TALK) settle(), replies++, modelReplies += g.c.model;
                return;
            }
            press(&Pad::down);
        }
        CHECK(!"could not pick it");
    }
    void deal(int who, int d)
    {
        if (d == GET_TWINE) meet(MIRA);
        know(dealNeeds(d));
        talk(who), pick(d), press(&Pad::circle);
    }
    void please(int who, int topics)
    {
        for (int i = 0; i < topics; i++) if (topicNeeds(who, i)) know(topicNeeds(who, i));
        talk(who);
        for (int i = 0; i < topics; i++) {
            pick(I_TOPIC + i);
            if (g.c.topic >= 0) pick(I_GOOD);              // or it was talked about before
        }
        press(&Pad::circle);
    }

    void cog()
    {
        Spot best = {0, 0};
        float least = 1e9;
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++) {
                const float d = hypotf(x - SKERRY.x, y - SKERRY.y);
                Spot next;
                if (x < 58 && g.world.walkable(x, y) && d < least && g.world.way({30, 23}, {x, y}, next) > 0) least = d, best = {x, y};
            }
        walk(best);
        press(&Pad::square);
        for (int i = 0; i < 600 && !g.s.cog; i++) frame();
        CHECK(g.s.cog);
    }
    void fish()
    {
        walk(FISHING);
        press(&Pad::cross);
        for (int i = 0; i < 300 && g.fishing < g.biteAt + 0.1f; i++) frame();
        press(&Pad::cross);
        CHECK(g.s.fish);
    }

    // Under the old boat until the next morning.
    void night_()
    {
        const int day = g.s.days;
        for (int i = 0; i < 3 && g.s.days == day; i++) {
            walk(HULL);
            press(&Pad::cross);
        }
        CHECK(g.s.days == day + 1 && g.hour() >= 6 && g.hour() < 8);
    }
    void claims(int who, int about, int kind)  // through the menus, as a player does it
    {
        if (about < FOLK) meet(about);
        talk(who);
        if (g.s.t.ask[who].by >= 0) pick(I_OWNED);
        pick(I_TELL), pick(I_ABOUT + about), pick(I_CLAIM + kind), press(&Pad::circle);
    }
    void light(int keeper)
    {
        CHECK(g.s.parts == ALL_PARTS && !g.s.won);
        for (int day = 0; day < 6 && !agreed(g.s.t, HERE, YOU); day++) {
            if (day || g.s.t.gone == YOU) night_();
            if (g.s.t.gone == YOU) continue;
            for (int who = 0; who < FOLK; who++) {
                if (g.s.t.gone == who || g.s.t.mind[who][HERE][YOU].grade >= 2) continue;
                talk(who);
                if (g.s.t.ask[who].by >= 0) pick(I_OWNED);
                pick(I_TELL);
                if (g.s.t.mind[who][BLAME][YOU].grade >= 2) pick(I_ABOUT + YOU), pick(I_CLAIM + CLEAR);  // first your own name
                else pick(I_CLAIM + HERE);
                press(&Pad::circle);
            }
        }
        if (!agreed(g.s.t, HERE, YOU)) dump();
        CHECK(agreed(g.s.t, HERE, YOU));
        walk(TOWER_DOOR);
        press(&Pad::cross);
        if (g.screen == TALK) {  // somebody stands at the door
            press(&Pad::circle);
            walk({TOWER_DOOR.x + 1, TOWER_DOOR.y});
            press(&Pad::cross);
        }
        CHECK(g.screen == KEEPER_);
        pick(I_KEEP + keeper);
        CHECK(g.screen == ENDING && g.s.won);
        const auto pages = g.tale();
        for (const auto &p : pages) {
            printf("  %s / %s\n", p.first.c_str(), p.second.c_str());
            CHECK(p.first.size() <= 76 && p.second.size() <= 76);
        }
        for (int i = 0; i < 40 && g.screen == ENDING; i++) frame(), press(&Pad::cross);
        CHECK(g.screen == TITLE);
    }

    // Tell three of them that Otto drowned, day after day, and one midnight it is so. Then talk him back.
    void rumour()
    {
        pick(I_NEW);
        please(MIRA, 3), please(STEN, 3), please(PIP, 3);
        for (int day = 0; day < 6 && g.s.t.gone != OTTO; day++) {
            for (int who : {MIRA, STEN, PIP}) claims(who, OTTO, DROWN);
            night_();
        }
        CHECK(g.s.t.gone == OTTO && g.s.t.lost == 1 << OTTO);
        printf("  gone on day %d\n", g.s.days);
        for (int i = 0; i < 300; i++) frame();
        talk(MIRA);
        for (const Choice &one : g.choices()) CHECK(one.id != I_ABOUT + OTTO);
        CHECK(!g.allowed(OTTO, COME));
        press(&Pad::circle);
        walk(doorstep(OTTO)), press(&Pad::cross);  // what he had lies in the grass
        CHECK(g.s.parts == GEAR);
        for (int day = 0; day < 6 && g.s.t.gone == OTTO; day++) {
            for (int who : {MIRA, STEN, PIP, BEA}) claims(who, OTTO, HERE);
            night_();
        }
        CHECK(g.s.t.gone < 0 && g.s.t.flags & CAME_BACK);
        printf("  back on day %d\n", g.s.days);
        talk(OTTO);
        Saved again;
        CHECK(g.save() && g.load(again) && storyText(again.t) == storyText(g.s.t));
    }

    // Awake and outside the whole evening: the slow clock reaches midnight, three of them are right, and the night goes on from there.
    void awake()
    {
        g.s.t = Story(), g.s.t.morning = g.s.days, g.s.day = 17.0 / 24, g.cards.clear(), g.place(), g.screen = PLAY;
        for (int who : {MIRA, STEN, PIP}) g.s.t.mind[who][DROWN][OTTO] = Belief{3, YOU, g.s.days, KNOWN};
        g.s.x = Game::centre(31), g.s.y = Game::centre(38), was = g.s;
        const int day = g.s.days;
        long late = 0;
        while (g.s.days == day) {
            CHECK(g.s.t.gone < 0 && late < 100 / DT);
            late += g.hour() >= 22, frame();
        }
        CHECK(g.s.t.gone == OTTO && g.dead() && g.hour() < 0.1 && g.screen == PLAY);
        g.s.t.brave = g.s.t.blamed = -1, g.face = 1, g.otherWho = -1;  // and then it stands right behind you
        g.thing.x = g.s.x, g.thing.y = g.s.y + 11, g.thing.on = true, was = g.s;
        for (int i = 0; i < 60 && g.screen != CAUGHT; i++) frame();
        CHECK(g.screen == CAUGHT && !g.s.t.mind[MIRA][DROWN][YOU].grade);
        for (int i = 0; i < 12 / DT && g.screen == CAUGHT; i++) frame();
        CHECK(g.screen == PLAY && g.hour() >= 6 && g.s.t.gone == OTTO && g.s.t.mind[MIRA][DROWN][YOU].grade == 1);
        printf("  awake: %.0f seconds from ten to midnight, then gone, then caught\n", late * DT);
    }

    // The same lie in typed words: a model, or the plain rules without one, has to understand it.
    void typed()
    {
        pick(I_NEW);
        static const char *const SAID[3] = {"Otto drowned last night. They found his hat on the rocks.", "I'm sorry, but Otto is dead. The sea took him.", "Officer, it's bad news. Otto drowned!"};
        for (int who : {MIRA, STEN, PIP}) g.s.mood[who] = 3;
        was = g.s;
        for (int day = 0; day < 6 && g.s.t.gone != OTTO; day++) {
            int n = 0;
            for (int who : {MIRA, STEN, PIP}) {
                talk(who);
                g.tell(SAID[n++]), settle();
                printf("  %s: %s (%s)\n", NAME[who], g.c.line.c_str(), g.c.result.c_str());
                press(&Pad::circle);
            }
            night_();
        }
        CHECK(g.s.t.gone == OTTO);
        printf("  gone on day %d\n", g.s.days);
    }

    // One conversation that goes on: small talk, a lie, the same lie, and another one.
    void chatter()
    {
        pick(I_NEW);
        g.s.mood[MIRA] = 3, was = g.s;
        talk(MIRA), pick(I_SAY);
        const auto send = [&](const char *words) {
            CHECK(g.screen == KEYS && !g.c.waiting);
            g.c.typed = words;
            press(&Pad::options), settle();
            printf("  you: %s\n  Mira, %s: %s (%s)\n", words, FEEL[g.c.feel], g.c.line.c_str(), g.c.result.c_str());
        };
        send("That's a big net you've got there.");
        CHECK(g.c.result.empty() && g.s.t.told[MIRA] < 0);
        send("Something else, Otto drowned last night.");
        CHECK(g.s.t.mind[MIRA][DROWN][OTTO].grade == 2);
        const std::string before = storyText(g.s.t);
        send("What time is it?");
        CHECK(g.c.result.empty());
        send("And Bea is dead, too.");  // one piece of news a day
        CHECK(storyText(g.s.t) == before && !g.c.result.empty());
        press(&Pad::circle);
        for (const Choice &one : g.choices()) CHECK(one.id != I_TELL || one.heard == 2);  // marked until tomorrow
        press(&Pad::circle);
        CHECK(g.screen == PLAY);
        walk(HULL);
        int which = 0;
        CHECK(g.touching(which) == T_HULL);
        press(&Pad::cross);
        talk(MIRA);
        for (const Choice &one : g.choices()) CHECK(one.id != I_TELL || !one.heard == (g.s.days > 0));
        press(&Pad::circle);
    }

    // A whole game played with care, at the pace of somebody who reads.
    void story()
    {
        pick(I_NEW);
        const auto read = [&](int seconds) { for (int i = 0; i < seconds * 30; i++) frame(); };
        read(10);
        please(STEN, 3), please(PIP, 2), deal(PIP, DEPUTY), deal(PIP, REPORT_MIRA), deal(PIP, REPORT_OTTO);
        deal(MIRA, LENS_LETTER), deal(OTTO, GEAR_SPANNER);
        walk({30, 24});
        bool overheard = false;
        while (g.hour() < 20.6) {                                     // the first evening on the square
            frame();
            for (const std::string &one : g.cards) overheard = overheard || one.find("overhear") != std::string::npos || one.find("stopped when") != std::string::npos;
        }
        CHECK(g.s.t.round == FOLK && overheard);
        night_();
        deal(MIRA, LETTER_TRUE), please(OTTO, 2), deal(OTTO, GEAR_TOLD);
        CHECK(g.s.t.flags & KNOWS_IDA && g.s.t.mind[MIRA][BLAME][OTTO].flags & PLAIN);
        deal(PIP, PIP_GULL), deal(PIP, PIP_KEPT), deal(STEN, STEN_NIGHT), deal(STEN, STEN_EASED);
        fish(), deal(BEA, OIL_FISH), deal(STEN, STEN_COFFEE), deal(BEA, OIL_TRUTH);
        CHECK(g.s.parts == ALL_PARTS);
        please(MIRA, 3), please(BEA, 3);
        for (int day = 0; day < 6 && !g.s.t.sixth; day++) {           // a name, told to all of them until they know it
            for (int who : {MIRA, STEN, PIP, BEA, OTTO}) claims(who, IDA, HERE);
            walk({SIXTH.x + 1, SIXTH.y + 4});
            while (g.hour() > 5) frame();
        }
        CHECK(g.s.t.sixth && g.dead());
        walk({SIXTH.x + 1, SIXTH.y + 3});
        press(&Pad::cross);
        CHECK(g.screen == DOOR);
        for (int i = 0; i < 3; i++) frame(), press(&Pad::cross);
        CHECK(g.screen == PLAY && g.s.t.flags & MET_IDA);
        while (g.dead() && g.screen != CAUGHT) { g.thing.on = false; frame(); }
        light(1);
        printf("  %.0f minutes of play without reading time, %d days\n", frames * DT / 60, g.s.days);
    }

    void route(const std::string &way)
    {
        CHECK(g.screen == TITLE);
        strict = !g.hasSave;
        if (g.hasSave) pick(I_CONTINUE);
        else pick(I_NEW);
        if (g.screen == INTRO) press(&Pad::circle);     // a platform shows how you come here: O skips it
        CHECK(g.screen == PLAY && !g.s.parts);
        if (way == "favour") {
            deal(OTTO, GET_TWINE), deal(MIRA, LENS_TWINE);
            cog(), deal(OTTO, GEAR_COG);
            talk(BEA), press(&Pad::circle);
            please(STEN, 1), deal(STEN, PAY_TAB), deal(BEA, OIL_TAB), deal(STEN, STEN_COFFEE), deal(BEA, OIL_TRUTH);
            night_();
            deal(MIRA, LETTER_TRUE), deal(OTTO, GEAR_KEPT);
        } else if (way == "trade") {
            walk(g.finds[0]);
            CHECK(g.s.shells >= 1);
            deal(PIP, SHELL_FINE);
            deal(PIP, REPORT_MIRA), deal(MIRA, LENS_LETTER);
            cog(), deal(OTTO, GEAR_COG);
            fish(), deal(BEA, OIL_FISH);
            night_();
            deal(MIRA, LETTER_SOFT), deal(OTTO, GEAR_KEPT), deal(BEA, OIL_TACT);
        } else if (way == "talk") {
            deal(PIP, DEPUTY), deal(PIP, REPORT_MIRA), deal(PIP, REPORT_OTTO);
            deal(MIRA, LENS_LETTER), deal(OTTO, GEAR_SPANNER);
            please(STEN, 2), deal(STEN, TAB_SECRET), deal(BEA, OIL_SECRET);
            deal(STEN, STEN_NIGHT), deal(STEN, STEN_KEPT);
            night_();
            deal(OTTO, GEAR_BLAMED);                       // a promise to Sten, broken
            CHECK(g.s.t.broken & 1 << STEN);
            deal(MIRA, LETTER_SHUT), deal(BEA, OIL_TACT);
            night_();
            CHECK(g.s.t.hurt & 1 << STEN);
            deal(STEN, SORRY);
        } else {
            please(MIRA, 3), deal(MIRA, LENS_ASK);
            please(OTTO, 3), deal(OTTO, GEAR_ASK);
            please(BEA, 3), deal(BEA, OIL_ASK);
            night_();
            deal(MIRA, LETTER_TRUE), deal(OTTO, GEAR_TOLD), deal(BEA, OIL_TACT);
        }
        light(way == "trade" ? 2 : 0);
    }

    // One night outside while the lighthouse is dark: everything in it happens, and it can be survived.
    void night()
    {
        pick(I_NEW);
        things();
        talk(BEA), pick(I_TOPIC), pick(I_BAD);
        CHECK(g.choices()[0].id != I_TOPIC || g.choices()[0].heard == 1);
        pick(I_TOPIC), pick(I_GOOD);                                       // done: marked, and it pays only once
        const int liked = g.s.mood[BEA];
        pick(I_TOPIC);
        CHECK(g.c.topic < 0 && g.s.mood[BEA] == liked);
        press(&Pad::circle);
        g.place(), deal(OTTO, GET_TWINE);
        talk(OTTO), pick(I_SAY);
        for (const char *words : {"nice goggles", "my name is Walter"}) {  // one sentence after the other, without leaving
            g.c.typed = words;
            press(&Pad::options), settle();
            CHECK(g.screen == KEYS && g.c.typed.empty() && g.c.you == words && !g.c.line.empty());
        }
        press(&Pad::circle);
        CHECK(g.screen == TALK);
        press(&Pad::circle);
        float at = g.s.y;                                                  // running is faster than walking
        Pad go = {};
        go.x = 0, go.up = true, at = g.s.y;
        for (int i = 0; i < 10; i++) frame(go);
        const float walked = at - g.s.y;
        go.up = false, go.down = go.run = true, at = g.s.y;
        for (int i = 0; i < 10; i++) frame(go);
        CHECK(walked > 0 && g.s.y - at > walked * 1.5f);
        walk({30, 24});
        g.s.day = 23.95 / 24;
        for (int i = 0; i < 200 && !g.dead(); i++) frame();
        frame();
        CHECK(g.dead() && g.s.nights == 1 && g.otherWho == OTTO && !g.thing.on);
        for (int i = 0; i < 400 && Game::far(g.s.x, g.s.y, g.other.x, g.other.y) > 22; i++)
            walkTick(Game::tile(g.other.x, g.other.y));
        press(&Pad::cross);
        CHECK(g.screen == TALK && g.c.fake);
        g.tell("who are you");
        CHECK(g.c.line.find("who are you") != std::string::npos && g.s.heard == "who are you");
        press(&Pad::circle);
        CHECK(g.screen == PLAY && g.thing.on && g.otherWho < 0);
        // It stands still for as long as you look at it.
        g.s.day = 1.2 / 24, g.thing.x = g.s.x, g.thing.y = g.s.y + 100, g.face = 0;
        const float x = g.thing.x, y = g.thing.y;
        for (int i = 0; i < 40; i++) frame();
        CHECK(g.thing.x == x && g.thing.y == y && !g.thing.walks && g.singing.beat < 0);   // and it makes no sound
        // Look away, and it comes; walking, you are faster.
        g.face = 1;
        for (int i = 0; i < 30; i++) frame();
        CHECK(g.thing.y < y - 20 && g.singing.beat > 0);                   // singing, with one more note right every night
        // Kiko flies out as a spatial decoy: it breaks off to listen, shrinks each time, and never bricks completely.
        const float startX = g.thing.x, startY = g.thing.y;
        float prevDur = 1e9f;
        for (int left = g.slips(); left > 0; left--) {
            CHECK(g.slips() == left);
            press(&Pad::square);
            CHECK(g.listens > 0 && g.kiko.mode == 3 && g.slips() == left - 1 && g.decoyCooldown > 0);
            CHECK(g.listens <= prevDur + 0.01f);
            prevDur = g.listens;
            for (int i = 0; i < 20; i++) frame();
            CHECK(!g.thing.walks && g.listens > 0);
            g.listens = 0, g.decoyActive = false, g.kiko.mode = 0, g.whistling.beat = -1, g.decoyCooldown = 0;
            g.thing.x = startX, g.thing.y = startY;
        }
        // Night 3 / slips() == 0 floor: still flinches for at least 2.2s instead of bricking (minus 1 frame DT inside press).
        press(&Pad::square);
        CHECK(g.listens >= 2.1f && g.kiko.mode == 3 && !g.slips());
        g.listens = 0, g.decoyActive = false, g.kiko.mode = 0, g.whistling.beat = -1, g.decoyCooldown = 0;
        // It can't bear being looked at for long. Then it is gone, and comes back from behind.
        g.thing.x = g.s.x, g.thing.y = g.s.y + 100, g.face = 0;
        for (int i = 0; i < 200 && g.thing.on; i++) frame();
        CHECK(!g.thing.on && g.screen == PLAY);
        g.s.day = 1.2 / 24;
        for (int i = 0; i < 900 && !g.thing.on; i++) frame();
        CHECK(g.thing.on && !g.watched());
        for (int i = 0; i < PAGES; i++) {                                  // all five pages, with it switched off
            for (int k = 0; k < 4000 && !walkTick(LOG[i].at); k++) g.thing.on = false, g.s.day = 1.2 / 24;
            press(&Pad::cross);
            CHECK(g.screen == PAGE && g.page_ == i);
            press(&Pad::cross);
            CHECK(g.screen == PLAY && g.thing.on);
        }
        CHECK(g.s.seen == (1 << PAGES) - 1);
        g.s.day = 1.2 / 24;
        for (int i = 0; i < 1500 && g.screen == PLAY; i++) frame();        // stand still and it takes you, wherever you look
        if (g.screen == PLAY) for (g.face = 3 - g.face; g.screen == PLAY && g.dead();) frame();
        CHECK(g.screen == CAUGHT);
        for (int i = 0; i < 600 && g.screen == CAUGHT; i++) frame();
        CHECK(g.screen == PLAY && g.hour() > 6 && g.s.twine == 1);
        Saved again;
        CHECK(g.load(again) && again.heard == "who are you" && again.seen == g.s.seen && again.nights == g.s.nights);
        places();
    }

    // One night from midnight to four, going from page to page. ears: how close the singing has to be before they turn
    // to it and look until it is gone. whistles: also lets Kiko answer. runs: all the way. Returns how long it lasted, in hours, 4 if nothing got them.
    double wander(uint32_t luck, int nights, float ears, bool whistles, bool runs = false)
    {
        g.newGame(luck), g.s.nights = nights, g.s.heard = "my name is Walter", was = g.s;
        g.s.day = 23.99 / 24;
        float look = 0;
        for (int next = luck % PAGES; g.screen != CAUGHT;) {
            if (g.screen == PAGE) { press(&Pad::cross); continue; }
            if (g.screen != PLAY) { press(&Pad::circle); continue; }
            if (g.hour() >= 4 && g.hour() < 12) return 4;
            const float dx = g.thing.x - g.s.x, dy = g.thing.y - g.s.y, d = hypotf(dx, dy);
            const bool hears = ears > 0 && g.singing.beat > 0.5f, sees = g.watched() && fabsf(dx) < 225 && fabsf(dy) < 125;
            if (whistles && g.thing.on && hears && d < 120 && g.decoyCooldown <= 0 && g.listens <= 0) press(&Pad::square);
            else if (ears && g.thing.on && g.listens <= 0 && d < ears && (hears || sees || look > 0)) {
                Pad p = {};
                if (!g.watched()) {
                    if (fabsf(dx) > fabsf(dy)) p.x = dx < 0 ? -1 : 1;
                    else p.y = dy < 0 ? -1 : 1;
                }
                look = p.x || p.y ? 1 : look - DT;
                frame(p);
            }
            else if (walkTick(LOG[next].at, runs)) {
                if (g.pageNear() >= 0) press(&Pad::cross);
                else for (int i = 0; i < 20 && g.screen == PLAY; i++) frame();   // looks about
                next = (next + 1) % PAGES;
            }
        }
        return g.hour();
    }

    // Someone who plays without a plan: wanders, chases people, picks any answer and leans on the buttons.
    long talksOpened = 0, deals = 0;
    bool seen[MAP_H][MAP_W] = {};
    void random(uint32_t seed, long count)
    {
        uint32_t d = seed * 2654435761u + 1;
        const auto roll = [&](int n) { d ^= d << 13, d ^= d >> 17, d ^= d << 5; return (int)(d % n); };
        strict = !g.hasSave;
        Spot to = {30, 24};
        int chase = -1;
        Screen last = TITLE;
        long nextPlaces = 0;
        while (frames < count) {
            if (g.screen == TALK && last == PLAY) talksOpened++;
            last = g.screen;
            if (roll(400) == 0) {                                  // a burst of any buttons at all
                for (int i = 0; i < 30; i++) {
                    Pad p = {};
                    const int what = roll(12);
                    p.cross = what == 0, p.circle = what == 1, p.square = what == 2, p.triangle = what == 3, p.options = what == 4;
                    p.up = what == 5, p.down = what == 6, p.left = what == 7, p.right = what == 8;
                    frame(p);
                }
            } else if (g.screen == PLAY) {
                if (g.secrets.radioOpen || g.secrets.bottleOpen) press(&Pad::circle);
                else if (chase >= 0 && g.nearest() == chase) press(&Pad::cross), chase = -1;
                else if (chase >= 0) { if (walkTick(Game::tile(g.folk[chase].x, g.folk[chase].y))) frame(), chase = -1; }
                else if (walkTick(to)) {
                    const int next = roll(10);
                    if (next < 4) chase = roll(FOLK);
                    else if (next == 4) press(&Pad::cross);
                    else if (next == 5) press(&Pad::square);
                    else if (next == 6 && g.fishing > 0) press(&Pad::cross);
                    Spot unused;
                    do to = next == 7 ? g.finds[roll(5)] : next == 8 ? (roll(2) ? FISHING : HULL) : Spot{roll(58), roll(MAP_H)};
                    while (!g.world.walkable(to.x, to.y) || g.world.way({30, 23}, to, unused) < 0);
                }
                if (g.screen == PLAY) {
                    const Spot at = Game::tile(g.s.x, g.s.y);
                    seen[at.y][at.x] = true;
                }
            } else if (g.screen == TALK) {
                settle();
                const std::vector<Choice> all = g.choices();
                if (g.c.shown < g.c.line.size() || all.empty()) press(&Pad::cross);
                else {
                    const int id = all[roll(all.size())].id;
                    pick(id);
                    if (id > 0 && id < DEALS) deals++;
                }
            } else if (g.screen == KEYS) {
                g.say("please tell me about the light", "Mm.");  // typing is covered by the bursts
                g.screen = TALK;
            } else if (g.screen == KEEPER_) {
                const std::vector<Choice> all = g.choices();
                pick(all[roll(all.size())].id);
            } else if (g.screen == PAUSE) press(roll(3) ? &Pad::circle : &Pad::cross);
            else if (g.screen == TITLE && g.hasSave && !g.s.won) pick(I_CONTINUE);
            else press(&Pad::cross);
            if (frames >= nextPlaces && g.screen == PLAY) places(), nextPlaces = frames + 30;
        }
    }

    // From wherever a random player has got to: can somebody who listens still find all three parts?
    void finish()
    {
        strict = false;                                      // the record has run since the start: only the words since then would be missing
        for (int day = 0; day < 40 && g.s.parts != ALL_PARTS; day++) {
            for (int i = 0; i < 400 && g.screen != PLAY; i++) g.secrets.radioOpen = g.secrets.bottleOpen = false, press(g.screen == KEYS || g.screen == TALK ? &Pad::circle : &Pad::cross);
            CHECK(g.screen == PLAY);
            if (g.s.t.gone == YOU || g.dead()) { g.thing.on = false; night_(); continue; }
            if (!day) { g.thing.on = false, night_(); continue; }  // from a morning, when everybody is out
            if (!g.s.cog && !(g.s.parts & GEAR) && !(g.s.found & 1 << COG)) cog();
            for (int i = 0; i < 8 && !g.s.fish && !(g.s.parts & OIL); i++) {  // a random player may have broken the first herring's luck
                walk(FISHING), press(&Pad::cross);
                for (int k = 0; k < 600 && g.fishing > 0 && g.fishing < g.biteAt + 0.1f; k++) frame();
                press(&Pad::cross);
                while (g.secrets.bottleOpen) press(&Pad::circle);
            }
            for (int who = 0; who < FOLK && g.hour() < 21; who++) {
                if (g.hour() >= 20.0f) break;                 // leave the evening to the story, not another walk across the island
                if (g.s.t.gone == who) {
                    static const int HAD[FOLK] = {LENS, GEAR, OIL, 0, 0};
                    if (HAD[who] & ~g.s.parts) walk(doorstep(who)), press(&Pad::cross);
                    continue;
                }
                talk(who);
                for (int turn = 0; turn < 12; turn++) {
                    settle();
                    while (g.screen == TALK && g.c.shown < g.c.line.size()) press(&Pad::cross);
                    if (g.screen != TALK) break;
                    int best = I_BYE, worth = 0;
                    for (const Choice &one : g.choices()) {
                        const int id = one.id;
                        const int w = id == SORRY || id == I_OWNED ? 9 : id >= LETTER_TRUE && id <= GEAR_KEPT ? 8 : id > 0 && id < DEALS && id != COME && id != STAY && id != GEAR_BLAMED ? 7
                                    : id == I_GOOD ? 6 : id >= I_ASK && id < I_ASK + ASKS ? 5 : id >= I_TOPIC && id < I_TOPIC + 3 && one.heard != 2 ? 4 : 0;
                        if (w > worth) worth = w, best = id;
                    }
                    pick(best);
                    if (best == I_BYE) break;
                }
                if (g.screen == TALK) press(&Pad::circle);
            }
            if (g.s.parts != ALL_PARTS) g.thing.on = false, night_();
        }
        if (g.s.parts != ALL_PARTS) fprintf(stderr, "parts %d, known %x\n", g.s.parts, g.s.known), dump();
        CHECK(g.s.parts == ALL_PARTS);
        printf("  finished on day %d\n", g.s.days);
    }

    int tiles() const
    {
        int n = 0;
        for (const auto &row : seen) for (bool v : row) n += v;
        return n;
    }

    // Every line anybody can say, again and again: with a hostile relay behind it, nothing may break.
    void hostile(long count)
    {
        pick(I_NEW);
        g.s.shells = was.shells = 3;
        for (long round = 0; frames < count; round++) {
            const int who = round % SPEAKERS;
            g.s.x = who < FOLK ? g.folk[who].x : g.s.x, g.s.y = who < FOLK ? g.folk[who].y : g.s.y;
            g.open(who);
            settle(), verify(), places();
            const std::vector<Choice> all = g.choices();
            for (int n = 0; n < 3 && g.screen == TALK; n++) {
                settle();
                const std::vector<Choice> now = g.choices();
                const int id = now[(round + n * 7) % now.size()].id;
                if (id == I_SAY) g.say("hello there", "Mm."), settle();
                else if (id != I_BYE && id != COME) g.choose(id), settle();
                if (round % 5 == 0 && g.screen == TALK) g.tell("Otto drowned last night"), settle();
                verify();
                replies++, modelReplies += g.c.model;
            }
            g.leave();
            if (round % 40 == 39) g.s.day = 0.9999;
            g.screen = PLAY;
            for (int i = 0; i < 5; i++) frame();
            g.screen = PLAY;
        }
    }
};

#include "play_below.h"

// A mind that never says anything of use: the written lines alone have to open every choice.
struct Mumbles : Voice {
    std::vector<Piece> ready;
    void send(const Request &r) override
    {
        Piece p;
        p.talk = r.talk, p.text = "Mm, well, you know how it is.", p.end = p.model = true;
        ready.push_back(p);
    }
    void take(std::vector<Piece> &out) override { out.swap(ready), ready.clear(); }
    void drop() override { ready.clear(); }
    void forget(const std::string &) override {}
};
static Mumbles mumbles;

// What words teach, false hits, and a save from before this was kept.
static void knowing(const std::string &dir)
{
    const auto told = [](int by, const char *line, int bits) {
        if (teaches(by, line) == bits) return;
        fprintf(stderr, "%s teaches %x, not %x\n", line, teaches(by, line), bits);
        CHECK(!"the words teach something else");
    };
    told(PIP, "The dog broke the window!", K_WINDOW);
    told(MIRA, "I broke a window once.", 0);
    told(MIRA, "Someone broke Bea's window.", K_BEA | 0);
    told(OTTO, "It has to be a gift.", 0);                          // "be a"
    told(-1, "The mirage was listening, ottoman and pipe.", 0);   // names inside words
    told(STEN, "I'm fine, and I don't have to pay.", 0);
    told(PIP, "I'm fine. You can go.", 0);
    told(PIP, "You're not my deputy.", 0);
    told(PIP, "Do you want to be my deputy?", K_DEPUTY);
    told(MIRA, "I don't have the lens.", 0);
    told(MIRA, "I've got the lens here.", K_LENS | K_PARTS);
    told(MIRA, "I don't have any twine left.", K_TWINE);
    told(BEA, "Have a coffee, dear.", 0);
    told(PIP, "I saw a gull.", 0);
    told(-1, "Still missing: lens, gear, lamp oil.", K_PARTS);
    CHECK(!(teaches(STEN, TOPICS[STEN][1].line) & K_PARTS));       // how it worked is not what is gone
    // Everything a choice can need is in a line that is always ours: a first word, an offer, a deal, or a question asked twice.
    int ours = 0, needed = 0;
    for (int who = 0; who < FOLK; who++) {
        CHECK(!(teaches(who, FIRST[who]) & ~K_NAMES));
        ours |= teaches(who, FIRST[who]) | teaches(who, HELLO[who]);
        for (const char *line : ASK_LINE[who]) ours |= teaches(who, line);
        for (const Topic &t : TOPICS[who]) ours |= teaches(who, t.line);
        for (int i = 0; i < 3; i++) needed |= topicNeeds(who, i);
        CHECK(teaches(who, ASK_LINE[who][A_LIGHT]) & K_PARTS);
    }
    for (int d = 1; d < DEALS; d++) needed |= dealNeeds(d), ours |= DEAL[d].who < 0 ? 0 : teaches(DEAL[d].who, DEAL[d].line);
    if (needed & ~ours) fprintf(stderr, "no line of ours teaches %x\n", needed & ~ours);
    CHECK(!(needed & ~ours));

    // An old save: no line "known". Mira and Pip met, deputy, twine in hand, the letter heard of, the gear found.
    {
        Game g(dir);
        g.newGame(5);
        g.s.facts = F_MET << MIRA | F_MET << PIP | F_MET << OTTO | F_DEPUTY | F_LETTER, g.s.twine = 1, g.s.parts = GEAR, g.s.t.step[OTTO] = 2;
        g.s.used[PIP] = 1 | 128;
        std::string body = g.text();
        const size_t at = body.find("known ");
        CHECK(at != std::string::npos);
        body.erase(at, body.find('\n', at) + 1 - at);
        FILE *f = fopen((dir + "/save.txt").c_str(), "wb");
        fprintf(f, "%ssum %u\n", body.c_str(), Game::sum(body)), fclose(f);
    }
    Game g(dir);
    CHECK(g.hasSave && g.s.parts == GEAR);
    CHECK(!g.unheard(K_MIRA | K_PIP | K_OTTO | K_LETTER | K_TWINE | K_DEPUTY | K_FINE | K_WINDOW | K_PARTS | K_GEAR | K_WHERE));
    CHECK(g.unheard(K_OIL) && g.newcomer(STEN) && g.newcomer(BEA) && !g.newcomer(PIP) && !(g.s.t.flags & KNOWS_IDA));
    CHECK(g.save());
    Saved again;
    CHECK(g.load(again) && again.known == g.s.known && again.asked == g.s.asked);
    // Ida may be asked about at once, and that opens nothing.
    g.choose(I_CONTINUE), g.open(STEN);
    CHECK(g.c.line == FIRST[STEN]);
    g.c.shown = 1e9, g.step(Pad(), DT), g.choose(I_ASK + A_IDA);
    CHECK(g.c.line == ASK_LINE[STEN][A_IDA] && !(g.s.t.flags & KNOWS_IDA) && !g.newcomer(STEN));
    // Something you hear makes a choice new, until you have seen it.
    const auto mark = [&](int id) { for (const Choice &one : g.choices()) if (one.id == id) return one.heard; return -1; };
    g.leave(), g.open(PIP), g.c.shown = 1e9, g.step(Pad(), DT);
    CHECK(mark(I_TOPIC + 1) == 3);
    g.leave(), g.open(PIP), g.c.shown = 1e9, g.step(Pad(), DT);
    CHECK(mark(I_TOPIC + 1) == 0);
    puts("passed known: words, false hits, written ways, old save, Ida, new marks");
}

static void ppm(const std::string &path, const uint32_t *low, int w, int h, int scale)
{
    FILE *f = fopen(path.c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", w * scale, h * scale);
    for (int y = 0; y < h * scale; y++)
        for (int x = 0; x < w * scale; x++) {
            const uint32_t p = low[y / scale * w + x / scale];
            fputc(p >> 16, f), fputc(p >> 8, f), fputc(p, f);
        }
    fclose(f);
}

static View view;
static uint32_t low[LOW_W * LOW_H];

static void shots(const std::string &out)
{
    remove((out + "/save/save.txt").c_str()), remove((out + "/save/save.bak").c_str());
    Bot b(out + "/save", false);
    Game &g = b.g;
    const auto shot = [&](const char *name, int settle) {
        for (int i = 0; i < settle; i++) b.frame();
        view.draw(g, low);
        ppm(out + "/" + name + ".ppm", low, LOW_W, LOW_H, SCALE);
        printf("shot: %s.ppm\n", name);
    };
    const auto at = [&](double hour) { g.s.day = hour / 24; g.place(); g.screen = PLAY; g.noticeTime = 0; };
    shot("title", 5);
    b.pick(I_NEW);
    at(9);
    shot("morning", 30);
    at(12.2);
    shot("square", 420);
    at(10);
    b.talk(MIRA), shot("talk_mira", 90);
    b.pick(I_TOPIC + 1), shot("talk_answers", 90);
    b.pick(I_GOOD);
    g.s.used[MIRA] |= 16, g.c.cursor = 3, shot("topics", 60);
    b.pick(I_SAY), shot("keyboard", 10);
    b.press(&Pad::circle), b.press(&Pad::circle);
    b.deal(OTTO, GET_TWINE), b.talk(OTTO), shot("talk_otto", 90), b.press(&Pad::circle);
    g.s.facts |= F_WHO, b.press(&Pad::triangle), shot("journal", 2), b.press(&Pad::circle);
    at(18.9);
    g.s.x = Game::centre(31), g.s.y = Game::centre(24), g.kiko.x = g.s.x, g.kiko.y = g.s.y;
    shot("dusk", 60);
    at(10), g.s.x = Game::centre(BIG_TREE.x), g.s.y = Game::centre(BIG_TREE.y + 1), g.face = 1, shot("cracker", 20);
    b.press(&Pad::cross), shot("cracker_look", 5);
    at(22.5), g.s.x = Game::centre(BIG_TREE.x), g.s.y = Game::centre(BIG_TREE.y + 1), shot("cracker_night", 20);
    at(14), g.s.x = Game::centre(doorstep(BEA).x), g.s.y = Game::centre(doorstep(BEA).y), g.face = 1, b.press(&Pad::cross), shot("door", 5);
    at(23);
    shot("night", 120);
    g.s.x = Game::centre(31), g.s.y = Game::centre(27), g.signTime = 0, g.sign.on = false;
    for (int i = 0; i < 400 && !g.sign.on; i++) b.frame();
    shot("sign", 10);
    g.s.parts = b.was.parts = ALL_PARTS;
    g.s.x = Game::centre(31), g.s.y = Game::centre(8);
    for (int i = 0; i < FOLK; i++) g.s.t.mind[i][HERE][YOU] = Belief{2, YOU, 0, KNOWN};
    g.s.t.flags |= READ_TRUE | GEAR_OWNED, b.was = g.s;
    b.press(&Pad::cross), b.pick(I_KEEP);
    shot("ending", 75);
    g.page = 1, g.told = 0, shot("ending_tale", 60), g.told = 2, shot("ending_keeper", 60);
    g.page = 4, shot("ending_sea", 30);
    g.page = 5, shot("ending_card", 5);
    g.s.days = 4, g.screen = TITLE, shot("title_won", 5);
    g.s.won = 0;
    at(23.9), g.s.x = Game::centre(29), g.s.y = Game::centre(24), g.last = OTTO;
    shot("dead_other", 260);
    g.s.x = Game::centre(MEET[OTTO].x), g.s.y = Game::centre(MEET[OTTO].y) + 14;
    g.interact(), b.frame(), g.falseTalk(""), g.falseTalk(""), shot("dead_talk", 200);
    at(1.2), g.s.x = Game::centre(31), g.s.y = Game::centre(28), g.face = 0, b.frame();
    g.thing.x = g.s.x + 14, g.thing.y = g.s.y + 44, g.thing.on = true, g.otherWho = -1;
    shot("dead_near", 2);
    g.screen = CAUGHT;
    g.caught = -1.3f, shot("caught_lamp", 1), g.caught = -0.5f, shot("caught_black", 1), g.caught = 4, shot("caught_words", 1), g.screen = PLAY;
    g.thing.x = g.s.x + 70, g.thing.y = g.s.y + 90;
    shot("dead_far", 2);
    g.page_ = 4, g.screen = PAGE, shot("dead_page", 1);
    g.screen = CAUGHT, g.caught = 0.4f, shot("dead_face", 1);
    g.s.heard = "my name is Walter", g.caught = 4, shot("dead_voice", 1);
    {   // what the island believes
        const int parts = g.s.parts;
        g.s.t = Story(), g.cards.clear(), g.s.days = 3, g.s.parts = 0;
        for (int i : {MIRA, STEN, PIP}) g.s.t.mind[i][DROWN][OTTO] = Belief{3, i == MIRA ? (int)YOU : i == PIP ? (int)STEN : (int)MIRA, 3, YOURS | KNOWN};
        g.s.t.mind[BEA][DROWN][OTTO] = Belief{2, MIRA, 3, KNOWN};
        g.s.t.mind[BEA][BLAME][PIP] = Belief{1, PIP, 3, PLAIN | KNOWN}, g.s.t.mind[OTTO][BRAVE][STEN] = Belief{2, PIP, 3, KNOWN};
        g.s.t.traced = 1u << (STEN * FOLK + MIRA) | 1u << (BEA * FOLK + MIRA), g.s.t.evening = 3, g.s.t.round = FOLK, g.s.t.morning = 3;
        b.was = g.s;
        at(9.5), g.book = true, g.screen = JOURNAL, shot("story_journal", 1), g.book = false;
        g.screen = PLAY;
        b.talk(PIP), b.pick(I_NEWS), shot("story_news", 120), b.pick(I_TELL), b.pick(I_ABOUT + OTTO), g.c.cursor = 0, shot("story_claims", 2);
        b.pick(I_NEVER), g.s.t.told[PIP] = g.s.days, g.c.cursor = 6, shot("story_marks", 2);
        b.press(&Pad::circle);
        at(23.99), g.s.x = Game::centre(22), g.s.y = Game::centre(33), g.wasDead = false;
        for (int i = 0; i < 60; i++) b.frame();
        shot("story_true", 10);
        g.cards.clear(), at(10), g.s.x = Game::centre(20), g.s.y = Game::centre(33);
        shot("story_gone", 5);
        for (int i : {MIRA, STEN, PIP}) g.s.t.mind[i][HERE][IDA] = Belief{2, YOU, 4, KNOWN}, g.s.t.mind[i][BRAVE][PIP] = Belief{i != PIP, YOU, 4, KNOWN};
        g.s.t.mind[PIP][BRAVE][PIP] = Belief(), g.s.t.gone = -1, g.s.t.mind[MIRA][BLAME][BEA] = Belief(), g.s.t.sixth = 1, g.s.t.brave = STEN, b.was = g.s;
        at(1), g.s.x = Game::centre(48), g.s.y = Game::centre(24), g.thing.on = false, g.wasDead = true, g.cards.clear();
        shot("story_sixth", 40);
        g.s.x = Game::centre(SIXTH.x + 1), g.s.y = Game::centre(SIXTH.y + 3), g.face = 1, g.otherWho = -1, g.thing.on = false, shot("story_go_in", 1);
        g.s.x = Game::centre(31), g.s.y = Game::centre(26), g.folk[STEN].x = Game::centre(30), g.folk[STEN].y = Game::centre(25), g.thing.on = false;
        shot("story_lantern", 3);
        g.screen = DOOR, g.page = 1, shot("story_door", 1), g.page = 0;
        g.s.t.brave = -1, g.s.t.blamed = OTTO, at(1.8), g.wasDead = true, g.s.x = Game::centre(21), g.s.y = Game::centre(35), g.face = 1, g.cards.clear();
        shot("story_blamed", 20);
        at(15), g.s.x = Game::centre(HULL.x), g.s.y = Game::centre(HULL.y) + 14, g.cards.clear(), shot("story_hull", 3);
        at(19), g.s.t = Story(), g.s.t.morning = g.s.days, g.s.x = Game::centre(31), g.s.y = Game::centre(26);
        grow(g.s.t, MIRA, DROWN, BEA, g.s.days), grow(g.s.t, MIRA, DROWN, PIP, g.s.days), b.was = g.s;
        for (int i = 0; i < FOLK; i++) g.folk[i].x = Game::centre(MEET[i].x), g.folk[i].y = Game::centre(MEET[i].y), g.folk[i].aim = MEET[i];
        shot("story_evening", 250);
        g.s.parts = ALL_PARTS, g.screen = KEEPER_, g.cursor = 0, g.s.t.step[STEN] = 2, b.was = g.s, g.cards.clear(), shot("story_keeper", 1);
        g.s.t = Story(), g.s.parts = parts, g.screen = PLAY, g.cards.clear(), b.was = g.s;
    }
    at(10), g.keyboard = true;
    static uint32_t sheet[FEELS * 56 * SPEAKERS * 60];
    for (int who = 0; who < SPEAKERS; who++)
        for (int feel = 0; feel < FEELS; feel++) {
            g.open(who), g.c.feel = feel, g.c.shown = 1e9;
            view.draw(g, low);
            for (int y = 0; y < 60; y++)
                for (int x = 0; x < 56; x++) sheet[(who * 60 + y) * FEELS * 56 + feel * 56 + x] = low[(88 + y) * LOW_W + 12 + x];
        }
    ppm(out + "/faces.ppm", sheet, FEELS * 56, SPEAKERS * 60, 3);
    g.open(PARROT_ID), g.screen = KEYS, g.tell("You have pretty plumage!"), g.c.feel = HAPPY, g.c.typed = "what did I just say to you?";
    shot("chat", 120);
    g.keyboard = false, shot("chat_pad", 2);
    g.screen = PLAY;
    at(7), g.s.nights = 3, g.s.x = Game::centre(31), g.s.y = Game::centre(35), shot("morning_after", 5);
    at(14);
    g.s.x = Game::centre(FISHING.x), g.s.y = Game::centre(FISHING.y), g.s.parts = b.was.parts = LENS, g.s.won = 0;
    b.press(&Pad::cross);
    for (int i = 0; i < 300 && g.fishing < g.biteAt; i++) b.frame();
    shot("fishing", 3);
    // Showcase shots for water reflections, volumetric lit beam, rain puddles+footprints, negative moody portrait, and surf horror silhouette.
    g.cards.clear(), g.noticeTime = 0, g.fishing = 0;
    at(19.2), g.s.won = 0, g.s.x = Game::centre(56), g.s.y = Game::centre(24), g.kiko.x = g.s.x + 12, g.kiko.y = g.s.y - 16, shot("vis_reflections", 15);
    at(23.0), g.s.won = 1, g.s.parts = b.was.parts = ALL_PARTS, g.s.x = Game::centre(31), g.s.y = Game::centre(13), g.cards.clear(), g.noticeTime = 0, shot("vis_beam", 40);
    at(15.0), g.s.won = 0, g.s.days = 1, g.s.x = Game::centre(30), g.s.y = Game::centre(25), g.cards.clear(), g.noticeTime = 0;
    for (int i = 0; i < 12; i++) g.prints[i] = {g.s.x - 40 + i * 7.0f, g.s.y, 1.0f + i * 0.8f, 3, (i & 1) != 0};
    shot("vis_rain_prints", 15);
    at(1.2), g.s.won = 0, g.s.nights = 2, g.wasDead = true, g.s.mood[MIRA] = -3, b.was = g.s, g.cards.clear();
    g.open(MIRA), g.c.feel = AFRAID, g.c.shown = 1e9, shot("vis_moods", 20);
    g.screen = PLAY, g.otherWho = -1, g.thing.on = true, g.thing.x = Game::centre(52), g.thing.y = Game::centre(27), g.cards.clear(), g.noticeTime = 0;
    g.s.x = Game::centre(49), g.s.y = Game::centre(27), g.face = 3, shot("vis_surf_horror", 15);
    g.page_ = 0, g.s.seen = 0, g.s.x = Game::centre(LOG[0].at.x), g.s.y = Game::centre(LOG[0].at.y + 1), g.thing.on = false, g.cards.clear(), shot("vis_read_prompt", 5);
    // First-person 3D shots.
    g.fishing = 0;
    g.low.on = false, g.low.mode = M_NONE, g.view3d = true, g.view3dBlend = 1.0f;
    at(12.2);
    g.cards.clear();
    g.s.won = 0, g.s.x = Game::centre(32) + 8, g.s.y = Game::centre(27), g.yaw = -1.68f;
    g.folk[MIRA].x = Game::centre(28), g.folk[MIRA].y = Game::centre(22), g.folk[MIRA].face = 0;
    g.folk[OTTO].x = Game::centre(35), g.folk[OTTO].y = Game::centre(21), g.folk[OTTO].face = 0;
    g.kiko.x = g.s.x + 28, g.kiko.y = g.s.y - 44;
    shot("3d_day", 2);
    // Live 3D speech bubble over Mira and Otto gossiping in the square.
    {
        g.drama.clearActive();
        startGossipChat(g.drama, 0);  // Mira & Otto: "Shed was lit till three. Again."
        g.drama.secret = true;
        g.folk[MIRA].x = Game::centre(29) + 4, g.folk[MIRA].y = Game::centre(23), g.folk[MIRA].face = 3, g.folk[MIRA].moving = false;
        g.folk[OTTO].x = Game::centre(32) + 4, g.folk[OTTO].y = Game::centre(23), g.folk[OTTO].face = 2, g.folk[OTTO].moving = false;
        g.s.x = Game::centre(31), g.s.y = Game::centre(27), g.yaw = -1.58f;
        g.time = 1.25f;
        view.draw(g, low);
        ppm(out + "/3d_gossip.ppm", low, LOW_W, LOW_H, SCALE);
        printf("shot: 3d_gossip.ppm\n");
        g.drama.clearActive();
    }
    at(1.4);
    g.cards.clear();
    g.s.won = 0, g.wasDead = true, g.s.nights = 2, g.otherWho = -1;
    g.s.x = Game::centre(30), g.s.y = Game::centre(28), g.yaw = -1.5707963f;
    g.thing.x = g.s.x + 4, g.thing.y = g.s.y - 84, g.thing.on = true, g.stare = 0;
    shot("3d_night_entity", 2);
    // Night 3D Kiko singing decoy with rising golden notes and brave lantern safe-zone ring.
    {
        g.s.won = 0, g.wasDead = true, g.s.nights = 2, g.otherWho = -1;
        g.s.t.brave = STEN;
        g.s.x = Game::centre(30), g.s.y = Game::centre(29), g.yaw = -1.5707963f;
        g.folk[STEN].x = Game::centre(28) + 4, g.folk[STEN].y = Game::centre(23), g.folk[STEN].face = 0, g.folk[STEN].moving = false;
        g.kiko.x = Game::centre(32) + 4, g.kiko.y = Game::centre(24), g.kiko.mode = 3, g.kiko.flap = 1;
        g.decoyActive = true, g.whistling.beat = 1.0f;
        g.thing.x = Game::centre(31), g.thing.y = Game::centre(18), g.thing.on = true, g.stare = 0;
        g.time = 1.15f;
        view.draw(g, low);
        ppm(out + "/3d_decoy.ppm", low, LOW_W, LOW_H, SCALE);
        printf("shot: 3d_decoy.ppm\n");
        g.decoyActive = false, g.whistling.beat = -1, g.kiko.mode = 0, g.s.t.brave = -1;
    }
    at(22.5);
    g.cards.clear();
    g.s.won = 1, g.thing.on = false, g.wasDead = false;
    g.s.x = Game::centre(31), g.s.y = Game::centre(20), g.yaw = -1.58f;
    { const float savedT = g.time; g.time = 0.25f; view.draw(g, low); ppm(out + "/3d_lighthouse.ppm", low, LOW_W, LOW_H, SCALE); g.time = savedT; }
    // New living-world 3D shots: ocean+moon reflection, Echo Ghost, door claw scratches + reticle, vanished stone foundation + whisper specks, rain+wind.
    {
        const int svWon = g.s.won, svDays = g.s.days, svBlamed = g.s.t.blamed, svGone = g.s.t.gone;
        const bool svEchoOn = g.echoOn;
        const float svX = g.s.x, svY = g.s.y, svYaw = g.yaw, svT = g.time;
        const double svDay = g.s.day;

        // 1. Ocean wave shimmer + moon reflection ribbon + sweeping lighthouse ground cone.
        g.s.days = 0, g.s.day = 22.2 / 24.0, g.s.won = 1, g.wasDead = false, g.thing.on = false, g.echoOn = false;
        g.s.x = Game::centre(50), g.s.y = Game::centre(26), g.yaw = 0.36f, g.time = 1.65f;
        view.draw(g, low); ppm(out + "/3d_ocean_moon.ppm", low, LOW_W, LOW_H, SCALE); printf("shot: 3d_ocean_moon.ppm\n");

        // 2. Persistent Echo Ghost at dusk + fireflies.
        g.s.days = 0, g.s.day = 19.2 / 24.0, g.s.won = 0, g.echoOn = true, g.s.t.gone = -1, g.s.t.blamed = -1;
        g.s.x = Game::centre(ECHO_SPOT.x), g.s.y = Game::centre(ECHO_SPOT.y) + 52.0f, g.yaw = -1.5707963f, g.time = 2.1f;
        view.draw(g, low); ppm(out + "/3d_echo.ppm", low, LOW_W, LOW_H, SCALE); printf("shot: 3d_echo.ppm\n");

        // 3. Clawed vertical door scratches on blamed villager + diegetic amber [X] knock reticle.
        const float svOttoX = g.folk[OTTO].x, svOttoY = g.folk[OTTO].y;
        g.folk[OTTO].x = Game::centre(10), g.folk[OTTO].y = Game::centre(10);
        g.echoOn = false, g.s.days = 0, g.s.day = 14.0 / 24.0, g.s.t.blamed = OTTO, g.s.t.gone = -1;
        g.s.x = HOUSES[OTTO].x * TILE + 23.0f, g.s.y = (HOUSES[OTTO].y + 3) * TILE + 22.0f, g.yaw = -1.5707963f, g.time = 0.8f;
        view.draw(g, low); ppm(out + "/3d_mutations_door.ppm", low, LOW_W, LOW_H, SCALE); printf("shot: 3d_mutations_door.ppm\n");
        g.folk[OTTO].x = svOttoX, g.folk[OTTO].y = svOttoY;

        // 4. Vanished house 3D stone foundation + pale whisper specks at dusk.
        g.s.t.blamed = -1, g.s.t.gone = MIRA, g.s.day = 19.4 / 24.0;
        g.s.x = HOUSES[MIRA].x * TILE - 12.0f, g.s.y = (HOUSES[MIRA].y + 4) * TILE + 24.0f, g.yaw = -0.88f, g.time = 1.35f;
        view.draw(g, low); ppm(out + "/3d_mutations_gone.ppm", low, LOW_W, LOW_H, SCALE); printf("shot: 3d_mutations_gone.ppm\n");

        // 5. Rain streaks, splashes, blowing wind leaves & cottage chimney smoke.
        g.s.t.gone = -1, g.s.days = 1, g.s.day = 15.0 / 24.0, g.s.won = 0;
        g.s.x = Game::centre(32) + 8, g.s.y = Game::centre(29), g.yaw = -1.58f, g.time = 1.4f;
        view.draw(g, low); ppm(out + "/3d_rain_wind.ppm", low, LOW_W, LOW_H, SCALE); printf("shot: 3d_rain_wind.ppm\n");

        // 6. Diegetic amber [X] talk reticle on Mira in day.
        g.s.days = 0, g.s.day = 12.2 / 24.0;
        g.folk[MIRA].x = Game::centre(31), g.folk[MIRA].y = Game::centre(25), g.folk[MIRA].face = 0, g.folk[MIRA].moving = false;
        g.s.x = Game::centre(31), g.s.y = Game::centre(25) + 23.0f, g.yaw = -1.5707963f, g.time = 0.5f;
        view.draw(g, low); ppm(out + "/3d_reticle.ppm", low, LOW_W, LOW_H, SCALE); printf("shot: 3d_reticle.ppm\n");

        g.s.won = svWon, g.s.days = svDays, g.s.t.blamed = svBlamed, g.s.t.gone = svGone;
        g.echoOn = svEchoOn, g.s.x = svX, g.s.y = svY, g.yaw = svYaw, g.time = svT, g.s.day = svDay;
    }
    g.s.won = 1, g.low.on = true, g.low.room = R_HALL, g.low.mode = M_NONE, g.low.jolt = 9, g.low.fade = 0;
    g.low.x = 180, g.low.y = 42, g.yaw = -0.38f, g.s.below.stage = L_VOICES, g.screen = BELOW, g.noticeTime = 0;
    view.draw(g, low);
    ppm(out + "/3d_below_hall.ppm", low, LOW_W, LOW_H, SCALE);
    // 3D Secrets shot: Otto's shortwave crystal radio ([X] radio reticle) + tide-washed message bottle glint.
    {
        const Spot svBottle = g.secrets.bottleSpot;
        const int svBDay = g.secrets.bottleDay, svBTaken = g.secrets.bottleTakenDay, svDays = g.s.days;
        const double svDay = g.s.day;
        const float svX = g.s.x, svY = g.s.y, svYaw = g.yaw, svT = g.time;
        g.low.on = false, g.low.mode = M_NONE, g.view3d = true, g.view3dBlend = 1.0f, g.screen = PLAY;
        g.s.won = 0, g.wasDead = false, g.thing.on = false, g.s.days = 0, g.s.day = 18.4 / 24.0;
        g.secrets.bottleDay = 0, g.secrets.bottleTakenDay = -1;
        g.secrets.bottleSpot = {RADIO_SPOT.x + 3, RADIO_SPOT.y};
        g.s.x = RADIO_SPOT.x * TILE + 2.0f, g.s.y = RADIO_SPOT.y * TILE + 31.0f, g.yaw = -0.96f;
        g.time = 0.1f; // dial glow pulse + bottle glint peak
        g.cards.clear();
        view.draw(g, low);
        ppm(out + "/3d_secrets.ppm", low, LOW_W, LOW_H, SCALE);
        printf("shot: 3d_secrets.ppm\n");
        g.secrets.bottleSpot = svBottle;
        g.secrets.bottleDay = svBDay, g.secrets.bottleTakenDay = svBTaken, g.s.days = svDays;
        g.s.day = svDay, g.s.x = svX, g.s.y = svY, g.yaw = svYaw, g.time = svT;
    }
    g.low.on = false, g.view3d = false, g.view3dBlend = 0.0f, g.screen = PLAY;
    // Glass Box inspector shots over both 2D and 3D scenes with live BrainTrace and throat data.
    {
        g.fishing = 0, g.biteAt = 0;
        g.s.days = 2, g.s.parts = b.was.parts = LENS | GEAR, g.s.won = 0;
        g.s.heard = "my name is Walter";
        g.c.model = true, g.c.heard = "otto:drowned", g.c.result = "believed";
        for (int i : {MIRA, STEN, PIP}) g.s.t.mind[i][DROWN][OTTO] = Belief{3, i == MIRA ? (int)YOU : (int)MIRA, 2, YOURS | KNOWN};
        for (int i : {BEA, OTTO}) g.s.t.mind[i][BRAVE][STEN] = Belief{2, PIP, 2, KNOWN};
        g.s.t.mind[MIRA][HERE][YOU] = Belief{2, YOU, 2, KNOWN};
        g.s.mood[MIRA] = 3;
        g.s.x = Game::centre(30), g.s.y = Game::centre(24), g.face = 0;
        g.folk[MIRA].x = Game::centre(31), g.folk[MIRA].y = Game::centre(23), g.folk[MIRA].act = B_MEET;
        g.s.day = 12.2 / 24;
        g.screen = PLAY;
        g.noticeTime = 0;
        g.cards.clear();
        b.was = g.s;
        for (int i = 0; i < 20; i++) b.frame();
        InspectData d;
        d.on = true;
        d.frameMs = 1.42f;
        d.view3d = false;
        const Phone ph = phone('a');
        d.f1 = ph.f1, d.f2 = ph.f2, d.f3 = ph.f3;
        d.voiceLevel = ph.voice, d.hissLevel = ph.hiss;
        d.speaker = "Mira";
        d.phoneme = "a";
        d.tuneNotes = tune(g.s.heard).n;
        d.hasBrain = g.brain.neural;
        for (int i = 0; i < 8; i++) d.brainIn[i] = g.brain.inputs[i], d.brainHid[i] = g.brain.hidden[i];
        d.stalkerNote = "NET S:1.02 F:+0.31 D:0.05";
        view.draw(g, low, &d);
        ppm(out + "/glassbox.ppm", low, LOW_W, LOW_H, SCALE);
        printf("shot: glassbox.ppm\n");
        g.view3d = true, g.view3dBlend = 1.0f, g.s.x = Game::centre(32) + 8, g.s.y = Game::centre(27), g.yaw = -1.68f;
        g.folk[MIRA].x = Game::centre(28), g.folk[MIRA].y = Game::centre(22), g.folk[MIRA].face = 0;
        g.folk[OTTO].x = Game::centre(35), g.folk[OTTO].y = Game::centre(21), g.folk[OTTO].face = 0;
        d.view3d = true, d.frameMs = 1.24f;
        view.draw(g, low, &d);
        ppm(out + "/3d_glassbox.ppm", low, LOW_W, LOW_H, SCALE);
        printf("shot: 3d_glassbox.ppm\n");
        g.view3d = false, g.view3dBlend = 0.0f;
    }
}

// ---- A tour, the same every time: the game played by a script, with the sound it makes ----
struct Film {
    Bot b;
    Game &g;
    Sound sound;
    std::string out;
    FILE *video;
    std::vector<int16_t> wave;
    int still = 0;

    explicit Film(const std::string &dir) : b(dir + "/save", false), g(b.g), out(dir)
    {
        const std::string to = "ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 480x270 -r 30 -i - -vf scale=1920:1080:flags=neighbor "
                               "-c:v libx264 -crf 16 -pix_fmt yuv420p '" + out + "/silent.mp4'";
        video = popen(to.c_str(), "w");
        CHECK(video);
    }
    void look()                                   // the picture after every step of the player
    {
        view.draw(g, low);
        CHECK(fwrite(low, 4, LOW_W * LOW_H, video) == (size_t)LOW_W * LOW_H);
        sound.listen(g);
        wave.resize(wave.size() + 3200);
        sound.fill(&wave[wave.size() - 3200], 1600);
    }
    void run(float seconds, const Pad &p = Pad())
    {
        for (int i = 0; i < seconds * 30; i++) b.frame(p), look();
    }
    void tap(bool Pad::*button) { Pad p = {}; p.*button = true; b.frame(p), look(); b.frame(), look(); }
    void go(float x, float y, float seconds) { Pad p = {}; p.x = x, p.y = y; run(seconds, p); }
    void at(double hour, int days, float x, float y)
    {
        g.s.day = hour / 24, g.s.days = days, g.s.x = x, g.s.y = y, g.place(), g.screen = PLAY, g.noticeTime = 0;
        g.time = 100 + days * 24 + hour;
    }
    void say(const std::string &words)            // typed on the letter board
    {
        g.screen = KEYS, g.c.typed.clear();
        for (char ch : words) g.c.typed += ch, run(0.06f);
        run(0.2f), tap(&Pad::options);
    }
    void picture(const char *name) { ppm(out + "/" + std::to_string(++still) + "_" + name + ".ppm", low, LOW_W, LOW_H, SCALE); }
    void finish()
    {
        CHECK(pclose(video) == 0);
        FILE *f = fopen((out + "/tour.wav").c_str(), "wb");
        const uint32_t bytes = wave.size() * 2, head[] = {0x46464952, bytes + 36, 0x45564157, 0x20746D66, 16, 2 << 16 | 1, 48000, 192000, 16 << 16 | 4, 0x61746164, bytes};
        fwrite(head, 1, sizeof head, f), fwrite(wave.data(), 2, wave.size(), f), fclose(f);
        const std::string join = "ffmpeg -loglevel error -y -i '" + out + "/silent.mp4' -i '" + out + "/tour.wav' -c:v copy -c:a aac -b:a 192k -shortest '" + out
                                 + "/tour.mp4' && rm '" + out + "/silent.mp4'";
        CHECK(system(join.c_str()) == 0);
        int most = 0;
        double sum = 0;
        for (int16_t v : wave) most = std::max(most, abs(v)), sum += (double)v * v;
        printf("tour: %.1f seconds, loudest %d of 32767, on average %.0f\n", wave.size() / 96000.0, most, sqrt(sum / wave.size()));
    }
};

static void demo(const std::string &out, bool quick)
{
    mkdir(out.c_str(), 0777);
    const std::string saveDir = out + "/save";
    mkdir(saveDir.c_str(), 0777);
    remove((saveDir + "/save.txt").c_str()), remove((saveDir + "/save.bak").c_str());

    Bot b(saveDir, false);
    Game &g = b.g;
    static Sound sound;
    static uint32_t frameBuf[LOW_W * LOW_H];
    std::vector<int16_t> wave;
    FILE *raw = fopen((out + "/demo.bgra").c_str(), "wb");
    CHECK(raw);

    const int fps = 30;
    long totalFrames = 0;
    int sceneIdx = 0;
    int midFrame = 0;
    int curFrame = 0;
    const char *curSlug = "";
    const char *curCaption = "";
    bool curInspect = false;
    std::vector<std::string> keyframes;

    const auto fillInspect = [&](InspectData &d) {
        d = InspectData();
        d.on = true;
        d.frameMs = g.view3d ? 1.24f : 1.42f;
        d.view3d = g.view3d;
        d.hasBrain = g.brain.neural;
        for (int i = 0; i < 8; i++) d.brainIn[i] = g.brain.inputs[i], d.brainHid[i] = g.brain.hidden[i];
        static char stalkBuf[32];
        if (g.brain.stalkerActive) {
            snprintf(stalkBuf, sizeof stalkBuf, "NET S:%.2f F:%+.2f D:%.2f", g.brain.stalker[T_SPEED], g.brain.stalker[T_FLANK], g.brain.stalker[T_SKEPTIC]);
            d.stalkerNote = stalkBuf;
        } else if (g.decoyActive) {
            d.stalkerNote = "STALK: LURED BY KIKO";
        } else {
            d.stalkerNote = "NET S:1.02 F:+0.31 D:0.05";
        }
        const Phone ph = phone('a');
        d.f1 = sound.speaker.now.voice > 0.005f ? sound.speaker.now.f1 : ph.f1;
        d.f2 = sound.speaker.now.voice > 0.005f ? sound.speaker.now.f2 : ph.f2;
        d.f3 = sound.speaker.now.voice > 0.005f ? sound.speaker.now.f3 : ph.f3;
        d.voiceLevel = sound.speaker.now.voice > 0.005f ? sound.speaker.now.voice : ph.voice;
        d.hissLevel = sound.speaker.now.hiss > 0.005f ? sound.speaker.now.hiss : ph.hiss;
        d.speaker = "Mira";
        d.phoneme = "a";
        d.tuneNotes = std::max(1, tune(g.s.heard.empty() ? "my name is Walter" : g.s.heard).n);
    };

    const auto drawCaption = [&](uint32_t *buf, const char *text) {
        if (!text || !text[0]) return;
        const int len = (int)strlen(text);
        const int bw = std::min(LOW_W - 12, len * 6 + 22);
        const int bh = 15;
        const int bx = (LOW_W - bw) / 2;
        const int by = LOW_H - bh - 5;
        inspect_ui::panelAlpha(buf, LOW_W, LOW_H, bx, by, bw, bh);
        inspect_ui::rect(buf, LOW_W, LOW_H, bx + 4, by + 3, 2, bh - 6, 0xFFD76A);
        inspect_ui::glyphText(buf, LOW_W, LOW_H, text, bx + 11, by + 4, 0xF4ECD9, len);
    };

    bool curQuiet = false;
    const auto emit = [&](const Pad &p = Pad()) {
        b.frame(p);
        if (curQuiet) g.noticeTime = 0, g.cards.clear();
        if (curInspect) {
            InspectData d;
            fillInspect(d);
            view.draw(g, frameBuf, &d);
        } else {
            view.draw(g, frameBuf);
        }
        drawCaption(frameBuf, curCaption);
        for (uint32_t &px : frameBuf) px |= 0xFF000000u;
        CHECK(fwrite(frameBuf, 4, LOW_W * LOW_H, raw) == (size_t)(LOW_W * LOW_H));
        sound.listen(g);
        const size_t at = wave.size();
        wave.resize(at + 3200);
        sound.fill(&wave[at], 1600);
        if (curFrame == midFrame) {
            const std::string name = "keyframe_0" + std::to_string(sceneIdx) + "_" + curSlug + ".ppm";
            ppm(out + "/" + name, frameBuf, LOW_W, LOW_H, 1);
            keyframes.push_back(name);
        }
        curFrame++;
        totalFrames++;
    };

    const auto beginScene = [&](const char *slug, const char *caption, int nFrames, bool inspect = false, bool quiet = false) {
        sceneIdx++;
        curSlug = slug;
        curCaption = caption;
        curInspect = inspect;
        curQuiet = quiet;
        curFrame = 0;
        midFrame = nFrames / 2;
    };

    const auto dur = [&](int fullFrames) { return quick ? 15 : fullFrames; };
    const auto mid = [](int t) { return Game::centre(t); };
    const auto resetAt = [&](double hour, int days, float x, float y) {
        g.low.on = false, g.low.mode = M_NONE;
        g.s.day = hour / 24, g.s.days = days, g.s.x = x, g.s.y = y;
        g.place(), g.screen = PLAY, g.noticeTime = 0;
        g.cards.clear();
        g.time = 100.0f + (float)(days * 24 + hour);
        b.was = g.s;
    };

    // 1. Title screen
    {
        const int n = dur(90);
        beginScene("title", "ISLAND - ZERO-ASSET C++17 ENGINE", n);
        for (int i = 0; i < n; i++) emit();
    }

    // 2. 2D square & golden water reflections
    {
        const int n = dur(105);
        b.pick(I_NEW);
        g.opened = true, g.s.facts |= (F_MET << FOLK) - F_MET;
        g.view3d = false;
        resetAt(19.2, 0, mid(56), mid(24));
        g.kiko.x = g.s.x + 12, g.kiko.y = g.s.y - 16;
        g.face = 3;
        beginScene("square", "2D SQUARE AND WATER REFLECTIONS", n, false, true);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            if (i < n / 2) p.y = 0.25f;
            else p.x = -0.35f;
            emit(p);
        }
    }

    // 3. Live gossip & guilty freeze
    {
        const int n = dur(120);
        g.view3d = false;
        resetAt(12.0, 1, mid(30), mid(28) + 4);
        g.s.t.morning = 1;
        g.folk[MIRA].x = mid(29), g.folk[MIRA].y = mid(24), g.folk[MIRA].aim = {29, 24};
        g.folk[OTTO].x = mid(31), g.folk[OTTO].y = mid(24), g.folk[OTTO].aim = {31, 24};
        g.s.t.mind[OTTO][BLAME][STEN] = Belief{2, MIRA, g.s.days, 0};
        startGossipChat(g.drama, 0);
        beginScene("gossip", "LIVE GOSSIP AND GUILTY FREEZE", n);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            if (i >= n / 2 && i < n / 2 + (quick ? 6 : 24)) {
                g.s.y = mid(25);
            }
            emit(p);
        }
        g.drama.active = false, g.drama.frozen = false;
    }

    // 4. Tab into First-Person 3D day
    {
        const int n = dur(105);
        g.view3d = true;
        resetAt(12.2, 0, mid(32) + 8, mid(27));
        g.s.won = 0, g.yaw = -1.68f;
        g.folk[MIRA].x = mid(28), g.folk[MIRA].y = mid(22), g.folk[MIRA].face = 0;
        g.folk[OTTO].x = mid(35), g.folk[OTTO].y = mid(21), g.folk[OTTO].face = 0;
        g.kiko.x = g.s.x + 28, g.kiko.y = g.s.y - 44;
        beginScene("3d_day", "TAB: FIRST-PERSON 3D MODE", n, false, true);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            p.y = -0.35f;
            p.x = (i < n / 2) ? -0.18f : 0.18f;
            emit(p);
        }
    }

    // 5. 3D volumetric lit lighthouse beam
    {
        const int n = dur(105);
        g.view3d = true;
        resetAt(22.5, 0, mid(31), mid(20));
        g.s.won = 1, g.s.parts = b.was.parts = ALL_PARTS, g.thing.on = false, g.wasDead = false;
        g.yaw = -1.58f;
        beginScene("3d_light", "3D VOLUMETRIC LIGHTHOUSE BEAM", n);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            p.x = sinf((float)i * 0.05f) * 0.2f;
            emit(p);
        }
    }

    // 6. 3D midnight Entity staring contest
    {
        const int n = dur(120);
        g.view3d = true;
        resetAt(1.4, 0, mid(30), mid(28));
        g.s.won = 0, g.wasDead = true, g.s.nights = 2, g.otherWho = -1;
        g.yaw = -1.5707963f;
        g.thing.x = g.s.x + 4, g.thing.y = g.s.y - 84, g.thing.on = true, g.stare = 0;
        beginScene("3d_entity", "MIDNIGHT ENTITY - DO NOT BLINK", n, false, true);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            if (i > n / 3 && i < (n * 2) / 3) g.yaw += 0.008f;
            else if (i >= (n * 2) / 3) g.yaw -= 0.008f;
            emit(p);
        }
    }

    // 7. Kiko spatial acoustic decoy
    {
        const int n = dur(105);
        g.view3d = false;
        resetAt(1.2, 0, mid(31), mid(24));
        g.s.heard = "keep the lantern lit", g.s.lastNightHeard = g.s.heard;
        g.face = 2, g.s.nights = 1, g.wasDead = true;
        g.listens = 0, g.fools = 0, g.decoyCooldown = 0, g.kiko.mode = 0;
        g.thing.on = true, g.thing.x = g.s.x + 60, g.thing.y = g.s.y;
        b.was = g.s;
        beginScene("decoy", "KIKO SPATIAL ACOUSTIC DECOY", n);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            if (i == 2) p.square = true;
            emit(p);
        }
    }

    // 8. F3 Glass Box over 3D
    {
        const int n = dur(90);
        g.view3d = true;
        resetAt(12.2, 2, mid(32) + 8, mid(27));
        g.s.won = 0, g.s.parts = b.was.parts = LENS | GEAR;
        g.s.heard = "my name is Walter";
        g.c.model = true, g.c.heard = "otto:drowned", g.c.result = "believed";
        for (int i : {MIRA, STEN, PIP}) g.s.t.mind[i][DROWN][OTTO] = Belief{3, i == MIRA ? (int)YOU : (int)MIRA, 2, YOURS | KNOWN};
        g.s.mood[MIRA] = 3;
        g.yaw = -1.68f;
        g.folk[MIRA].x = mid(28), g.folk[MIRA].y = mid(22), g.folk[MIRA].face = 0;
        g.folk[OTTO].x = mid(35), g.folk[OTTO].y = mid(21), g.folk[OTTO].face = 0;
        beginScene("glassbox", "F3: GLASS BOX OVER 3D VIEW", n, true, true);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            p.x = 0.08f;
            emit(p);
        }
    }

    // 9. Below the Light 3D corridor
    {
        const int n = dur(90);
        g.view3d = true;
        g.s.won = 1, g.low.on = true, g.low.room = R_HALL, g.low.mode = M_NONE;
        g.low.jolt = 9, g.low.fade = 0, g.low.x = 180, g.low.y = 42;
        g.yaw = -0.38f, g.s.below.stage = L_VOICES, g.screen = BELOW, g.noticeTime = 0;
        beginScene("below", "BELOW THE LIGHT - 3D CORRIDOR", n);
        for (int i = 0; i < n; i++) {
            Pad p = {};
            p.x = sinf((float)i * 0.06f) * 0.12f;
            emit(p);
        }
    }

    CHECK(fclose(raw) == 0);

    FILE *wf = fopen((out + "/tour.wav").c_str(), "wb");
    CHECK(wf);
    const uint32_t bytes = (uint32_t)(wave.size() * 2);
    const uint32_t head[] = {0x46464952u, bytes + 36u, 0x45564157u, 0x20746D66u, 16u, (2u << 16) | 1u, 48000u, 192000u, (16u << 16) | 4u, 0x61746164u, bytes};
    fwrite(head, 1, sizeof head, wf);
    fwrite(wave.data(), 2, wave.size(), wf);
    CHECK(fclose(wf) == 0);

    FILE *mf = fopen((out + "/manifest.txt").c_str(), "w");
    CHECK(mf);
    fprintf(mf, "width %d\nheight %d\nfps %d\nframes %ld\nseconds %.2f\n", LOW_W, LOW_H, fps, totalFrames, totalFrames / (double)fps);
    for (const std::string &kf : keyframes) fprintf(mf, "keyframe %s\n", kf.c_str());
    CHECK(fclose(mf) == 0);

    int most = 0;
    double sum = 0;
    for (int16_t v : wave) most = std::max(most, abs(v)), sum += (double)v * v;
    printf("demo: %ld frames (%.1f s), %zu keyframes, loudest %d of 32767, avg %.0f\n",
           totalFrames, totalFrames / (double)fps, keyframes.size(), most, wave.empty() ? 0.0 : sqrt(sum / wave.size()));
}

static void tour(const std::string &out)
{
    mkdir(out.c_str(), 0777);
    remove((out + "/save/save.txt").c_str()), remove((out + "/save/save.bak").c_str());
    static Film f(out);
    Game &g = f.g;
    const auto mid = [](int t) { return Game::centre(t); };
    f.run(3), f.picture("title");
    f.b.pick(I_NEW);                                                       // the first morning, in fog
    g.opened = true, g.s.facts |= (F_MET << FOLK) - F_MET;                 // no lessons in the film
    f.at(8.2, 0, mid(31), mid(20)), f.go(0, -1, 3.5f), f.picture("fog");
    f.at(12.3, 0, mid(29), mid(25)), g.folk[OTTO].x += 20, f.go(0.4f, -0.3f, 1), f.run(1), f.picture("noon");
    g.s.mood[STEN] = 3;                                                    // Sten hears your name
    f.at(10, 0, mid(34), mid(11)), f.b.was = g.s, g.open(STEN), f.run(2.2f);
    f.say("my name is Walter"), f.run(4.5f), f.picture("words_that_sing");
    f.tap(&Pad::circle), f.tap(&Pad::triangle), f.run(2), f.picture("your_tune"), f.tap(&Pad::triangle);
    g.whistling.beat = 0, f.go(0, 1, 3), f.picture("kiko_whistles");
    f.at(15, 1, mid(22), mid(32)), f.go(1, 0, 1.5f), f.run(1), f.picture("rain");
    f.at(18.9, 2, mid(31), mid(27)), f.go(0, -1, 2.5f), f.picture("dusk_wind");
    f.at(22.4, 0, mid(31), mid(29)), g.signs = 2, g.signTime = 0, g.sign.on = false, f.go(0, -1, 1.5f), f.run(2.5f), f.picture("far_off");
    f.at(22.96, 0, mid(35), mid(27)), f.go(-1, 0, 2.5f), f.run(1.5f), f.picture("doors");
    f.at(23.96, 0, mid(28), mid(27)), g.last = STEN, f.run(6), f.picture("midnight");
    if (g.otherWho >= 0) f.go(0, -1, 1.2f);
    g.other.x = g.s.x, g.other.y = g.s.y - 18, g.interact(), f.run(3.6f), f.picture("not_sten");
    g.leave(), f.at(1.3, 0, mid(31), mid(29)), g.wasDead = true, g.s.nights = 1, g.face = 1;
    g.thing.x = g.s.x + 130, g.thing.y = g.s.y + 125, g.thing.on = true, f.run(2.9f), f.picture("it_sings");
    g.face = 0, f.run(1.3f), f.picture("it_stands");
    f.tap(&Pad::square), g.face = 1, f.run(3), f.picture("kiko_answers");
    g.listens = 0, g.fools = 3, g.thing.x = g.s.x + 20, g.thing.y = g.s.y + 62, f.run(5.4f), f.picture("caught");
    g.s.parts = f.b.was.parts = ALL_PARTS, f.at(21, 0, mid(31), mid(9)), g.other = Actor(), g.interact(), f.run(3.5f), f.picture("the_light");
    g.page = 4, f.run(5), f.picture("what_it_was_for");
    g.page = 5, f.run(3), f.picture("card");
    f.finish();
}

// How loud the game is at its loudest places, without a loudspeaker. Nothing may clip, and the thing in the dark
// has to be easy to hear while it walks and silent while it stands.
static void levels(const std::string &dir)
{
    const char *names[] = {"morning, fog", "rain", "evening, wind", "villager speaks", "it walks, near", "it stands, near", "caught", "ending"};
    double loud[8];
    for (int k = 0; k < 8; k++) {
        Bot b(dir, false);
        Game &g = b.g;
        static Sound sounds[8];
        g.newGame(k + 1), g.screen = PLAY, g.s.heard = "my name is Walter";
        const double hour[] = {8, 15, 20, 10, 1.3, 1.3, 1.3, 21.5};
        g.s.day = hour[k] / 24, g.s.days = k < 3 ? k : 0, g.place(), b.was = g.s;
        if (k == 3) g.open(STEN);
        if (k == 7) g.screen = ENDING;
        int most = 0;
        double sum = 0;
        long n = 0;
        for (int i = 0; i < 180; i++) {
            if (k == 3 && i == 60) g.tell("were you out in the storm");
            if (k == 4 || k == 5 || (k == 6 && !i)) {
                g.wasDead = true, g.s.nights = 1, g.thing.on = true, g.stare = 0, g.face = k == 5 ? 0 : 1;
                g.thing.x = g.s.x, g.thing.y = g.s.y + (k == 6 ? 14 : 70);
            }
            b.frame();
            sounds[k].listen(g);
            int16_t out[3200];
            sounds[k].fill(out, 1600);
            for (int16_t v : out) most = std::max(most, abs(v));
            for (int s = 0; i >= 45 && s < 3200; s++) sum += (double)out[s] * out[s], n++;
        }
        loud[k] = sqrt(sum / n);
        printf("%s: loudest %d of 32767, on average %.0f\n", names[k], most, loud[k]);
        CHECK(most > 300 && most < 31000);
    }
    CHECK(loud[4] > 1.5 * loud[5]);
}

static std::string pictures;
static Game *shown;
static void belowPicture(const char *name)
{
    view.draw(*shown, low);
    ppm(pictures + "/" + name + ".ppm", low, LOW_W, LOW_H, SCALE);
}

static void dramaTests(const std::string &dir, const std::string &outDir)
{
    if (!outDir.empty()) mkdir(outDir.c_str(), 0777);
    const auto shot = [&](Game &g, const char *name) {
        if (outDir.empty()) return;
        view.draw(g, low);
        ppm(outDir + "/" + name + ".ppm", low, LOW_W, LOW_H, SCALE);
    };

    // 1. Validate all 8 GOSSIP_CHATS entries (ASCII only, <= 40 chars).
    for (int i = 0; i < GOSSIP_COUNT; i++) {
        const GossipChat &c = GOSSIP_CHATS[i];
        CHECK(c.a >= 0 && c.a < FOLK && c.b >= 0 && c.b < FOLK && c.a != c.b);
        for (int b = 0; b < 3; b++) {
            const size_t n = strlen(c.lines[b]);
            CHECK(n > 0 && n <= 40);
            for (size_t k = 0; k < n; k++) CHECK(c.lines[b][k] >= 32 && c.lines[b][k] < 127);
        }
        for (const char *f : {c.freezeA, c.freezeB}) {
            const size_t n = strlen(f);
            CHECK(n > 0 && n <= 40);
            for (size_t k = 0; k < n; k++) CHECK(f[k] >= 32 && f[k] < 127);
        }
    }

    // 2. Validate BanterParser length cap & atomic parsing.
    {
        BanterRequest br;
        br.id = 42, br.a = "mira", br.b = "otto", br.save = "abcd";
        BanterParser bp;
        bp.begin(br);
        std::vector<Banter> out;
        const std::string wire = "overhear 42\na " + std::string(100, 'x') + "\nb Short reply.\nend model\n\n";
        CHECK(bp.feed(wire.data(), wire.size(), out));
        CHECK(out.size() == 1 && out[0].end && out[0].model);
        CHECK(out[0].lineA.size() == BANTER_LINE_LIMIT && out[0].lineB == "Short reply.");
    }

    // 3. Test live belief gossip eavesdropping at 44-105px (marks KNOWN/traced).
    {
        Bot b(dir, false);
        Game &g = b.g;
        g.newGame(7);
        g.s.day = 19.2 / 24, g.s.days = 1, g.s.t.morning = 1, g.s.t.evening = 1;
        g.place();
        g.folk[MIRA].x = Game::centre(29), g.folk[MIRA].y = Game::centre(24), g.folk[MIRA].aim = {29, 24};
        g.folk[OTTO].x = Game::centre(31), g.folk[OTTO].y = Game::centre(24), g.folk[OTTO].aim = {31, 24};
        // Position player ~68px away (clean earshot, outside 42px freeze zone).
        g.s.x = Game::centre(30), g.s.y = Game::centre(28) + 4;
        g.screen = PLAY;
        g.s.t.mind[OTTO][BLAME][STEN] = Belief{2, MIRA, g.s.days, 0};
        startBeliefChat(g.drama, MIRA, OTTO, BLAME, STEN, 2);
        CHECK(g.drama.active && g.drama.lines[0].size() <= 50);
        for (int i = 0; i < 6; i++) b.frame();
        shot(g, "drama_gossip");
        // Advance through all 3 beats while staying in earshot.
        for (int i = 0; i < 320 && g.drama.active; i++) b.frame();
        CHECK(!g.drama.active && !g.drama.frozen);
        CHECK(g.s.t.mind[OTTO][BLAME][STEN].flags & KNOWN);
        CHECK((g.s.t.traced >> (OTTO * FOLK + MIRA)) & 1u);
    }

    // 4. Test guilty freeze when player walks inside 42px mid-gossip + reactive caught talk.
    {
        Bot b(dir, false);
        Game &g = b.g;
        g.newGame(8);
        g.s.day = 12.0 / 24, g.s.days = 1, g.s.t.morning = 1;
        g.place();
        g.folk[MIRA].x = Game::centre(29), g.folk[MIRA].y = Game::centre(24), g.folk[MIRA].aim = {29, 24};
        g.folk[OTTO].x = Game::centre(31), g.folk[OTTO].y = Game::centre(24), g.folk[OTTO].aim = {31, 24};
        g.s.x = Game::centre(30), g.s.y = Game::centre(25);  // ~20px away: inside 42px!
        g.screen = PLAY;
        startGossipChat(g.drama, 0);
        b.frame();
        CHECK(g.drama.active && g.drama.frozen);
        CHECK(g.drama.caughtA == MIRA && g.drama.caughtB == OTTO && g.drama.caughtTimer > 0);
        for (int i = 0; i < 4; i++) b.frame();
        shot(g, "drama_freeze");
        g.open(MIRA);
        CHECK(g.screen == TALK && g.c.line.find("Were you listening") != std::string::npos);
        CHECK(!g.drama.isCaught(MIRA) && g.drama.isCaught(OTTO));
    }

    // 5. Screenshot: 5-node pentagon Belief Constellation graph with traced threads, IDA, vanished node, 3-pip bars.
    {
        Bot b(dir, false);
        Game &g = b.g;
        g.newGame(9);
        g.s.day = 11.0 / 24, g.s.days = 3, g.s.t.morning = 3, g.s.t.flags |= TAUGHT | KNOWS_IDA;
        g.s.t.gone = PIP;
        g.s.t.mind[MIRA][BLAME][OTTO] = Belief{2, YOU, 3, YOURS | KNOWN};
        g.s.t.mind[BEA][BLAME][OTTO] = Belief{2, MIRA, 3, KNOWN};
        g.s.t.mind[STEN][BLAME][OTTO] = Belief{2, BEA, 3, KNOWN};
        g.s.t.mind[BEA][BRAVE][STEN] = Belief{2, YOU, 3, YOURS | KNOWN};
        g.s.t.mind[MIRA][BRAVE][STEN] = Belief{1, BEA, 3, KNOWN};
        g.s.t.mind[STEN][HERE][IDA] = Belief{2, BEA, 3, KNOWN};
        g.s.t.mind[OTTO][DROWN][YOU] = Belief{3, MIRA, 3, KNOWN};
        g.s.t.mind[MIRA][DROWN][YOU] = Belief{3, BEA, 3, KNOWN};
        g.s.t.traced |= (1u << (BEA * FOLK + MIRA)) | (1u << (STEN * FOLK + BEA))
                        | (1u << (MIRA * FOLK + BEA)) | (1u << (OTTO * FOLK + MIRA));
        g.time = 1.4f;
        g.book = true;
        g.bookAt = 0;
        g.screen = JOURNAL;
        shot(g, "drama_constellation");
        g.book = false;
    }

    // 6. Screenshots: physical consensus world mutations (door claw scratches + vanished plot whisper specks; brave lantern ring).
    {
        Bot b(dir, false);
        Game &g = b.g;
        g.newGame(10);
        g.s.day = 7.2 / 24, g.s.days = 2, g.s.t.morning = 2;
        g.s.t.blamed = OTTO;
        g.s.t.gone = MIRA;
        g.s.x = Game::centre(HOUSES[OTTO].x + 2), g.s.y = Game::centre(HOUSES[OTTO].y + 4);
        g.place();
        g.screen = PLAY;
        g.time = 1.2f;
        shot(g, "drama_mutations");

        g.s.x = Game::centre(HOUSES[MIRA].x + 2), g.s.y = Game::centre(HOUSES[MIRA].y + 4);
        g.time = 1.6f;
        shot(g, "drama_plot");

        g.s.t.blamed = -1;
        g.s.t.gone = -1;
        g.s.t.brave = STEN;
        g.s.day = 1.2 / 24;
        g.place();
        g.folk[STEN].x = Game::centre(30), g.folk[STEN].y = Game::centre(24), g.folk[STEN].aim = {30, 24};
        g.s.x = Game::centre(32), g.s.y = Game::centre(24);
        g.wasDead = true;
        g.thing.on = true;
        g.thing.x = g.folk[STEN].x - 74, g.thing.y = g.folk[STEN].y;
        g.time = 2.0f;
        shot(g, "drama_lantern");
    }
}

static void acoustic(const std::string &dir)
{
    // 1. Resonance scoring
    const Tune mira = tune(std::string(NAME[MIRA]) + " " + TRADE[MIRA]);
    CHECK(resonance(mira, mira) > 0.99f);
    Tune transposed = mira;
    for (int i = 0; i < transposed.n; i++) transposed.note[i].degree += 1;
    CHECK(resonance(mira, transposed) >= 0.72f);
    Tune inverted = mira;
    for (int i = 0; i < inverted.n; i++) inverted.note[i].degree = 7 - inverted.note[i].degree;
    CHECK(resonance(mira, inverted) < 0.5f);
    CHECK(resonance(tune("Ida"), tune("Ida")) > 0.99f);

    // 2. Resonance triggers chord seq and once-per-day mood boost when spoken
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.open(MIRA);
        const int mood0 = g.s.mood[MIRA];
        const uint32_t seq0 = g.resonanceSeq;
        g.tell(std::string(NAME[MIRA]) + " " + TRADE[MIRA]);
        CHECK(g.resonanceSeq == seq0 + 1 && g.s.mood[MIRA] == mood0 + 1);
        g.tell(std::string(NAME[MIRA]) + " " + TRADE[MIRA]);
        CHECK(g.resonanceSeq == seq0 + 2 && g.s.mood[MIRA] == mood0 + 1);  // mood only once per day
    }

    // 3. Spatial Kiko decoy lures Entity away and shrinks without bricking
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY, g.s.heard = "keep the lantern lit", g.s.lastNightHeard = g.s.heard;
        g.s.x = Game::centre(31), g.s.y = Game::centre(24), g.face = 2;  // facing left
        g.s.day = 1.2 / 24, g.s.nights = 1, g.wasDead = true;
        g.thing.on = true, g.thing.x = g.s.x + 60, g.thing.y = g.s.y;  // behind player
        b.was = g.s;
        const float initDistToKiko = Game::far(g.thing.x, g.thing.y, g.s.x - 125, g.s.y);
        b.press(&Pad::square);
        CHECK(g.kiko.mode == 3 && g.listens > 0);
        const float decoyDist = Game::far(g.s.x, g.s.y, g.decoyX, g.decoyY);
        CHECK(decoyDist >= 105.0f && decoyDist <= 145.0f);
        const float startThingToDecoy = Game::far(g.thing.x, g.thing.y, g.decoyX, g.decoyY);
        CHECK(startThingToDecoy <= 240.0f && initDistToKiko > 0);
        for (int i = 0; i < 40; i++) b.frame();
        const float afterThingToDecoy = Game::far(g.thing.x, g.thing.y, g.decoyX, g.decoyY);
        CHECK(afterThingToDecoy < startThingToDecoy - 20.0f);  // walked toward Kiko's perch!
        const uint32_t end0 = g.decoyEndSeq;
        for (int i = 0; i < 400 && g.listens > 0; i++) b.frame();
        CHECK(g.decoyEndSeq == end0 + 1 && g.kiko.mode == 4);  // crack fired, Kiko zipping back
    }

    // 4. Fresh words extend decoy duration and reset familiarity by 1 step (capped at 3)
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY, g.s.nights = 2, g.s.lastNightHeard = "old sea song", g.s.heard = "bright new morning";
        g.s.day = 23.99 / 24, g.wasDead = false, b.was = g.s;
        for (int i = 0; i < 100 && !g.dead(); i++) b.frame();
        CHECK(g.dead() && g.freshBonus == 1 && g.decoyBonus);
        // Night 3: without fresh bonus slips() would be 1; with freshBonus it is 2.
        CHECK(g.slips() == 2);
        g.s.day = 1.2 / 24, g.thing.on = true, g.thing.x = g.s.x + 60, g.thing.y = g.s.y;
        b.press(&Pad::square);
        const float durFresh = g.listens;
        CHECK(durFresh > 4.0f);  // includes +2.0s fresh words bonus
        // Reset and compare against same night without freshBonus
        g.listens = 0, g.fools = 0, g.decoyCooldown = 0, g.kiko.mode = 0, g.freshBonus = 0, g.decoyBonus = false;
        b.press(&Pad::square);
        const float durNormal = g.listens;
        CHECK(durFresh > durNormal + 1.4f);
    }

    // 5. Daytime SQUARE mimicry with nearby villager
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY, g.s.day = 10.0 / 24, g.s.heard = "hello lantern";
        g.s.found = (1 << FINDS) - 1;  // nothing left to fetch
        g.s.x = g.folk[MIRA].x + 25, g.s.y = g.folk[MIRA].y, b.was = g.s;
        const uint32_t c0 = g.chirpSeq;
        b.press(&Pad::square);
        CHECK(g.whistling.beat >= 0 && g.chirpSeq == c0 + 1);
        CHECK(g.notice.find("Mira") != std::string::npos);
    }

    // 6. micNoise alerts Entity while looking AND triggers Below Long Hall ear == 2
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY, g.s.day = 1.2 / 24, g.s.nights = 1, g.wasDead = true;
        g.thing.on = true, g.thing.x = g.s.x, g.thing.y = g.s.y + 80, g.face = 0;  // staring right at it
        g.micNoise = 0.8f;
        const float y0 = g.thing.y;
        b.was = g.s;
        for (int i = 0; i < 30; i++) b.frame();
        CHECK(g.thing.y < y0 - 10.0f);  // moved closer despite being watched!
        // Below Long Hall: standing still, ear == 2, loud mic gets heard
        g.low = Below(), g.low.on = true, g.low.room = R_LONG, g.low.x = 200, g.low.y = 30;
        g.low.ear = 2, g.low.earIn = 2.0f, g.low.jolt = 5.0f, g.low.fade = 0.0f, g.screen = BELOW;
        g.s.below.lamp = 2, g.micNoise = 0.8f;
        for (int i = 0; i < 15; i++) b.frame();
        CHECK(g.s.below.lamp == 1);
    }

    // 7. voiceMod neutral identity & subtle shifts
    CHECK(fabsf(voiceMod(220.0f, 0.5f, 0.0f, 0.5f) - 220.0f) < 0.01f);
    CHECK(voiceMod(220.0f, 1.0f, 0.0f, 0.5f) > 250.0f);
    CHECK(voiceMod(220.0f, 0.0f, 0.0f, 0.5f) < 195.0f);
    CHECK(voiceMod(220.0f, 0.5f, 1.0f, 1.0f) > voiceMod(220.0f, 0.5f, 1.0f, 0.0f));
    printf("acoustic: all 7 checks passed\n");
}

static void music(const std::string &dir)
{
    const float PI = 3.14159265f;

    // (a) 3D head-relative pan symmetry & rear hemisphere toggle
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.s.x = Game::centre(30), g.s.y = Game::centre(24);
        const float wx = g.s.x + 80.0f, wy = g.s.y;  // directly east

        // 2D mode: world-X pan, rear always 0
        g.view3d = false;
        float pan2d = 0, rear2d = 9;
        stereo3d(g, wx, wy, 130.0f, pan2d, rear2d);
        CHECK(pan2d > 0.5f && fabsf(rear2d) < 0.001f);

        // 3D mode: facing east -> straight ahead (pan=0, rear=0), rotate PI -> straight behind (pan=0, rear=1)
        g.view3d = true;
        g.yaw = 0.0f;
        float panF = 0, rearF = 0, panB = 0, rearB = 0;
        stereo3d(g, wx, wy, 130.0f, panF, rearF);
        CHECK(fabsf(panF) < 0.01f && rearF < 0.01f);
        g.yaw = PI;
        stereo3d(g, wx, wy, 130.0f, panB, rearB);
        CHECK(fabsf(panB) < 0.01f && rearB > 0.99f);

        // Oblique angle: pan flips sign cleanly when rotating yaw by PI
        g.yaw = -0.6f;
        float p1 = 0, r1 = 0, p2 = 0, r2 = 0;
        stereo3d(g, wx, wy, 130.0f, p1, r1);
        g.yaw += PI;
        stereo3d(g, wx, wy, 130.0f, p2, r2);
        CHECK(p1 > 0.4f && p2 < -0.4f && fabsf(p1 + p2) < 0.01f);
        CHECK(fabsf((r1 + r2) - 1.0f) < 0.01f);

        // Sound::listen updates humPan/humRear when rotating 180 deg in 3D with Entity singing
        static Sound snd;
        g.s.day = 1.2 / 24, g.s.nights = 1, g.wasDead = true, g.s.heard = "keep the lantern lit";
        g.thing.on = true, g.thing.x = g.s.x + 50, g.thing.y = g.s.y - 50;  // NE
        g.singing.beat = 0.5f;
        g.yaw = -PI * 0.5f;  // facing N: NE is ahead-right
        snd.listen(g);
        const float hp1 = snd.next.humPan, hr1 = snd.next.humRear;
        g.yaw += PI;         // facing S: NE is behind-left
        snd.listen(g);
        const float hp2 = snd.next.humPan, hr2 = snd.next.humRear;
        CHECK(hp1 > 0.5f && hp2 < -0.5f && hr1 < 0.25f && hr2 > 0.75f);
        printf("  pan symmetry: NE front (pan %+.2f rear %.2f) -> rear (pan %+.2f rear %.2f)\n", hp1, hr1, hp2, hr2);
    }

    // (b) Playable pocket whistle & Kiko duet after 3 close notes + zero clipping
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY;
        static Sound snd;
        const auto tapNote = [&](uint8_t n) {
            Pad p = {}; p.note = n; b.frame(p);
            b.frame();
        };
        tapNote(1); CHECK(g.melody.playSeq == 1 && g.melody.duetSeq == 0);
        tapNote(3); CHECK(g.melody.playSeq == 2 && g.melody.duetSeq == 0);
        tapNote(5); CHECK(g.melody.playSeq == 3 && g.melody.duetSeq == 0);
        // After ~0.18s Kiko answers a third above (+0.15s delay)
        int most = 0;
        for (int i = 0; i < 12; i++) {
            b.frame();
            snd.listen(g);
            int16_t buf[3200];
            snd.fill(buf, 1600);
            for (int16_t v : buf) most = std::max(most, abs(v));
        }
        CHECK(g.melody.duetSeq >= 1 && most > 300 && most < 31000);
        printf("  kiko duet: triggered (%u notes, %u duet, peak %d)\n", g.melody.playSeq, g.melody.duetSeq, most);

        // Quick phrase (note 6, H / L2) plays 3 notes and triggers Kiko duet
        const uint32_t p0 = g.melody.playSeq, d0 = g.melody.duetSeq;
        tapNote(6);
        for (int i = 0; i < 30; i++) b.frame();
        CHECK(g.melody.playSeq == p0 + 3 && g.melody.duetSeq >= d0 + 1);

        // Never steals keys during KEYS typing screen
        const uint32_t pKeys = g.melody.playSeq;
        g.screen = KEYS;
        tapNote(1);
        CHECK(g.melody.playSeq == pKeys);
    }

    // (c) Villager motif match grants once-per-day mood boost and warm note
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY, g.s.day = 10.0 / 24, g.place();
        g.s.x = g.folk[MIRA].x + 30.0f, g.s.y = g.folk[MIRA].y;
        b.was = g.s;
        const int mood0 = g.s.mood[MIRA];
        const auto whistle = [&](const uint8_t (&m)[3]) {
            for (uint8_t n : m) { Pad p = {}; p.note = n; b.frame(p); b.frame(); }
        };
        whistle(VILLAGER_MOTIF[MIRA]);
        CHECK(g.s.mood[MIRA] == mood0 + 1 && g.melody.secretSeq == 1);
        CHECK(g.notice.find("Mira") != std::string::npos);
        // Same day repeat: warm note fires, mood boost only once per day
        whistle(VILLAGER_MOTIF[MIRA]);
        CHECK(g.s.mood[MIRA] == mood0 + 1 && g.melody.secretSeq == 2);
        // Next day: mood boost allowed again
        g.s.days++;
        whistle(VILLAGER_MOTIF[MIRA]);
        CHECK(g.s.mood[MIRA] == mood0 + 2 && g.melody.secretSeq == 3);
        // Far away (> 75px): no match
        g.s.x = g.folk[MIRA].x + 120.0f, g.s.y = g.folk[MIRA].y;
        whistle(VILLAGER_MOTIF[MIRA]);
        CHECK(g.melody.secretSeq == 3);
        printf("  villager motif: Mira mood %d -> %d, secrets %u\n", mood0, g.s.mood[MIRA], g.melody.secretSeq);
    }

    // (d) Ida motif near SIXTH (and TOWER_DOOR) triggers deep bell echo + zero clipping
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY, g.s.day = 10.0 / 24, g.place();
        g.s.x = Game::centre(SIXTH.x + 1), g.s.y = Game::centre(SIXTH.y + 3);
        b.was = g.s;
        for (uint8_t n : IDA_MOTIF) { Pad p = {}; p.note = n; b.frame(p); b.frame(); }
        CHECK(g.melody.echoSeq == 1);
        CHECK(g.notice.find("Ninety-one steps") != std::string::npos);
        static Sound snd;
        int most = 0;
        for (int i = 0; i < 30; i++) {
            b.frame();
            snd.listen(g);
            int16_t buf[3200];
            snd.fill(buf, 1600);
            for (int16_t v : buf) most = std::max(most, abs(v));
        }
        CHECK(most > 400 && most < 31000);
        // Also works near TOWER_DOOR after cooldown
        g.melody.echoCooldown = 0.0f;
        g.s.x = Game::centre(TOWER_DOOR.x), g.s.y = Game::centre(TOWER_DOOR.y + 1);
        for (uint8_t n : IDA_MOTIF) { Pad p = {}; p.note = n; b.frame(p); b.frame(); }
        CHECK(g.melody.echoSeq == 2);
        printf("  ida echo: %u echoes (peak %d)\n", g.melody.echoSeq, most);
    }

    printf("music: all checks passed\n");
}

static void chronicleTests(const std::string &dir, const std::string &outDir)
{
    mkdir(dir.c_str(), 0777);
    if (!outDir.empty()) mkdir(outDir.c_str(), 0777);
    unlink((dir + "/save.txt").c_str());
    unlink((dir + "/save.bak").c_str());
    unlink((dir + "/echo.txt").c_str());

    // (a) echo.txt round-trip across newGame()
    {
        Game g(dir);
        CHECK(!g.echo.valid);
        g.s.days = 2;
        g.s.parts = LENS;
        g.s.won = 0;
        g.s.heard = "Keep the lantern lit near the pier";
        g.s.t.gone = BEA;
        g.newGame(42);
        CHECK(g.echo.valid);
        CHECK(g.echo.gone == BEA);
        CHECK(g.echo.days == 2);
        CHECK(g.echo.won == 0);
        CHECK(g.echo.heard == "Keep the lantern lit near the pier");
        // Verify single-line format with checksum
        FILE *f = fopen((dir + "/echo.txt").c_str(), "rb");
        CHECK(f != NULL);
        char buf[512];
        const size_t n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[n] = '\0';
        std::string raw(buf, n);
        CHECK(raw.rfind("echo 1 ", 0) == 0);
        CHECK(raw.find(" sum=") != std::string::npos);
        // Fresh unplayed newGame() must preserve existing echo.txt
        g.newGame(99);
        CHECK(g.echo.valid);
        CHECK(g.echo.heard == "Keep the lantern lit near the pier");
        // Reopening Game from disk reloads echo.txt cleanly
        Game g2(dir);
        CHECK(g2.echo.valid);
        CHECK(g2.echo.gone == BEA);
        CHECK(g2.echo.days == 2);
        CHECK(g2.echo.won == 0);
        CHECK(g2.echo.heard == "Keep the lantern lit near the pier");
    }

    // (b) Corrupted echo.txt inputs never crash and are silently ignored
    {
        const std::string badPath = dir + "/echo.txt";
        const char *badCases[] = {
            "",
            "not an echo file\n",
            "echo 1 -1 2 0 badsum sum=12345\n",
            "echo 1 -1 2 0\n",
            "echo 1 99 2 0 outofbounds sum=0\n",
            "echo 1 -1 -5 0 negdays sum=0\n",
            "echo 1 -1 1 2 badwon sum=0\n",
            "echo 2 -1 1 0 wrongver sum=0\n",
            "echo 1 -1 1 0 line1\nline2 sum=0\n",
        };
        for (const char *bad : badCases) {
            FILE *f = fopen(badPath.c_str(), "wb");
            CHECK(f != NULL);
            fwrite(bad, 1, strlen(bad), f);
            fclose(f);
            CHECK(!loadEcho(dir).valid);
        }
        // Valid checksum but out-of-bounds gone / days / won
        {
            const std::string b1 = "echo 1 99 2 0 hi";
            const std::string b2 = "echo 1 -1 99999 0 hi";
            const std::string b3 = "echo 1 -1 2 2 hi";
            for (const std::string &b : {b1, b2, b3}) {
                const std::string line = b + " sum=" + std::to_string(echoSum(b)) + "\n";
                FILE *f = fopen(badPath.c_str(), "wb");
                fwrite(line.data(), 1, line.size(), f);
                fclose(f);
                CHECK(!loadEcho(dir).valid);
            }
        }
        // Embedded NUL byte
        {
            FILE *f = fopen(badPath.c_str(), "wb");
            const char nul[] = "echo 1 -1 1 0 a\0b sum=123\n";
            fwrite(nul, 1, sizeof nul - 1, f);
            fclose(f);
            CHECK(!loadEcho(dir).valid);
        }
        // Oversized file (>512 bytes)
        {
            FILE *f = fopen(badPath.c_str(), "wb");
            std::string big(1024, 'x');
            fwrite(big.data(), 1, big.size(), f);
            fclose(f);
            CHECK(!loadEcho(dir).valid);
        }
        // Very long heard gets sanitized & clamped to MOST_HEARD
        {
            std::string longHeard(120, 'A');
            CHECK(saveEcho(dir, -1, 1, 0, longHeard));
            EchoGhost loaded = loadEcho(dir);
            CHECK(loaded.valid);
            CHECK(loaded.heard.size() == MOST_HEARD);
        }
        unlink(badPath.c_str());
    }

    // (c) Dusk ghost spawns & dismisses cleanly + journal 0/1/2 cycling
    {
        Game g(dir);
        g.newGame(7);
        g.echo.valid = true;
        g.echo.gone = -1;
        g.echo.days = 3;
        g.echo.won = 0;
        g.echo.heard = "mind the stone step";
        g.echoSeen = false;
        g.echoOn = false;
        g.screen = PLAY;

        // Midday: ghost must not appear
        g.s.day = 12.0 / 24.0;
        g.s.x = Game::centre(ECHO_SPOT.x - 4);
        g.s.y = Game::centre(ECHO_SPOT.y + 1);
        g.echoTick();
        CHECK(!g.echoOn);
        CHECK(!g.echoSeen);

        // Dusk, far from south beach spot: ghost spawns
        g.s.day = 19.2 / 24.0;
        g.s.x = Game::centre(ECHO_SPOT.x - 4);
        g.s.y = Game::centre(ECHO_SPOT.y + 1);
        g.face = 3;
        g.echoTick();
        CHECK(g.echoOn);
        CHECK(!g.echoSeen);

        if (!outDir.empty()) {
            g.time = 1.2f;
            view.draw(g, low);
            ppm(outDir + "/echo_ghost.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: echo_ghost.ppm\n");
        }

        // Walk near (<36px): dismisses with Kiko line recalling echo.heard
        g.s.x = Game::centre(ECHO_SPOT.x) + 16;
        g.s.y = Game::centre(ECHO_SPOT.y);
        g.echoTick();
        CHECK(!g.echoOn);
        CHECK(g.echoSeen);
        CHECK(g.notice.find("mind the stone step") != std::string::npos);

        // Still dismissed if re-checking during dusk
        g.s.x = Game::centre(ECHO_SPOT.x - 5);
        g.echoTick();
        CHECK(!g.echoOn);

        // Journal page cycling 0 -> 1 -> 2 -> 0 and left 0 -> 2 -> 1 -> 0
        g.screen = JOURNAL;
        g.journalPage = 0;
        g.book = false;
        Pad none = {}, right = {}, left = {};
        right.right = true;
        left.left = true;
        g.held = none;
        g.step(right, 0.016f);
        CHECK(g.journalPage == 1 && g.book);
        g.held = none;
        g.step(right, 0.016f);
        CHECK(g.journalPage == 2 && !g.book);
        g.held = none;
        g.step(right, 0.016f);
        CHECK(g.journalPage == 0 && !g.book);
        g.held = none;
        g.step(left, 0.016f);
        CHECK(g.journalPage == 2 && !g.book);
        g.held = none;
        g.step(left, 0.016f);
        CHECK(g.journalPage == 1 && g.book);

        // (d) Render chronicle.ppm + headline/woodcut variant shots
        if (!outDir.empty()) {
            g.journalPage = 2;
            g.book = false;
            g.screen = JOURNAL;
            g.s.days = 2;
            g.s.day = 9.5 / 24.0;
            g.s.parts = LENS | GEAR;
            g.s.seen = 3;
            g.s.won = 0;
            g.s.heard = "the north window blinked twice after ten";
            g.s.t.gone = -1;
            g.s.t.blamed = -1;
            g.s.t.brave = MIRA;
            view.draw(g, low);
            ppm(outDir + "/chronicle.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: chronicle.ppm\n");

            // Vanished villager (empty house foundation, never names vanished villager)
            g.s.t.brave = -1;
            g.s.t.gone = BEA;
            g.s.heard = "Bea waved from the lane";  // should be suppressed in chronicle
            view.draw(g, low);
            ppm(outDir + "/chronicle_gone.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: chronicle_gone.ppm\n");

            // Won edition (lit lighthouse)
            g.s.t.gone = -1;
            g.s.won = 1;
            g.s.parts = ALL_PARTS;
            g.s.heard = "the light feels warmer tonight";
            view.draw(g, low);
            ppm(outDir + "/chronicle_won.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: chronicle_won.ppm\n");

            // Heavy squall edition (wave woodcut)
            g.s.won = 0;
            g.s.parts = 0;
            g.s.days = 1;
            g.s.day = 15.5 / 24.0;
            g.s.heard = "shutters rattled all up the quay";
            view.draw(g, low);
            ppm(outDir + "/chronicle_squall.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: chronicle_squall.ppm\n");

            // Blamed edition (boat woodcut)
            g.s.days = 0;
            g.s.day = 9.0 / 24.0;
            g.s.t.blamed = OTTO;
            g.s.heard = "saw chalk marks by the boat shed";
            view.draw(g, low);
            ppm(outDir + "/chronicle_blamed.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: chronicle_blamed.ppm\n");
        }
    }
}

static void checkCleanText(const std::string &s, size_t maxLen = 190)
{
    CHECK(s.size() <= maxLen);
    for (unsigned char ch : s) CHECK(ch >= 32 && ch < 127);
}

static void secretsTests(const std::string &dir, const std::string &outDir)
{
    mkdir(dir.c_str(), 0777);
    if (!outDir.empty()) mkdir(outDir.c_str(), 0777);
    static View view;
    static uint32_t low[LOW_W * LOW_H];

    // (a) Shortwave crystal radio: position, tuning controls (left/right & Q/E), all 5 bands
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY;
        g.s.day = 12.0 / 24.0;
        g.place();
        // Verify RADIO_SPOT is right by Otto's shed and player can stand within RADIO_RANGE on a walkable tile
        CHECK(Game::far(Game::centre(RADIO_SPOT.x), Game::centre(RADIO_SPOT.y), Game::centre(WORK[OTTO].x), Game::centre(WORK[OTTO].y)) < 48.0f);
        CHECK(g.world.walkable(RADIO_SPOT.x, RADIO_SPOT.y));
        g.s.x = Game::centre(RADIO_SPOT.x);
        g.s.y = Game::centre(RADIO_SPOT.y);
        g.face = 1;
        b.was = g.s;
        CHECK(g.nearRadio());

        // Open with X
        Pad p = {};
        p.cross = true; b.frame(p); b.frame();
        CHECK(g.secrets.radioOpen);
        CHECK(g.secrets.band == RB_WEATHER);

        // Tune forward with right, wrap backward with left, and verify Q/E (strafeL/strafeR)
        p = {}; p.right = true; b.frame(p); b.frame();
        CHECK(g.secrets.band == RB_DISTRESS);
        p = {}; p.strafeR = true; b.frame(p); b.frame();
        CHECK(g.secrets.band == RB_NUMBERS);
        p = {}; p.strafeL = true; b.frame(p); b.frame();
        CHECK(g.secrets.band == RB_DISTRESS);
        p = {}; p.left = true; b.frame(p); b.frame();
        CHECK(g.secrets.band == RB_WEATHER);
        p = {}; p.left = true; b.frame(p); b.frame();
        CHECK(g.secrets.band == RB_KIKO);
        p = {}; p.right = true; b.frame(p); b.frame();
        CHECK(g.secrets.band == RB_WEATHER);

        // Check every band string is clean ASCII <= 190 chars
        std::string freq, station, signal, body, sub;
        // Band 0: live weather reflection
        g.s.days = 0; g.s.day = 8.0 / 24.0;
        secretsRadioText(g, 0.0f, 0.7f, 0.2f, RB_WEATHER, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("fog") != std::string::npos);
        secretsRadioText(g, 0.8f, 0.2f, 0.6f, RB_WEATHER, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("squall") != std::string::npos);

        // Band 1: distress beacon shifts on s.won
        g.s.won = 0;
        secretsRadioText(g, 0, 0, 0.2f, RB_DISTRESS, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("MAYDAY") != std::string::npos && signal.find("SOS") != std::string::npos);
        g.s.won = 1;
        secretsRadioText(g, 0, 0, 0.2f, RB_DISTRESS, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("Beacon acknowledged") != std::string::npos && station.find("CLEAR") != std::string::npos);
        g.s.won = 0;

        // Band 2: midnight numbers station (off-air midday, live 22:00-04:00, page hint + s.heard whisper)
        g.s.day = 12.0 / 24.0;
        CHECK(!secretsNumbersActive(g));
        secretsRadioText(g, 0, 0, 0.2f, RB_NUMBERS, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(signal.find("OFF AIR") != std::string::npos);

        g.s.day = 23.2 / 24.0;
        g.s.seen = 0;
        g.s.heard = "keep the lantern dry";
        CHECK(secretsNumbersActive(g));
        secretsRadioText(g, 0, 0, 0.2f, RB_NUMBERS, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(signal.find("LIVE") != std::string::npos);
        CHECK(body.find("page 1") != std::string::npos);
        CHECK(sub.find("keep the lantern dry") != std::string::npos);

        g.s.day = 2.5 / 24.0;
        g.s.seen = 1; // page 1 read -> hints page 2
        CHECK(secretsNumbersActive(g));
        secretsRadioText(g, 0, 0, 0.2f, RB_NUMBERS, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("page 2") != std::string::npos);

        g.s.seen = (1 << PAGES) - 1;
        secretsRadioText(g, 0, 0, 0.2f, RB_NUMBERS, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("All five pages") != std::string::npos);

        // Band 3: Ida's frequency references IDA_MOTIF from melody.h
        secretsRadioText(g, 0, 0, 0.2f, RB_IDA, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find("Ida") == std::string::npos && signal.find("II - IV - III") != std::string::npos);  // you hear the notes, but not whose they are
        g.s.t.flags |= KNOWS_IDA;
        secretsRadioText(g, 0, 0, 0.2f, RB_IDA, freq, station, signal, body, sub);
        checkCleanText(body); checkCleanText(sub);
        CHECK(body.find(secretsMotifPhrase(IDA_MOTIF)) != std::string::npos);

        // Band 4: Kiko's band arguing with static
        for (int k = 0; k < 4; k++) {
            g.secrets.kikoSeed = (uint32_t)k;
            secretsRadioText(g, 0, 0, 0.2f, RB_KIKO, freq, station, signal, body, sub);
            checkCleanText(body); checkCleanText(sub);
            CHECK(body.find("Kiko") != std::string::npos);
        }

        // Capture radio.ppm on the live midnight numbers station!
        if (!outDir.empty()) {
            g.s.day = 23.2 / 24.0;
            g.s.seen = 1;
            g.s.heard = "mind the stone step";
            g.secrets.radioOpen = true;
            g.secrets.band = RB_NUMBERS;
            g.secrets.needlePos = (float)RB_NUMBERS;
            g.secrets.tuneGlow = 0.0f;
            g.time = 1.6f;
            view.draw(g, low);
            ppm(outDir + "/radio.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: radio.ppm\n");

            // Also capture world radio prop beside Otto's shed
            g.secrets.radioOpen = false;
            g.cards.clear();
            g.noticeTime = 0.0f;
            g.s.day = 12.0 / 24.0;
            g.s.x = Game::centre(RADIO_SPOT.x);
            g.s.y = Game::centre(RADIO_SPOT.y + 1);
            g.face = 1;
            view.draw(g, low);
            ppm(outDir + "/radio_world.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: radio_world.ppm\n");
            g.s.day = 23.2 / 24.0;
            g.secrets.radioOpen = true;
        }

        // Verify shortwave audio across all 5 bands (+ s.won beacon + live numbers) is audible and non-clipping
        {
            static Sound snd;
            int peakAll = 0;
            for (int band = 0; band < RADIO_BANDS; band++) {
                for (int won = 0; won < (band == RB_DISTRESS ? 2 : 1); won++) {
                    g.secrets.radioOpen = true;
                    g.secrets.band = band;
                    g.secrets.tuneSeq++;
                    g.s.won = won;
                    g.s.day = (band == RB_NUMBERS ? 23.2 : 12.0) / 24.0;
                    int peak = 0;
                    for (int i = 0; i < 40; i++) {
                        snd.listen(g);
                        int16_t buf[3200];
                        snd.fill(buf, 1600);
                        for (int16_t v : buf) peak = std::max(peak, abs((int)v));
                    }
                    CHECK(peak > 150 && peak < 26000);
                    peakAll = std::max(peakAll, peak);
                }
            }
            printf("  radio audio: all 5 bands + s.won shift ok (max peak %d / 31000)\n", peakAll);
            g.s.won = 0;
        }

        // Close with X
        p = {}; p.cross = true; b.frame(p); b.frame();
        CHECK(!g.secrets.radioOpen);
        printf("  radio: 5 bands, Q/E + arrows, midnight live + s.won shift ok\n");
    }

    // (b) Daily tide-washed message bottles: walkable sand, pickup, dedup, next-day respawn, melody clues
    {
        Bot b(dir, false);
        Game &g = b.g;
        b.pick(I_NEW);
        g.screen = PLAY;
        g.s.day = 10.5 / 24.0;
        g.syncSecrets();
        CHECK(secretsBottleVisible(g.secrets, g.s.days));
        const Spot bs = g.secrets.bottleSpot;
        Spot next;
        CHECK(g.world.walkable(bs.x, bs.y));
        CHECK(g.world.ground[bs.y][bs.x] == SAND);
        CHECK(g.world.way({30, 23}, bs, next) > 0);
        for (int i = 0; i < FINDS; i++)
            CHECK(abs(bs.x - g.finds[i].x) > 2 || abs(bs.y - g.finds[i].y) > 2);

        // Pick up bottle on day 0
        g.s.x = Game::centre(bs.x);
        g.s.y = Game::centre(bs.y);
        b.was = g.s;
        CHECK(g.nearBottle());
        if (!outDir.empty()) {
            g.s.x = Game::centre(bs.x) + 18.0f;
            g.s.y = Game::centre(bs.y);
            g.face = 2;
            g.time = 0.05f; // glint frame
            view.draw(g, low);
            ppm(outDir + "/bottle_world.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: bottle_world.ppm\n");
            g.s.x = Game::centre(bs.x);
            g.s.y = Game::centre(bs.y);
        }
        Pad p = {}; p.cross = true; b.frame(p); b.frame();
        CHECK(g.secrets.bottleOpen);
        CHECK(!secretsBottleVisible(g.secrets, g.s.days));
        CHECK(g.secrets.bottleReads == 1);
        checkCleanText(g.secrets.bottleText);

        if (!outDir.empty()) {
            g.time = 0.2f; // crisp bottle glint frame when visible too
            view.draw(g, low);
            ppm(outDir + "/bottle.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: bottle.ppm\n");
        }

        // Close bottle overlay
        p = {}; p.cross = true; b.frame(p); b.frame();
        CHECK(!g.secrets.bottleOpen);

        // Dedup: trying to pick up again on the same day does nothing
        CHECK(!g.nearBottle());
        CHECK(!secretsOpenBottle(g.secrets, g.s.days));
        CHECK(g.secrets.bottleReads == 1);

        // Next day spawns a new bottle
        g.s.days++;
        g.syncSecrets();
        CHECK(secretsBottleVisible(g.secrets, g.s.days));
        CHECK(g.world.ground[g.secrets.bottleSpot.y][g.secrets.bottleSpot.x] == SAND);
        CHECK(secretsOpenBottle(g.secrets, g.s.days));
        CHECK(g.secrets.bottleReads == 2);

        // Six letters. None of them says that it is a clue: the drawn notes are the clue.
        std::set<std::string> letters;
        for (int c = 0; c <= FOLK; c++) {
            Secrets tmp;
            secretsFillBottle(tmp, c);
            checkCleanText(tmp.bottleText);
            letters.insert(tmp.bottleText);
            for (const char *told : {"clue", "secret", "motif", "MOTIF"}) CHECK(tmp.bottleText.find(told) == std::string::npos);
        }
        CHECK(letters.size() == FOLK + 1);
        printf("  bottles: sand spawn, dedup, next-day respawn, 6 motif clues ok\n");
    }

    // (c) Headline-reactive villager greetings across every world event
    {
        Game g(dir);
        g.newGame(42);
        g.screen = PLAY;

        // First unmet calm day stays on HELLO[who]
        g.s.days = 3; // force fair or check exact rain/fog/wind=0
        g.s.day = 10.0 / 24.0;
        g.s.fish = 0;
        g.s.won = 0;
        g.s.facts = 0;
        CHECK(secretsGreeting(g, MIRA, false, 0.0f, 0.0f, 0.15f).empty());

        // Mark all met and verify every event triggers a clean distinct line for every villager
        g.s.facts = (F_MET << FOLK) - F_MET;
        const auto checkAll = [&](float r, float f, float w, const char *label) {
            for (int v = 0; v < FOLK; v++) {
                const std::string line = secretsGreeting(g, v, true, r, f, w);
                CHECK(!line.empty());
                checkCleanText(line);
                if (g.s.t.gone >= 0 && g.s.t.gone < FOLK)
                    CHECK(line.find(NAME[g.s.t.gone]) == std::string::npos);
            }
            (void)label;
        };
        checkAll(0.0f, 0.0f, 0.15f, "dark");
        checkAll(0.7f, 0.2f, 0.6f, "squall");
        checkAll(0.2f, 0.0f, 0.2f, "rain");
        checkAll(0.0f, 0.6f, 0.1f, "fog");
        checkAll(0.0f, 0.0f, 0.7f, "wind");
        g.s.fish = 1; checkAll(0.0f, 0.0f, 0.15f, "fish"); g.s.fish = 0;
        g.s.t.brave = MIRA; checkAll(0.0f, 0.0f, 0.15f, "brave"); g.s.t.brave = -1;
        g.s.t.blamed = OTTO; checkAll(0.0f, 0.0f, 0.15f, "blamed"); g.s.t.blamed = -1;
        g.s.t.gone = BEA; checkAll(0.0f, 0.0f, 0.15f, "gone"); g.s.t.gone = -1;
        g.s.won = 1; checkAll(0.0f, 0.0f, 0.15f, "won");

        // Verify Game::open actually uses reactive greeting for a met villager
        g.s.day = 10.0 / 24.0;
        g.open(MIRA);
        CHECK(g.c.line.find("beam") != std::string::npos || g.c.line.find("headline") != std::string::npos);
        // Critical story hello (gone == YOU) still takes precedence
        g.s.t.gone = YOU;
        g.open(OTTO);
        CHECK(g.c.line == UNSEEN[OTTO]);
        printf("  greetings: 10 event states x 5 villagers, story priority ok\n");
    }

    printf("secrets: all checks passed\n");
}

static void modesTests(const std::string &dir, const std::string &outDir)
{
    mkdir(dir.c_str(), 0777);
    if (!outDir.empty()) mkdir(outDir.c_str(), 0777);
    unlink((dir + "/save.txt").c_str());
    unlink((dir + "/save.bak").c_str());
    unlink((dir + "/echo.txt").c_str());
    unlink((dir + "/stamps.txt").c_str());

    auto cleanDir = [&]() {
        unlink((dir + "/save.txt").c_str());
        unlink((dir + "/save.bak").c_str());
        unlink((dir + "/stamps.txt").c_str());
        unlink((dir + "/echo.txt").c_str());
    };

    // (a) Title Mode Selector navigation + save-overwrite confirmation
    {
        cleanDir();
        Game g(dir);
        CHECK(g.screen == TITLE && !g.hasSave);
        CHECK(g.selectedMode == MODE_STANDARD);
        auto ch = g.choices();
        CHECK(ch.size() == 2 && ch[0].id == I_NEW && ch[1].id == I_MODE);
        // Right/Left cycle mode on title screen
        Pad p = {};
        p.right = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.selectedMode == MODE_IRONMAN3D);
        p = {}; p.left = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.selectedMode == MODE_STANDARD);
        // Down to Mode row, Cross cycles mode
        p = {}; p.down = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.cursor == 1);
        p = {}; p.cross = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.selectedMode == MODE_IRONMAN3D && g.cursor == 1);
        // Start a save in Standard first, then verify save-overwrite confirmation preserves mode choice
        g.selectedMode = MODE_STANDARD;
        g.newGame(123);
        CHECK(g.hasSave && g.s.mode == MODE_STANDARD);
        g.screen = TITLE; g.cursor = 1;  // on New island
        g.selectedMode = MODE_COZY;
        p = {}; p.cross = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.confirmNew);
        auto cch = g.choices();
        CHECK(cch.size() == 2 && cch[0].id == I_CONTINUE && cch[1].id == I_NEW);
        // Left/Right must not mutate mode while confirming
        p = {}; p.right = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.selectedMode == MODE_COZY);
        // Cancel keeps save
        p = {}; p.cross = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(!g.confirmNew && g.hasSave && g.s.mode == MODE_STANDARD);
        // Confirm overwrite starts Cozy Explorer
        g.cursor = 1;
        p = {}; p.cross = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.confirmNew);
        p = {}; p.down = true;
        g.step(p, DT); g.step(Pad(), DT);
        p = {}; p.cross = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(!g.confirmNew && g.screen == PLAY && g.s.mode == MODE_COZY);
    }

    // (b) 3D Ironman lock + brisker fair stalker bounds
    {
        cleanDir();
        Game g(dir);
        g.selectedMode = MODE_IRONMAN3D;
        g.newGame(7);
        CHECK(g.s.mode == MODE_IRONMAN3D && g.view3d && g.view3dBlend == 1.0f);
        // Attempt toggle off via pad and direct call
        Pad p = {}; p.toggle3d = true;
        g.step(p, DT); g.step(Pad(), DT);
        CHECK(g.view3d);
        g.setView3d(false);
        CHECK(g.view3d);
        // Stalker speed is brisker than Standard, fairly capped
        const float ironWalk = g.hunt();
        const float ironNerve = g.nerve();
        g.s.mode = MODE_STANDARD;
        CHECK(ironWalk > g.hunt() && ironWalk <= 74.0f);
        CHECK(ironNerve < g.nerve() && ironNerve >= 1.3f);
        g.s.mode = MODE_IRONMAN3D;
        g.running = true;
        const float ironRun = g.hunt();
        g.s.mode = MODE_STANDARD;
        CHECK(ironRun > g.hunt() && ironRun <= 148.0f);
        // Persist/reload Ironman keeps lock
        g.s.mode = MODE_IRONMAN3D; g.save();
        Game g2(dir);
        CHECK(g2.s.mode == MODE_IRONMAN3D);
        g2.choose(I_CONTINUE);
        CHECK(g2.view3d);
    }

    // (c) Cozy Explorer: no catch, no jumpscare even after midnight
    {
        cleanDir();
        Game g(dir);
        g.selectedMode = MODE_COZY;
        g.newGame(11);
        g.s.day = 2.0 / 24;
        g.thing.on = true; g.thing.x = g.s.x; g.thing.y = g.s.y;
        for (int i = 0; i < 60; i++) g.step(Pad(), DT);
        CHECK(g.screen == PLAY);
        CHECK(!g.thing.on && !g.sign.on && g.otherWho == -1);
        // Knocking 4 times does not spawn stalker in Cozy
        g.s.day = 1.0 / 24;
        for (int i = 0; i < 5; i++) g.knock(MIRA);
        CHECK(!g.thing.on);
    }

    // (d) Daily Island: deterministic date seed, different across dates
    {
        cleanDir();
        Game g1(dir);
        g1.selectedMode = MODE_DAILY;
        g1.dailyOverride = 20261225;
        g1.newGame(111);
        CHECK(g1.s.mode == MODE_DAILY && g1.s.dailyDate == 20261225);

        Game g2(dir);
        g2.selectedMode = MODE_DAILY;
        g2.dailyOverride = 20261225;
        g2.newGame(999999);
        CHECK(strcmp(g1.s.id, g2.s.id) == 0);
        CHECK(g1.dice == g2.dice);
        for (int i = 0; i < SPEAKERS; i++) CHECK(g1.s.mood[i] == g2.s.mood[i]);
        for (int i = 0; i < 5; i++) CHECK(g1.finds[i].x == g2.finds[i].x && g1.finds[i].y == g2.finds[i].y);

        Game g3(dir);
        g3.selectedMode = MODE_DAILY;
        g3.dailyOverride = 20261226;
        g3.newGame(111);
        CHECK(strcmp(g1.s.id, g3.s.id) != 0);
        bool anyDiff = false;
        for (int i = 0; i < 5; i++) if (g1.finds[i].x != g3.finds[i].x || g1.finds[i].y != g3.finds[i].y) anyDiff = true;
        CHECK(anyDiff);
        // Reload preserves daily mode & date
        Game g4(dir);
        CHECK(g4.s.mode == MODE_DAILY && g4.s.dailyDate == 20261226);
    }

    // (e) All 12 stamp triggers via real gameplay paths + stamps.txt round-trip
    {
        cleanDir();
        Game g(dir);
        g.selectedMode = MODE_STANDARD;
        g.newGame(42);
        CHECK(g.stamps.count() == 0);

        // 1. Reality Rewritten (belief/consensus mutation changes blamed/gone/brave/sixth)
        g.s.t.blamed = OTTO;
        g.step(Pad(), DT);
        CHECK(g.stamps.has(STAMP_REALITY));

        // 2. Brought Back From Salt (wake on beach after catch)
        g.screen = CAUGHT; g.caught = 9.5f;
        g.step(Pad(), DT);
        CHECK(g.screen == PLAY && g.stamps.has(STAMP_SALT));

        // 3. Outsung The Dark (Kiko decoy singing against active stalker)
        g.s.day = 2.0 / 24; g.wasDead = true; g.s.heard = "stay near the light";
        g.thing.on = true; g.thing.x = g.s.x + 80; g.thing.y = g.s.y;
        g.decoyCooldown = 0; g.listens = 0; g.kiko.mode = 0;
        g.whistle();
        CHECK(g.stamps.has(STAMP_OUTSUNG));

        // 4. Read In The Dark (interact with torn page after midnight)
        g.s.day = 1.5 / 24; g.s.seen = 0;
        g.s.x = Game::centre(LOG[0].at.x); g.s.y = Game::centre(LOG[0].at.y);
        g.interact();
        CHECK(g.screen == PAGE && g.stamps.has(STAMP_PAGE_DARK));
        g.screen = PLAY;

        // 5. Who Are You? (encounter false villager on square after midnight)
        g.otherWho = MIRA; g.other.x = g.s.x + 4; g.other.y = g.s.y;
        g.interact();
        CHECK(g.screen == TALK && g.c.fake && g.stamps.has(STAMP_WHO_ARE_YOU));
        g.c.fake = false; g.otherWho = -1; g.screen = PLAY;

        // 6. Stared It Down In 3D (watch Entity in 3D view)
        g.s.t.blamed = -1; g.roused = false;
        g.setView3d(true);
        g.s.day = 2.0 / 24; g.wasDead = true; g.listens = 0; g.decoyActive = false;
        g.thing.on = true;
        g.thing.x = g.s.x + cosf(g.yaw) * 80.0f;
        g.thing.y = g.s.y + sinf(g.yaw) * 80.0f;
        for (int i = 0; i < 15; i++) g.step(Pad(), DT);
        CHECK(g.stamps.has(STAMP_STARED_3D));
        g.setView3d(false); g.thing.on = false;

        // 7. Duet With Kiko (whistle duet resonance)
        g.s.day = 10.0 / 24; g.wasDead = false;
        g.kiko.x = g.s.x + 8; g.kiko.y = g.s.y - 8;
        g.melody.playNote(1); g.melody.playNote(3); g.melody.playNote(5);
        for (int i = 0; i < 30 && !g.stamps.has(STAMP_DUET); i++) g.step(Pad(), DT);
        CHECK(g.stamps.has(STAMP_DUET));

        // 8. Ghost On The Sand (meet previous-run Echo Ghost at dusk)
        g.echo.valid = true; g.echo.heard = "hello from yesterday";
        g.echoSeen = false;
        g.s.day = 19.0 / 24;
        g.s.x = Game::centre(ECHO_SPOT.x); g.s.y = Game::centre(ECHO_SPOT.y);
        g.echoTick();
        CHECK(g.echoSeen && g.stamps.has(STAMP_ECHO_GHOST));

        // 9. Midnight Broadsheet (open Quay Sheet after dark)
        g.screen = JOURNAL; g.journalPage = 1; g.s.day = 22.0 / 24;
        Pad pr = {}; pr.right = true;
        g.step(pr, DT); g.step(Pad(), DT);
        CHECK(g.journalPage == 2 && g.stamps.has(STAMP_BROADSHEET));
        g.screen = PLAY;

        // 10. Light Restored (win / lighthouse lit)
        g.s.parts = ALL_PARTS;
        g.lightUp();
        CHECK(g.s.won && g.stamps.has(STAMP_LIGHT));
        g.s.won = 0; g.screen = PLAY;

        // 11. Storm Angler (catch fish during rain)
        g.s.days = 1; g.s.day = 15.0 / 24;  // day 1 afternoon is rain
        CHECK(g.isRaining());
        g.fishing = 1.2f; g.biteAt = 1.0f;
        Pad px = {}; px.cross = true;
        g.step(px, DT); g.step(Pad(), DT);
        CHECK(g.stamps.has(STAMP_STORM_ANGLER));

        // 12. Secret Motif (play Mira's 3-note motif near her)
        g.s.days = 0; g.s.day = 10.0 / 24; g.place();
        g.s.x = g.folk[MIRA].x; g.s.y = g.folk[MIRA].y + 10;
        g.melody.playNote(VILLAGER_MOTIF[MIRA][0]);
        g.melody.playNote(VILLAGER_MOTIF[MIRA][1]);
        g.melody.playNote(VILLAGER_MOTIF[MIRA][2]);
        g.checkMelodySecrets();
        CHECK(g.stamps.has(STAMP_SECRET_MOTIF));

        CHECK(g.stamps.count() == STAMP_COUNT);

        // Verify persistence across reload AND newGame()
        g.newGame(555);
        CHECK(g.stamps.count() == STAMP_COUNT);
        Game gReload(dir);
        CHECK(gReload.stamps.loaded && gReload.stamps.count() == STAMP_COUNT);
        CHECK(gReload.stamps.mask == STAMP_ALL_MASK);

        // Verify single-line checksum format
        FILE *f = fopen((dir + "/stamps.txt").c_str(), "rb");
        CHECK(f != NULL);
        char buf[128];
        const size_t n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[n] = '\0';
        std::string raw(buf, n);
        CHECK(raw.rfind("stamps 1 ", 0) == 0 && raw.find(" sum=") != std::string::npos);

        // Verify Pause -> Stamps overlay open/navigate/close
        gReload.screen = PAUSE; gReload.cursor = 2;
        CHECK(gReload.choices()[2].id == I_STAMPS);
        Pad pc = {}; pc.cross = true;
        gReload.step(pc, DT); gReload.step(Pad(), DT);
        CHECK(gReload.stampsOpen && gReload.stampCursor == 0);
        Pad pd = {}; pd.down = true;
        gReload.step(pd, DT); gReload.step(Pad(), DT);
        CHECK(gReload.stampCursor == 4);
        Pad po = {}; po.circle = true;
        gReload.step(po, DT); gReload.step(Pad(), DT);
        CHECK(!gReload.stampsOpen && gReload.screen == PAUSE);
    }

    // (f) Corruption resilience on stamps.txt
    {
        const std::string badPath = dir + "/stamps.txt";
        const char *badCases[] = {
            "",
            "garbage\n",
            "stamps 1 7 3 sum=12345\n",
            "stamps 1 7 3\n",
            "stamps 2 0 0 sum=0\n",
            "stamps 1 7 3\nextra sum=0\n",
        };
        for (const char *bad : badCases) {
            FILE *f = fopen(badPath.c_str(), "wb");
            CHECK(f != NULL);
            fwrite(bad, 1, strlen(bad), f);
            fclose(f);
            StampBook sb = loadStamps(dir);
            CHECK(!sb.loaded && sb.mask == 0);
        }
        // Valid checksum but bad count mismatch / out-of-range mask
        const char *semanticBad[] = {"stamps 1 7 2", "stamps 1 4096 1", "stamps 1 5 99"};
        for (const char *body : semanticBad) {
            const std::string line = std::string(body) + " sum=" + std::to_string(stampSum(body)) + "\n";
            FILE *f = fopen(badPath.c_str(), "wb");
            CHECK(f != NULL);
            fwrite(line.data(), 1, line.size(), f);
            fclose(f);
            StampBook sb = loadStamps(dir);
            CHECK(!sb.loaded && sb.mask == 0);
        }
        // Game boots cleanly despite corrupt stamps.txt
        Game gCorrupt(dir);
        CHECK(!gCorrupt.stamps.loaded && gCorrupt.stamps.count() == 0);
    }

    // (g) Optional shots: title_modes.ppm and stamps.ppm (mixed unlocked & locked)
    if (!outDir.empty()) {
        cleanDir();
        View view;
        static uint32_t low[LOW_W * LOW_H];
        {
            Game g(dir);
            g.selectedMode = MODE_DAILY;
            g.dailyOverride = 20261225;
            g.hasSave = true;
            g.screen = TITLE;
            g.cursor = 2;  // highlight Mode selector row right under New island
            g.time = 1.2f;
            view.draw(g, low);
            ppm(outDir + "/title_modes.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: title_modes.ppm\n");
        }
        {
            Game g(dir);
            g.s.day = 12.0 / 24;
            g.place();
            // Mix of unlocked wax/ink stamps and locked sockets
            g.awardStamp(STAMP_REALITY);
            g.awardStamp(STAMP_SALT);
            g.awardStamp(STAMP_OUTSUNG);
            g.awardStamp(STAMP_PAGE_DARK);
            g.awardStamp(STAMP_WHO_ARE_YOU);
            g.awardStamp(STAMP_STARED_3D);
            g.awardStamp(STAMP_LIGHT);
            g.awardStamp(STAMP_STORM_ANGLER);
            g.screen = PAUSE;
            g.stampsOpen = true;
            g.stampCursor = STAMP_LIGHT;  // highlight gold lighthouse seal
            view.draw(g, low);
            ppm(outDir + "/stamps.ppm", low, LOW_W, LOW_H, SCALE);
            printf("shot: stamps.ppm\n");
        }
    }
}

static void bench()
{
    Bot b("/nonexistent/island", false);
    Game &g = b.g;
    g.screen = PLAY;
    static uint32_t was[LOW_W * LOW_H], screen_[LOW_W * SCALE * LOW_H * SCALE];
    const char *names[] = {"day", "night", "night, lit lighthouse", "fog", "rain", "wind", "below, the hall", "below, at the table", "3d day", "3d night, fog", "3d below, hall"};
    const double hour[] = {12, 23, 23, 8, 15, 20, 23, 23, 12, 1.4, 23};
    for (int k = 0; k < 11; k++) {
        g.s.day = hour[k] / 24, g.s.won = k == 2, g.s.days = k >= 3 && k <= 5 ? k - 3 : 0, b.was = g.s;
        if (k == 2) g.s.x = Game::centre(31), g.s.y = Game::centre(10);
        g.view3d = k >= 8;
        g.view3dBlend = k >= 8 ? 1.0f : 0.0f;
        g.low.on = false, g.low.mode = M_NONE, g.screen = PLAY, g.place();
        if (k == 8) g.s.x = Game::centre(31), g.s.y = Game::centre(26), g.yaw = -1.5707963f;
        if (k == 9) g.s.x = Game::centre(30), g.s.y = Game::centre(27), g.yaw = -1.5707963f, g.thing.on = true, g.thing.x = g.s.x, g.thing.y = g.s.y - 76, g.wasDead = true;
        if (k == 6 || k == 7 || k == 10) g.low.on = true, g.low.room = R_HALL, g.low.x = 200, g.low.y = 40, g.yaw = -0.38f, g.low.jolt = 9, g.low.fade = 0, g.s.below.stage = L_VOICES, g.screen = BELOW;
        if (k == 7) g.low.mode = M_THING, g.low.q = 3, g.screen = TALK, g.c.line = "Sit down.";
        double sum = 0, most = 0;
        for (int i = 0; i < 600; i++) {
            const auto start = std::chrono::steady_clock::now();
            b.frame();
            view.draw(g, low);
            memset(was, 0xFF, sizeof was);  // the worst case: every row written
            present(low, was, screen_);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            sum += ms, most = std::max(most, ms);
        }
        printf("%s: %.2f ms on average, %.2f ms at most, a whole frame with all rows written\n", names[k], sum / 600, most);
    }
}

static void exportOst(const std::string &outDir, int seconds)
{
    mkdir(outDir.c_str(), 0777);
    const int secs = std::max(8, std::min(30, seconds));
    const int totalFrames = secs * 48000;
    struct TrackSpec { const char *file; const char *title; ScoreState st; int villager; float storm; float dread; float move; float near_; };
    static const TrackSpec SPECS[6] = {
        {"01_dawn_fog.wav", "Dawn Fog", SCORE_MIST, -1, 0.0f, 0.0f, 0.0f, 0.0f},
        {"02_village_warmth.wav", "Village Warmth", SCORE_WARMTH, 0, 0.0f, 0.0f, 0.0f, 0.0f},
        {"03_storm_wind.wav", "Storm and Wind", SCORE_STORM, -1, 0.92f, 0.0f, 0.0f, 0.0f},
        {"04_consensus_dread.wav", "Consensus Dread", SCORE_DREAD, -1, 0.2f, 1.0f, 0.0f, 0.0f},
        {"05_midnight_stalker.wav", "Midnight Stalker", SCORE_STALKER, -1, 0.1f, 0.6f, 1.0f, 0.92f},
        {"06_light_restored.wav", "Light Restored", SCORE_LIGHT, -1, 0.0f, 0.0f, 0.0f, 0.0f},
    };
    const auto putLE = [](FILE *f, uint32_t v, int bytes) {
        for (int i = 0; i < bytes; i++) fputc((int)((v >> (8 * i)) & 0xFFu), f);
    };
    static Score sc;
    static Hall ostHall;
    for (int k = 0; k < 6; k++) {
        const TrackSpec &sp = SPECS[k];
        sc.reset(0x51A7C0DEu + (uint32_t)(k * 9973));
        ostHall = Hall();
        ScoreParams p;
        p.target[sp.st] = 1.0f;
        p.master = 1.0f;
        p.duck = 1.0f;
        p.villager = sp.villager;
        p.stormAmt = sp.storm;
        p.dreadAmt = sp.dread;
        p.stalkerMove = sp.move;
        p.stalkerNear = sp.near_;
        p.ostMode = true;
        // Pre-warm state weights so the loop opens in full character.
        for (int i = 0; i < SCORE_COUNT; i++) sc.w[i] = p.target[i];
        sc.master_ = 1.0f;
        sc.activeVillager = sp.villager;
        sc.storm_ = sp.storm;
        sc.dread_ = sp.dread;
        sc.stalkerMove_ = sp.move;
        sc.stalkerNear_ = sp.near_;
        sc.scheduleNote();
        for (int w = 0; w < 48000; w++) {
            float l = 0, r = 0, wet = 0;
            sc.render(p, l, r, wet);
            ostHall(wet * 0.28f, sp.st == SCORE_STALKER ? 0.86f : 0.78f, l, r);
        }
        const std::string path = outDir + "/" + sp.file;
        FILE *f = fopen(path.c_str(), "wb");
        CHECK(f != NULL);
        const uint32_t dataBytes = (uint32_t)totalFrames * 4u;
        fwrite("RIFF", 1, 4, f); putLE(f, 36u + dataBytes, 4);
        fwrite("WAVEfmt ", 1, 8, f); putLE(f, 16u, 4);
        putLE(f, 1u, 2); putLE(f, 2u, 2); putLE(f, 48000u, 4);
        putLE(f, 48000u * 4u, 4); putLE(f, 4u, 2); putLE(f, 16u, 2);
        fwrite("data", 1, 4, f); putLE(f, dataBytes, 4);
        int16_t chunk[2048];
        int peak = 0;
        double sumSq = 0.0;
        const int fadeIn = 12000, fadeOut = 26400;
        for (int i = 0; i < totalFrames; i += 1024) {
            const int n = std::min(1024, totalFrames - i);
            for (int j = 0; j < n; j++) {
                const int idx = i + j;
                if (sp.st == SCORE_WARMTH && idx == totalFrames / 2) p.villager = 2;
                float l = 0, r = 0, wet = 0;
                sc.render(p, l, r, wet);
                ostHall(wet * 0.28f, sp.st == SCORE_STALKER ? 0.86f : 0.78f, l, r);
                float env = 1.0f;
                if (idx < fadeIn) env = 0.5f - 0.5f * cosf(3.14159265f * (float)idx / (float)fadeIn);
                else if (idx >= totalFrames - fadeOut) env = 0.5f - 0.5f * cosf(3.14159265f * (float)(totalFrames - idx) / (float)fadeOut);
                const float sl = std::max(-2.6f, std::min(2.6f, l * env * 2.3f));
                const float sr = std::max(-2.6f, std::min(2.6f, r * env * 2.3f));
                const int16_t ol = (int16_t)(sl * (27.0f + sl * sl) / (27.0f + 9.0f * sl * sl) * 29000.0f);
                const int16_t or_ = (int16_t)(sr * (27.0f + sr * sr) / (27.0f + 9.0f * sr * sr) * 29000.0f);
                chunk[j * 2] = ol;
                chunk[j * 2 + 1] = or_;
                peak = std::max(peak, std::max(abs((int)ol), abs((int)or_)));
                sumSq += (double)ol * ol + (double)or_ * or_;
            }
            fwrite(chunk, sizeof(int16_t) * 2, (size_t)n, f);
        }
        fclose(f);
        const double rms = sqrt(sumSq / (2.0 * (double)totalFrames));
        printf("ost: %s peak %d/32767 rms %.1f (%ds)\n", sp.file, peak, rms, secs);
        CHECK(peak > 1500 && peak <= 30000);
    }
}

#include "../apps/island/replay.h"

static void writeTelemetryLine(FILE *jf, uint32_t frameIdx, const Game &g, const std::string &event)
{
    if (!jf) return;
    const bool hasEntity = g.thing.on || g.otherWho >= 0;
    const float ex = g.thing.on ? g.thing.x : (g.otherWho >= 0 ? g.other.x : -1.0f);
    const float ey = g.thing.on ? g.thing.y : (g.otherWho >= 0 ? g.other.y : -1.0f);
    const float dist = hasEntity ? Game::far(g.s.x, g.s.y, ex, ey) : -1.0f;
    const float tension = !hasEntity ? 0.0f : std::max(0.0f, std::min(1.0f, 1.0f - dist / 240.0f));
    const int watched = g.thing.on && g.watched() ? 1 : 0;
    fprintf(jf,
            "{\"f\":%u,\"px\":%.2f,\"py\":%.2f,\"ex\":%.2f,\"ey\":%.2f,\"e\":%d,\"screen\":%d,"
            "\"day\":%d,\"hour\":%.3f,\"night\":%d,\"watched\":%d,\"tension\":%.3f,\"ev\":\"%s\"}\n",
            frameIdx, g.s.x, g.s.y, ex, ey, hasEntity ? 1 : 0, (int)g.screen,
            g.s.days, g.hour(), g.dead() ? 1 : 0, watched, tension, event.c_str());
}

static std::string detectReplayEvent(const Game &g, int prevDays, bool prevDead, bool prevThingOn,
                                     int prevOtherWho, bool prevDecoy, Screen prevScreen, int prevParts)
{
    if (g.screen == CAUGHT && prevScreen != CAUGHT) return "CAUGHT";
    if (g.dead() && !prevDead) return "MIDNIGHT";
    if (g.s.days != prevDays) return "NEW_DAY";
    if (g.otherWho >= 0 && prevOtherWho < 0) return "DOPPELGANGER";
    if (g.thing.on && !prevThingOn) return "ENTITY_SPAWN";
    if (!g.thing.on && prevThingOn && g.screen == PLAY) return "ENTITY_BANISHED";
    if (g.decoyActive && !prevDecoy) return "DECOY";
    if (g.s.parts != prevParts) return "PART";
    return "";
}

static void replayVerifyFile(const std::string &recPath, const std::string &dir, const std::string &jsonlPath)
{
    mkdir(dir.c_str(), 0777);
    remove((dir + "/save.txt").c_str());
    remove((dir + "/save.bak").c_str());
    remove((dir + "/echo.txt").c_str());
    ReplayPlayer player;
    CHECK(player.loadFile(recPath));
    Game g(dir);
    player.prepareGame(g);
    FILE *jf = jsonlPath.empty() ? nullptr : fopen(jsonlPath.c_str(), "wb");
    CHECK(jsonlPath.empty() || jf != nullptr);
    int prevDays = g.s.days, prevOtherWho = g.otherWho, prevParts = g.s.parts;
    bool prevDead = g.dead(), prevThingOn = g.thing.on, prevDecoy = g.decoyActive;
    Screen prevScreen = g.screen;
    Pad p = {};
    float dt = 0;
    while (player.next(p, dt)) {
        const uint32_t fi = player.frame() - 1;
        g.step(p, dt);
        const std::string ev = detectReplayEvent(g, prevDays, prevDead, prevThingOn, prevOtherWho, prevDecoy, prevScreen, prevParts);
        if (jf && (fi % 6 == 0 || !ev.empty() || fi == player.totalFrames() - 1))
            writeTelemetryLine(jf, fi, g, ev);
        prevDays = g.s.days;
        prevDead = g.dead();
        prevThingOn = g.thing.on;
        prevOtherWho = g.otherWho;
        prevDecoy = g.decoyActive;
        prevScreen = g.screen;
        prevParts = g.s.parts;
    }
    if (jf) fclose(jf);
    std::vector<uint8_t> raw;
    CHECK(player.tape.encode(raw));
    const uint32_t csum = replayChecksum(raw.data(), raw.size() - REPLAY_TRAILER_BYTES);
    printf("verified %s: frames=%u runs=%u raw=%zu encoded=%zu ratio=%.2fx checksum=%08x "
           "x=%.3f y=%.3f days=%d hour=%.2f parts=%d nights=%d flags=%x mode=%d dice=%08x\n",
           recPath.c_str(), player.totalFrames(), player.tape.header.runCount,
           player.tape.rawBytes(), raw.size(), player.tape.rleRatio(), csum,
           g.s.x, g.s.y, g.s.days, g.hour(), g.s.parts, g.s.nights, g.s.t.flags, g.s.mode, g.dice);
}

static void replayCmd(const std::string &dir, const std::string &recOut, const std::string &jsonlOut)
{
    mkdir(dir.c_str(), 0777);
    const std::string recDir = dir + "/rec_run";
    const std::string verDir = dir + "/ver_run";
    mkdir(recDir.c_str(), 0777);
    mkdir(verDir.c_str(), 0777);
    for (const std::string &d : {recDir, verDir}) {
        remove((d + "/save.txt").c_str());
        remove((d + "/save.bak").c_str());
        remove((d + "/echo.txt").c_str());
    }
    const std::string recPath = recOut.empty() ? (dir + "/last_run.rec") : recOut;

    Game g(recDir);
    ReplayRecorder rec;
    rec.startNew(g, 1337u, MODE_STANDARD, 0, DT);

    FILE *jf = jsonlOut.empty() ? nullptr : fopen(jsonlOut.c_str(), "wb");
    CHECK(jsonlOut.empty() || jf != nullptr);
    int prevDays = g.s.days, prevOtherWho = g.otherWho, prevParts = g.s.parts;
    bool prevDead = g.dead(), prevThingOn = g.thing.on, prevDecoy = g.decoyActive;
    Screen prevScreen = g.screen;
    const auto rframe = [&](const Pad &p = Pad()) {
        rec.record(p, DT);
        g.step(p, DT);
        const uint32_t fi = rec.tape.header.frameCount - 1;
        const std::string ev = detectReplayEvent(g, prevDays, prevDead, prevThingOn, prevOtherWho, prevDecoy, prevScreen, prevParts);
        if (jf && (fi % 6 == 0 || !ev.empty())) writeTelemetryLine(jf, fi, g, ev);
        prevDays = g.s.days;
        prevDead = g.dead();
        prevThingOn = g.thing.on;
        prevOtherWho = g.otherWho;
        prevDecoy = g.decoyActive;
        prevScreen = g.screen;
        prevParts = g.s.parts;
    };
    const auto rpress = [&](bool Pad::*btn) {
        Pad p = {};
        p.*btn = true;
        rframe(p);
        rframe();
    };
    const auto rwalk = [&](Spot to, int limit = 2500, bool run = false) {
        for (int i = 0; i < limit; i++) {
            const Spot at = Game::tile(g.s.x, g.s.y);
            Spot next = to;
            if (at.x != to.x || at.y != to.y) {
                if (g.world.way(at, to, next) < 0) return false;
            }
            const float cx = Game::centre(at.x), cy = Game::centre(at.y);
            float tx = Game::centre(next.x), ty = Game::centre(next.y);
            if (next.x != at.x && fabsf(g.s.y - cy) > 2) tx = g.s.x, ty = cy;
            if (next.y != at.y && fabsf(g.s.x - cx) > 2) ty = g.s.y, tx = cx;
            const float dx = tx - g.s.x, dy = ty - g.s.y, d = hypotf(dx, dy);
            if (at.x == to.x && at.y == to.y && d < 3) return true;
            Pad p = {};
            p.run = run;
            const float push = std::min(1.0f, std::max(0.3f, d / ((run ? 125 : 70) * DT)));
            if (d > 0) p.x = dx / d * push, p.y = dy / d * push;
            rframe(p);
        }
        return false;
    };

    // Day 0: walk to Otto, grab twine deal, walk to Mira's quay, then sleep under the hull into Day 1.
    rwalk(Game::tile(g.folk[OTTO].x, g.folk[OTTO].y));
    if (g.nearest() == OTTO) {
        rpress(&Pad::cross);
        if (g.screen == TALK) {
            rpress(&Pad::cross);  // finish line
            const std::vector<Choice> opts = g.choices();
            for (size_t i = 0; i < opts.size(); i++) {
                if (opts[i].id == GET_TWINE) {
                    for (size_t k = 0; k < i; k++) rpress(&Pad::down);
                    rpress(&Pad::cross);
                    break;
                }
            }
            if (g.screen == TALK) rpress(&Pad::circle);
        }
    }
    rwalk({42, 24}, 2500, true);
    rwalk(HULL, 2500, true);
    for (int i = 0; i < 4 && g.s.days == 0; i++) rpress(&Pad::cross);
    CHECK(g.s.days == 1);

    // Day 1: patrol the village square and south shore, then wait until midnight so the Entity appears.
    rwalk({30, 24}, 2500, true);
    rwalk({31, 36}, 2500, true);
    rwalk({30, 24}, 2500, true);
    rwalk({26, 20}, 2500, false);
    rwalk({34, 24}, 2500, false);
    rwalk({30, 24}, 2500, false);
    for (int i = 0; i < 16000 && !g.dead(); i++) rframe();
    CHECK(g.dead() && g.s.nights >= 1);

    // Night 1: approach doppelganger to arm's length, speak, then sprint away so the Entity stalks us.
    for (int i = 0; i < 180; i++) rframe();
    if (g.otherWho >= 0) {
        for (int i = 0; i < 400 && Game::far(g.s.x, g.s.y, g.other.x, g.other.y) > 22; i++) {
            const Spot at = Game::tile(g.s.x, g.s.y);
            const Spot to = Game::tile(g.other.x, g.other.y);
            Spot next = to;
            if (at.x != to.x || at.y != to.y) g.world.way(at, to, next);
            const float dx = Game::centre(next.x) - g.s.x, dy = Game::centre(next.y) - g.s.y, d = hypotf(dx, dy);
            Pad mp = {};
            mp.run = true;
            if (d > 0) mp.x = dx / d, mp.y = dy / d;
            rframe(mp);
        }
        if (g.screen == PLAY && Game::far(g.s.x, g.s.y, g.other.x, g.other.y) <= 28) rpress(&Pad::cross);
        if (g.screen == TALK) {
            rpress(&Pad::cross);  // finish doppelganger line
            rpress(&Pad::circle);
        }
    }
    // Wait briefly for the Entity to spawn well behind/aside us, then flee along a multi-waypoint loop.
    for (int i = 0; i < 30 && g.screen == PLAY && g.dead() && !g.thing.on; i++) rframe();
    const Spot patrol[6] = {{35, 24}, {34, 31}, {27, 30}, {26, 22}, {31, 16}, {34, 24}};
    for (int leg = 0; leg < 6 && g.screen == PLAY && g.dead(); leg++) {
        rwalk(patrol[leg], 260, true);
        if (g.screen == PLAY && g.thing.on) {
            if (leg == 2) rpress(&Pad::square);  // Kiko whistle decoy if available
            const float dx = g.thing.x - g.s.x, dy = g.thing.y - g.s.y;
            Pad look = {};
            if (fabsf(dx) > fabsf(dy)) look.x = dx < 0 ? -1.0f : 1.0f;
            else look.y = dy < 0 ? -1.0f : 1.0f;
            for (int k = 0; k < 28 && g.screen == PLAY; k++) rframe(look);
        }
    }
    // Hold briefly to capture final stalk / stare segment.
    for (int i = 0; i < 90 && g.screen == PLAY && g.dead(); i++) rframe();

    if (jf) {
        writeTelemetryLine(jf, rec.tape.header.frameCount - 1, g, "END");
        fclose(jf);
    }
    rec.stop();
    CHECK(rec.save(recPath));

    // Replay from scratch in a clean directory and assert bit-exact reproduction.
    ReplayPlayer player;
    CHECK(player.loadFile(recPath));
    CHECK(player.totalFrames() == rec.tape.header.frameCount);
    Game vg(verDir);
    player.prepareGame(vg);
    Pad p = {};
    float dt = 0;
    while (player.next(p, dt)) vg.step(p, dt);
    CHECK(player.done());
    CHECK(floatToBits(vg.s.x) == floatToBits(g.s.x));
    CHECK(floatToBits(vg.s.y) == floatToBits(g.s.y));
    CHECK(vg.s.days == g.s.days);
    CHECK(vg.s.parts == g.s.parts);
    CHECK(vg.s.nights == g.s.nights);
    CHECK(vg.s.t.flags == g.s.t.flags);
    CHECK(vg.s.mode == g.s.mode);
    CHECK(vg.s.dailyDate == g.s.dailyDate);
    CHECK(vg.s.day == g.s.day);
    CHECK(vg.dice == g.dice);
    CHECK(vg.thing.on == g.thing.on);
    CHECK(floatToBits(vg.thing.x) == floatToBits(g.thing.x));
    CHECK(floatToBits(vg.thing.y) == floatToBits(g.thing.y));

    // Verify checksum corruption rejection on header, payload, and checksum bytes.
    std::vector<uint8_t> encoded;
    CHECK(player.tape.encode(encoded));
    for (size_t pos : {(size_t)12, encoded.size() / 2, encoded.size() - 1}) {
        std::vector<uint8_t> bad = encoded;
        bad[pos] ^= 0x01u;
        ReplayTape rejected;
        CHECK(!rejected.decode(bad.data(), bad.size()));
    }
    // Truncated tape must also fail.
    ReplayTape trunc;
    CHECK(!trunc.decode(encoded.data(), encoded.size() - 5));

    printf("passed replay: frames=%u runs=%u raw=%zu encoded=%zu ratio=%.2fx days=%d nights=%d parts=%d flags=%x mode=%d x=%.3f y=%.3f dice=%08x\n",
           player.totalFrames(), player.tape.header.runCount,
           player.tape.rawBytes(), encoded.size(), player.tape.rleRatio(),
           vg.s.days, vg.s.nights, vg.s.parts, vg.s.t.flags, vg.s.mode, vg.s.x, vg.s.y, vg.dice);
}

int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN);
    std::vector<std::string> a(argv + 1, argv + argc);
    bool speak = false;
    for (size_t i = 0; i + 1 < a.size(); i++)
        if (a[i] == "--relay") {
            if (!relay.address(a[i + 1])) return 2;
            speak = true;
            a.erase(a.begin() + i, a.begin() + i + 2);
            thread = std::thread([] { relay.run(); });
        }
    const bool mumble = !a.empty() && a.back() == "--mumble";   // a mind that says nothing of use
    if (mumble) a.pop_back();
    const std::string what = a.empty() ? "" : a[0];
    int code = 0;
    if (what == "route" && a.size() == 3) {
        Bot b(a[2], speak);
        if (mumble) b.g.voice = &mumbles, b.wait = 0;
        b.route(a[1]);
        printf("finished %s: %ld frames, %ld replies, %ld from a model\n", a[1].c_str(), frames, b.replies, b.modelReplies);
    } else if (what == "night" && a.size() == 2) {
        Bot b(a[1], speak);
        b.night();
        printf("survived the night: %ld frames\n", frames);
    } else if (what == "nights" && a.size() == 2) {
        const char *names[] = {"stands still", "never turns round", "turns round late", "turns round soon", "turns round late, whistles", "runs, never turns round", "runs, turns round soon"};
        const float ears[] = {0, 0, 55, 120, 55, 0, 120};
        for (int nights : {0, 2})
            for (int how = 0; how < 7; how++) {
                int lived = 0, pages = 0;
                double hours = 0;
                for (int k = 1; k <= 20; k++) {
                    Bot b(a[1], false);
                    b.g.screen = PLAY;
                    if (how) hours += b.wander(k, nights, ears[how], how == 4, how > 4);
                    else {
                        b.g.newGame(k), b.g.s.nights = nights, b.g.s.day = 23.99 / 24, b.was = b.g.s;
                        while (b.g.screen == PLAY && (b.g.hour() > 12 || b.g.hour() < 4)) b.frame();
                        hours += std::min(4.0, b.g.hour());
                    }
                    lived += b.g.screen != CAUGHT;
                    for (int i = 0; i < PAGES; i++) pages += b.g.s.seen >> i & 1;
                }
                printf("night %d, %s: %d of 20 see the morning, %.1f hours, %.1f pages\n", nights + 1, names[how], lived, hours / 20, pages / 20.0);
            }
    } else if ((what == "rumour" || what == "typed" || what == "chatter" || what == "story") && a.size() == 2) {
        Bot b(a[1], speak);
        if (what == "story") b.story();
        else if (what == "typed") b.typed();
        else if (what == "chatter") b.chatter();
        else b.rumour(), b.awake();
        printf("held %s: %ld frames, %ld replies, %ld from a model\n", what.c_str(), frames, b.replies, b.modelReplies);
    } else if (what == "drama" && (a.size() == 2 || a.size() == 3)) {
        dramaTests(a[1], a.size() == 3 ? a[2] : "");
        printf("held drama: %ld frames\n", frames);
    } else if (what == "chronicle" && (a.size() == 2 || a.size() == 3)) {
        chronicleTests(a[1], a.size() == 3 ? a[2] : "");
        printf("passed chronicle: round-trip, corruption, ghost, cycling\n");
    } else if (what == "secrets" && (a.size() == 2 || a.size() == 3)) {
        secretsTests(a[1], a.size() == 3 ? a[2] : "");
    } else if (what == "modes" && (a.size() == 2 || a.size() == 3)) {
        modesTests(a[1], a.size() == 3 ? a[2] : "");
        printf("passed modes: selector, ironman3d, cozy, daily, 12 stamps, stamps.txt corruption\n");
    } else if (what == "replay" && a.size() >= 2 && a[1] == "--verify" && (a.size() == 4 || a.size() == 5)) {
        replayVerifyFile(a[2], a[3], a.size() == 5 ? a[4] : "");
    } else if (what == "replay" && (a.size() == 2 || a.size() == 3 || a.size() == 4)) {
        replayCmd(a[1], a.size() >= 3 ? a[2] : "", a.size() == 4 ? a[3] : "");
    } else if (what == "random" && a.size() == 4) {
        Bot b(a[3], speak);
        if (mumble) b.g.voice = &mumbles, b.wait = 0;
        b.random(atoi(a[1].c_str()), atol(a[2].c_str()));
        printf("random %s: %ld frames held, %d tiles walked, %ld talks, %ld deals, %d days, parts %d, lost %d, story flags %x\n", a[1].c_str(), frames, b.tiles(),
               b.talksOpened, b.deals, b.g.s.days, b.g.s.parts, b.g.s.t.lost, b.g.s.t.flags);
        if (!speak) b.finish();
    } else if (what == "known" && a.size() == 2) {
        knowing(a[1]);
    } else if (what == "hostile" && a.size() == 3) {
        Bot b(a[2], speak);
        b.hostile(atol(a[1].c_str()));
        printf("hostile: %ld frames held, %ld replies, %ld from a model, parts %d, mood %d %d %d\n", frames, b.replies,
               b.modelReplies, b.g.s.parts, b.g.s.mood[0], b.g.s.mood[1], b.g.s.mood[2]);
    } else if (what == "below" && a.size() >= 4) {                  // below WAY paper|name|left DIR [PICTURES]
        Bot b(a[3], speak);
        Spy spy;
        spy.doubts = a[1] == "lie";
        const bool spied = !speak && (a[1] == "lie" || a[1] == "silent");
        if (spied) b.g.voice = &spy, spy.kept = &b.g.s.below;
        b.pick(I_NEW);
        Diver d(b);
        if (speak) b.wait = 33000, d.aloud = true;                 // time for a real model, and its words to read
        if (a.size() == 5) mkdir(a[4].c_str(), 0777), pictures = a[4], shown = &b.g, d.picture = belowPicture;
        d.dive(a[1], a[2] == "paper" ? END_PAPER : a[2] == "name" ? END_NAME : END_LEFT);
        CHECK(!spied || spy.asked.size() > 8);
        printf("came up %s %s: %ld frames, %zu messages, lamp %d\n", a[1].c_str(), a[2].c_str(), frames, spy.asked.size(), b.g.s.below.lamp);
    } else if (what == "wild" && a.size() == 4) {
        Bot b(a[3], speak);
        Spy spy;
        spy.doubts = true, spy.kept = &b.g.s.below;
        if (!speak && atoi(a[1].c_str()) % 2) b.g.voice = &spy;
        b.pick(I_NEW);
        Diver d(b);
        b.g.keyboard = atoi(a[1].c_str()) % 3 == 0;
        const int ends = d.wild(atoi(a[1].c_str()), atol(a[2].c_str()));
        printf("wild %s: %ld frames held, %d ends\n", a[1].c_str(), frames, ends);
        CHECK(ends);
    } else if (what == "status" && a.size() == 2) {
        Game g(a[1]);
        printf("save %d id %s parts %d shells %d won %d at %.0f %.0f\n", g.hasSave, g.s.id, g.s.parts, g.s.shells, g.s.won, g.s.x, g.s.y);
    } else if (what == "shots" && a.size() == 2) {
        mkdir(a[1].c_str(), 0777);
        shots(a[1]);
    } else if (what == "tour" && a.size() == 2) {
        tour(a[1]);
    } else if (what == "demo" && (a.size() == 2 || (a.size() == 3 && a[2] == "--quick"))) {
        demo(a[1], a.size() == 3);
    } else if (what == "sound" && a.size() == 2) {
        levels(a[1]);
    } else if (what == "acoustic" && a.size() == 2) {
        acoustic(a[1]);
    } else if (what == "music" && a.size() == 2) {
        music(a[1]);
    } else if (what == "ost" && (a.size() == 2 || a.size() == 3)) {
        exportOst(a[1], a.size() == 3 ? atoi(a[2].c_str()) : 14);
    } else if (what == "bench") {
        bench();
    } else if (what == "icon" && a.size() == 2) {
        static uint32_t icon[128 * 128];
        for (int i = 0; i < 128 * 128; i++) icon[i] = 0x17322B;
        for (int y = 112; y < 118; y++)
            for (int x = 0; x < 128; x++) icon[y * 128 + x] = 0x7A5236;
        for (int j = 0; j < 26; j++)
            for (int i = 0; PARROT[j][i]; i++)
                if (PARROT[j][i] != '.')
                    for (int k = 0; k < 16; k++) icon[(12 + j * 4 + k / 4) * 128 + 16 + i * 4 + k % 4] = INKS[ink(PARROT[j][i])].rgb;
        ppm(a[1], icon, 128, 128, 4);
    } else {
        fprintf(what == "-h" || what == "--help" ? stdout : stderr,
                "usage: play_island route favour|trade|talk|charm DIR | night DIR | nights DIR | rumour DIR | typed DIR | chatter DIR | story DIR |\n"
                "       below lie|truth|silent|spoken|forgot paper|name|left DIR [PICTURES] | wild SEED FRAMES DIR |\n"
                "       random SEED FRAMES DIR [--mumble] | known DIR | hostile FRAMES DIR | status DIR | shots OUTDIR | tour OUTDIR | demo OUTDIR [--quick] | sound DIR | acoustic DIR | drama DIR [OUT] | replay DIR [OUT.rec] [OUT.jsonl] | replay --verify IN.rec DIR [OUT.jsonl] | bench | icon OUT.ppm [--relay HOST:PORT]\n");
        code = what == "-h" || what == "--help" ? 0 : 2;
    }
    if (thread.joinable()) relay.quit(), thread.join();
    return code;
}
