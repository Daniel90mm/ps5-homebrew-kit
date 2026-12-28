// What people say, what you can answer, and the menus over the island in light: one look, at the TV's own 1920 x 1080.
// The game's own drawing (view.h) leaves these out when View::pages is set, and keeps the journal, the stamps and the rooms below.
// Quiet on purpose: one dark green for every panel, cream to read, amber only for what the buttons touch. Everything stays
// 96 pixels from the sides of the TV and 54 from the top and bottom.
#pragma once
#include "view.h"                    // the game's: names, choices, hints
#include "letters.h"

namespace light {

struct Pages {
    enum : uint32_t { PANEL = 0xE80E1F1B, FIELD = 0xFF17322B, ROW = 0xFF24493E, HAIR = 0xFF2C5447, CREAM = 0xFFF4ECD9, SOFT = 0xFFD8CDB4,
        MUTED = 0xFFA3BEB0, AMBER = 0xFFFF9B52, YELLOW = 0xFFFFD76A, RED = 0xFFF0605A, NIGHT = 0xFF0E1F1B, NOTHING_ = 0 };
    enum { LEFT = 96, TOP = 54, RIGHT = 1920 - LEFT, BOTTOM = 1080 - TOP, ROUND = 16, STEP = 50, TALK_X = 240, TALK_W = 1440, PAD = 44, MOST_LINES = 40 };
    typedef isle::Game Game;
    typedef const std::string &Text;
    Letters to;

    void open() { to.open(); }

    template <class Ready> void draw(const Game &g, uint32_t *page, Ready ready)
    {
        to.begin();
        if (isle::View::written(g)) screen(g);               // the rest is the game's own drawing
        to.paint(page, ready);
    }

private:
    void screen(const Game &g)
    {
        using namespace isle;
        switch (g.screen) {
        case TITLE: title(g); break;
        case INTRO: intro(g); break;
        case PLAY:
            hud(g);
            if (g.aloud.stage) heard(g, TALK_X, BOTTOM - 196, TALK_W, true); else news(g);
            break;
        case TALK: talk(g); break;
        case KEYS:
            if (g.keyboard) { talk(g); break; }
            asked(g);
            if (g.aloud.stage) heard(g, TALK_X, BOTTOM - 196, TALK_W, true); else keys(g);
            break;
        case KEEPER_: menu(g, "The lamp is ready. Somebody has to mind it.", 860); break;
        case PAUSE: menu(g, "Paused", 600); break;
        case ENDING: ending(g); break;
        default: break;
        }
    }

    // ---- Pieces ----
    void panel(float x, float y, float w, float h) { to.box(x, y, w, h, ROUND, PANEL); }
    static uint32_t faint(uint32_t color, float much) { return (color & 0xffffff) | (uint32_t)(g_sat(much) * (color >> 24) + 0.5f) << 24; }
    // A button as it looks on the controller, or the name of a key. y: the baseline of the words beside it. Returns its width.
    float key(Text name, float x, float y)
    {
        static const struct { const char *name; Sign sign; } SIGNS_[] = {{"X", CROSS}, {"O", CIRCLE}, {"SQUARE", SQUARE}, {"TRIANGLE", TRIANGLE}};
        const float middle = y - 10;
        for (const auto &s : SIGNS_)
            if (name == s.name) { to.sign(DISC, x + 20, middle, 40, ROW), to.sign(s.sign, x + 20, s.sign == TRIANGLE ? middle - 2 : middle, 20, AMBER); return 40; }
        const float w = to.width(name, SMALL) + 24;
        to.box(x, middle - 20, w, 40, 10, ROW), to.text(name, x + 12, y, SMALL, AMBER);
        return w;
    }
    float prompt(Text name, Text words, float x, float y, uint32_t color = MUTED) { const float w = key(name, x, y) + 12; return w + to.text(words, x + w, y, SMALL, color); }
    float wide(Text name, Text words) { to.dry = true; const float w = prompt(name, words, 0, 0); to.dry = false; return w; }
    // One line of the game's own hints: "SQUARE  send Kiko for it" is a button and what it does.
    static bool split(Text s, std::string &name, std::string &words)
    {
        const size_t at = s.find("  ");
        name = at == std::string::npos ? "" : s.substr(0, at), words = at == std::string::npos ? s : s.substr(at + 2);
        return !name.empty();
    }
    // Lines of s from line 'skip', at most 'most', centred on 'middle' or from x; the letters after 'shown' are not there yet.
    void lines(Text s, const Letters::Line *l, int n, float x, float y, Size size, float step, uint32_t color, float shown = 1e9f)
    {
        for (int i = 0; i < n; i++) to.letters(s, l[i].from, l[i].to, x, y + i * step, size, [=](int at) { return faint(color, (shown - at) / 3); });
    }
    void middle(Text s, float x, float y, Size size, uint32_t color) { to.text(s, x - to.width(s, size) / 2, y, size, color); }

    void rows(const std::vector<isle::Choice> &all, int at, float x, float y, float w, int most)
    {
        const int n = (int)all.size(), from = std::max(0, std::min(at - most / 2, n - most));
        for (int i = from; i < std::min(n, from + most); i++) {
            const isle::Choice &c = all[i];
            const float top = y + (i - from) * STEP, base = top + 35;
            const bool here = i == at;
            if (here) to.box(x, top, w, STEP - 2, 10, ROW), to.sign(CROSS, x + 27, top + 24, 20, AMBER);
            float end = x + 56 + to.text(c.label, x + 56, base, BODY, here ? CREAM : c.heard == 2 ? MUTED : SOFT) + 20;
            if (c.heard == 2) to.sign(TICK, end + 11, top + 25, 22, MUTED);
            else if (c.heard) to.text(c.heard == 1 ? "try again" : "new", end, base, SMALL, c.heard == 1 ? AMBER : YELLOW);
        }
        if (from > 0) to.sign(UP, x + w - 28, y + 24, 20, AMBER);
        if (from + most < n) to.sign(DOWN, x + w - 28, y + (most - 1) * STEP + 24, 20, AMBER);
    }

    // ---- Talking ----
    void name(const Game &g, float x, float y, float right)
    {
        using namespace isle;
        const Conversation &c = g.c;
        const std::string who = c.fake ? NAME[c.who] : capital(g.called(c.who)), trade = c.fake ? "not sure" : who == NAME[c.who] ? TRADE[c.who] : "";
        x += to.text(who, x, y, LINE, YELLOW) + 18;
        x += to.text(trade, x, y, SMALL, MUTED) + 22;
        if (!c.result.empty() && !c.waiting) to.text(c.result, x, y, SMALL, AMBER);
        const int hearts = g.s.mood[c.who];                  // how they feel about you
        for (int i = 0; i < 5 && c.who < FOLK && !c.fake; i++) to.sign(HEART, right - 13 - (4 - i) * 34, y - 12, 26, i < abs(hearts) ? hearts > 0 ? AMBER : RED : HAIR);
    }
    // The last 'most' lines that have been said so far.
    void said(const Game &g, Text line, const Letters::Line *l, int n, int most, float x, float y)
    {
        const isle::Conversation &c = g.c;
        if (c.called && c.you.empty() && line.empty()) {     // your words on the way began this talk: nobody has spoken yet
            to.text(isle::capital(g.called(c.who)) + " listens", x, y, LINE, MUTED);
            return;
        }
        if (c.waiting && line.empty()) {
            x += to.text(isle::capital(g.called(c.who)) + " is thinking", x, y, LINE, MUTED) + 16;
            for (int i = 0; i < 3; i++) to.sign(DISC, x + i * 20, y - 6, 9, (int)(g.time * 3) % 3 == i ? AMBER : HAIR);
            return;
        }
        int last = 0;
        while (last + 1 < n && l[last + 1].from < c.shown) last++;
        const int skip = std::max(0, last + 1 - most);
        lines(line, l + skip, std::min(n - skip, most), x, y, LINE, 54, CREAM, c.shown);
    }
    void talk(const Game &g)
    {
        using namespace isle;
        const Conversation &c = g.c;
        const float x = TALK_X + PAD, w = TALK_W - 2 * PAD;
        const std::string line = buttons(g, c.line);
        Letters::Line l[MOST_LINES];
        const int n = std::min<int>(to.wrap(line, LINE, w, l, MOST_LINES), MOST_LINES), high = std::max(2, std::min(4, n));
        const float below = 3 * STEP + 22, top = BOTTOM - below - 38 - high * 54 - 72;
        panel(TALK_X, top, TALK_W, BOTTOM - top);
        name(g, x, top + 58, x + w);
        // Your own last words, and the tune in them, beside the head and not over it.
        if (!c.you.empty()) {
            Letters::Line own[8];                            // spoken words are long: the box grows upwards, all of them are there
            const int k = std::min(8, to.wrap(c.you, SMALL, to.even(c.you, SMALL, 560), own, 8));
            float wide_ = 0;
            for (int i = 0; i < k; i++) wide_ = std::max(wide_, to.width(c.you, SMALL, own[i].from, own[i].to));
            const float h = k * 40 + 28, left = TALK_X + TALK_W - wide_ - 56, y = top - 14 - h;
            panel(left, y, wide_ + 56, h);
            const float now = c.sung;
            for (int i = 0; i < k; i++)
                to.letters(c.you, own[i].from, own[i].to, left + 28, y + 43 + i * 40, SMALL, [=](int at) { return now < 0 ? SOFT : at > now ? 0xFF5F8272 : at > now - 4 ? AMBER : SOFT; });
        }
        const float answers = BOTTOM - below;
        to.box(x, answers - 14, w, 2, 0, HAIR);
        if (g.aloud.stage) heard(g, x - 14, answers, w + 28, false);
        else if (g.screen == KEYS) {                         // a real keyboard
            if (!c.next.empty() && c.typed.empty()) later(g, x, answers + 36, w, 3);
            else typed(g, x, answers + 36, w, 2);
            if (!c.waiting) { const float a = prompt("Enter", "say it", x, answers + 138); prompt("Esc", "the choices", x + a + 40, answers + 138); }
        } else {
            const std::vector<Choice> all = g.choices();
            if (!all.empty()) rows(all, std::min<int>(c.cursor, (int)all.size() - 1), x - 14, answers, w + 28, 3);
            else if (!c.next.empty()) later(g, x, answers + 36, w, 3);
            else prompt(g.keyboard ? "Esc" : "O", "leave", x, answers + 36);
        }
        said(g, line, l, n, high, x, top + 122);             // last, so that a new letter changes nothing else in the list
    }
    // What waits to be said, after its label. Of a very long one the beginning goes, never the label or the newest words.
    void later(const Game &g, float x, float y, float w, int most)
    {
        const std::string label = "You will say: ";
        std::string s = g.c.next;
        while (to.wrap(label + s, SMALL, w, nullptr, 0) > most) {
            const size_t at = s.find(' ', 4);
            if (at == std::string::npos) break;
            s = "..." + s.substr(at + 1);
        }
        fitted(label + s, x, y, w, 46, MUTED, most);
    }
    // A long text in little room: smaller letters when two lines are not enough, at most 'most' lines, and its end, the newest, is
    // never cut away. y, step: for the larger letters. Returns how many lines it wrote.
    int fitted(Text s, float x, float y, float w, float step, uint32_t color, int most)
    {
        const bool small = to.wrap(s, BODY, w, nullptr, 0) > 2;
        const Size size = small ? SMALL : BODY;
        Letters::Line l[MOST_LINES];
        const int n = std::min<int>(to.wrap(s, size, w, l, MOST_LINES), MOST_LINES), skip = std::max(0, n - most);
        lines(s, l + skip, n - skip, x, n - skip > 2 ? y - 10 : y, size, small ? 34 : step, color);    // three lines begin higher
        return n - skip;
    }
    // What you have typed, its last lines, and where the next letter comes.
    void typed(const Game &g, float x, float y, float w, int most)
    {
        const std::string &s = g.c.typed;
        Letters::Line l[MOST_LINES];
        const int n = std::min<int>(to.wrap(s, BODY, w - 8, l, MOST_LINES), MOST_LINES), skip = std::max(0, n - most), k = n - skip;
        lines(s, l + skip, k, x, y, BODY, 46, CREAM);
        const float end = k ? to.width(s, BODY, l[n - 1].from, (int)s.size()) : 0;
        to.box(x + end + 3, y + std::max(0, k - 1) * 46 - 28, 3, 36, 0, (int)(g.time * 2) % 2 ? AMBER : NOTHING_);
    }

    // The letters on the screen: who you talk with above, the letters below, the face between them.
    void asked(const Game &g)
    {
        const std::string line = isle::buttons(g, g.c.line);
        const float x = TALK_X + PAD, w = TALK_W - 2 * PAD;
        Letters::Line l[MOST_LINES];
        const int n = std::min<int>(to.wrap(line, LINE, w, l, MOST_LINES), MOST_LINES), high = std::max(1, std::min(2, n));
        panel(TALK_X, TOP, TALK_W, 84 + high * 54);
        name(g, x, TOP + 52, x + w), said(g, line, l, n, high, x, TOP + 112);
    }
    void keys(const Game &g)
    {
        using namespace isle;
        enum { KEY_W = 92, KEY_H = 54, GAP = 10, W = 10 * KEY_W + 9 * GAP, H = 100 + 5 * (KEY_H + GAP) + 62 };
        const Conversation &c = g.c;
        const float x = (1920 - W) / 2, y = BOTTOM - H - 24;
        panel(x - 36, y - 24, W + 72, H + 48);
        to.box(x, y, W, 100, 10, FIELD);
        if (!c.next.empty() && c.typed.empty()) later(g, x + 20, y + 40, W - 40, 2); else typed(g, x + 20, y + 40, W - 40, 2);
        const auto one = [&](Text s, float left, float top, float w, bool at) {
            to.box(left, top, w, KEY_H, 10, at ? AMBER : FIELD), middle(s, left + w / 2, top + 37, BODY, at ? NIGHT : CREAM);
        };
        for (int row = 0; row < 4; row++)
            for (int i = 0; i < 10; i++) one(std::string(1, KEYBOARD[row][i]), x + i * (KEY_W + GAP), y + 114 + row * (KEY_H + GAP), KEY_W, c.ky == row && c.kx == i);
        static const char *const WORDS_[3] = {"space", "delete", "send"};
        const float w = (W - 2 * GAP) / 3.0f;
        for (int i = 0; i < 3; i++) one(WORDS_[i], x + i * (w + GAP), y + 114 + 4 * (KEY_H + GAP), w, c.ky == 4 && c.kx == i);
        static const char *const HELP[][2] = {{"X", "type"}, {"SQUARE", "delete"}, {"TRIANGLE", "space"}, {"R2", "send"}, {"O", "back"}};
        float all = -44;
        for (const auto &h : HELP) all += wide(h[0], h[1]) + 44;
        float at = (1920 - all) / 2;
        for (const auto &h : HELP) at += prompt(!c.next.empty() && c.typed.empty() && h[0][0] == 'S' ? "SQUARE" : h[0], !c.next.empty() && c.typed.empty() && h[0][0] == 'S' ? "change it" : h[1], at, y + H - 4) + 44;
    }

    // You talk into the microphone: in the place of the choices, or in a panel of its own.
    void heard(const Game &g, float x, float y, float w, bool own)
    {
        using namespace isle;
        const Aloud &a = g.aloud;
        if (own) panel(x, y, w, 196), y += 24;
        x += own ? PAD : 14, w -= own ? 2 * PAD : 28;
        if (a.stage == Aloud::LISTENS) {
            to.sign(DISC, x + 12, y + 26, 22, (int)(g.time * 3) % 2 ? RED : 0xFF8A3B38);
            const float at = x + 40 + to.text("Listening", x + 40, y + 38, BODY, CREAM) + 32, room = x + w - at;
            to.box(at, y + 22, room, 10, 5, ROW), to.box(at, y + 22, std::max(10.0f, room * std::min(1.0f, sqrtf(a.level))), 10, 5, AMBER);
            if (g.screen == PLAY) to.text(View::listener(g), x, y + 79, SMALL, SOFT);    // on your way: who turns to you
            const float foot = g.screen == PLAY ? y + 130 : y + 118;    // lower when the line above is there
            const float k = prompt("L2", "let go when you are done", x, foot);
            prompt("O", "cancel", x + k + 44, foot);
        } else if (a.stage == Aloud::WORKS) {
            const float at = x + to.text("Listening back", x, y + 38, BODY, MUTED) + 18;
            for (int i = 0; i < 3; i++) to.sign(DISC, at + i * 20, y + 33, 9, (int)(g.time * 4) % 3 == i ? AMBER : HAIR);
        } else {
            const float foot = fitted(a.words, x, y + 38, w, 44, CREAM, 3) > 2 ? y + 140 : y + 128;
            if (a.stage == Aloud::SORRY) return;
            float at = x + prompt("X", "say it", x, foot) + 44;
            at += prompt("O", "cancel", at, foot) + 44;
            at += prompt("SQUARE", "change it", at, foot) + 44;
            const float room = x + w - at;                   // how long you may still change your mind
            to.box(at, foot - 13, room, 6, 3, ROW), to.box(at, foot - 13, room * std::max(0.0f, 1 - a.time / Aloud::LET_SEE), 6, 3, AMBER);
        }
    }

    // ---- Walking ----
    void hud(const Game &g)
    {
        using namespace isle;
        const Saved &s = g.s;
        static const Sign SIGNS_[3] = {LENS_, GEAR_, DROP};
        panel(LEFT, TOP, 188, 64);
        for (int i = 0; i < 3; i++) to.sign(SIGNS_[i], LEFT + 38 + i * 56, TOP + 32, 38, s.parts & 1 << i ? YELLOW : 0xFF3C6556);
        char when[32];
        snprintf(when, sizeof when, "%02d:%02d", (int)g.hour(), (int)(g.hour() * 6) % 6 * 10);
        panel(RIGHT - 132, TOP, 132, 64), middle(when, RIGHT - 66, TOP + 45, BODY, g.dark() ? MUTED : CREAM);
        std::string bag;
        if (s.shells) bag += "shells " + std::to_string(s.shells) + ", ";
        if (s.twine) bag += "twine, ";
        if (s.cog) bag += "cog, ";
        if (s.fish) bag += "fish, ";
        if (bag.empty()) return;
        bag.resize(bag.size() - 2);
        panel(LEFT + 200, TOP, to.width(bag, SMALL) + 48, 64), to.text(bag, LEFT + 224, TOP + 43, SMALL, SOFT);
    }
    // One message at a time, always in this place: the longer news first, then short notes, then the button that helps.
    void news(const Game &g)
    {
        const bool card = !g.cards.empty();
        if (card || (g.noticeTime > 0 && !g.notice.empty())) {
            const std::string &s = card ? g.cards[0] : g.notice;
            Letters::Line l[4];
            const float room = to.even(s, BODY, 1000);
            const int n = std::min(4, to.wrap(s, BODY, room, l, 4));
            const float w = (n > 1 ? room : to.width(s, BODY)) + 2 * PAD, h = n * 48 + 40, x = (1920 - w) / 2;
            panel(x, BOTTOM - h, w, h), lines(s, l, n, x + PAD, BOTTOM - h + 55, BODY, 48, card && g.dead() ? 0xFFFFB4AC : CREAM);
            return;
        }
        std::string name, words;
        const bool button = split(isle::buttons(g, isle::hint(g)), name, words);
        if (words.empty()) return;
        const float w = button ? wide(name, words) : to.width(words, SMALL), x = (1920 - w) / 2;
        panel(x - 24, BOTTOM - 64, w + 48, 64);
        if (button) prompt(name, words, x, BOTTOM - 22, CREAM); else to.text(words, x, BOTTOM - 22, SMALL, CREAM);
    }

    // ---- Menus ----
    void menu(const Game &g, Text head, float w)
    {
        const std::vector<isle::Choice> all = g.choices();
        const float h = 112 + all.size() * STEP + 84, x = (1920 - w) / 2, y = (1080 - h) / 2;
        const bool pause = g.screen == isle::PAUSE;
        panel(x, y, w, h);
        if (pause) to.text(head, x + PAD, y + 76, HEAD, CREAM); else to.text(head, x + PAD, y + 70, BODY, CREAM);
        rows(all, std::min<int>(g.cursor, (int)all.size() - 1), x + PAD - 14, y + 106, w - 2 * PAD + 28, (int)all.size());
        const float base = y + h - 34, a = prompt(g.keyboard ? "Enter" : "X", "choose", x + PAD, base);
        prompt(g.keyboard ? "Esc" : "O", pause ? "go on" : "not yet", x + PAD + a + 40, base);
    }
    void title(const Game &g)
    {
        using namespace isle;
        const float x = 192, w = 760;
        float at = x - 6;
        for (const char *c = "ISLAND"; *c; c++) at += roundf(to.text(std::string(1, *c), at, 300, HUGE_, CREAM)) + 12;   // whole pixels: only these letters are ready
        to.text(g.confirmNew ? "Replace your saved island?" : g.s.won ? "The light was never for the ships." : "The lighthouse is dark.", x, 374, LINE, CREAM);
        const std::vector<Choice> all = g.choices();
        const int sel = std::min<int>(g.cursor, (int)all.size() - 1);
        const float top = 424, foot = top + 22 + all.size() * STEP + 14;
        panel(x, top, w, all.size() * STEP + (g.confirmNew ? 110 : 174));
        rows(all, sel, x + 22, top + 22, w - 44, (int)all.size());
        const std::string yes = g.keyboard ? "Enter" : "X", no = g.keyboard ? "Esc" : "O";
        if (g.confirmNew) { const float a = prompt(yes, "choose", x + 36, foot + 42); prompt(no, "cancel", x + 76 + a, foot + 42); return; }
        to.box(x + 36, foot, w - 72, 2, 0, HAIR);
        const std::string about = g.selectedMode == MODE_DAILY ? std::string("Seed ") + formatDailyKey(g.dailyOverride > 0 ? g.dailyOverride : currentDailyKey()) + ". Shared weather, fish and moods." : MODE_INFO[g.selectedMode].shortDesc;
        to.text(about, x + 36, foot + 44, SMALL, SOFT);     // the longest of them fits
        const float a = prompt(yes, "choose", x + 36, foot + 108);
        prompt("< >", "mode", x + 76 + a, foot + 108);
    }
    // A teller's words at the foot of a scene.
    void told(Text name, Text words, Text one, Text two, Text key1, Text key2)
    {
        const float x = TALK_X + PAD, w = TALK_W - 2 * PAD;
        Letters::Line l[3];
        const int n = std::min(3, to.wrap(words, LINE, w, l, 3)), head = name.empty() ? 0 : 52;
        const float h = 40 + head + std::max(2, n) * 54 + 62, y = BOTTOM - h;
        panel(TALK_X, y, TALK_W, h);
        if (head) to.text(name, x, y + 56, BODY, YELLOW);
        lines(words, l, n, x, y + 62 + head, LINE, 54, CREAM);
        float at = x + w - wide(key1, one) - (two.empty() ? 0 : wide(key2, two) + 40);
        at += prompt(key1, one, at, BOTTOM - 28) + 40;
        if (!two.empty()) prompt(key2, two, at, BOTTOM - 28);
    }
    void intro(const Game &g)
    {
        using namespace isle;
        const Coming &c = COMING[std::min(g.page, INTROS - 1)];
        // A teller has no name above the words. The parrot has none either until he has said it.
        told(c.voice == TELLS ? "" : c.voice == SKIPPER ? "The skipper" : c.scene == AT_KIKO ? "The parrot" : "Kiko",
             c.two[0] ? std::string(c.one) + " " + c.two : c.one, "go on", "skip", g.keyboard ? "Enter" : "X", g.keyboard ? "Esc" : "O");
    }
    void ending(const Game &g)
    {
        std::string one, two;
        isle::View::lastWords(g, one, two);
        told("", one + " " + two, g.page == 2 ? "the end" : "go on", "", g.keyboard ? "Enter" : "X", "");
    }
};

}  // namespace light
