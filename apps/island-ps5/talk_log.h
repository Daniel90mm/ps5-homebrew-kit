// What players say and what they get, one JSON line each, to find words heard wrong. OFF in every normal build: only TALKS=1 has it.
// These are people's words: tell every player before they speak, and never give away a program built with it. guides/island.md.
// Text only: no sound is kept, and nothing is sent. The file stays on the console until you delete it.
//   {"at":1798300000,"kind":"heard","how":"words","text":"Oh, I mean parts.","speech":0.99,"sure":0.55,"seconds":3.1,"took":0.12}
//   {"at":1798300002,"kind":"answer","who":"parrot","said":"Oh, I mean parts.","reply":"...","act":"","mood":0,"whole":1}
// how: words, not sure, too short, silence. A heard line without an answer after it was taken back by the player.
#pragma once
#include <stdio.h>
#include <time.h>
#include <string>

struct TalkLog {
    enum { MOST_BYTES = 16 << 20 };              // then it stops: about 60,000 lines
    std::string path;                            // "" keeps nothing

    static std::string quoted(const std::string &text)
    {
        std::string out = "\"";
        for (const char c : text) {
            if (c == '"' || c == '\\') out += '\\';
            out += (unsigned char)c < 32 ? ' ' : c;
        }
        return out + "\"";
    }

    // Called from the game's and the microphone's thread: each line is one write to a file opened for it alone.
    void line(const std::string &rest) const
    {
        if (path.empty()) return;
        FILE *f = fopen(path.c_str(), "ab");
        if (!f) return;
        fseek(f, 0, SEEK_END);
        if (ftell(f) < MOST_BYTES) fprintf(f, "{\"at\":%lld,%s}\n", (long long)time(nullptr), rest.c_str());
        fclose(f);
    }

    void heard(const char *how, const std::string &text, float speech, float sure, double seconds, double took) const
    {
        char numbers[120];
        snprintf(numbers, sizeof numbers, ",\"speech\":%.2f,\"sure\":%.2f,\"seconds\":%.1f,\"took\":%.2f", speech, sure, seconds, took);
        line("\"kind\":\"heard\",\"how\":" + quoted(how) + ",\"text\":" + quoted(text) + numbers);
    }

    void answer(const std::string &who, const std::string &said, const std::string &reply, const std::string &act, int mood, bool whole) const
    {
        line("\"kind\":\"answer\",\"who\":" + quoted(who) + ",\"said\":" + quoted(said) + ",\"reply\":" + quoted(reply)
             + ",\"act\":" + quoted(act) + ",\"mood\":" + std::to_string(mood) + ",\"whole\":" + (whole ? "1" : "0"));
    }
};

static TalkLog talkLog;
