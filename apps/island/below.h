// Below the light: the stair under the lighthouse, and the sixth house at the end of it.
//
// The idea: the thing down there is the language model, and it really does not know who you are. You write three
// answers on a piece of paper. It cannot read; it only hears. All chapter long it tries to make you say them aloud,
// and it believes what it hears, so you can lie to it. Then it stands at a child's door as you, with exactly what it
// learned, and she must pick the real one. What is on the paper never goes to the relay (Kept::paper): only words
// you said aloud do. Without a model the written lines play the same part.
//
// Only words, places and state here. The rules are in below_rules.h, the pictures in below_view.h, the sound in
// below_sound.h.
#pragma once
#include <math.h>
#include <string>
#include <vector>
#include "relay.h"
#include "talk.h"

namespace isle {

struct Game;
struct Pad;
struct Choice;

enum Stage { L_NONE, L_STAIR, L_HOUSE, L_VOICES, L_TABLE, L_LONG, L_DOOR, L_ROOM, L_OVER, STAGES };
enum End { END_NONE, END_PAPER, END_NAME, END_LEFT, ENDS };
enum Room { R_STAIR, R_HALL, R_KITCHEN, R_PARLOUR, R_PANTRY, R_LONG, R_NURSERY, ROOMS };
enum Question { Q_NAME, Q_FEAR, Q_REASON, QUESTIONS, Q_BYE = QUESTIONS, Q_DONE };
static const int LAMP_FULL = 4;
static const size_t MOST_SAID = 16, MOST_ANSWER = 40;
static const char *const GIRL_NAME = "Ida";
static const Spot IDA_AT = {30, 28};            // where she stands by day, if she came up

struct Kept {                                   // what is saved of this chapter
    int stage = 0, end = 0, lamp = LAMP_FULL, voices = 0, doubted = 0 /* bit 3: it turned round once */, named = 0, lost = 0;
    std::string paper[QUESTIONS];               // yours: never leaves the game
    std::string believed[QUESTIONS], bye;       // what it heard, true or not
    std::vector<std::string> said;              // your last sentences aloud, on the island and down here
};

struct Size { int w, h; };
static const Size FLOOR[ROOMS] = {{76, 740}, {416, 62}, {224, 122}, {224, 104}, {150, 92}, {1010, 62}, {166, 92}};

enum Fixed { K_EXIT, K_DOOR, K_TOP, K_TALLY, K_GIRLDOOR, K_COATS, K_TABLE, K_STOVE, K_MARKS, K_CUPBOARD, K_PAINTINGS, K_CLOCK,
             K_ARMCHAIR, K_JARS, K_HATCH, K_FALSEDOOR, K_BED, K_DRAWINGS, K_GIRL, K_COPY };
struct Fixture {
    int kind, x, y;                             // the middle of its foot, on the floor; y 0 is the back wall
    int w, h;                                   // how much floor it blocks, up from y; 0: nothing
    int to, tx, ty;                             // K_DOOR and K_EXIT: the room behind it
};

enum Mode { M_NONE, M_LOOK, M_GIRL, M_PAPER, M_VOICE, M_THING, M_TRIAL, M_TIE, M_ROOM, M_NAME, M_CHOICE, M_END, M_IDA };
enum LowChoice { I_LOW = 500, L_GO, L_SAY, L_TRUTH, L_SILENT, L_WRITE, L_HELLO, L_WHAT, L_ECHO, L_PLEAD, L_SHUT, L_PAPER, L_NAME, L_LEAVE,
                 L_UP, L_LOW_END };

struct Below {
    bool on = false;
    int room = R_STAIR, mode = M_NONE, step = 0, q = 0, who = 0, turns = 0, tabled = 0, pending = -1, looked = 0, again = 0, asks = 0, greeted = 0, score = 0, page = 0;
    float x = 38, y = 24, fade = 0, stride = 0, walked = 0, sway = 0;
    int face = 0;
    bool moving = false, running = false, answered = false, wish = false, told = false;
    std::string clash;                          // what you said before, when it does not fit
    std::string next;                           // a second thing to say when this one has been read
    // It listens: 0 no, 1 the breathing stops, 2 it hears every step.
    int ear = 0;
    float jolt = 9;                             // the one shock: below 0 the lamp goes out, at 0 it has turned round, from 2 on it is over
    int stops = 0;
    float earIn = 5, heardFor = 0, murmurIn = 9, shade = 0;
    std::vector<float> echoes;                  // steps that are not yours, still to come
    volatile int steps = 0, others = 0, doors = 0, knocks = 0;   // counted for the sound

    // Rules, in below_rules.h
    bool open(const Game &g) const;
    bool enter(Game &g);
    void leave(Game &g);
    void place(Game &g, int to, float tx, float ty);
    std::vector<Fixture> fixtures(const Kept &k) const;
    int near_(const Kept &k) const;
    bool free_(const Kept &k, float px, float py) const;
    bool frame(Game &g, const Pad &p, const Pad &tap, float dt);
    void listen(Game &g, float dt);
    void touch(Game &g);
    void look(Game &g, const std::string &text, const std::string &after = "");
    void line(Game &g, const std::string &text, const std::string &you = "");
    void speak(Game &g, const std::string &said, const std::string &fallback);
    std::vector<std::string> knows(const Game &g, bool first) const;
    void settled(Game &g);
    std::vector<Choice> choices(const Game &g) const;
    void choose(Game &g, int id);
    void tell(Game &g, const std::string &words, bool written);
    bool wants(const Game &g) const;
    void back(Game &g);
    static void overhear(Kept &k, const std::string &words);
    void leak(Kept &k, const std::string &words);
    void dim(Game &g);
    void answer(Game &g, const std::string &words);
    void silent(Game &g);
    void voice(Game &g, int question);
    void nextAtTable(Game &g, const std::string &said, const std::string &reaction);
    void copySpeaks(Game &g);
    void reply(Game &g, const std::string &words);
    void verdict(Game &g, bool in);
    void finish(Game &g, int end);
    std::string endText(const Kept &k, int at) const;
    int endPages() const { return 5; }
    bool meet(Game &g);
    bool girlUp(const Game &g) const;
    std::string goal(const Kept &k) const;
    void aftermath(const Game &g, int who_, std::vector<std::string> &k) const;
};

// ---- What people say. Every line fits the box: 190 letters at most. ----
static const char *const ASKED[QUESTIONS] = {"What's your name?", "What are you most afraid of?", "What would you go back up for?"};
static const char *const PAPER_NAME[QUESTIONS] = {"your name", "what you're afraid of", "what you'd go back for"};

static const char *const GIRL_LINES[] = {
    "Don't say anything! It hears every word, all of it, but it can't read. I'm pushing a paper under the door, and a pencil.",
    "Now I'll know you. When you come back I'll ask, and you say what you wrote, and then I'll open. Remember it, because I'm keeping the paper.",
    "It took the handle off my door, so it'll have to give it back. First it comes as people you know, and it's very good at people.",
    "If it asks you these, make something up. It believes whatever it hears. I don't think anybody has ever lied to it before.",
};
static const char *const GIRL_SSH = "Sssh! Now it's heard that, and it never puts anything back. Take the paper. Write, don't talk.";

// The voice behind the cupboard: whoever you spoke to last on the island.
static const char *const ASK_NAME[FOLK] = {
    "That you? I came down after you, and it's shut behind me. Say your name, would you, so I know who I'm opening for.",
    "Oh, thank goodness, somebody! I followed the humming, well, no, it wasn't humming exactly. Who is that? Do say who you are.",
    "Is somebody there, dear? I'd like to write down who came for me, only I can't seem to remember what you're called.",
    "I thought I heard feet on the stair. My ears aren't what they were, so you'll have to tell me who it is.",
    "I'm not scared, I'm just stuck! You have to say your name first, because that's the rule, and then I'm allowed to come out.",
};
static const char *const ASK_FEAR[2] = {
    "It's very dark in here, dear, and I've never been fond of it. What is it that frightens you? Then we could both be frightened, and it's only fair.",
    "I'm no good with small rooms, if you want to know. What is it with you? Everybody's got one thing, and telling it passes the time."};
static const char *const ASK_REASON[2] = {
    "I've got the door up here, but it's a heavy one, and I'm an old man. What are you coming back up for? Give me something to hold on to.",
    "The door wants to shut, it's taken against me. Quick, what is it you'd come back up for? I can hold it better if there's a reason."};
static const char *const PRESS[4] = {
    "That isn't really an answer, is it? I only asked because I was worried about you.",
    "You can say it quietly. There's nobody here but me, and I won't pass it on.",
    "You told the others all sorts of things. I heard you, through the wall, and I thought, why not me?",
    "All right. I'll ask again when you're tired, because people do say things when they're tired."};
static const char *const SILENCE = "That's all right. I've got time, I've had nothing else. But I'll take a bit of your lamp for the waiting.";
static const char *const GOT_IT = "Thank you. I'll look after that for you. You won't need it much longer.";
static const char *const GOT_LIE = "Is it really? I'd never have guessed. I'll practise it tonight, until it sounds like you.";

static const char *const TABLE_OPEN = "Sit down, it's still warm. I've stopped being the others now. It's tiring, and I'd rather be somebody new.";
static const char *const TABLE_ASK[3] = {
    "I can do the voices, but I can't do the bits in between. What do you do when there's nobody looking at you?",
    "If you didn't come up again, who'd notice first? I'd like to know who I have to be careful with.",
    "Tell me something small. Something you said once and wished you hadn't. The small things are what they check."};
static const char *const TABLE_Q[QUESTIONS] = {
    "I still haven't got a name for you, and it's awkward, sitting here. What do they call you when they want you to come?",
    "There's one thing you walk round, even in daylight. I can hear you walking round it now. What is it?",
    "Something up there still has hold of you, or you'd be a lot easier. What is it you'd go back for?"};
static const char *const TABLE_BYE = "Then there's only the end of it. Say goodbye to me, the way you'd say it to them. I want to get that part right.";
static const char *const TABLE_DONE = "There. That's enough to be going on with. Take the handle, she won't open for me. She'll open for you, though, won't she?";
static const char *const TABLE_QUIET = "You're saving it up. That's a way of talking too.";
static const char *const TABLE_HM[4] = {"Mm. Do it again with your mouth closed.", "You breathe in before you say something true. Did you know that?",
    "I like how that goes down at the end. I'll keep that.", "They'll love me up there."};
static const char *const YOU_ASK[3][2] = {
    {"What are you?", "I'm what sits just outside the light. I was very little when they lit the first one. I've only got what people leave lying about."},
    {"What happened to the family?", "I called them by their names until there weren't any names left. They're still in the chairs, if you look at it the way I do."},
    {"What do you want up there?", "Supper. Somebody shouting that it's getting cold. You've had that so often that you've stopped hearing it."}};

static const char *const COPY_KNOWS[QUESTIONS] = {"It's \"%s\". You know it is, you've got it there on the paper.", "I wrote \"%s\". I don't like saying it out loud, not down here.",
    "\"%s\". That's what I'd go back for. Can I come in now?"};
static const char *const COPY_LOST[QUESTIONS] = {"I had it a minute ago. I wrote it down so I wouldn't have to... It's me. You can hear that it's me.",
    "This. Standing out here, with that thing next to me, while you ask me questions. I'm afraid of this!", "For you. I'd go back up for you. That's what I wrote, isn't it?"};

static const char *const ROOM_LINES[] = {
    "It's you. I drew you coming down, and I drew you a long time ago, so I'd nearly stopped looking at the door.",
    "Do you know what I was called? It was on my things, before it got to them. Write it for me, and don't say it, whatever you do."};
static const char *const ROOM_RIGHT = "Ida. Oh, that's it, it's so short! Mum used to call it down the stairs. I'm not going to say it until I'm outside.";
static const char *const ROOM_WRONG = "No, that's somebody else's. It isn't your fault. Nobody up there knows it either, and I had tea with all of them.";
static const char *const ROOM_GO = "There are four plates, and it counts them. It won't let anybody up while one of them's empty. Come on, I'll hold your sleeve.";
static const char *const TOLL = "Nobody goes up for nothing. There are four plates in there and one of them's empty, and I've been so patient. What are you leaving me?";
static const char *const TOLL_LOST = "She let me in. She's asleep now, I did you very well. You can go up if you like. Or give me the name properly, and I'll give you her.";

// The first words of somebody who has lost you (END_NAME).
static const char *const FORGOT[SPEAKERS] = {
    "You're new. Mind the net. Have we... no. You've just got that sort of face.",
    "Hello! I don't think we've met, though Gudrun rang when you came in, and she only does that for people she knows.",
    "Good morning, dear. I don't believe you have an account here. How odd, there's a page for you, and nothing on it.",
    "Sit down, stranger, there's room. Somebody used to sit there and ask me about the light. I forget who.",
    "Halt! State your name! ... That's funny, I had a deputy once, and I can't think what they looked like.",
    "Kiko knows that coat. Kiko knows the shoulder. Give Kiko a moment, he'll get the rest.",
};
static const char *const IDA_UP[2][4] = {
    {"It's so loud up here! Did you know the sea just goes on, even when nobody's listening to it?", "Mira says I can have the other half of her bench. She cried, and she doesn't know why.",
     "I sleep with the lamp on. Bea put it on the bill, and then she crossed it out again.", "If it calls you, don't answer. It'll ask what the paper says. It asks me every night."},
    {"They all say hello to me, and they walk straight past you. I'm sorry. I know who you are, I've got it on the paper.", "I'll say your name to you every morning, if you like. Quietly.",
     "It's using it already. I heard it through the floor, practising.", "You've still got the thing you'd go back for. I checked. It's still on the paper."}};

// ---- Reading what somebody typed. Plain rules, so that the game is the judge and never the model. ----
static std::vector<std::string> wordsOf(const std::string &text, bool keysOnly)
{
    static const char *const SMALL = " the a an my your i im am is it its of to and in on for be being was that this me would go back name names called call scared afraid fear "
                                     "frightened most because id up really just very so of they say its mine ";
    std::vector<std::string> all, keys;
    std::string word;
    for (size_t i = 0; i <= text.size(); i++) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (isalnum((unsigned char)ch)) word += (char)tolower((unsigned char)ch);
        else if (ch != '\'' && !word.empty()) {
            all.push_back(word);
            if (!strstr(SMALL, (" " + word + " ").c_str())) keys.push_back(word);
            word.clear();
        }
    }
    return keysOnly && !keys.empty() ? keys : all;
}

static bool sameWord(const std::string &a, const std::string &b)  // one slip of the finger is forgiven in a longer word
{
    if (a == b) return true;
    const size_t n = a.size(), m = b.size();
    if (std::min(n, m) < 5 || std::max(n, m) - std::min(n, m) > 1) return false;
    size_t i = 0;
    while (i < std::min(n, m) && a[i] == b[i]) i++;
    if (n == m) return a.substr(i + 1) == b.substr(i + 1);
    return n > m ? a.substr(i + 1) == b.substr(i) : a.substr(i) == b.substr(i + 1);
}

static bool holds(const std::string &text, const std::string &answer)  // at least half of the words that matter
{
    const std::vector<std::string> want = wordsOf(answer, true), have = wordsOf(text, false);
    size_t got = 0;
    for (const std::string &w : want)
        for (const std::string &h : have)
            if (sameWord(w, h)) { got++; break; }
    return !want.empty() && got * 2 >= want.size();
}

static bool startsWith(const std::string &t, const char *with) { return t.rfind(with, 0) == 0; }
static std::string lower(std::string t) { for (char &c : t) c = (char)tolower((unsigned char)c); return t; }

static bool refuses(const std::string &text)  // no answer in it: a question back, a no, or a noise
{
    const std::string t = lower(text);
    if (t.find('?') != std::string::npos) return true;
    for (const char *w : {"no", "why", "who", "what", "where", "how", "nothing", "none of", "go away", "leave me", "stop", "you're not", "youre not", "you are not",
                          "i won't", "i wont", "i'm not", "im not", "not telling", "shut up", "i don't", "i dont", "hello", "hi"})
        if (startsWith(t, w) && (t.size() == strlen(w) || !isalpha((unsigned char)t[strlen(w)]))) return true;
    int letters = 0, vowels = 0;
    for (char c : t) letters += isalpha((unsigned char)c) != 0, vowels += c && strchr("aeiouy", c) != NULL;
    return letters < 2 || !vowels;
}

static std::string claimOf(const std::string &text)  // "I think my name is Bob." gives "Bob"
{
    const std::string t = lower(text);
    size_t from = 0;
    for (const char *w : {"my name is ", "my name's ", "i'm called ", "im called ", "call me ", "afraid of ", "scared of ", "frightened of ", "back for ", "back up for ", "it's ", "its ",
                          "i am ", "i'm ", "im "}) {
        const size_t at = t.find(w);
        if (at != std::string::npos && (!at || t[at - 1] == ' ')) { from = at + strlen(w); break; }
    }
    std::string got = text.substr(from, MOST_ANSWER);
    while (!got.empty() && strchr(" .,!\"", got.back())) got.pop_back();
    while (!got.empty() && strchr(" .,!\"", got[0])) got.erase(0, 1);
    return got;
}

static std::string nameSaid(const Kept &k, std::string &where)  // a name you gave yourself aloud earlier
{
    for (size_t i = k.said.size(); i-- > 0;) {
        const std::string t = lower(k.said[i]);
        for (const char *w : {"my name is ", "my name's ", "i'm called ", "call me "})
            if (t.find(w) != std::string::npos) { where = k.said[i]; return claimOf(k.said[i]); }
    }
    return "";
}

// ---- The save: lines of their own after the island's, so that older saves simply lack them. ----
static std::string textOf(const Kept &k)
{
    if (!k.stage && k.said.empty()) return "";
    char t[96];
    snprintf(t, sizeof t, "below %d %d %d %d %d %d %d\n", k.stage, k.end, k.lamp, k.voices, k.doubted, k.named, k.lost);
    std::string out = t;
    for (const std::string &p : k.paper) out += "paper " + p + "\n";
    for (const std::string &b : k.believed) out += "believed " + b + "\n";
    out += "bye " + k.bye + "\n";
    for (const std::string &s : k.said) out += "said " + s + "\n";
    return out;
}

static bool readFrom(const std::string &all, Kept &to)  // false: values that no game writes
{
    size_t at = all.find("\nbelow ");
    if (at == std::string::npos) return true;
    Kept k;
    if (sscanf(all.c_str() + at, " below %d %d %d %d %d %d %d", &k.stage, &k.end, &k.lamp, &k.voices, &k.doubted, &k.named, &k.lost) != 7) return false;
    if (k.stage < 0 || k.stage >= STAGES || k.end < 0 || k.end >= ENDS || k.lamp < 1 || k.lamp > LAMP_FULL || k.voices < 0 || k.voices > 7
        || k.doubted < 0 || k.doubted > 15 || k.named < 0 || k.named > 1 || k.lost < 0 || k.lost > 1) return false;
    int papers = 0, beliefs = 0;
    for (at = all.find('\n', at + 1); at != std::string::npos && at + 1 < all.size();) {
        const size_t end = all.find('\n', at + 1);
        const std::string one = all.substr(at + 1, end == std::string::npos ? end : end - at - 1);
        const std::string value = one.find(' ') == std::string::npos ? "" : plain(one.substr(one.find(' ') + 1)).substr(0, 60);
        if (startsWith(one, "paper ") && papers < QUESTIONS) k.paper[papers++] = value.substr(0, MOST_ANSWER);
        else if (startsWith(one, "believed ") && beliefs < QUESTIONS) k.believed[beliefs++] = value.substr(0, MOST_ANSWER);
        else if (startsWith(one, "bye ")) k.bye = value;
        else if (startsWith(one, "said ") && k.said.size() < MOST_SAID) k.said.push_back(value);
        at = end;
    }
    if (k.stage > L_HOUSE) for (const std::string &p : k.paper) if (p.empty()) return false;
    to = k;
    return true;
}

}  // namespace isle
