// The map of a folder: each thing is a block, and a block twice as large holds twice as much. The blocks grow while sizes.h counts.
// How they are laid: "Squarified Treemaps", Bruls, Huizing and van Wijk, 2000. It keeps blocks close to squares, so names fit in.
#pragma once
#include <sys/statvfs.h>
#include "look.h"
#include "sizes.h"

struct Block { float x, y, w, h; };

// size: largest first, more than 0. Fills the area with one block for each.
static void lay(const double *size, int count, Block area, Block *out)
{
    double all = 0;
    for (int i = 0; i < count; i++) all += size[i];
    const double dots = all > 0 ? (double)area.w * area.h / all : 0;
    for (int i = 0; i < count;) {
        const double side = fmax(fmin(area.w, area.h), 0.001);
        double sum = 0, worst = 1e30;
        int end = i;
        for (; end < count; end++) {             // as long as the row's blocks come closer to squares
            const double more = sum + size[end] * dots, thick = more / side;
            const double now = fmax(size[i] * dots / thick / thick, thick * thick / (size[end] * dots));
            if (now > worst) break;
            sum = more, worst = now;
        }
        const float thick = end == count ? fmaxf(area.w, area.h) : (float)(sum / side);
        const bool upright = area.w >= area.h;
        float along = upright ? area.y : area.x;
        for (; i < end; i++) {
            const float part = (float)(size[i] * dots / sum * side);
            out[i] = upright ? Block{area.x, along, thick, part} : Block{along, area.y, part, thick};
            along += part;
        }
        if (upright) area.x += thick, area.w -= thick; else area.y += thick, area.h -= thick;
    }
}

struct Map {
    enum { MOST = 40, MOST_INNER = 24, REST = -1 };      // so many blocks; the rest is one block
    static constexpr double SMALLEST = 0.002;    // of the whole: a block below it could not be seen
    Sizes sizes;

    void begin(const Browser &files)
    {
        memset(now, 0, sizeof now);
        blocks = 0, wait = 0, all = 0;
        counted = false;
        struct statvfs disk;
        char place[Browser::LONGEST];
        free_bytes = disk_bytes = 0;
        if (files.full(place, files.path) && !statvfs(place, &disk)) free_bytes = (int64_t)disk.f_bavail * (int64_t)disk.f_frsize, disk_bytes = (int64_t)disk.f_blocks * (int64_t)disk.f_frsize;
        sizes.start(files);
    }
    void stop() { sizes.stop(); }

    void step(Browser &files, float seconds)
    {
        wait -= seconds;
        if (!counted && wait <= 0) counted = sizes.done(), plan(files), wait = 0.2f;     // done() first: then this plan has everything
        const float near = 1 - expf(-seconds * 12);
        for (int i = 0; i < blocks; i++) {
            Block &b = now[slot(i)];
            const Block &to = goal[i];
            if (b.w <= 0) b = {to.x + to.w / 2, to.y + to.h / 2, 1, 1};
            b.x += (to.x - b.x) * near, b.y += (to.y - b.y) * near, b.w += (to.w - b.w) * near, b.h += (to.h - b.h) * near;
        }
    }

    // To the nearest block in that direction; what lies straight ahead comes before what lies aside.
    void move(Browser &files, int across, int down) const
    {
        if (!across && !down) return;
        const Block *at = nullptr;
        for (int i = 0; i < blocks; i++) if (who[i] == files.chosen) at = &goal[i];
        if (!at) return;
        float best = 1e30f;
        int to = files.chosen;
        for (int i = 0; i < blocks; i++) {
            const Block &b = goal[i];
            const float ahead = across ? (across > 0 ? b.x - at->x - at->w : at->x - b.x - b.w) : down > 0 ? b.y - at->y - at->h : at->y - b.y - b.h;
            const float aside = across ? fabsf(b.y + b.h / 2 - at->y - at->h / 2) - (b.h + at->h) / 2 : fabsf(b.x + b.w / 2 - at->x - at->w / 2) - (b.w + at->w) / 2;
            if (who[i] == REST || ahead < -1) continue;
            const float far = ahead + 4 * fmaxf(aside + 2, 0) + 0.001f * (float)i;
            if (far < best) best = far, to = who[i];
        }
        files.chosen = to;
    }

    void draw(Paper &p, const Browser &files) const
    {
        if (!blocks) { p.text(LEFT, TOP + 47, body, SOFT, counted ? "Nothing here takes any space" : "Counting"); return; }
        for (int i = 0; i < blocks; i++) if (who[i] != files.chosen) draw_block(p, files, i);
        for (int i = 0; i < blocks; i++) if (who[i] == files.chosen) draw_block(p, files, i);    // last, or a neighbour that still moves covers its edge
        p.clip();
    }

    void draw_top(Paper &p) const                // on the right: how much is here, and what the disk has left
    {
        char size[24], words[80], total[24];
        size_words(size, sizeof size, all);
        snprintf(words, sizeof words, counted ? "%s in this folder" : "%s, still counting", size);
        p.text_right(RIGHT, 128, small, counted ? INK : BAR, words);
        if (!disk_bytes) return;
        size_words(size, sizeof size, free_bytes), size_words(total, sizeof total, disk_bytes);
        snprintf(words, sizeof words, "%s free of %s", size, total);
        p.text_right(RIGHT, 180, small, SOFT, words);
    }

    void draw_chosen(Paper &p, const Browser &files) const       // the whole story of the chosen block, for one too small for words
    {
        if (!files.count || all <= 0) return;
        char size[24], words[60];
        const int64_t n = sizes.of(files.chosen);
        size_words(size, sizeof size, n);
        const double part = 100 * (double)n / (double)all;
        snprintf(words, sizeof words, part < 1 ? "%s, below 1%%" : "%s, %.0f%%", size, part);
        const int w = Paper::width(small, words);
        p.text(RIGHT - w, HINTS + 9, small, SOFT, words);
        const char *name = files.now()->name;
        const int most = 620, wide = Paper::width(body, name);
        p.text_short(RIGHT - w - 24 - (wide < most ? wide : most), HINTS + 9, body, INK, name, most);
    }

private:
    Block now[Browser::MOST + 1], goal[MOST + 1];    // now: where each thing's block is, the last one for the rest
    int who[MOST + 1], blocks = 0, others = 0;
    int64_t all = 0, others_size = 0, free_bytes = 0, disk_bytes = 0;
    float wait = 0;
    bool counted = false;

    int slot(int i) const { return who[i] == REST ? (int)Browser::MOST : who[i]; }

    void plan(Browser &files)
    {
        static int order[Browser::MOST];
        static int64_t size[Browser::MOST];      // a copy: the numbers grow while we sort
        int n = 0;
        all = 0;
        for (int i = 0; i < files.count; i++) if ((size[i] = sizes.of(i)) > 0) order[n++] = i, all += size[i];
        std::sort(order, order + n, [](int a, int b) { return size[a] != size[b] ? size[a] > size[b] : a < b; });
        double wanted[MOST + 1] = {};
        blocks = others = 0, others_size = 0;
        for (int i = 0; i < n; i++) {
            if (blocks < MOST && (double)size[order[i]] >= SMALLEST * (double)all) who[blocks] = order[i], wanted[blocks++] = (double)size[order[i]];
            else others++, others_size += size[order[i]];
        }
        // The rest gets room to be seen, and comes last, also where that is a little too large.
        if (others) who[blocks] = REST, wanted[blocks++] = fmax((double)others_size, SMALLEST * (double)all);
        lay(wanted, blocks, {LEFT, TOP, RIGHT - LEFT, 720}, goal);
        bool shown = false;
        for (int i = 0; i < blocks; i++) shown |= who[i] == files.chosen;
        if (!shown && blocks && who[0] != REST) files.chosen = who[0];
    }

    void draw_block(Paper &p, const Browser &files, int i) const
    {
        const Block &b = now[slot(i)];
        const float gap = 3, x = b.x + gap, y = b.y + gap, w = b.w - 2 * gap, h = b.h - 2 * gap;
        if (w < 2 || h < 2) return;
        const bool rest = who[i] == REST, here = !rest && who[i] == files.chosen, folder = !rest && files.entry[who[i]].folder;
        const uint32_t color = rest ? RAISED : folder ? FOLDERS : FILES;
        const float r = fminf(12, fminf(w, h) / 2);
        if (here) p.round_box(x - 5, y - 5, w + 10, h + 10, r + 5, BAR), p.round_box(x + 1, y + 1, w - 2, h - 2, r, color);
        else p.round_box(x, y, w, h, r, color);
        if (w < 90 || h < 48) return;
        p.clip((int)x, (int)y, (int)w, (int)h);
        const int edge = w < 160 ? 10 : 18, left = (int)x + edge, most = (int)w - 2 * edge, line = (int)y + 41;
        char name[40], size[24];
        snprintf(name, sizeof name, "%d smaller", others);
        size_words(size, sizeof size, rest ? others_size : sizes.of(who[i]));
        const Letters &large = w > 200 && h > 90 ? body : small;
        p.text_short(left, line, large, rest ? SOFT : INK, rest ? name : files.entry[who[i]].name, most);
        if (h > 90) p.text_short(left, line + 36, small, Paper::mix(color, INK, 0.75f), size, most);
        if (folder && w > 150 && h > 170) draw_inner(p, who[i], {x + 12, y + 94, w - 24, h - 106}, Paper::mix(color, LEAF, 0.22f));
        p.clip();
    }

    void draw_inner(Paper &p, int of, const Block &area, uint32_t color) const   // what is in the folder, without names
    {
        double size[MOST_INNER] = {};
        int n = 0;
        for (int i = 0, count = sizes.part_count(); i < count; i++) {
            const Sizes::Part &part = sizes.part(i);
            if (part.of != of) continue;
            const double bytes = (double)part.size;          // the largest ones, in their order
            if (n < MOST_INNER) n++;
            else if (size[n - 1] >= bytes) continue;
            int at = n - 1;
            for (; at > 0 && size[at - 1] < bytes; at--) size[at] = size[at - 1];
            size[at] = bytes;
        }
        if (!n) return;
        Block block[MOST_INNER];
        lay(size, n, area, block);
        for (int i = 0; i < n; i++) if (block[i].w > 6 && block[i].h > 6) p.round_box(block[i].x + 2, block[i].y + 2, block[i].w - 4, block[i].h - 4, 6, color);
    }
};
