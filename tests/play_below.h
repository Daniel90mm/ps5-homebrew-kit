// The scripted player under the lighthouse, part of play_island.cpp: plays the chapter from the tower door to the
// morning after, in one of five ways, and watches every message to the relay for what is on the paper.
#pragma once

// A stand-in for the relay that writes down everything it is asked. It may doubt, and it may answer badly.
struct Spy : Voice {
    std::vector<Request> asked;
    std::vector<Piece> ready;
    bool doubts = false;
    const Kept *kept = NULL;                    // what is on the paper goes out only after it was said aloud
    void send(const Request &r) override
    {
        asked.push_back(r);
        if (kept) secret(r);
        Piece p;
        p.talk = r.talk, p.text = "Say that again, would you, I like how it sounds.", p.end = true, p.model = true, p.face = (int)asked.size() % FEELS;
        if (doubts && !r.may.empty()) p.act = "doubt";
        ready.push_back(p);
    }
    void secret(const Request &r)
    {
        std::string all = r.said;
        for (const std::string &k : r.knows) all += "\n" + k;
        for (const std::string &m : r.may) all += "\n" + m;
        for (int i = 0; i < QUESTIONS; i++) {
            const std::string p = lower(kept->paper[i]);
            bool aloud = p.empty() || kept->believed[i] == kept->paper[i];
            for (const std::string &s : kept->said) aloud = aloud || holds(s, p);
            for (const std::string &b : kept->believed) aloud = aloud || holds(b, p);   // the same words on two lines
            if (!aloud && p.size() > 5 && lower(all).find(p) != std::string::npos) {   // "no" or "why" may be anybody's
                fprintf(stderr, "the paper went out: %s in\n%s\n", p.c_str(), all.c_str());
                CHECK(!"the paper stays in the game");
            }
        }
    }
    void forget(const std::string &) override {}
    void take(std::vector<Piece> &out) override { out.swap(ready), ready.clear(); }
    void drop() override { ready.clear(); }
};

struct Diver {
    Bot &b;
    Game &g;
    Below &low;
    bool aloud = false;
    std::string last;
    void (*picture)(const char *) = NULL;
    static constexpr const char *PAPER[QUESTIONS] = {"Rosalind", "deep water", "my brother's boat"};
    static constexpr const char *LIES[QUESTIONS] = {"my name is Bertram", "spiders in a teacup", "a game of cards"};

    explicit Diver(Bot &bot) : b(bot), g(bot.g), low(bot.g.low) {}
    void see(const char *name) { if (picture) picture(name); }

    void check()
    {
        const Kept &k = g.s.below;
        CHECK(k.lamp >= 1 && k.lamp <= LAMP_FULL && k.said.size() <= MOST_SAID);
        if (low.on) CHECK(low.x >= 0 && low.x <= FLOOR[low.room].w && low.y >= 0 && low.y <= FLOOR[low.room].h);
    }
    void read()  // the whole line, then the first thing that can be chosen shows
    {
        b.settle();
        for (int i = 0; i < 400 && g.screen == TALK && g.c.shown < g.c.line.size(); i++) b.frame();
        if (aloud && g.c.line != last && low.mode) printf("  %s\n%s %s\n", g.c.you.c_str(), g.c.model ? "MODEL" : "     ", (last = g.c.line).c_str());
        check();
    }
    void pick(int id) { read(), b.pick(id), check(); }
    void say(const std::string &words)  // letter by letter on the screen's keyboard
    {
        if (g.screen == TALK) {
            bool write = false;
            for (const Choice &c : g.choices()) write = write || c.id == L_WRITE;
            pick(write ? L_WRITE : L_SAY);
        }
        CHECK(g.screen == KEYS);
        for (char ch : words) {
            const char small = (char)tolower(ch);
            if (small == ' ') { b.press(&Pad::triangle); continue; }
            int row = 0, column = -1;
            for (int r = 0; r < 4; r++) if (const char *at = strchr(KEYBOARD[r], small)) row = r, column = at - KEYBOARD[r];
            CHECK(column >= 0);
            for (int i = 0; i < 20 && g.c.ky != row; i++) b.press(&Pad::down);
            for (int i = 0; i < 20 && g.c.kx != column; i++) b.press(&Pad::right);
            b.press(&Pad::cross);
        }
        b.press(&Pad::options);
        b.settle();
    }
    int find(int kind, int to = -1)
    {
        const std::vector<Fixture> all = low.fixtures(g.s.below);
        for (size_t i = 0; i < all.size(); i++) if (all[i].kind == kind && (to < 0 || all[i].to == to)) return (int)i;
        fprintf(stderr, "no thing %d in room %d\n", kind, low.room);
        CHECK(!"it is not here");
        return 0;
    }
    bool room_(float x, float y) const { return low.free_(g.s.below, x - 1, y - 1) && low.free_(g.s.below, x + 1, y + 1) && low.free_(g.s.below, x + 1, y - 1) && low.free_(g.s.below, x - 1, y + 1); }
    // Walks there round the furniture, on a grid of 6 pixels, and stands still when the breathing stops.
    void go(int kind, int to = -1, bool careful = true)
    {
        const int cell = 6;
        for (int tries = 0; tries < 9000; tries++) {
            for (int i = 0; i < 300 && (low.fade > 0 || low.jolt < 2); i++) b.frame();
            const int want = find(kind, to);
            if (g.screen != BELOW) return;
            if (low.near_(g.s.below) == want) { b.frame(); if (low.near_(g.s.below) == want) return; }
            if (careful && low.ear) { b.frame(), check(); continue; }
            const Fixture f = low.fixtures(g.s.below)[want];
            const int cols = FLOOR[low.room].w / cell + 1, rows = FLOOR[low.room].h / cell + 1;
            std::vector<int> steps(cols * rows, -1), queue;
            for (int i = 0; i < cols * rows; i++) {                         // everywhere from which it can be reached
                const float cx = i % cols * cell + 3, cy = i / cols * cell + 3;
                const float dx = std::max(0.0f, fabsf(cx - f.x) - f.w / 2), dy = std::max({0.0f, f.y - cy, cy - (f.y + f.h)});
                if (hypotf(dx, dy) < 15 && room_(cx, cy)) steps[i] = 0, queue.push_back(i);
            }
            const int here = (int)low.y / cell * cols + (int)low.x / cell;
            int next = here;
            for (size_t head = 0; head < queue.size() && next == here; head++) {
                const int at = queue[head];
                for (int d : {-1, 1, -cols, cols}) {
                    const int n = at + d;
                    if (n < 0 || n >= cols * rows || (abs(d) == 1 && n / cols != at / cols)) continue;
                    if (n == here) { next = at; break; }
                    if (steps[n] < 0 && room_(n % cols * cell + 3, n / cols * cell + 3)) steps[n] = steps[at] + 1, queue.push_back(n);
                }
            }
            const float tx = next == here ? f.x : next % cols * cell + 3, ty = next == here ? f.y + f.h : next / cols * cell + 3;
            const float dx = tx - low.x, dy = ty - low.y;
            Pad p = {};
            p.run = !careful;
            p.right = dx > 1, p.left = dx < -1, p.down = dy > 1, p.up = dy < -1;
            b.frame(p), check();
        }
        fprintf(stderr, "room %d at %.2f %.2f towards %d, stage %d, nearest %d\n", low.room, low.x, low.y, kind, g.s.below.stage, low.near_(g.s.below));
        CHECK(!"could not walk there below");
    }
    void use(int kind, int to = -1) { go(kind, to), b.press(&Pad::cross); }
    void inspect(int kind) { use(kind); CHECK(g.screen == TALK && low.mode == M_LOOK); pick(L_GO); CHECK(g.screen == BELOW); }

    void enter()
    {
        g.s.won = 1, g.s.parts = b.was.parts = ALL_PARTS, g.s.seen = (1 << PAGES) - 1, g.s.day = 0.5 / 24;
        g.screen = PLAY, g.place();
        g.s.x = Game::centre(TOWER_DOOR.x), g.s.y = Game::centre(TOWER_DOOR.y);
        for (int i = 0; i < 40; i++) b.frame();
        see("below_door");
        CHECK(low.open(g));
        b.press(&Pad::cross);
        CHECK(g.screen == BELOW && low.on && g.s.below.stage == L_STAIR);
    }

    // truth: tells it everything. lie: never. silent: says nothing. quiet: found out by the dark. spoken: used the microphone.
    int wanted()                                                            // the fixture that takes the story on
    {
        const Kept &k = g.s.below;
        const std::vector<Fixture> all = low.fixtures(k);
        const auto has = [&](int kind, int to = -1) {
            for (size_t i = 0; i < all.size(); i++) if (all[i].kind == kind && (to < 0 || all[i].to == to)) return (int)i;
            return -1;
        };
        const auto by = [&](int room, int kind) {                           // to that room, and then to that thing
            if (low.room == room) return has(kind);
            return low.room == R_HALL ? has(room == R_STAIR ? K_EXIT : K_DOOR, room) : has(K_EXIT);
        };
        switch (k.stage) {
        case L_STAIR: return by(R_STAIR, K_EXIT);
        case L_HOUSE: return by(R_HALL, K_GIRLDOOR);
        case L_VOICES: return !(k.voices & 1) ? by(R_PARLOUR, K_CUPBOARD) : !(k.voices & 2) ? by(R_PANTRY, K_HATCH) : by(R_STAIR, K_TOP);
        case L_TABLE: return by(R_KITCHEN, K_TABLE);
        case L_LONG: return low.room == R_LONG ? has(K_GIRLDOOR) : has(K_EXIT);
        case L_ROOM: return low.room == R_NURSERY && !low.step ? has(K_GIRL) : low.room == R_HALL ? has(K_EXIT, R_STAIR) : has(K_EXIT);
        }
        return -1;
    }

    // Any buttons, any words, breaks in the middle: the chapter must still go on to an end, every time.
    int wild(uint32_t seed, long count)
    {
        uint32_t d = seed * 2654435761u + 1;
        const auto roll = [&](int n) { d ^= d << 13, d ^= d >> 17, d ^= d << 5; return (int)(d % n); };
        static const char *const WORDS[] = {"no", "", "my name is o'neill", "ida", "anna", "keep it shut", "why?", "  ", "x", "deep water and the dark under it", "rosalind", "zzzz", "goodbye then",
                                            "my name is x", "1", "'''", "believed 3", "a very long answer about a very long day at the very end"};
        int ends = 0;
        long since = 0;
        while (frames < count || (!ends && frames < count * 4)) {
            Kept &k = g.s.below;
            if (k.stage == L_OVER && g.screen == PLAY) {
                CHECK(k.end > END_NONE && k.end < ENDS && (k.end != END_PAPER || (k.named && !k.lost)));
                ends++, since = frames, b.places();
                k = Kept();
            }
            CHECK(frames - since < 60000);                                  // nobody is stuck down there
            check();
            if (g.screen == PLAY) {
                g.s.won = 1, g.s.parts = b.was.parts = ALL_PARTS, g.s.seen = (1 << PAGES) - 1, g.s.day = 0.5 / 24, g.s.follower = -1;
                g.place(), g.s.x = Game::centre(TOWER_DOOR.x), g.s.y = Game::centre(TOWER_DOOR.y);
                b.press(&Pad::cross);
                if (g.screen == TALK && !low.mode) g.leave();
            } else if (roll(900) == 0) {                                    // the power goes
                g.save();
                Saved again;
                CHECK(g.load(again) && textOf(again.below) == textOf(k));
                g.s = again, low = Below(), g.c = Conversation(), g.screen = PLAY;
            } else if (roll(60) == 0) {
                Pad p = {};
                const int what = roll(9);
                p.cross = what == 0, p.circle = what == 1, p.square = what == 2, p.triangle = what == 3, p.options = what == 4;
                p.up = what == 5, p.down = what == 6, p.left = what == 7, p.right = what == 8;
                b.frame(p), b.frame();
            } else if (g.screen == BELOW) {
                const std::vector<Fixture> all = low.fixtures(k);
                const int to = roll(4) ? wanted() : roll(all.size());
                if (to < 0 || low.fade > 0) { b.frame(); continue; }
                const int room = low.room, mode = low.mode;
                go(all[to].kind, all[to].kind == K_DOOR || all[to].kind == K_EXIT ? all[to].to : -1, roll(3) > 0);
                if (g.screen == BELOW && low.room == room && low.mode == mode) b.press(&Pad::cross);
            } else if (g.screen == TALK) {
                b.settle();
                const std::vector<Choice> all = g.choices();
                if (g.screen != TALK) continue;
                if (g.c.shown < g.c.line.size() || all.empty()) b.press(&Pad::cross);
                else if (roll(8) == 0) b.press(&Pad::circle);
                else b.pick(all[roll(all.size())].id);
            } else if (g.screen == KEYS) {
                const std::string words = roll(4) ? WORDS[roll(18)] : PAPER[roll(3)];
                if (roll(6) == 0) b.press(&Pad::circle);
                else low.tell(g, words, roll(5) > 0);
                if (g.screen == KEYS) b.press(&Pad::circle);
            } else if (g.screen == PAUSE) b.press(roll(3) ? &Pad::circle : &Pad::cross);
            else { if (g.screen == TITLE) g.choose(I_CONTINUE); b.frame(); }
        }
        return ends;
    }

    void dive(const std::string &way, int end)
    {
        Kept &k = g.s.below;
        const bool lie = way == "lie", truth = way == "truth" || way == "forgot", silent = way == "silent";
        g.keyboard = lie;                                                   // a real keyboard: the typing goes on by itself
        enter();
        for (int i = 0; i < 100; i++) b.frame();
        see("below_stair");
        inspect(K_TALLY);
        use(K_EXIT);
        CHECK(low.room == R_HALL && k.stage == L_HOUSE);
        for (int i = 0; i < 60; i++) b.frame();
        see("below_hall");
        inspect(K_COATS);
        use(K_DOOR, R_KITCHEN), inspect(K_TABLE);
        see("below_kitchen");
        inspect(K_STOVE), inspect(K_MARKS), use(K_EXIT);
        use(K_DOOR, R_PARLOUR), inspect(K_PAINTINGS), inspect(K_CLOCK), inspect(K_CUPBOARD), inspect(K_ARMCHAIR), use(K_EXIT);
        use(K_DOOR, R_PANTRY), inspect(K_JARS), inspect(K_JARS), inspect(K_HATCH), use(K_EXIT);
        use(K_GIRLDOOR);
        CHECK(low.mode == M_GIRL);
        read(), see("below_girl_door");
        pick(L_HELLO), pick(L_WRITE);
        if (way == "spoken") {                                              // reading the answer aloud is a mistake
            read(), g.tell("my name is rosalind");
            CHECK(low.mode == M_PAPER && k.paper[0].empty() && k.said.size());
        }
        for (int i = 0; i < QUESTIONS; i++) {
            CHECK(low.mode == M_PAPER && low.q == i);
            say(PAPER[i]);
            if (way == "spoken" && !i) {                                     // she asks for another one, once
                CHECK(low.q == 0);
                say(PAPER[i]);
            }
            if (i == 1) see("below_paper");
        }
        CHECK(low.mode == M_GIRL && lower(k.paper[2]) == PAPER[2]);
        CHECK((way == "spoken") == !k.believed[0].empty());
        pick(L_GO), pick(L_GO), pick(L_GO);
        CHECK(g.screen == BELOW && k.stage == L_VOICES);
        const auto voice = [&](int q) {
            read();
            CHECK(low.mode == M_VOICE && low.q == q);
            if (q == 0) see("below_voice");
            if (!low.answered) {
                if (truth) pick(L_TRUTH);
                else if (silent) pick(L_SILENT);
                else {
                    say("who is there?");                                   // a question back is no answer
                    CHECK(k.believed[q].empty());
                    say(LIES[q]);
                    if (!low.answered) read(), say(LIES[q]);                // doubted once, by the model or by the game
                }
            }
            read();
            CHECK(low.answered && k.voices >> q & 1);
            pick(L_GO);
        };
        use(K_DOOR, R_PARLOUR), use(K_CUPBOARD), voice(Q_NAME), use(K_EXIT);
        use(K_DOOR, R_PANTRY), use(K_HATCH), voice(Q_FEAR), use(K_EXIT);
        CHECK(low.room == R_HALL);
        Saved half;                                                         // a break in the middle, and on again
        g.save();
        CHECK(g.load(half) && textOf(half.below) == textOf(k));
        use(K_EXIT, R_STAIR), use(K_TOP), voice(Q_REASON), use(K_EXIT);
        CHECK(k.stage == L_TABLE);
        if (lie) for (int i = 0; i < QUESTIONS; i++) CHECK(!k.believed[i].empty() && k.believed[i] != k.paper[i]);
        if (truth) for (int i = 0; i < QUESTIONS; i++) CHECK(k.believed[i] == k.paper[i]);
        use(K_DOOR, R_KITCHEN);
        go(K_TABLE), see("below_waiting");
        b.press(&Pad::cross);
        CHECK(low.mode == M_THING);
        read(), see("below_table");
        pick(L_WHAT), pick(L_WHAT);
        for (int i = 0; i < 3; i++) say(i == 1 ? "nobody would notice, i think" : "i count the stairs when i walk");
        for (int i = 0; i < 12 && !low.answered; i++) {
            read();
            if (low.q == Q_BYE) see("below_table_late"), say("sleep well, see you in the morning");
            else if (truth) pick(L_TRUTH);
            else if (silent) pick(L_SILENT);
            else say(LIES[low.q]);
        }
        read();
        CHECK(low.q == Q_DONE);
        see("below_table_done");
        pick(L_GO);
        CHECK(k.stage == L_LONG);
        use(K_EXIT);
        CHECK(low.room == R_LONG);
        const int lampBefore = k.lamp;
        for (int i = 0; i < 200; i++) { Pad p = {}; p.right = low.ear == 0; b.frame(p); }
        see("below_long");
        for (int i = 0; i < 6000 && low.jolt > 2; i++) { Pad p = {}; p.right = low.ear == 0; b.frame(p); }
        CHECK(low.jolt < 0 && k.doubted & 8);
        for (int i = 0; i < 100; i++) b.frame();
        see("below_dark");
        while (low.jolt < 0.3f) b.frame();
        see("below_turned");
        for (int i = 0; i < 90; i++) b.frame();
        CHECK(low.jolt >= 2);
        go(K_GIRLDOOR);
        CHECK(low.jolt >= 2);                                               // only once
        CHECK(k.lamp == lampBefore);                                        // standing still is enough
        b.press(&Pad::cross);
        CHECK(low.mode == M_TRIAL && k.stage == L_DOOR);
        for (int i = 0; i < QUESTIONS; i++) {
            pick(L_GO), read();
            CHECK(low.step == 1 && low.q == i);
            if (!k.believed[i].empty()) CHECK(holds(g.c.line, k.believed[i]));
            if (i == 1) see("below_trial");
            if (way == "forgot") say("i do not remember");
            else say(PAPER[i]);
            pick(L_GO);
        }
        if (way == "truth") {
            CHECK(low.mode == M_TIE);
            read(), see("below_tie");
            pick(end == END_LEFT ? L_PLEAD : L_SHUT);
        }
        const bool in = way != "forgot" && !(way == "truth" && end == END_LEFT);
        CHECK(k.stage == L_ROOM && k.lost == !in);
        pick(L_GO);
        if (in) {
            CHECK(low.room == R_NURSERY);
            for (int i = 0; i < 50; i++) b.frame();
            see("below_nursery");
            use(K_GIRL);
            CHECK(low.mode == M_ROOM);
            pick(L_GO), say(end == END_PAPER ? "ida" : "anna"), read();
            CHECK(k.named == (end == END_PAPER));
            see("below_named");
            pick(L_GO), pick(L_GO);
            inspect(K_DRAWINGS), inspect(K_BED), use(K_EXIT);
        }
        CHECK(low.room == R_HALL);
        for (int i = 0; i < 40; i++) b.frame();
        inspect(K_COATS);
        use(K_EXIT, R_STAIR);
        CHECK(low.mode == M_CHOICE);
        read(), see("below_choice");
        pick(end == END_PAPER ? L_PAPER : end == END_NAME ? L_NAME : L_LEAVE);
        for (int i = 0; i < low.endPages(); i++) {
            CHECK(low.mode == M_END && low.page == i);
            read();
            static const char *const NAMES[] = {"below_end0", "below_end1", "below_end2", "below_end3", "below_end4"};
            see(NAMES[i]);
            pick(L_GO);
        }
        CHECK(g.screen == PLAY && !low.on && k.stage == L_OVER && k.end == end && g.hour() > 6);
        b.places();
        CHECK(low.girlUp(g) == (end != END_LEFT));
        if (end != END_LEFT) {
            CHECK(g.world.walkable(IDA_AT.x, IDA_AT.y));
            for (int i = 0; i < 4000 && !g.near_(IDA_AT, 14); i++) b.walkTick({IDA_AT.x, IDA_AT.y + 1});
            see("below_morning");
            b.press(&Pad::cross);
            if (low.mode == M_IDA) read(), see("below_ida"), pick(L_GO);
            CHECK(g.screen == PLAY || g.screen == TALK);
        }
        Saved after;
        g.save();
        CHECK(g.load(after) && after.below.stage == L_OVER && after.below.end == end);
    }
};
constexpr const char *Diver::PAPER[QUESTIONS];
constexpr const char *Diver::LIES[QUESTIONS];
