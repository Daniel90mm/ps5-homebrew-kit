// The rules of the chapter under the lighthouse (below.h). Included at the end of game.h.
#pragma once
#include "game.h"

namespace isle {

inline bool Below::open(const Game &g) const { return g.s.won && g.s.seen == (1 << PAGES) - 1 && g.late() && g.s.below.stage < L_OVER; }

inline bool Below::enter(Game &g)
{
    Kept &k = g.s.below;
    if (!open(g)) {
        if (k.stage == L_OVER && g.late())
            g.note(k.end == END_PAPER ? "Under the floor somebody spells out loud, and gets nowhere." : k.end == END_NAME ? "Eleven steps down there's a wall. It says your name, politely."
                   : "Eleven steps down there's a wall. Behind it a table's being laid.");
        else if (g.late() && k.stage < L_OVER) {
            int left = 0;
            for (int i = 0; i < PAGES; i++) left += !(g.s.seen >> i & 1);
            g.note("Somebody hums under the floor. " + std::to_string(left) + (left == 1 ? " torn page" : " torn pages") + " still out in the dark.");
        }
        else return false;
        return true;
    }
    *this = Below();
    on = true;
    if (k.stage < L_STAIR) k.stage = L_STAIR;
    if (k.stage == L_DOOR) k.stage = L_LONG;    // she asks from the start
    if (k.stage == L_STAIR) place(g, R_STAIR, 38, 26), g.note("Kiko stops at the door. \"Somebody has to count who comes up.\"");
    else if (k.stage == L_LONG) place(g, R_LONG, 24, 30);
    else if (k.stage == L_ROOM && !k.lost) place(g, R_NURSERY, 83, 76);
    else place(g, R_HALL, 40, 34), g.note("The house has kept your place.");
    g.screen = BELOW;
    g.save();
    return true;
}

inline void Below::leave(Game &g)  // back on the island, as if from the tower door
{
    on = false, mode = M_NONE;
    g.screen = PLAY;
}

inline void Below::place(Game &g, int to, float tx, float ty)
{
    room = to, x = tx, y = ty, fade = 1, moving = false, ear = 0, earIn = 5, heardFor = 0, doors++;
    echoes.clear();
    shade = std::min(x + 120, 900.0f);
    const Kept &k = g.s.below;
    if (to != R_HALL) return;
    if (k.stage == L_STAIR) g.s.below.stage = L_HOUSE, g.note("A hall, with a carpet. You're ninety-one steps under the sea."), g.save();
    else if (k.stage == L_VOICES && !told) told = true, g.note("Three people are calling, softly, from three different places.");
    else if (k.stage == L_VOICES && k.voices) g.note("The doors aren't where they were.");
    else if (k.stage == L_TABLE) g.note("In the kitchen somebody pulls out a chair.");
}

// What stands where. The house is not the same when you come back.
inline std::vector<Fixture> Below::fixtures(const Kept &k) const
{
    std::vector<Fixture> f;
    const auto add = [&](int kind, int fx, int fy, int w = 0, int h = 0, int to = 0, int tx = 0, int ty = 0) { f.push_back({kind, fx, fy, w, h, to, tx, ty}); };
    if (room == R_STAIR) {
        add(K_TOP, 38, 0), add(K_TALLY, 6, 372);
        add(K_EXIT, 38, FLOOR[R_STAIR].h, 0, 0, R_HALL, 20, 34);
    } else if (room == R_HALL) {
        static const int SLOT[3] = {74, 150, 352};
        int turn = 0;
        for (int i = 0; i < 3; i++) turn += k.stage == L_VOICES && (k.voices >> i & 1);
        add(K_EXIT, 0, 34, 0, 0, R_STAIR, 38, FLOOR[R_STAIR].h - 14);
        add(K_DOOR, SLOT[turn % 3], 0, 0, 0, R_KITCHEN, 112, 110);
        add(K_DOOR, SLOT[(turn + 1) % 3], 0, 0, 0, R_PARLOUR, 112, 92);
        add(K_DOOR, SLOT[(turn + 2) % 3], 0, 0, 0, R_PANTRY, 75, 80);
        add(K_COATS, 210, 0), add(K_GIRLDOOR, 280, 0);
        if (k.stage == L_ROOM) add(K_COPY, 112, 0);
    } else if (room == R_KITCHEN) {
        add(K_TABLE, 112, 34, 84, 34), add(K_STOVE, 30, 0, 36, 10), add(K_MARKS, 190, 0);
        add(K_EXIT, 112, FLOOR[room].h, 0, 0, k.stage == L_LONG ? R_LONG : R_HALL, k.stage == L_LONG ? 24 : 150, k.stage == L_LONG ? 30 : 14);
    } else if (room == R_PARLOUR) {
        add(K_PAINTINGS, 84, 0), add(K_CUPBOARD, 186, 0), add(K_CLOCK, 18, 0, 16, 8), add(K_ARMCHAIR, k.voices ? 176 : 60, k.voices ? 22 : 48, 24, 14);
        add(K_EXIT, 112, FLOOR[room].h, 0, 0, R_HALL, 200, 14);
    } else if (room == R_PANTRY) {
        add(K_JARS, 40, 0, 56, 8), add(K_HATCH, 116, 40);
        add(K_EXIT, 75, FLOOR[room].h, 0, 0, R_HALL, 340, 14);
    } else if (room == R_LONG) {
        for (int i = 0; i < 9; i++) add(K_FALSEDOOR, 80 + i * 92, 0);
        add(K_GIRLDOOR, 940, 0);
    } else {
        add(K_BED, 34, 0, 40, 30), add(K_DRAWINGS, 100, 0), add(K_GIRL, 110, 34, 10, 5);
        add(K_EXIT, 83, FLOOR[room].h, 0, 0, R_HALL, 280, 14);
    }
    return f;
}

inline bool Below::free_(const Kept &k, float px, float py) const
{
    if (px < 6 || py < 5 || px > FLOOR[room].w - 6 || py > FLOOR[room].h - 3) return false;
    for (const Fixture &f : fixtures(k))
        if (f.w && px > f.x - f.w / 2 - 4 && px < f.x + f.w / 2 + 4 && py > f.y - 2 && py < f.y + f.h + 3) return false;
    return true;
}

inline int Below::near_(const Kept &k) const  // the fixture in reach, or -1
{
    const std::vector<Fixture> all = fixtures(k);
    int best = -1;
    float least = 24;
    for (size_t i = 0; i < all.size(); i++) {
        const Fixture &f = all[i];
        const float dx = std::max(0.0f, fabsf(x - f.x) - f.w / 2), dy = std::max({0.0f, f.y - y, y - (f.y + f.h)});
        const float d = hypotf(dx, dy) + (f.kind == K_EXIT ? 5 : 0);
        if (d < least) least = d, best = (int)i;
    }
    return best;
}

inline std::string Below::goal(const Kept &k) const
{
    switch (k.stage) {
    case L_STAIR: return "Down. There's nothing else here but up.";
    case L_HOUSE: return "There's light under one of the doors, low down.";
    case L_VOICES: return "Parlour, pantry, stair: three people are calling.";
    case L_TABLE: return "Somebody is sitting in the kitchen, waiting to be asked.";
    case L_LONG: return "Bring her the handle. When the breathing stops, stand still.";
    case L_ROOM: return k.lost ? "The stair is at the end of the hall." : "She's waiting in her room. Then the stair.";
    }
    return "Up.";
}

// ---- Walking about ----
inline bool Below::frame(Game &g, const Pad &p, const Pad &tap, float dt)
{
    if (!on || g.screen != BELOW) return false;
    Kept &k = g.s.below;
    sway += dt;
    if (jolt < 2) {                             // your feet will not go; the dark does the rest
        const bool before_ = jolt < 1;
        jolt += dt, moving = false, ear = 2;
        if (before_ && jolt >= 1) shade = 900, x = std::max(6.0f, x - 60);
        if (jolt >= 2) ear = 0, earIn = 6, g.note("Your lamp's burning again. You're further back than you were, and there's nobody in front of you.");
        return true;
    }
    if (fade > 0) { fade -= dt * 1.6f; moving = false; return true; }
    float dx = (p.right ? 1.0f : 0) - (p.left ? 1.0f : 0), dy = (p.down ? 1.0f : 0) - (p.up ? 1.0f : 0);
    if (fabsf(p.x) > 0.25f) dx = p.x;
    if (fabsf(p.y) > 0.25f) dy = p.y;
    const float length = hypotf(dx, dy);
    if (length > 1) dx /= length, dy /= length;
    const bool was = moving;
    const float px = x, py = y;
    if (length > 0) {
        face = fabsf(dx) > fabsf(dy) ? (dx < 0 ? 2 : 3) : dy < 0 ? 1 : 0;
        const float pace = p.run ? 96 : 54;
        if (free_(k, x + dx * pace * dt, y)) x += dx * pace * dt;
        if (free_(k, x, y + dy * pace * dt)) y += dy * pace * dt;
    }
    const float went = hypotf(x - px, y - py);
    moving = went > 0.01f, running = moving && p.run;
    if (moving) {
        stride += dt * (running ? 13 : 8);
        if ((walked += went) > 22) {
            walked = 0, steps++;
            if (k.stage >= L_TABLE) echoes.push_back(0.34f);
        }
    } else if (was && k.stage >= L_HOUSE && room != R_NURSERY) {    // it is late in stopping: first now and then, later always, and by one step more
        if (k.stage > L_HOUSE || ++stops % 4 == 0) echoes.push_back(0.55f);
        if (k.stage > L_HOUSE) echoes.push_back(1.05f);
    }
    for (float &e : echoes) e -= dt;
    while (!echoes.empty() && echoes[0] <= 0) echoes.erase(echoes.begin()), others++;
    listen(g, dt);
    if (g.screen != BELOW) return true;
    if (tap.cross) touch(g);
    else if (tap.triangle) g.note(goal(k));
    else if (tap.options || tap.circle) g.screen = PAUSE, g.cursor = 0;
    return true;
}

inline void Below::listen(Game &g, float dt)
{
    Kept &k = g.s.below;
    if (room == R_LONG) {
        if (x > 640 && !(k.doubted & 8)) {      // you have got used to it by now
            k.doubted |= 8, jolt = -5, echoes.clear(), moving = false;
            g.noticeTime = 0;
            g.save();
            return;
        }
        shade = std::min(900.0f, std::max(shade, x + 96 + 20 * sinf(sway * 0.4f)));
        if (x > 860) ear = 0;
        else if ((earIn -= running && !ear ? dt * 2.2f : dt) <= 0) {
            ear = (ear + 1) % 3;
            earIn = ear == 0 ? 3.4f + g.roll() % 25 / 10.0f : ear == 1 ? 1.1f : 2.6f;
            if (ear == 1) g.note("The breathing has stopped.");
        }
        const bool noisy = g.micNoise > 0.45f;
        heardFor = (moving || noisy) && (ear == 2 || (ear == 1 && (running || noisy) && earIn < 0.5f)) ? heardFor + dt : 0;   // running or breathing loud carries further
        if (heardFor > 0.2f) {
            ear = 0, earIn = 4, heardFor = 0, moving = false;
            g.note(noisy ? "\"I heard you,\" says somebody, with your mouth." : "\"There you are,\" says somebody, with your mouth.");
            dim(g);
        }
        return;
    }
    if (k.stage < L_VOICES || k.stage == L_ROOM || k.said.empty() || room == R_STAIR || (murmurIn -= dt) > 0) return;
    murmurIn = 24 + g.roll() % 17;               // it practises
    const std::string &one = k.said[g.roll() % k.said.size()];
    g.note("Next door, in your voice: \"" + one.substr(0, 34) + (one.size() > 34 ? "..." : "") + "\"");
}

inline void Below::dim(Game &g)  // the lamp burns lower; in the dark you talk to yourself
{
    Kept &k = g.s.below;
    if (--k.lamp > 0) return;
    k.lamp = 2;
    int i = 0;
    while (i < QUESTIONS && !k.believed[i].empty()) i++;
    if (i == QUESTIONS) for (i = 0; i < QUESTIONS && k.believed[i] == k.paper[i];) i++;
    if (i == QUESTIONS || k.paper[i].empty()) return;
    k.believed[i] = k.paper[i];
    g.note("The lamp's out. In the dark you say it aloud: \"" + k.paper[i].substr(0, 24) + "\"");
}

inline void Below::touch(Game &g)
{
    Kept &k = g.s.below;
    const int at = near_(k);
    if (at < 0) return;
    const Fixture f = fixtures(k)[at];
    switch (f.kind) {
    case K_EXIT: case K_DOOR:
        if (room == R_HALL && f.to == R_STAIR && k.stage == L_ROOM) {
            mode = M_CHOICE, g.c = Conversation(), g.screen = TALK;
            speak(g, "", k.lost ? TOLL_LOST : TOLL);
            return;
        }
        if (room == R_NURSERY && !step) { look(g, "\"Don't go yet,\" she whispers. \"You've only just come.\""); return; }
        place(g, f.to, f.tx, f.ty);
        face = f.kind == K_DOOR ? 1 : 0;
        if (f.to == R_STAIR && k.stage == L_VOICES) g.note("The door at the top is shut. You left it open.");
        break;
    case K_TOP:
        if (k.stage == L_VOICES && !(k.voices & 1 << Q_REASON)) voice(g, Q_REASON);
        else if (k.stage > L_HOUSE) look(g, "It's shut, and there's no handle on this side. There was one when you came down.");
        else leave(g), g.note("Kiko counts you. \"One.\"");
        break;
    case K_TALLY: look(g, "Somebody has counted the steps on the wall, in fives. Lower down somebody small has counted them too, and got one more."); break;
    case K_COATS:
        look(g, k.stage < L_LONG ? "Six coats. The smallest is yellow, and there's a name in the collar, sewn in red thread by somebody who took their time: Ida."
                                 : "Seven coats now, and the seventh is yours. You're wearing yours. In the small yellow one the red thread doesn't say anything.");
        break;
    case K_TABLE:
        if (k.stage == L_TABLE) {
            mode = M_THING, turns = 0, tabled = 0, asks = 0, answered = false, pending = -1, q = -1;
            g.c = Conversation(), g.screen = TALK;
            speak(g, "", TABLE_OPEN);
        } else look(g, k.stage < L_VOICES ? ((g.s.t.flags & MET_IDA) ? "Four plates, not three like the house by the shop. The soup is hot. Three spoons are clean, the fourth has never been used."
                                                                    : "The table's laid for four, and the soup is hot. One of the spoons has been used, and put back very carefully.")
                       : k.stage == L_VOICES ? "Three of the bowls are empty now. The fourth chair has been pulled out, about as far as you'd pull it out yourself."
                                             : "Four plates. Three have a name scratched into them, over and over, by somebody who can't write. The fourth is clean.");
        break;
    case K_STOVE: look(g, "It's warm, and there's nothing in it, no wood and no ash. The warmth is coming from the wall."); break;
    case K_MARKS:
        look(g, k.stage < L_LONG ? ((g.s.t.flags & MET_IDA) ? "Ida 4, 5, 6. In the house above they stopped at 9. Here they go past your head, without a name, up to the ceiling."
                                                            : "Pencil marks on the door frame. Ida 4. Ida 5. Ida 6. After that they go on without a name, past your shoulder, past your head, up to the ceiling.")
                                 : "Pencil marks on the door frame. 4. 5. 6. There used to be a word in front of the numbers. The newest mark is exactly your height.");
        break;
    case K_CUPBOARD:
        if (k.stage == L_VOICES && !(k.voices & 1 << Q_NAME)) voice(g, Q_NAME);
        else look(g, k.stage < L_VOICES ? "A cupboard without a handle. It's been papered over twice, and both times from the inside." : "The cupboard's open a hand's width. There's nobody in it, and there isn't room for anybody, either.");
        break;
    case K_HATCH:
        if (k.stage == L_VOICES && !(k.voices & 1 << Q_FEAR)) voice(g, Q_FEAR);
        else look(g, k.stage < L_VOICES ? "A hatch in the floor, bolted. The bolt's on this side, thank goodness, and it's worn quite thin." : "The hatch is bolted. It was bolted the whole time somebody was talking to you out of it.");
        break;
    case K_PAINTINGS: {
        const int n = (k.voices & 1) + (k.voices >> 1 & 1) + (k.voices >> 2 & 1);
        look(g, (g.s.t.gone >= 0 && g.s.t.gone < FOLK)
                    ? "Four faces, and a blank frame where you can't remember who goes. The paint's been scraped off, down to the wood."
                    : !n ? "Mira, Otto, Bea, Sten and Pip, painted by somebody who's fond of them. Whoever it was hasn't done the eyes yet."
                : n == 1 ? "The eyes are done now. They're very good. They're looking at the empty place on the wall next to Pip."
                         : "There's a sixth picture, and the paint's still wet. It's got your coat on. The face is only a pencil line, with a question mark.");
        break;
    }
    case K_CLOCK: look(g, "The clock ticks when you move. You stand still for a bit, and so does the clock, and then it ticks once, by itself."); break;
    case K_ARMCHAIR: look(g, k.voices ? "The armchair's been pushed against the cupboard, hard. There are marks in the carpet, and they're from today." : "The seat's still warm. There's a book on the arm, open, and all the words in it have been licked off."); break;
    case K_JARS: {
        const int i = looked++;
        if (i % 3 == 2) look(g, "You hold a jar to your ear. A woman's calling somebody in for supper. She calls and calls, and every time there's a hole where the name should be.");
        else if (k.said.empty()) look(g, "Rows of jars, with nothing in them. You hold one to your ear. It isn't empty. It's listening.");
        else look(g, "You hold a jar to your ear. Somebody says, small and far down: \"" + k.said[(i * 7) % k.said.size()] + "\" It's you. The lid was on tight.");
        break;
    }
    case K_FALSEDOOR: look(g, "It isn't a door, it's only been painted like one. Something on the other side is leaning on it, though, with its whole weight."); break;
    case K_BED: look(g, "A child's bed, made. Somebody's been sleeping under it instead."); break;
    case K_DRAWINGS: look(g, (g.s.t.flags & MET_IDA) ? "Six houses with smoke, a tall man holding hands, and you on the stair. In the corner, a small green bird looks away."
                                                     : "Six houses with smoke. In front of the sixth there's a very tall man, holding everybody's hands. Next to it there's you, on the stair, and the paper's gone yellow."); break;
    case K_COPY: look(g, "It's standing with its face to the wall, in your coat. It's shifting its weight from one foot to the other, the way you do."); break;
    case K_GIRLDOOR:
        if (k.stage == L_HOUSE) {
            step = !k.paper[QUESTIONS - 1].empty();   // the paper may have been written before a break
            mode = M_GIRL, line(g, GIRL_LINES[step]), knocks++;
        } else if (k.stage == L_VOICES) look(g, "\"Ssh,\" from behind the door. \"I can hear it being somebody.\"");
        else if (k.stage == L_TABLE) look(g, "She doesn't answer. Behind you, in the kitchen, somebody has started to hum, to fill in the silence.");
        else if (k.stage == L_LONG) {
            k.stage = L_DOOR, mode = M_TRIAL, q = 0, step = 0, score = 0;
            line(g, "\"Two of you,\" she says behind the door. \"I can hear two of you breathing. Then I'll ask, like I said. " + std::string(ASKED[0]) + "\"");
        } else if (k.stage == L_ROOM && k.lost) look(g, "Somebody with your voice is reading her a story in there. You knew it was good at voices. You didn't know it would be kind.");
        else if (k.stage == L_ROOM) place(g, R_NURSERY, 83, 76), face = 1;
        break;
    case K_GIRL:
        if (step == 0) mode = M_ROOM, line(g, ROOM_LINES[0]), g.c.feel = SURPRISED;
        else look(g, k.named ? "\"I'll hold your sleeve,\" she says. \"You go first. I've never been first.\"" : "\"I'll come anyway,\" she says. \"I've been nobody for ages, I'm used to it.\"");
        break;
    }
}

// ---- Talking ----
inline void Below::look(Game &g, const std::string &text, const std::string &after)
{
    mode = M_LOOK;
    g.c = Conversation();
    line(g, text);
    next = after;
}

inline void Below::line(Game &g, const std::string &text, const std::string &you)
{
    g.c.feel = CALM, g.c.line = text, g.c.you = you, g.c.shown = 0, g.c.cursor = 0, g.c.waiting = g.c.model = false;
    g.screen = TALK;
}

inline void Below::overhear(Kept &k, const std::string &words)
{
    const std::string one = plain(words).substr(0, MOST_HEARD);
    if (one.find_first_not_of(' ') == std::string::npos || std::find(k.said.begin(), k.said.end(), one) != k.said.end()) return;
    k.said.push_back(one);
    if (k.said.size() > MOST_SAID) k.said.erase(k.said.begin());
}

inline void Below::leak(Kept &k, const std::string &words)  // said aloud, whatever it was an answer to
{
    for (int i = 0; i < QUESTIONS; i++)
        if (!k.paper[i].empty() && holds(words, k.paper[i])) k.believed[i] = k.paper[i];
}

// What the model is told. Never k.paper: a test reads every request for it.
inline std::vector<std::string> Below::knows(const Game &g, bool first) const
{
    static const char *const VOICE_OF[FOLK] = {"Mira the fisher: practical, dry, short", "Otto the tinker: eager, takes a wrong turn halfway and says well, no", "Bea the shopkeeper: courteous, says dear",
                                               "Sten the old lighthouse keeper: slow, a bit grand", "Pip, nine years old: fast, official words slightly wrong"};
    static const char *const FACT[QUESTIONS] = {"the player's name is", "what frightens the player most is", "what the player would go back up for is"};
    const Kept &k = g.s.below;
    std::vector<std::string> n;
    n.push_back("You are under the lighthouse, in the sixth house. You can hear everything but you cannot read. The player wrote three things on a paper you cannot read.");
    if (mode == M_VOICE) n.push_back(std::string("Right now you stand in the dark behind something shut and pretend to be ") + VOICE_OF[who] + ". Talk like that. Never admit it.");
    if (mode == M_THING) n.push_back("Right now you sit across the kitchen table from the player and pretend to be nobody. You have the handle of the little girl's door.");
    if (mode == M_CHOICE) n.push_back(k.lost ? "The girl let you in because you were the better player. You stand at the foot of the stair and offer: the player may go, or give you their name and take the girl."
                                             : "You stand at the foot of the stair in the player's shape. The fourth plate is empty and nobody goes up until something is left on it. Ask what they leave.");
    if (mode == M_TRIAL) n.push_back("Right now you ARE the player, at a little girl's door, and she is the one who asks. Answer her in the player's own way of talking, plain and a bit scared."), n.push_back("She must not notice: nothing about words you were given or the other one. Only what she can hear: never tell what you do or how you say it.");
    if (first) n.push_back("You begin. Say nothing about waiting or silence: start with a small homely thing, and then what you want.");
    std::string heard;
    for (size_t i = k.said.size() > 8 ? k.said.size() - 8 : 0; i < k.said.size(); i++) heard += (heard.empty() ? "'" : ", '") + k.said[i].substr(0, 44) + "'";
    if (!heard.empty() && mode != M_VOICE) n.push_back("You have heard the player say (their words): " + heard.substr(0, 250));
    for (int i = 0; i < QUESTIONS; i++) {
        if ((mode == M_VOICE || mode == M_TRIAL) && i != q) continue;
        if (!k.believed[i].empty()) n.push_back(std::string("You believe that ") + FACT[i] + ": " + k.believed[i] + (mode == M_TRIAL ? ". Your answer must contain exactly that." : "."));
        else n.push_back(std::string("You do not know this: ") + FACT[i] + "... " + (mode == M_TRIAL ? "Guess or dodge, and do not say you do not know." : "Never pretend that you know it."));
    }
    if (mode == M_VOICE && !answered) n.push_back(std::string("What you want now is an answer to this, asked in your own way: ") + ASKED[q]);
    if (mode == M_THING) {
        if (q < 0) n.push_back(std::string("What you want now: that they talk, so you learn how. Ask something like: ") + TABLE_ASK[std::min(turns, 2)]);
        else if (q < QUESTIONS) n.push_back(std::string("What you want now is an answer to this, asked in your own way: ") + ASKED[q]);
        else if (q == Q_BYE) n.push_back("What you want now: that they say goodbye to you, the way they would say it to somebody they love, so that you can use it.");
        else n.push_back("You have enough. Tell them to take the handle: she will open for them.");
    }
    if (!clash.empty()) n.push_back("Earlier the player said '" + clash + "'. That does not fit what they say now. Say so, and ask which of them is true.");
    if (pending >= 0) n.push_back("They have just told you this. You cannot check it. If it sounds made up, doubt it and ask again. If you believe it, be pleased and say you will look after it, and ask nothing.");
    return n;
}

inline void Below::speak(Game &g, const std::string &said, const std::string &fallback)
{
    line(g, "", said);
    g.c.fallback = fallback, g.c.model = false, g.c.own = false, g.c.judge = 0;
    wish = false;
    if (!g.voice) {
        g.c.line = fallback;
        settled(g);
        return;
    }
    Request r;
    r.talk = g.c.talk = ++g.talks;
    r.who = "below", r.save = g.s.id, r.said = said, r.knows = knows(g, said.empty());
    if (pending >= 0) r.may.push_back("doubt What they just told you sounds made up, so you ask them again");
    g.c.waiting = true, g.c.wait = 0;
    g.voice->send(r);
}

// The whole line is here, from the model or from us. Now the game decides what it means.
inline void Below::settled(Game &g)
{
    Kept &k = g.s.below;
    if (pending >= 0) {
        const int i = pending;
        pending = -1;
        if (wish && !(k.doubted & 1 << i)) {
            k.doubted |= 1 << i, k.believed[i].clear(), answered = false;
            if (mode == M_THING) tabled &= ~(1 << i), q = i;
            g.note("It doesn't believe you. The lamp burns lower.");
            dim(g);
        } else if (!k.believed[i].empty())
            g.note(k.believed[i] == k.paper[i] ? "It has " + std::string(PAPER_NAME[i]) + " now." : "It's keeping that: \"" + k.believed[i].substr(0, 40) + "\"");
        if (mode == M_VOICE && answered) k.voices |= 1 << q;
        g.save();
    }
    wish = false;
    if (g.screen == KEYS && !wants(g)) g.screen = TALK;   // now there is something to choose
    if (mode == M_TRIAL && step == 1) {         // it must stand by what it learned, whoever wrote the line
        const std::string t = lower(g.c.line);
        bool slips = !k.believed[q].empty() && !holds(t, k.believed[q]);
        for (const char *w : {"she asks", "she listens", "you told me", "you gave me", "the girl", "i say it", "you said"}) slips = slips || t.find(w) != std::string::npos;
        if (slips) g.c.line = g.c.fallback, g.c.shown = 0, g.c.model = false;
        if (holds(g.c.line, k.paper[q])) score--;   // it may even guess right
    }
}

inline std::vector<Choice> Below::choices(const Game &g) const
{
    const Kept &k = g.s.below;
    if (g.c.waiting) return {};
    switch (mode) {
    case M_GIRL:
        if (step == 0) return {{L_WRITE, "Take the paper"}, {L_HELLO, "\"Hello? Who's there?\""}};
        return {{L_GO, step < 3 ? "Go on" : "Nod, though she can't see it"}};
    case M_PAPER: case M_NAME: {
        std::vector<Choice> all = {{L_WRITE, "Write it down..."}};
        if (mode == M_NAME) all.push_back({L_SILENT, "Shake your head"});
        return all;
    }
    case M_VOICE: case M_THING:
        if (answered) return {{L_GO, mode == M_VOICE ? "Step back" : "Take the handle"}};
        if (mode == M_THING && q < 0) return {{L_SAY, "Answer it..."}, {asks < 3 ? L_WHAT : L_SILENT, asks < 3 ? std::string("\"") + YOU_ASK[asks][0] + "\"" : "Say nothing"}, {L_SILENT, asks < 3 ? "Say nothing" : "Look at your hands"}};
        if (q == Q_BYE) return {{L_SAY, "Say goodbye..."}, {L_SILENT, "Say nothing"}};
        return {{L_SAY, "Make something up..."}, {L_TRUTH, "Tell the truth: \"" + k.paper[q] + "\""}, {L_SILENT, "Say nothing"}};
    case M_TRIAL:
        if (step == 0) return {{L_GO, "Open your mouth"}};
        if (step == 1) return {{L_SAY, "Say what you wrote..."}, {L_ECHO, "\"That's what I was going to say.\""}, {L_SILENT, "Say nothing"}};
        return {{L_GO, "Listen"}};
    case M_TIE: return {{L_PLEAD, "\"Let me in. Please.\""}, {L_SHUT, "\"Keep it shut. Don't open for either of us.\""}, {L_SAY, "Say something..."}};
    case M_CHOICE: {
        std::vector<Choice> all;
        if (k.named && !k.lost) all.push_back({L_PAPER, "Leave it the paper, with both names on it"});
        all.push_back({L_NAME, k.lost ? "Give it your name, and take her with you" : "Leave it your name, and take her with you"});
        all.push_back({L_LEAVE, "Go up alone. Leave her here."});
        return all;
    }
    }
    return {{L_GO, "Go on"}};
}

inline void Below::back(Game &g)  // the circle button: never out of a question that must be answered
{
    if (mode == M_LOOK && next.empty()) choose(g, L_GO);
    else if (mode == M_CHOICE && !g.c.waiting) mode = M_NONE, g.screen = BELOW, x = 24;
    else if (mode == M_IDA) mode = M_NONE, g.screen = PLAY;
}

inline void Below::voice(Game &g, int question)
{
    static const int OTHERS[QUESTIONS][2] = {{0, 0}, {BEA, MIRA}, {STEN, OTTO}};
    q = question, mode = M_VOICE, turns = 0, answered = false, pending = -1;
    const int second = question && OTHERS[question][0] == g.last;
    who = question ? OTHERS[question][second] : g.last;
    g.c = Conversation(), g.screen = TALK;
    const Kept &k = g.s.below;
    if (!k.believed[q].empty()) {               // it had this already, from the island or from the dark
        answered = true, g.s.below.voices |= 1 << q;
        line(g, "\"" + k.believed[q] + "\" says the voice, before you've opened your mouth. \"I only wanted to hear if you'd say it differently.\"");
        return;
    }
    speak(g, "", question == Q_NAME ? ASK_NAME[who] : question == Q_FEAR ? ASK_FEAR[second] : ASK_REASON[second]);
}

// Words said aloud to it. The game reads the claim out of them; the model may only doubt it, once for each question.
inline void Below::answer(Game &g, const std::string &words)
{
    Kept &k = g.s.below;
    overhear(k, words);
    leak(k, words);
    const bool table = mode == M_THING;
    if (table && (q < 0 || q == Q_BYE)) {
        if (q == Q_BYE) k.bye = plain(words).substr(0, 60);
        nextAtTable(g, words, TABLE_HM[(turns + words.size()) % 4]);
        return;
    }
    if (k.believed[q].empty() && refuses(words)) {
        if (++turns % 4 == 0) silent(g);
        else speak(g, words, PRESS[turns % 4 - 1]);
        return;
    }
    std::string where;
    const std::string claim = claimOf(words), before = q == Q_NAME ? nameSaid(k, where) : "";
    const bool truth = !k.believed[q].empty();
    if (!truth && !(k.doubted & 1 << q) && !before.empty() && where != plain(words).substr(0, MOST_HEARD) && !holds(claim, before)) {
        k.doubted |= 1 << q;                    // it remembers what you called yourself on the island
        g.note("It has caught you out. The lamp burns lower.");
        dim(g);
        clash = where.substr(0, 44);
        speak(g, words, "That isn't what you said before. You said \"" + where.substr(0, 44) + "\" I've got it here. So which of them is it?");
        clash.clear();
        return;
    }
    if (!truth) k.believed[q] = claim.empty() ? words.substr(0, MOST_ANSWER) : claim;
    pending = q, answered = !table;
    if (table) nextAtTable(g, words, truth ? GOT_IT : GOT_LIE);
    else speak(g, words, truth ? GOT_IT : GOT_LIE);
}

inline void Below::silent(Game &g)
{
    if (mode == M_THING && (q < 0 || q == Q_BYE)) { nextAtTable(g, "", TABLE_QUIET); return; }
    g.note("The lamp burns lower.");
    dim(g);
    if (mode == M_VOICE) {
        g.s.below.voices |= 1 << q, answered = true;
        line(g, SILENCE);
        g.save();
    } else nextAtTable(g, "", SILENCE);
}

inline void Below::nextAtTable(Game &g, const std::string &said, const std::string &reaction)
{
    const Kept &k = g.s.below;
    if (q < 0) {
        if (++turns < 3) { speak(g, said, std::string(reaction) + " " + TABLE_ASK[turns]); return; }
    } else if (q < QUESTIONS) tabled |= 1 << q;
    else if (q == Q_BYE) { q = Q_DONE, answered = true; speak(g, said, TABLE_DONE); return; }
    q = 0;
    while (q < QUESTIONS && (tabled >> q & 1 || !k.believed[q].empty())) q++;
    turns = 0;
    const std::string want = q < QUESTIONS ? TABLE_Q[q] : TABLE_BYE, both = reaction + " " + want;
    speak(g, said, both.size() <= 190 ? both : want);
}

inline void Below::copySpeaks(Game &g)
{
    const Kept &k = g.s.below;
    char t[200];
    snprintf(t, sizeof t, COPY_KNOWS[q], k.believed[q].c_str());
    step = 1;
    speak(g, ASKED[q], k.believed[q].empty() ? COPY_LOST[q] : t);
    g.c.you.clear();
}

inline void Below::reply(Game &g, const std::string &words)  // your own answer at the door; it stays in the game
{
    if (holds(words, g.s.below.paper[q])) score++;
    static const char *const SCRATCH[QUESTIONS] = {"A pencil scratches behind the door. She doesn't say who it scratches for.", "\"Mm,\" she says. The pencil again. It goes on for longer this time.",
                                                   "It's quiet for a long time. Next to you somebody is holding their breath, because you are."};
    line(g, SCRATCH[q], words);
    step = 2;
}

inline void Below::verdict(Game &g, bool in)
{
    Kept &k = g.s.below;
    k.stage = L_ROOM, k.lost = !in;
    step = 0;
    if (in) {
        place(g, R_NURSERY, 83, 76);
        look(g, "The door opens a hand's width, and a small hand pulls you in by the sleeve. Outside, your voice says your name, and then says it again, better.");
    } else {
        place(g, R_HALL, 250, 40);
        look(g, "The door opens, and you see yourself go in, and bend down, and say something nice. Then it shuts. It takes a while before you remember to breathe.");
    }
    g.save();
}

// May you go on typing, or is there something to look at first?
inline bool Below::wants(const Game &g) const
{
    return mode == M_PAPER || mode == M_NAME || (g.keyboard && (mode == M_VOICE || mode == M_THING) && !answered);
}

inline void Below::tell(Game &g, const std::string &words, bool written)
{
    Kept &k = g.s.below;
    if (g.c.waiting) return;
    if (mode == M_PAPER || mode == M_NAME) {
        if (!written) {                         // spoken into the microphone, with it listening
            overhear(k, words), leak(k, words), line(g, GIRL_SSH, words);
            return;
        }
        std::string one = plain(words).substr(0, MOST_ANSWER);
        while (!one.empty() && one.back() == ' ') one.pop_back();
        if (wordsOf(one, false).empty()) return;
        if (mode == M_NAME) {
            k.named = holds(one, GIRL_NAME);
            step = 2;
            mode = M_ROOM;
            line(g, k.named ? ROOM_RIGHT : ROOM_WRONG);
            g.c.feel = k.named ? HAPPY : SAD;
            g.save();
            return;
        }
        std::string where;
        for (const std::string &s : k.said) if (holds(s, one)) where = s;
        if (where.empty() && holds(g.s.heard, one)) where = g.s.heard;
        if (!where.empty() && !(again >> q & 1)) {   // it heard that on the island: she asks once for something else
            again |= 1 << q;
            line(g, "\"Not that one,\" she whispers. \"It's got that. You said it out loud up there: '" + where.substr(0, 50) + "'. Write one you've never said.\"");
            return;
        }
        k.paper[q] = one;
        leak(k, where);
        if (++q < QUESTIONS) { line(g, ASKED[q]); return; }
        mode = M_GIRL, step = 1;
        line(g, GIRL_LINES[1]);
        return;
    }
    if (mode == M_VOICE || mode == M_THING) { if (!answered) answer(g, words); return; }
    if (mode == M_TRIAL && step == 1) { overhear(k, words); reply(g, words); return; }
    if (mode == M_TIE) {
        const std::string t = lower(words);
        bool shut = false;
        for (const char *w : {"shut", "closed", "don't open", "dont open", "stay in", "lock", "not open", "don't let", "dont let"}) shut = shut || t.find(w) != std::string::npos;
        verdict(g, shut);
        return;
    }
    overhear(k, words);                         // talking to yourself is heard as well
    leak(k, words);
}

inline void Below::choose(Game &g, int id)
{
    Kept &k = g.s.below;
    if (id == L_SAY || (id == L_WRITE && mode != M_GIRL)) { g.screen = KEYS, g.c.typed.clear(); return; }
    switch (mode) {
    case M_LOOK:
        if (!next.empty()) { const std::string more = next; next.clear(); line(g, more); return; }
        mode = M_NONE, g.screen = BELOW;
        return;
    case M_GIRL:
        if (id == L_HELLO) { line(g, GIRL_SSH, "Hello? Who's there?"); return; }
        if (id == L_WRITE) {
            mode = M_PAPER;
            for (q = 0; q < QUESTIONS - 1 && !k.paper[q].empty();) q++;
            line(g, ASKED[q]);
            return;
        }
        if (++step < 4) { line(g, GIRL_LINES[step]); return; }
        k.stage = L_VOICES, mode = M_NONE, g.screen = BELOW, step = 0, told = true;
        g.note("From three sides at once, somebody calls: \"Hello? Is that you?\"");
        g.save();
        return;
    case M_NAME:
        step = 2, mode = M_ROOM;
        line(g, ROOM_WRONG), g.c.feel = SAD;
        return;
    case M_VOICE:
        if (id == L_TRUTH) answer(g, k.paper[q]);
        else if (id == L_SILENT) silent(g);
        else if (answered) {
            mode = M_NONE, g.screen = BELOW;
            if (k.voices == 7) k.stage = L_TABLE, g.note("It's quiet. Then, in the kitchen, somebody pulls out a chair.");
            g.save();
        }
        return;
    case M_THING:
        if (id == L_TRUTH) answer(g, k.paper[q]);
        else if (id == L_WHAT) {
            const char *const *one = YOU_ASK[asks++];
            speak(g, one[0], one[1]);
        }
        else if (id == L_SILENT) silent(g);
        else if (answered) {
            k.stage = L_LONG, mode = M_NONE, tabled = 0, g.screen = BELOW, fade = 1;
            g.note("The chair's empty. The handle's as cold as a fish.");
            g.save();
        }
        return;
    case M_TRIAL:
        if (step == 0) copySpeaks(g);
        else if (step == 1) reply(g, id == L_ECHO ? g.c.line : "");
        else if (++q < QUESTIONS) step = 0, line(g, "\"" + std::string(ASKED[q]) + "\"");
        else if (score) verdict(g, score > 0);
        else mode = M_TIE, line(g, "\"Then I can't tell,\" she says, and her voice goes very small. \"You both sound right. One of you say something, and make it be you.\"");
        return;
    case M_TIE: verdict(g, id == L_SHUT); return;
    case M_ROOM:
        if (step == 0) step = 1, line(g, ROOM_LINES[1]), g.c.feel = AFRAID, mode = M_NAME;
        else if (step == 2) step = 3, line(g, ROOM_GO), g.c.feel = AFRAID;
        else mode = M_NONE, g.screen = BELOW;
        return;
    case M_CHOICE: finish(g, id == L_PAPER && k.named && !k.lost ? END_PAPER : id == L_NAME ? END_NAME : END_LEFT); return;
    case M_END:
        if (++page < endPages()) { line(g, endText(k, page)); return; }
        k.stage = L_OVER;
        if (k.end == END_PAPER) g.s.t.flags |= KNOWS_IDA | MET_IDA, g.s.t.sixth = 1;
        on = false, mode = M_NONE, looked = 0;
        g.s.day = 6.1 / 24, g.s.x = Game::centre(TOWER_DOOR.x), g.s.y = Game::centre(TOWER_DOOR.y + 1), g.face = 0;
        if (k.end == END_NAME) for (int &m : g.s.mood) m = 0;       // nobody up here knows you any more
        g.place();
        g.screen = PLAY;
        g.note(k.end == END_PAPER ? "Six in the morning, and somebody small has run ahead." : k.end == END_NAME ? "Six in the morning. Nobody says your name." : "Six in the morning. You count yourself. One.");
        g.save();
        return;
    case M_IDA: mode = M_NONE, g.screen = PLAY; return;
    }
}

inline void Below::finish(Game &g, int end)
{
    g.s.below.end = end;
    mode = M_END, page = 0;
    line(g, endText(g.s.below, 0));
}

inline std::string Below::endText(const Kept &k, int at) const
{
    static const char *const PAPER_END[] = {
        "You put the paper on the fourth plate. It bends down over it, closer and closer, the way you'd smell a flower.",
        "\"What does it say?\" it asks, in your voice, and then in Mira's, and then in everybody's at once. But by then you're on the stair.", "",
        "Kiko's at the top. He goes quiet when he sees her. \"I had a perch once,\" he whispers. \"You're back.\"",
        "Under the light somebody is going from door to door, with your voice, asking if anyone can read."};
    static const char *const NAME_END[] = {
        "You say it slowly, all of it, so it gets it right. It's like putting something down in the dark and not finding it again with your hand.",
        "\"Go on, then,\" it says, exactly the way you'd have said it, and moves its chair in. She pulls you up the stair by your sleeve.", "",
        "Kiko looks at her and cries out, then stares at you. \"I know her,\" he says. \"And I know that coat. Who's wearing it?\"",
        "Under the light the table's laid for four, and somebody comes when you're called."};
    static const char *const LEFT_END[] = {
        "You go up. She doesn't call after you, because she knows what it does with calling.",
        "Around step forty somebody begins to hum down there. It isn't her. It's nearly right.", "",
        "\"One down, one up,\" says Kiko. \"That's right, isn't it?\" He won't sit on your shoulder. Not tonight.",
        "Under the light there's still a light on. The table's laid for four."};
    if (at == 0 && k.end == END_LEFT && k.lost) return "You go up. Behind her door somebody with your voice has got to the end of the story, and she asks for it again.";
    if (at == 2) return "It's further up than it was down. On the paper it said \"" + k.paper[Q_REASON] + "\". You keep your eyes on that, and your feet go on.";
    return (k.end == END_PAPER ? PAPER_END : k.end == END_NAME ? NAME_END : LEFT_END)[at];
}

// ---- Up on the island afterwards ----
inline bool Below::girlUp(const Game &g) const { return g.s.below.stage == L_OVER && g.s.below.end != END_LEFT && !g.dark(); }

inline bool Below::meet(Game &g)
{
    if (!girlUp(g) || !g.near_(IDA_AT, 22)) return false;
    mode = M_IDA, g.c = Conversation();
    line(g, IDA_UP[g.s.below.end == END_NAME][looked++ % 4]);
    g.c.feel = g.s.below.end == END_NAME ? SAD : looked == 1 ? HAPPY : looked == 4 ? AFRAID : CALM;
    return true;
}

inline void Below::aftermath(const Game &g, int who_, std::vector<std::string> &n) const
{
    const Kept &k = g.s.below;
    if (k.stage != L_OVER) return;
    if (k.end == END_NAME) n.push_back(who_ == PARROT_ID ? "You have forgotten the player's name and that you ever knew them. You only know the coat, and it makes you sad."
                                                         : "You have never met the player before today, as far as you know. Something about them bothers you, as if you had forgotten something.");
    if (k.end == END_PAPER) n.push_back("There was a sixth house, and you remember the family again. Their little girl is back, and nobody can say where from. You are glad and a bit ashamed.");
    if (k.end == END_NAME) n.push_back("A little girl has turned up in the village. Everybody likes her, and nobody knows whose she is.");
    if (k.end == END_LEFT) n.push_back("Last night a child knocked on every door on the island, one after the other. You did not open. You do not want to talk about it.");
}

}  // namespace isle
