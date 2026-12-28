// How much each thing in a folder holds, with all that is below it. A thread of its own counts, so the picture goes on.
// Only reads names and sizes. It does not follow links, and stays on the disk where each thing begins: else it would count a disk twice.
#pragma once
#include <pthread.h>
#include "browser.h"

struct Sizes {
    enum { DEEPEST = 48, MOST_PARTS = 16384 };
    struct Part { int64_t size; int of; };       // one thing inside a folder of this folder, for the small blocks

    void start(const Browser &files)             // files must stay as it is until stop()
    {
        stop();
        from = &files, parts = 0, quit = 0, finished = 0;
        memset(size, 0, sizeof size);
        running = !pthread_create(&thread, nullptr, count, this);
        if (!running) finished = 1;
    }
    void stop()
    {
        if (!running) return;
        __atomic_store_n(&quit, 1, __ATOMIC_RELAXED);
        pthread_join(thread, nullptr);
        running = false;
    }
    int64_t of(int i) const { return __atomic_load_n(&size[i], __ATOMIC_RELAXED); }
    bool done() const { return __atomic_load_n(&finished, __ATOMIC_ACQUIRE); }
    int part_count() const { return __atomic_load_n(&parts, __ATOMIC_ACQUIRE); }     // the parts below this number are whole
    const Part &part(int i) const { return list[i]; }

private:
    const Browser *from = nullptr;
    int64_t size[Browser::MOST];
    Part list[MOST_PARTS];
    int parts = 0;
    uint32_t quit = 0, finished = 0;
    bool running = false;
    pthread_t thread;
    char place[Browser::LONGEST];                // one for all folders below each other: a thread's stack is small

    static void *count(void *me)
    {
        Sizes &s = *(Sizes *)me;
        for (int i = 0; i < s.from->count; i++) {
            const Entry &e = s.from->entry[i];
            struct stat own;
            if (!s.from->full(s.place, s.from->path, e.name)) continue;
            if (!e.folder) { if (e.plain) s.add(i, e.size); }
            else if (!lstat(s.place, &own) && S_ISDIR(own.st_mode)) s.below(i, own.st_dev, 0);
        }
        __atomic_store_n(&s.finished, 1, __ATOMIC_RELEASE);
        return nullptr;
    }
    void add(int i, int64_t bytes) { __atomic_add_fetch(&size[i], bytes, __ATOMIC_RELAXED); }

    int64_t below(int top, dev_t disk, int depth)    // place is the folder, and is the same again afterwards
    {
        DIR *d = depth < DEEPEST ? opendir(place) : nullptr;
        if (!d) return 0;
        const size_t end = strlen(place);
        int64_t all = 0;
        while (const dirent *e = readdir(d)) {
            if (__atomic_load_n(&quit, __ATOMIC_RELAXED)) break;
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            struct stat s;
            int64_t here = 0;
            if (end + 1 + strlen(e->d_name) < sizeof place) {
                place[end] = '/', strcpy(place + end + 1, e->d_name);
                if (!lstat(place, &s)) {
                    if (S_ISREG(s.st_mode)) add(top, here = s.st_size);
                    else if (S_ISDIR(s.st_mode) && s.st_dev == disk) here = below(top, disk, depth + 1);
                }
                place[end] = 0;
            }
            all += here;
            if (!depth && here && parts < MOST_PARTS) list[parts] = {here, top}, __atomic_store_n(&parts, parts + 1, __ATOMIC_RELEASE);
        }
        closedir(d);
        return all;
    }
};
