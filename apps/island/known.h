// What the player has heard of. The rule: a choice may only name what somebody has said or what stands in front of you.
// A line teaches by its words, so a model's answer opens the same choices as a written one. guides/island.md has the table.
#pragma once
#include "talk.h"

namespace isle {

enum Know {  // the first five are the names, by villager
    K_MIRA = 1, K_OTTO = 2, K_BEA = 4, K_STEN = 8, K_PIP = 16, K_NAMES = 31,
    K_WHERE = 1 << 5,     // what this place is
    K_PARTS = 1 << 6,     // the light has lost parts
    K_LENS = 1 << 7, K_GEAR = 1 << 8, K_OIL = 1 << 9,  // Mira, Otto and Bea have them
    K_TWINE = 1 << 10,    // Mira needs it
    K_COG = 1 << 11,      // Otto needs it
    K_COFFEE = 1 << 12,   // Sten owes Bea for it
    K_WINDOW = 1 << 13,   // somebody broke Bea's
    K_GULL = 1 << 14,     // Pip says a seagull did
    K_DEPUTY = 1 << 15,   // Pip wants one
    K_FINE = 1 << 16,     // Pip wants a shell
    K_SPANNER = 1 << 17, K_LETTER = 1 << 18,  // what Pip saw: also F_SPANNER and F_LETTER
    K_SECRET = 1 << 19,   // Sten does pay, and Bea never crosses it off: also F_SECRET
    K_ALL = (1 << 20) - 1
};

static const char *const NAME_WORD[FOLK] = {"mira", "otto", "bea", "sten", "pip"};
static const char *const UNNAMED[FOLK] = {"the fisher", "the tinker", "the shopkeeper", "the old man", "the kid in the police hat"};

// Is one of the words in the text? Whole words only, any case: "a|b c|d".
static bool word(const std::string &text, const char *any)
{
    const auto letter = [](char c) { return isalnum((unsigned char)c) != 0; };
    for (const char *from = any; *from;) {
        const char *to = strchr(from, '|');
        const size_t n = to ? to - from : strlen(from);
        for (size_t at = 0; at + n <= text.size(); at++)
            if ((!at || !letter(text[at - 1])) && (at + n == text.size() || !letter(text[at + n])) && !strncasecmp(text.c_str() + at, from, n)) return true;
        from += n + (to != NULL);
    }
    return false;
}

// One sentence teaches a bit when it has a word from each list. by: who has to say it, -1: anybody, a note or a card too.
// denied: also when the sentence says no ("I don't have any twine" still tells you what is needed).
struct Teach { int bit, by; const char *a, *b; bool denied; };
static const Teach TEACH[] = {
    {K_PARTS, -1, "parts|lens|gear|lamp oil", "missing|gone|lost|broke|broken|fell|need|needs|got|has|found|without", true},
    {K_LENS, MIRA, "lens", "have|I've|got|found|net|give|borrow|talk about", false},
    {K_LENS, -1, "lens", "Mira", false},
    {K_GEAR, OTTO, "gear|gears", "have|I've|got|inside|took|take|Gudrun|timer|give", false},
    {K_GEAR, -1, "gear", "Otto", false},
    {K_OIL, BEA, "oil", "have|I've|got|can|bottle|left|trade|sell|give", false},
    {K_OIL, -1, "oil", "Bea", false},
    {K_TWINE, MIRA, "twine|string", "", true},
    {K_TWINE, -1, "twine", "Mira", true},
    {K_COG, OTTO, "cog", "", true},
    {K_COFFEE, BEA, "coffee|coffees|tab", "owe|owes|owed|pay|paid|tab", true},
    {K_COFFEE, STEN, "coffee|coffees|tab", "owe|owes|owed|pay|paid|tab", true},
    {K_COFFEE, BEA, "thirty-one|31", "owe|owes|owed", true},
    {K_WINDOW, BEA, "window", "broke|broken|break|smashed|cracked|hit", true},
    {K_WINDOW, PIP, "window", "broke|broken|break|smashed|cracked|hit", true},
    {K_WINDOW, -1, "Bea's", "broken window|window broke|window got broken", true},
    {K_GULL, PIP, "seagull|gull", "did|broke|flew|window|smashed|crashed|hit", false},
    {K_DEPUTY, PIP, "deputy", "", false},
    {K_FINE, PIP, "fine|fines", "shell|pay", false},
    {K_SPANNER, PIP, "Otto", "spanner|wrench", false},
    {K_LETTER, PIP, "letter", "", false},
    {K_SECRET, STEN, "money|pay|paid|tab|coffee|coffees", "every month|same as before", true},
};

static int teaches(int by, const std::string &text)
{
    int bits = 0;
    for (int i = 0; i < FOLK; i++) if (word(text, NAME_WORD[i])) bits |= 1 << i;
    for (size_t from = 0; from < text.size();) {
        size_t to = text.find_first_of(".!?", from);
        if (to == std::string::npos) to = text.size();
        const std::string one = text.substr(from, to - from);
        const bool no = word(one, "no|not|never|nobody|nothing") || one.find("n't") != std::string::npos;
        for (const Teach &t : TEACH)
            if ((t.by < 0 || t.by == by) && (t.denied || !no) && word(one, t.a) && (!*t.b || word(one, t.b))) bits |= t.bit;
        from = to + 1;
    }
    return bits;
}

// What a deal may only be offered after. The state behind it (a fish in your hand, a day that has passed) is in Game::allowed.
static int dealNeeds(int d)
{
    switch (d) {
    case LENS_TWINE: return K_TWINE;
    case LENS_LETTER: return K_LETTER;
    case LENS_ASK: return K_LENS;
    case GEAR_COG: return K_COG;
    case GEAR_SPANNER: return K_GEAR | K_SPANNER;
    case GEAR_ASK: case STEN_GEAR: return K_GEAR;
    case OIL_FISH: case OIL_ASK: return K_OIL;
    case OIL_TAB: return K_STEN | K_COFFEE;
    case OIL_SECRET: return K_STEN | K_SECRET;
    case GET_TWINE: return K_MIRA | K_TWINE;
    case DEPUTY: return K_DEPUTY;
    case SHELL_FINE: return K_FINE;
    case REPORT_OTTO: return K_OTTO;
    case REPORT_MIRA: return K_MIRA;
    case WHO_HAS: return K_PARTS;
    case PAY_TAB: case TAB_SECRET: return K_BEA | K_COFFEE;
    case GEAR_BLAMED: return K_STEN;
    case STEN_COFFEE: return K_BEA;
    case PIP_GULL: return K_WINDOW | K_GULL;
    }
    return 0;
}

static int topicNeeds(int who, int topic)
{
    return who == BEA && topic == 2 ? K_OIL : who == PIP && topic == 1 ? K_BEA | K_WINDOW : 0;
}

// What somebody washed ashore asks. The first words to a stranger are only these; the rest follows once you have talked.
enum Ask { A_BOAT, A_WHO, A_WHERE, A_LIGHT, A_IDA, ASKS };
static const char *const ASK_LABEL[ASKS] = {"My boat broke on the rocks.", "Who are you?", "Where am I?", "What happened to the light?", "Do you know anybody called Ida?"};
static const char *const ASK_LINE[FOLK][ASKS] = {  // Otto and Sten have said who they are already
    {"I thought so. There are rocks all along that side, and you can't see them without the light. Sit down for a bit if you're cold.",
     "I'm Mira. I fish, and when I'm not fishing I sit here and mend what I tore the day before.",
     "You're on the island. There are only five of us living here, and there's one shop, up in the north-east.",
     "The storm broke it. Some of the parts are gone, and it won't burn without them. Ask Sten about it, because he used to look after it.",
     "Ida? I don't know anyone by that name. It's gone cold out here, hasn't it?"},
    {"Oh no, I'm so sorry. That's because the light is out, isn't it? Are you hurt? I can make you some tea.",
     "I'm Otto. I make things, and I mend things, and sometimes they work afterwards.",
     "You're on the island! It's just the five of us here. The square is in the middle, and the lighthouse is up in the north.",
     "It stopped in the storm. Some of the parts are gone, but I'm not the right person to ask. Sten was the keeper, so he can tell you more about it.",
     "Ida? No, I don't think so. That's funny, I've got goosebumps. Where did you hear that name?"},
    {"Oh, you poor thing. Stay here until you're warm again, dear. You're not the first one those rocks have caught.",
     "I'm Bea, dear, and this is my shop. If you need something dry to put on, just tell me.",
     "You're on our island, dear. It's so small that you can't get lost. The square is in the middle, and the lighthouse is up in the north.",
     "It went out in the storm, dear, and some of the parts are gone. Sten was the keeper for years, so he can tell you more than I can.",
     "Ida? No, dear, I don't think I've ever met an Ida. Now I've forgotten what I was doing."},
    {"I'm sorry to hear that. There should have been a light to warn you. There always was, until the storm.",
     "I'm Sten. I used to be the keeper up at the lighthouse.",
     "This is the island with the lighthouse. The ships used to come in by that light, but none of them dare to now that it's out.",
     "The storm broke it. The lens is gone, and so is the gear that turns it, and the lamp needs oil. I think the others have picked up most of it.",
     "Ida? No. I thought I knew the name of everybody who has lived here. Could we talk about something else?"},
    {"On MY beach? Then I have to write a report about it! But you're not in trouble, because you're allowed to sink.",
     "I'm Pip! I'm the harbour police, and this is my hat, so you can see that it's true.",
     "You're in my harbour! It's an island, so there's water all the way around. I've checked.",
     "It broke in the storm, and now some of the parts are missing! I've looked everywhere. You should ask Sten, because he was the keeper.",
     "There isn't any Ida here! I know everybody. But it's weird, because it feels like I forgot something."},
};

}  // namespace isle
