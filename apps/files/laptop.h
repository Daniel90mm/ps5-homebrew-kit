// For scripts/try_laptop.py: a small disk to look at, the TV's stand-in, which writes a picture each second to FOLDER, and a player who
// goes through every screen and leaves. The controller's calls are ../dualsense/check.c.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <utime.h>
#define DISK FOLDER "/disk"

struct Video {
    int shown = 0;
    bool open() { make_disk(); return true; }
    void close() {}
    void draw_sharp(const uint32_t *dot)
    {
        if (++shown % 60) return;
        char name[400];
        snprintf(name, sizeof name, FOLDER "/%02d.ppm", shown / 60);
        FILE *f = fopen(name, "wb");
        if (!f) return;
        fprintf(f, "P6 1920 1080 255\n");
        for (int i = 0; i < 1920 * 1080; i++) for (int k = 16; k >= 0; k -= 8) fputc((int)(dot[i] >> k & 255), f);
        fclose(f);
    }
    bool flip() { usleep(16667); return true; }

    static void make(const char *name, int bytes, int day, const char *words = nullptr)      // bytes below 0: a folder
    {
        char place[600];
        snprintf(place, sizeof place, DISK "%s", name);
        if (bytes < 0) mkdir(place, 0755);
        else if (FILE *f = fopen(place, "wb")) {
            if (words) fputs(words, f);
            else if (bytes) fputc(0, f), fseek(f, bytes - 1, SEEK_SET), fputc(0, f);
            fclose(f);
        }
        const time_t t = 1798000000 + day * 86400;
        const utimbuf times = {t, t};
        utime(place, &times);
    }
    static void make_disk()
    {
        make("", -1, 0), make("/data", -1, 0), make("/mnt", -1, 0), make("/data/homebrew", -1, 0);
        static const char *const apps[] = {"controller-lab", "files", "island", "lights-at-sea", "mind", "spark-tug", "starter"};
        char name[200];
        for (int i = 0; i < 7; i++) snprintf(name, sizeof name, "/data/homebrew/%s", apps[i]), make(name, -1, i);
        make("/data/homebrew/a folder with a name that is much too long for one line of the television.old", -1, 1);
        make("/data/homebrew/Café menu, crème brûlée", -1, 2);
        static const struct { const char *name; int bytes; } large[] = {
            {"mind/bonsai-9b.beak", 2100000000}, {"mind/heads.beak", 310000000}, {"mind/words.bin", 42000000}, {"mind/mind.elf", 9000000},
            {"island/island.elf", 96000000}, {"island/hearing.bin", 77000000}, {"island/small.bin", 480000000}, {"island/saves/one.save", 21000000}, {"island/saves/two.save", 18000000},
            {"controller-lab/hearing.bin", 77000000}, {"controller-lab/controller-lab.elf", 1400000}, {"lights-at-sea/song.wav", 240000000}, {"spark-tug/spark-tug.elf", 640000}, {"files/files.elf", 4700000}};
        make("/data/homebrew/island/saves", -1, 4);
        for (const auto &l : large) snprintf(name, sizeof name, "/data/homebrew/%s", l.name), make(name, l.bytes, 4);
        make("/data/homebrew/recording.mp4", 890000000, 2);
        make("/data/homebrew/empty", -1, 2);
        make("/data/homebrew/.hidden", 12, 2, "Found me.\n");
        make("/data/homebrew/notes.txt", 0, 3, "Things to try next\n\n- the boat's own picture\n- a song while it plays\n- vibration when a light is caught\n");
        make("/data/homebrew/broken \xff name.bin", 5300000, 1);
        make("/data/homebrew/starter/starter.elf", 638000, 5);
        make("/data/homebrew/starter/homebrew.js", 0, 5, "async function main() {\n    return { mainText: \"Lights at Sea\" };\n}\n");
        make("/data/homebrew/starter/best.txt", 0, 6, "14\n");
        static char log[40000];
        int n = snprintf(log, sizeof log, "starter, app slot 1\nbest so far: 9\npicture on: 1920 x 1080\ncontroller open; voice coils: 1\n");
        for (int i = 1; i <= 300; i++) n += snprintf(log + n, sizeof log - (size_t)n, "light %d caught, %d points, the boat at %d\n", i, i * 10, i * 37 % 480);
        n += snprintf(log + n, sizeof log - (size_t)n, "a long line:");
        for (int i = 0; i < 60; i++) n += snprintf(log + n, sizeof log - (size_t)n, " word%d", i);
        snprintf(log + n, sizeof log - (size_t)n, "\nbest: 14, 2699 pictures\nleaving with code 0\n");
        make("/data/homebrew/starter/log.txt", 0, 6, log);
    }
};

// One press each 0.2 s, and long enough on each screen for a picture of it. '.' waits.
static uint32_t played(const View &)
{
    static int frame;
    static const char *const keys =
        "......" "DDD......" "RR......" "X......" "U......" "X......" "O"     // down the list, to its end; a file that is not text, and a small text
        "UU......" "X......" "DD......" "X......" "R......" "T......" "OO"    // a folder, and the log in it: read it, page, to its end
        "T......" "D" "X......" "DD" "X......" "O......"                      // the menu: largest first, hidden files
        "S............" "l......" "u......" "X......" "O" "d......" "X............" "O......"      // the map: around on it, a file, into a block and back
        "S......" "T......" "DDDDDD......" "X......" "S......";               // the list, and the whole console
    const int press = frame++ / 12, part = (frame - 1) % 12;
    if (frame > PLAY_SECONDS * 60 || press >= (int)strlen(keys)) return PAD_OPTIONS;     // held until the program leaves
    if (part > 5) return 0;
    switch (keys[press]) {
    case 'U': return PAD_UP;
    case 'D': return PAD_DOWN;
    case 'R': return PAD_R1;
    case 'S': return PAD_SQUARE;
    case 'l': return PAD_LEFT;
    case 'r': return PAD_RIGHT;
    case 'u': return PAD_UP;
    case 'd': return PAD_DOWN;
    case 'X': return PAD_CROSS;
    case 'O': return PAD_CIRCLE;
    case 'T': return PAD_TRIANGLE;
    default: return 0;
    }
}
