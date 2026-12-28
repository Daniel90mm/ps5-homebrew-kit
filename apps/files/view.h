// What is on the screen and what each button does: the list with a preview, the menu, the reader, and the map in map.h.
// Structure: a list beside its preview, one bright bar for what is chosen. Calls of the console: none.
#pragma once
#include <time.h>
#include "browser.h"
#include "look.h"
#include "map.h"

struct Input { int move, across, page; bool open, back, menu, map; };     // -1: up or left, 1: down or right

struct View {
    enum { LIST_RIGHT = 1200, SIDE = 1288, ROW = 72, ROWS = 10, LINE = 40, MENU_W = 600, MENU_ROW = 64, MOST_LINES = 65536 };
    enum Screen { LIST, MENU, READER, MAP };
    enum Act { SORT, HIDDEN, GO };
    struct Item { const char *words; Act act; int order; const char *place; };

    Browser files;
    Map map;
    Screen screen = LIST, under = LIST;          // under: where the reader goes back to
    float bar = 0, first = 0, menu_in = 0, arrived = 0, still = 0;       // bar, first: rows, and they glide to where they belong
    char note[160] = "";                         // what went wrong, until the next button
    bool looked = false;
    int inside = 0, head = 0;                    // of the chosen one: things in the folder, or the error of reading its text
    Item item[24];
    int items = 0, picked = 0;
    const char *line[MOST_LINES + 1];            // where each line of the reader begins
    int lines = 0, at = 0;

    void start(const char *root)
    {
        files.root = root;
        if (files.open(files.there("/data/homebrew") ? "/data/homebrew" : "/")) complain("Cannot open this folder", errno);
        settle();
    }

    void step(const Input &in, float seconds)
    {
        if (in.move || in.page || in.open || in.back || in.menu || in.map || in.across) note[0] = 0;
        if (screen == LIST) list(in);
        else if (screen == MAP) on_map(in);
        else if (screen == MENU) menu(in);
        else reader(in);
        const float near = 1 - expf(-seconds * 22);
        if (screen == MAP) map.step(files, seconds);
        bar += ((float)files.chosen - bar) * near;
        first += (goal() - first) * near;
        menu_in += ((screen == MENU ? 1.0f : 0.0f) - menu_in) * near;
        arrived += (1 - arrived) * near;
        still += seconds;
        if (screen == LIST && !looked && still > 0.12f) look();    // not while the list runs past: that would open every file on the way
    }

    void draw(Paper &p) const
    {
        p.clip();
        p.box(0, 0, Paper::W, Paper::H, PAPER);
        if (screen == READER) { draw_reader(p); return; }
        draw_top(p);
        if (screen == MAP) { map.draw(p, files); draw_hints(p); return; }
        draw_list(p);
        draw_side(p);
        draw_hints(p);
        if (menu_in > 0.01f) draw_menu(p);
    }

private:
    static int within(int i, int count) { return i < 0 || !count ? 0 : i >= count ? count - 1 : i; }
    static float glow(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }

    void complain(const char *what, int error) { snprintf(note, sizeof note, "%s: %s", what, strerror(error)); }
    float goal() const                           // the first row that is shown: the chosen one stays away from the edge
    {
        const float most = fmaxf((float)(files.count - ROWS), 0), c = (float)files.chosen;
        return fminf(fmaxf(fminf(fmaxf(first, c - ROWS + 3), c - 2), 0), most);
    }
    void chose() { looked = false, still = 0; }
    void settle() { chose(); bar = (float)files.chosen, first = 0, first = goal(), arrived = 0; }
    void look()
    {
        looked = true;
        files.length = 0, inside = 0, head = 0;
        if (!files.count) return;
        if (files.now()->folder) inside = files.inside();
        else head = files.read(false);
    }

    void list(const Input &in)
    {
        const int was = files.chosen, wanted = was + in.move + (in.page + in.across) * (ROWS - 1);
        files.chosen = within(wanted, files.count);
        if (files.chosen != was) chose();
        if (in.menu) { fill_menu(); screen = MENU; return; }
        if (in.map) { screen = MAP; map.begin(files); return; }
        go(in);
    }

    void on_map(const Input &in)
    {
        if (in.map) { map.stop(); screen = LIST; settle(); return; }
        map.move(files, in.across, in.move);
        if (!in.back && !in.open) return;
        if (!in.back && !files.count) return;
        const bool moves = in.back || files.now()->folder;       // the folder changes, so nobody may count in the old one
        if (moves) map.stop();
        go(in);
        if (moves) map.begin(files);
    }

    void go(const Input &in)                     // Circle and Cross, on the list and on the map
    {
        if (in.back) {
            if (const int error = files.up()) complain("Cannot open the folder above", error);
            else settle();
        } else if (in.open && files.count) {
            if (files.now()->folder) {
                if (const int error = files.enter()) complain("Cannot open this folder", error);
                else settle();
            } else if (const int error = files.read(true)) {
                chose();
                if (error == EILSEQ) snprintf(note, sizeof note, "This file is not text, so there is nothing to read here");
                else if (error == EINVAL) snprintf(note, sizeof note, "This is not a file that can be read");
                else complain("Cannot read this file", error);
            } else wrap(), at = 0, under = screen, screen = READER;
        }
    }

    void fill_menu()
    {
        static const char *const usb[] = {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3", "/mnt/usb4", "/mnt/usb5", "/mnt/usb6", "/mnt/usb7"};
        items = 0;
        item[items++] = {"Name", SORT, BY_NAME, nullptr};
        item[items++] = {"Largest first", SORT, BY_SIZE, nullptr};
        item[items++] = {"Newest first", SORT, BY_DATE, nullptr};
        item[items++] = {"Hidden files", HIDDEN, 0, nullptr};
        if (files.there("/data/homebrew")) item[items++] = {"Homebrew", GO, 0, "/data/homebrew"};
        if (files.there("/data")) item[items++] = {"Data", GO, 0, "/data"};
        item[items++] = {"The whole console", GO, 0, "/"};
        for (const char *u : usb) if (items < 11 && files.mounted(u, "/mnt")) item[items++] = {"USB disk", GO, 0, u};
        picked = 0;
    }

    void menu(const Input &in)
    {
        picked = within(picked + in.move, items);
        if (in.back || in.menu) { screen = LIST; return; }
        if (!in.open) return;
        const Item &i = item[picked];
        if (i.act == GO) {
            if (const int error = files.open(i.place)) complain("Cannot open this folder", error);
            else settle();
            screen = LIST;
            return;
        }
        if (i.act == SORT) files.order = (Order)i.order;
        else files.hidden = !files.hidden;
        files.again();
        settle();
    }

    void wrap()
    {
        lines = 0;
        for (char *c = files.text; *c; c++) if (*c == '\t' || *c == '\r') *c = ' ';
        for (const char *s = files.text; *s && lines < MOST_LINES;) {
            line[lines++] = s;
            s = line_end(s, RIGHT - LEFT);
            if (*s == '\n') s++;
        }
        line[lines] = files.text + files.length;
    }
    static const char *line_end(const char *s, int width)    // at the end of the line, or where it is full
    {
        int pen = 0;
        for (const char *start = s; *s && *s != '\n';) {
            const char *before = s;
            pen += Paper::find(small, Paper::next(s)).step;
            if (pen > width * 64 && before > start) return before;
        }
        return s;
    }

    enum { READER_TOP = 196, READER_LINES = 19 };
    int last_top() const { return lines > READER_LINES ? lines - READER_LINES : 0; }
    void reader(const Input &in)
    {
        if (in.back) { screen = under; chose(); return; }
        at += in.move + (in.page + in.across) * (READER_LINES - 1);
        if (in.menu) at = at < last_top() ? last_top() : 0;
        at = at < 0 ? 0 : at > last_top() ? last_top() : at;
    }

    // ---- the pictures ----

    void draw_top(Paper &p) const
    {
        const char *name = strrchr(files.path, '/') + 1;
        p.text_short(LEFT, 128, title, INK, *name ? name : "The whole console", 1290);
        p.text_short(LEFT, 180, small, SOFT, files.path, 1290);
        char words[80];
        if (screen == MAP) { map.draw_top(p); return; }
        const int plain = files.count - files.folders;
        snprintf(words, sizeof words, "%s%d folder%s, %d file%s", files.more ? "the first " : "", files.folders, files.folders == 1 ? "" : "s", plain, plain == 1 ? "" : "s");
        p.text_right(RIGHT, 128, small, SOFT, words);
    }

    void rows(Paper &p, bool on_bar, float slide) const
    {
        for (int i = (int)first; i < files.count && (float)i < first + ROWS + 1; i++) {
            const Entry &e = files.entry[i];
            const int x = LEFT + 24 + (int)slide, y = TOP + (int)lroundf(((float)i - first) * ROW);
            const uint32_t ink = on_bar ? (uint32_t)ON_BAR : Paper::mix(PAPER, INK, arrived), quiet = on_bar ? (uint32_t)ON_BAR : Paper::mix(PAPER, SOFT, arrived);
            if (e.folder) folder_sign(p, (float)x, (float)y + 21, on_bar ? (uint32_t)ON_BAR : Paper::mix(PAPER, LEAF, arrived));
            else file_sign(p, (float)x, (float)y + 20, quiet);
            char size[24] = "";
            if (e.plain) size_words(size, sizeof size, e.size), p.text_right(LIST_RIGHT - 28, y + 46, small, quiet, size);
            p.text_short(x + 64, y + 47, body, ink, e.name, LIST_RIGHT - LEFT - (e.plain ? 294 : 116));
        }
    }

    void draw_list(Paper &p) const
    {
        if (!files.count) { p.text(LEFT, TOP + 47, body, SOFT, "Nothing in this folder"); return; }
        const float slide = (1 - arrived) * 36;
        p.clip(LEFT, TOP, LIST_RIGHT - LEFT, ROWS * ROW);
        rows(p, false, slide);
        // The bar on top, and what it covers once more in dark letters: so a letter changes its color exactly at the bar's edge.
        const int y = TOP + (int)lroundf((bar - first) * ROW);
        p.round_box(LEFT, (float)y, LIST_RIGHT - LEFT, ROW, 14, BAR);
        const int from = y > TOP ? y : (int)TOP, to = y + ROW < TOP + ROWS * ROW ? y + (int)ROW : TOP + ROWS * ROW;
        p.clip(LEFT, from, LIST_RIGHT - LEFT, to - from);
        rows(p, true, slide);
        p.clip();
        if (files.count > ROWS) track(p, LIST_RIGHT + 24, TOP, ROWS * ROW, first / (float)files.count, (float)ROWS / (float)files.count);
    }

    static void track(Paper &p, int x, int y, int h, float from, float part)     // where we are in something long
    {
        p.round_box((float)x, (float)y, 6, (float)h, 3, RAISED);
        const float size = fmaxf((float)h * part, 40);
        p.round_box((float)x, (float)y + ((float)h - size) * glow(from / fmaxf(1 - part, 0.0001f)), 6, size, 3, SOFT);
    }

    void draw_side(Paper &p) const
    {
        if (!files.count) return;
        const Entry &e = *files.now();
        const int wide = RIGHT - SIDE;
        int y = TOP + 47;
        const char *s = e.name;
        for (int i = 0; i < 3 && *s; i++, y += 46) {         // the whole name, on three lines at most
            const char *end = Paper::fits(body, s, wide);
            if (i == 2) p.text_short(SIDE, y, body, INK, s, wide);
            else p.text(SIDE, y, body, INK, s, end);
            s = end;
        }
        char words[96], size[24];
        if (e.folder) {
            if (!looked) snprintf(words, sizeof words, "Folder");
            else if (inside < 0) snprintf(words, sizeof words, "Folder, may not be opened");
            else if (!inside) snprintf(words, sizeof words, "Empty folder");
            else snprintf(words, sizeof words, "Folder with %d thing%s", inside, inside == 1 ? "" : "s");
        } else if (e.plain) size_words(size, sizeof size, e.size), snprintf(words, sizeof words, "File, %s", size);
        else snprintf(words, sizeof words, "Not a file that can be read");
        p.text(SIDE, y, small, SOFT, words), y += LINE;
        const time_t t = (time_t)e.changed;
        struct tm day;
        if (t && localtime_r(&t, &day)) strftime(words, sizeof words, "Changed %e %b %Y, %H:%M", &day), p.text(SIDE, y, small, SOFT, words);
        y += 36;
        if (e.folder || !looked) return;
        p.box(SIDE, y, wide, 2, EDGE), y += 48;
        if (head == EILSEQ) { p.text(SIDE, y, small, SOFT, "Not text"); return; }
        if (head || !files.length) { if (e.plain) p.text(SIDE, y, small, SOFT, head ? "May not be read" : "Empty"); return; }
        const char *at_line = files.text;
        for (; *at_line && y < TOP + ROWS * ROW; y += LINE) {
            const char *end = strchr(at_line, '\n');
            char one[200];
            snprintf(one, sizeof one, "%.*s", (int)fminf((float)(end ? end - at_line : (long)strlen(at_line)), 150), at_line);
            for (char *c = one; *c; c++) if (*c == '\t' || *c == '\r') *c = ' ';
            p.text_short(SIDE, y, small, Paper::mix(INK, PAPER, 0.15f), one, wide);
            if (!end) return;
            at_line = end + 1;
        }
    }

    void draw_hints(Paper &p) const
    {
        if (note[0]) { p.text_short(LEFT, HINTS + 9, small, BAR, note, RIGHT - LEFT); return; }
        int x = LEFT;
        if (files.count) x = hint(p, x, CROSS, files.now()->folder ? "Open" : "Read");
        if (files.path[1]) x = hint(p, x, CIRCLE, "Back");
        if (screen == MAP) { hint(p, x, SQUARE, "List"); map.draw_chosen(p, files); return; }
        x = hint(p, x, TRIANGLE, "Menu");
        x = hint(p, x, SQUARE, "Map");
        if (files.count > ROWS) x = hint(p, x, SHOULDERS, "Page");
        hint(p, x, OPTIONS, "Leave");
    }

    void draw_menu(Paper &p) const
    {
        p.box(0, 0, Paper::W, Paper::H, PAPER, 0.62f * menu_in);
        const int x = Paper::W - (int)lroundf((float)MENU_W * menu_in), wide = MENU_W - 96;
        p.box(x, 0, MENU_W, Paper::H, RAISED);
        p.box(x, 0, 2, Paper::H, EDGE);
        int y = 84;
        for (int i = 0; i < items; i++, y += MENU_ROW) {
            const Item &m = item[i];
            const char *heading = i == 0 ? "Sort by" : m.act == HIDDEN ? "Show" : m.act == GO && item[i - 1].act != GO ? "Go to" : nullptr;
            if (heading) y += i ? 28 : 0, p.text(x + 72, y + 24, small, SOFT, heading), y += 44;
            const bool here = i == picked;
            const uint32_t ink = here ? ON_BAR : INK;
            if (here) p.round_box((float)x + 48, (float)y, (float)wide, MENU_ROW, 14, BAR);
            p.text(x + 72, y + 43, body, ink, m.words);
            const float cx = (float)(x + 48 + wide - 40), cy = (float)y + 32;
            if (m.place) p.text_right(x + 48 + wide - 24, y + 42, small, here ? ON_BAR : SOFT, m.place);
            else if (m.act == HIDDEN ? files.hidden : files.order == m.order)
                p.line(cx - 10, cy, cx - 3, cy + 8, 4, ink), p.line(cx - 3, cy + 8, cx + 11, cy - 8, 4, ink);
        }
        const int end = hint(p, x + 72, CROSS, "Choose");
        hint(p, end, CIRCLE, "Close");
    }

    void draw_reader(Paper &p) const
    {
        p.text_short(LEFT, 128, title, INK, files.now()->name, 1290);
        char words[80];
        snprintf(words, sizeof words, "line %d to %d of %d%s", lines ? at + 1 : 0, at + READER_LINES < lines ? at + READER_LINES : lines, lines, files.cut ? ", the file's end" : "");
        p.text_right(RIGHT, 128, small, SOFT, words);
        if (!lines) p.text(LEFT, READER_TOP + 30, body, SOFT, "This file is empty");
        for (int i = 0; i < READER_LINES && at + i < lines; i++) {
            const char *s = line[at + i], *end = line[at + i + 1];
            if (end > s && end[-1] == '\n') end--;
            p.text(LEFT, READER_TOP + 30 + i * LINE, small, INK, s, end);
        }
        if (lines > READER_LINES) track(p, RIGHT + 24, READER_TOP, READER_LINES * LINE, (float)at / (float)lines, (float)READER_LINES / (float)lines);
        int x = hint(p, LEFT, CIRCLE, "Back");
        if (lines <= READER_LINES) return;
        x = hint(p, x, TRIANGLE, at < last_top() ? "To the end" : "To the start");
        hint(p, x, SHOULDERS, "Page");
    }
};
