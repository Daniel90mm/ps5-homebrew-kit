// Play the island from the laptop, for tests while nobody is at the console: put remote.txt beside the
// saves, and the game does what it says and removes it. One step on a line, one after the other:
//   cross 0.1          hold a button (or two: l1+up) for so many seconds, then let go for a moment
//   lx=-1,ly=0.5 2     hold the sticks: lx ly rx ry, from -1 to 1, for so many seconds
//   wait 3             nothing for so many seconds
//   type words         put the words on the keyboard's line; send them with r2
//   shot               the picture, 480 x 270, as shot.ppm beside the saves: the laptop fetches it with http (websrv, /fs)
//   log words          write the words in the log, with what is on the screen
//   quit               save and end the game
#pragma once
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include "platform.h"

struct Remote {
    std::string steps;                          // what is left of the file
    double until = 0, look = 0;
    bool shot = false;
    isle::Controls held;
#ifdef __linux__
    timespec began{};
#else
    time_t began = 0;
#endif
    time_t ignored = 0;
    Remote()
    {
#ifdef __linux__
        clock_gettime(CLOCK_REALTIME, &began);
#else
        began = time(nullptr);
#endif
    }
    bool active() const { return !steps.empty() || until > 0; }

    void picture(const char *path, const uint32_t *low)      // after the game has drawn
    {
        if (!shot) return;
        shot = false;
        FILE *f = fopen(path, "wb");
        if (!f) return;
        fprintf(f, "P6 %d %d 255\n", isle::LOW_W, isle::LOW_H);
        for (int i = 0; i < isle::LOW_W * isle::LOW_H; i++) for (int k = 16; k >= 0; k -= 8) fputc(low[i] >> k, f);
        fclose(f);
    }

    static bool parse(const std::string &what, isle::Controls &c)
    {
        static const struct { const char *name; uint32_t bit; } NAMES[] = {
            {"cross", isle::B_CROSS}, {"circle", isle::B_CIRCLE}, {"square", isle::B_SQUARE}, {"triangle", isle::B_TRIANGLE},
            {"up", isle::B_UP}, {"down", isle::B_DOWN}, {"left", isle::B_LEFT}, {"right", isle::B_RIGHT}, {"options", isle::B_OPTIONS},
            {"l1", isle::B_L1}, {"r1", isle::B_R1}, {"l2", isle::B_L2}, {"r2", isle::B_R2}, {"l3", isle::B_L3}, {"r3", isle::B_R3}};
        for (size_t at = 0; at < what.size();) {
            const size_t end = std::min(what.find_first_of("+,", at), what.size());
            const std::string one = what.substr(at, end - at);
            at = end + 1;
            bool known = one == "wait";
            for (const auto &n : NAMES) if (one == n.name) c.buttons |= n.bit, known = true;
            if (one.size() > 3 && one[2] == '=') {
                const float v = std::max(-1.0f, std::min(1.0f, (float)atof(one.c_str() + 3)));
                uint8_t *const axis = one[0] == 'l' ? (one[1] == 'x' ? &c.leftX : &c.leftY) : (one[1] == 'x' ? &c.rightX : &c.rightY);
                *axis = (uint8_t)std::min(255.0f, 128 + v * 127.5f), known = true;
            }
            if (!known) return false;
        }
        return true;
    }

    // Called for every picture. True: c is what the remote holds now, and the real controller waits.
    template <class Say> bool read(const char *path, double now, isle::Game &g, isle::Controls &c, Say say)
    {
        if (!active()) {
            if (now < look) return false;
            look = now + 0.25;
            struct stat about;
            if (stat(path, &about) != 0) return false;
#ifdef __linux__
            const bool older = about.st_mtim.tv_sec < began.tv_sec ||
                (about.st_mtim.tv_sec == began.tv_sec && about.st_mtim.tv_nsec < began.tv_nsec);
#else
            const bool older = about.st_mtime < began;
#endif
            if (older) {
                if (ignored != about.st_mtime) {
                    ignored = about.st_mtime;
                    if (remove(path)) say("remote: ignored a file older than this start; cannot remove it");
                    else say("remote: ignored a file older than this start");
                }
                return false;
            }
            ignored = 0;
            FILE *f = fopen(path, "rb");
            if (!f) return false;
            char room[8192];
            steps.assign(room, fread(room, 1, sizeof room, f));
            fclose(f);
            if (remove(path)) { say("remote: the file cannot be removed, so it is not played"); steps.clear(); return false; }
            say("remote: a new list");
        }
        if (now < until) { c = held; return true; }
        if (until > 0 && held.buttons) { held = {}, until = now + 0.1; c = held; return true; }  // let go, so that the next press counts
        until = 0, held = {}, c = held;
        const size_t end = std::min(steps.find('\n'), steps.size());
        const std::string line = steps.substr(0, end), word = line.substr(0, line.find(' '));
        const std::string rest = word.size() < line.size() ? line.substr(word.size() + 1) : "";
        steps.erase(0, end + 1);
        if (word == "quit") g.quit = true;
        else if (word == "shot") shot = true;
        else if (word == "type") g.c.typed = rest;
        else if (word == "log") say("remote: %s, screen %d, line: %.150s", rest.c_str(), (int)g.screen, g.c.line.c_str());
        else if (!word.empty() && !parse(word, held)) held = {}, say("remote: not known: %s", line.c_str());
        else if (!word.empty()) until = now + std::max(0.02, atof(rest.c_str())), c = held;
        if (steps.empty() && until <= 0) say("remote: done");
        return true;
    }
};
