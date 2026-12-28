// Plain sentences that make something happen: "Follow me, please." "Where is the lighthouse?" "Kiko, fetch!"
// Code reads them, not the model, and the whole sentence has to be one of these. So a story about following, half a sentence,
// a no, or two different wishes at once does nothing. Game::grant does what is wished; the model may only word the answer.
#pragma once
#include <ctype.h>
#include <string.h>
#include <string>
#include <vector>
#include "world.h"

namespace isle {

enum Wished { W_NONE, W_COME, W_STAY, W_SHOW, W_FETCH };
enum { WHO_KIKO = FOLK, TO_PLACE };                 // a name: a villager or Kiko; a goal: a villager, or a place from TO_PLACE on

struct Wish { int kind = W_NONE, to = -1, named = -1; bool home = false; };  // home: to their house, not to them

struct Place { const char *names, *name; Spot at; };
static const Place PLACES[] = {
    {"lighthouse|light house|tower|light tower", "the lighthouse", {31, 9}},
    {"well", "the well", {30, 23}},
    {"village|square|village square", "the village square", {30, 24}},
    {"quay|harbour|harbor|dock|docks|pier|jetty", "the quay", {52, 24}},
    {"beach|south beach", "the beach", {31, 38}},
    {"big tree|old tree|big old tree|old big tree", "the big tree", {49, 34}},
    {"shop|store", "the shop", {39, 16}},
    {"workshop|forge", "the workshop", {22, 31}},
};
static const int PLACE_COUNT = sizeof PLACES / sizeof PLACES[0];

// Is the text one of these, from its first letter to its last? "a|b c|d"
static bool oneOf(const std::string &text, const char *any)
{
    for (const char *from = any; *from;) {
        const size_t n = strcspn(from, "|");
        if (text.size() == n && !text.compare(0, n, from, n)) return true;
        from += n + (from[n] == '|');
    }
    return false;
}

// Their names, and what the speech model writes for them.
static int nameIn(const std::string &w)
{
    static const char *const AS[FOLK + 1] = {"mira|mirra|meera|myra|mirror", "otto|oto|auto", "bea|bee|beah|bia", "sten|stan|stenn|steen|stein|stean", "pip|pipp|pep",
                                             "kiko|kico|keiko|keeko|kikko|kiku|kyko|kikoh|diko|tiko|chico"};
    for (int i = 0; i <= FOLK; i++) if (oneOf(w, AS[i])) return i;
    return -1;
}

// The words of each sentence in small letters, without apostrophes.
static std::vector<std::vector<std::string>> sentences(const std::string &text)
{
    std::vector<std::vector<std::string>> out(1);
    std::string one;
    for (const char ch : text + ".") {
        if (isalnum((unsigned char)ch)) one += (char)tolower((unsigned char)ch);
        else if (ch != '\'') {
            if (!one.empty()) out.back().push_back(one), one.clear();
            if (strchr(".!?", ch) && !out.back().empty()) out.emplace_back();
        }
    }
    out.pop_back();
    return out;
}

// Whose attention you call: "Kiko, ..." or "Hey Otto". A villager's name that only begins a story ("Otto took it") calls nobody.
static int calledFirst(const std::string &text)
{
    std::string one;
    bool greeted = false;
    for (const char ch : text + ".") {
        if (isalnum((unsigned char)ch)) { one += (char)tolower((unsigned char)ch); continue; }
        if (one.empty()) continue;
        const int who = nameIn(one);
        if (who >= 0) return who == WHO_KIKO || greeted || ch != ' ' ? who : -1;
        if (!oneOf(one, "hey|hi|hello|ok|okay|oh")) return -1;
        greeted = true, one.clear();
    }
    return -1;
}

static bool goal(std::string t, Wish &w)                // "the lighthouse", "Otto", "Bea's shop"
{
    for (const char *with : {"the ", "that ", "your "}) if (!t.compare(0, strlen(with), with)) t.erase(0, strlen(with));
    for (int i = 0; i < PLACE_COUNT; i++) if (oneOf(t, PLACES[i].names)) { w.to = TO_PLACE + i; return true; }
    const size_t space = t.find(' ');
    std::string who = t.substr(0, space);
    if (space != std::string::npos) {
        if (!oneOf(t.substr(space + 1), "house|home|shop|shed|place|workshop|door") || who.back() != 's') return false;
        who.pop_back(), w.home = true;
    }
    w.to = nameIn(who);
    return w.to >= 0 && w.to < FOLK;
}

static Wish wishOf(std::vector<std::string> w)          // of one sentence
{
    Wish out;
    // Kind words around it, and the name of whom you ask.
    static const char *const BEFORE[] = {"can you", "could you", "will you", "would you", "i want you to", "i would like you to", "id like you to"};
    static const char *const AFTER[] = {"for a bit", "for a while", "a bit", "will you", "would you", "can you", "thank you", "right now"};
    static const char *const SMALL = "hey|hi|hello|ok|okay|oh|well|so|now|then|please|yes|just|thanks|again|and";
    const auto join = [&](size_t from, size_t n) { std::string t; for (size_t i = 0; i < n; i++) t += (i ? " " : "") + w[from + i]; return t; };
    const auto count = [](const char *t) { size_t n = 1; for (; *t; t++) n += *t == ' '; return n; };
    const auto small = [&](const std::string &one) { const int who = nameIn(one); if (who >= 0 && out.named < 0) out.named = who; return who >= 0 || oneOf(one, SMALL); };
    for (bool more = true; more && !w.empty();) {
        more = false;
        for (const char *b : BEFORE) if (w.size() > count(b) && join(0, count(b)) == b) { w.erase(w.begin(), w.begin() + (long)count(b)), more = true; break; }
        if (!more && small(w[0])) w.erase(w.begin()), more = true;
    }
    const std::vector<std::string> whole = w;           // "Where is Otto": there the name at the end is the goal
    for (bool more = true; more && !w.empty();) {
        more = false;
        for (const char *a : AFTER) if (w.size() > count(a) && join(w.size() - count(a), count(a)) == a) { w.resize(w.size() - count(a)), more = true; break; }
        if (!more && small(w.back())) w.pop_back(), more = true;
    }
    std::string t = join(0, w.size());
    for (const char *to : {"follow me to ", "come with me to ", "come along to "})      // and where to, when that is a place
        if (!t.compare(0, strlen(to), to)) { Wish place; if (goal(t.substr(strlen(to)), place)) t = "follow me"; }
    if (oneOf(t, "follow me|follow us|come with me|come with us|come along|come along with me|walk with me|join me|keep me company")) out.kind = W_COME;
    else if (oneOf(t, "stay|stay here|stay there|stay put|stay where you are|wait|wait here|wait there|wait for me|wait here for me|wait for me here|stop|stop here|"
                      "stop following|stop following me|dont follow me|do not follow me|you can go home|you can go back|go home")) out.kind = W_STAY;
    else if (oneOf(t, "fetch|fetch it|fetch that|go fetch|get it|get that|go get it|go and get it|bring it|bring it to me|bring me that|bring that to me|pick it up|pick that up")) out.kind = W_FETCH;
    if (out.kind) return out;
    const size_t ends = whole.size() - w.size();
    for (size_t cut = 0; cut <= ends && !out.kind; cut++) {
        w = whole, w.resize(whole.size() - cut), t = join(0, w.size());
        for (const char *way : {"show me the way to ", "show us the way to ", "take me to ", "take us to ", "lead me to ", "lead the way to ", "bring me to ", "guide me to ",
                                "walk me to ", "where is ", "wheres ", "whereas ", "how do i get to ", "how can i get to ", "how do i find ", "help me find ", "show me where ",
                                "i want to go to ", "i need to go to ", "i want to find ", "i need to find ", "lets go to "}) {
            if (t.compare(0, strlen(way), way)) continue;
            std::string to = t.substr(strlen(way));
            if (!strcmp(way, "show me where ")) { if (to.size() < 4 || to.compare(to.size() - 3, 3, " is")) continue; to.resize(to.size() - 3); }
            if (goal(to, out)) { out.kind = W_SHOW, out.named = out.named == out.to ? -1 : out.named; break; }
        }
    }
    return out;
}

static Wish wish(const std::string &text)
{
    Wish found;
    for (const std::vector<std::string> &one : sentences(text)) {
        const Wish w = wishOf(one);
        if (w.kind && found.kind && (w.kind != found.kind || w.to != found.to)) return Wish();      // which of them?
        if (w.kind) { const int named = w.named >= 0 ? w.named : found.named; found = w, found.named = named; continue; }
        for (const std::string &x : one) if (oneOf(x, "no|not|dont|never|nevermind|wont|cant|if|unless")) return Wish();
    }
    return found;
}

}  // namespace isle
