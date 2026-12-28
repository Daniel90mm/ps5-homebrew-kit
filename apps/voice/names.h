// Names that the speech model writes as an English word: Sten, said with an accent, and it wrote "Steen" (laptop) and
// "Sting" (PS5, 27 December 2026). Only whole words with a capital change, so "the bees sting" stays. Add a spelling when
// talks.jsonl shows it. Not for a loose likeness: that once made "today" into "Ida".
#pragma once
#include <ctype.h>
#include <string>

static inline std::string rightNames(const std::string &heard)
{
    static const char *const STEN[] = {"Steen", "Sting", "Stein", "Stean", "Stenn", "Stan"};
    std::string out;
    for (size_t at = 0; at < heard.size();) {
        size_t end = at;
        while (end < heard.size() && isalnum((unsigned char)heard[end])) end++;
        if (end == at) { out += heard[at++]; continue; }
        std::string word = heard.substr(at, end - at);
        for (const char *const one : STEN) if (word == one) { word = "Sten"; break; }
        out += word, at = end;
    }
    return out;
}
