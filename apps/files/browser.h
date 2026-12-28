// The files: what is in a folder, in which order, and the text of a file. Only reads, never writes. Paints nothing.
#pragma once
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>

enum Order { BY_NAME, BY_SIZE, BY_DATE };

struct Entry {
    char name[256];
    int64_t size, changed;                       // changed: seconds since 1970
    bool folder, plain;                          // neither: a device or a pipe, which is never opened, because reading it can wait forever
};

struct Browser {
    enum { MOST = 4096, LONGEST = 1024, HEAD = 2048, TEXT = 512 * 1024 };
    const char *root = "";                       // goes before each path. Empty on the console; on your computer a folder that plays its disk
    char path[LONGEST] = "/";
    Entry entry[MOST];
    int count = 0, folders = 0, chosen = 0;
    bool more = false, hidden = false;           // more: the folder has more than MOST; hidden: show names that begin with a dot
    Order order = BY_NAME;

    char text[TEXT + 1];                         // of the file that is open in the reader, or the head of the chosen one
    int length = 0;
    bool cut = false;                            // the file was larger: this is its end

    const Entry *now() const { return count ? &entry[chosen] : nullptr; }

    bool full(char *out, const char *folder, const char *name = "") const
    {
        const char *between = *name && folder[strlen(folder) - 1] != '/' ? "/" : "";
        return snprintf(out, LONGEST, "%s%s%s%s", root, folder, between, name) < LONGEST;
    }

    bool there(const char *folder) const
    {
        char place[LONGEST];
        struct stat s;
        return full(place, folder) && !stat(place, &s) && S_ISDIR(s.st_mode);
    }

    // A USB disk's folder can be there without a disk. With one, it is on another device than the folder above it.
    bool mounted(const char *folder, const char *above) const
    {
        char place[LONGEST];
        struct stat s, up;
        return there(folder) && full(place, folder) && !stat(place, &s) && full(place, above) && !stat(place, &up) && s.st_dev != up.st_dev;
    }

    // 0, or the error, and then everything stays as it was. choose: the name that is chosen afterwards.
    int open(const char *folder, const char *choose = "")
    {
        char place[LONGEST], wanted[LONGEST], name[256];
        if (snprintf(wanted, sizeof wanted, "%s", folder) >= (int)sizeof wanted || !full(place, folder)) return ENAMETOOLONG;
        snprintf(name, sizeof name, "%s", choose);       // copies: both may point into what is overwritten now
        DIR *d = opendir(place);
        if (!d) return errno;
        memcpy(path, wanted, sizeof path);
        count = folders = chosen = 0, more = false;
        while (const dirent *e = readdir(d)) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || (!hidden && e->d_name[0] == '.')) continue;
            if (count == MOST) { more = true; break; }
            Entry &n = entry[count];
            n = {};
            snprintf(n.name, sizeof n.name, "%s", e->d_name);
            struct stat s;
            if (full(place, path, n.name) && !stat(place, &s)) n.size = s.st_size, n.changed = s.st_mtime, n.folder = S_ISDIR(s.st_mode), n.plain = S_ISREG(s.st_mode);
            folders += n.folder;
            count++;
        }
        closedir(d);
        sort(name);
        return 0;
    }

    void sort(const char *choose)                // folders first
    {
        std::sort(entry, entry + count, [this](const Entry &a, const Entry &b) {
            if (a.folder != b.folder) return a.folder;
            if (order == BY_SIZE && !a.folder && a.size != b.size) return a.size > b.size;
            if (order == BY_DATE && a.changed != b.changed) return a.changed > b.changed;
            const int names = strcasecmp(a.name, b.name);
            return names ? names < 0 : strcmp(a.name, b.name) < 0;
        });
        chosen = 0;
        for (int i = 0; i < count; i++) if (!strcmp(entry[i].name, choose)) chosen = i;
    }

    void again() { char name[256]; snprintf(name, sizeof name, "%s", count ? now()->name : ""); open(path, name); }

    int enter()
    {
        char next[LONGEST];
        if (snprintf(next, sizeof next, "%s%s%s", path, path[strlen(path) - 1] == '/' ? "" : "/", now()->name) >= (int)sizeof next) return ENAMETOOLONG;
        return open(next);
    }

    int up()                                     // the folder that we came out of stays chosen
    {
        char above[LONGEST];
        memcpy(above, path, sizeof above);
        char *slash = strrchr(above, '/');
        if (!slash[1]) return 0;
        char from[256];
        snprintf(from, sizeof from, "%s", slash + 1);
        slash[slash == above] = 0;
        return open(above, from);
    }

    int inside() const                           // how many things the chosen folder holds, -1: may not be read
    {
        char place[LONGEST];
        DIR *d = full(place, path, now()->name) ? opendir(place) : nullptr;
        if (!d) return -1;
        int n = 0;
        while (const dirent *e = readdir(d)) if ((hidden || e->d_name[0] != '.') && strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && ++n == MOST) break;
        closedir(d);
        return n;
    }

    // Reads the chosen file's first bytes, or with all its last TEXT bytes. 0, or the error; EILSEQ: it is not text.
    int read(bool all)
    {
        char place[LONGEST];
        length = 0, cut = false, text[0] = 0;
        if (!now()->plain) return EINVAL;
        if (!full(place, path, now()->name)) return ENAMETOOLONG;
        const int f = ::open(place, O_RDONLY);
        if (f < 0) return errno;
        const int most = all ? (int)TEXT : (int)HEAD;
        const off_t size = lseek(f, 0, SEEK_END);
        cut = size > most;
        lseek(f, all && cut ? size - most : 0, SEEK_SET);
        for (ssize_t got; length < most && (got = ::read(f, text + length, (size_t)(most - length))) > 0;) length += (int)got;
        close(f);
        text[length] = 0;
        if (memchr(text, 0, (size_t)length)) { length = 0, text[0] = 0; return EILSEQ; }
        if (all && cut) {                        // begin at a whole line
            const char *line = strchr(text, '\n');
            if (line) length -= (int)(line + 1 - text), memmove(text, line + 1, (size_t)length + 1);
        }
        return 0;
    }
};
