// One number that survives the end of the program: the best score. A new file takes the old one's place, so a crash cannot leave half of it.
// More to keep: write more lines in save_best and read them in load_best. Call both from main.cpp, never from game.h.
#pragma once
#include <stdio.h>

static int load_best(const char *path)           // 0: nothing there, or it cannot be read
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int value = 0;
    if (fscanf(f, "%d", &value) != 1 || value < 0) value = 0;
    fclose(f);
    return value;
}

static bool save_best(const char *path, int value)
{
    char fresh[400];
    if (snprintf(fresh, sizeof fresh, "%s.new", path) >= (int)sizeof fresh) return false;
    FILE *f = fopen(fresh, "w");
    if (!f) return false;
    const bool wrote = fprintf(f, "%d\n", value) > 0;
    if (fclose(f) || !wrote || rename(fresh, path)) { remove(fresh); return false; }
    return true;
}
