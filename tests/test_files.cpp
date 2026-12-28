// For test_files.py: the parts of apps/files without the program around them. argv[1]: a folder that the test filled.
#include <assert.h>
#include <stdlib.h>
#include "../apps/files/view.h"
#include "../apps/island-ps5/video.h"

static Paper paper;
static Browser files;
static Sizes sizes;
static View view;

static int find(const Browser &b, const char *name)
{
    for (int i = 0; i < b.count; i++) if (!strcmp(b.entry[i].name, name)) return i;
    return -1;
}

static void blocks_fill_the_area_in_proportion()
{
    srand(1);
    for (int round = 0; round < 300; round++) {
        double size[41], all = 0;
        const int n = 1 + rand() % 41;
        for (double &s : size) s = pow(10, rand() % 1000 / 200.0);
        std::sort(size, size + n, [](double a, double b) { return a > b; });
        for (int i = 0; i < n; i++) all += size[i];
        const Block area = {96, 232, 1728, 720};
        Block b[41];
        lay(size, n, area, b);
        for (int i = 0; i < n; i++) {
            assert(fabs((double)b[i].w * b[i].h - size[i] / all * 1728 * 720) < 60);
            assert(b[i].x > 95.5f && b[i].y > 231.5f && b[i].x + b[i].w < 1824.5f && b[i].y + b[i].h < 952.5f);
            for (int j = 0; j < i; j++)
                assert(fminf(b[i].x + b[i].w, b[j].x + b[j].w) - fmaxf(b[i].x, b[j].x) < 0.5f || fminf(b[i].y + b[i].h, b[j].y + b[j].h) - fmaxf(b[i].y, b[j].y) < 0.5f);
        }
    }
}

static void a_sharp_picture_lies_as_a_coarse_one_does()
{
    enum { PIXELS = Video::BUFFER_BYTES / 4 };
    alignas(64) static uint32_t coarse[PIXELS], sharp[PIXELS], low[480 * 270], full[1920 * 1080];
    static Video video;
    for (uint32_t &d : low) d = (uint32_t)rand() & 0xffffff;
    for (int i = 0; i < 1920 * 1080; i++) full[i] = low[i / 1920 / 4 * 480 + i % 1920 / 4];
    video.tiles[0] = coarse, video.draw(low);
    video.tiles[0] = sharp, video.draw_sharp(full);
    assert(!memcmp(coarse, sharp, sizeof sharp));
    for (int i = 0; i < 1920 * 1080; i++) full[i] = (uint32_t)i;             // and each pixel at its own place
    video.draw_sharp(full);
    for (uint32_t y = 0; y < 1080; y++) for (uint32_t x = 0; x < 1920; x++) {
        const uint32_t row = (y >> 7) * (15u << 14), at = row + (Video::tile_x(x) ^ (Video::tile_y(y) - row)), n = y * 1920 + x;
        assert(sharp[at] == (0xff000000 | (n & 0xff) << 16 | (n & 0xff00) | n >> 16));
    }
}

static void letters_of_every_kind()
{
    const char *s = "aø…";
    assert(Paper::next(s) == 'a' && Paper::next(s) == 0xf8 && Paper::next(s) == 0x2026 && !*s);
    for (const char *broken : {"\xff", "\xc3", "\xe2\x80", "\xf0\x9f\x98", "\x80", "\xc0\x80"}) {
        const char *at = broken;
        while (*at) Paper::next(at);             // must stop at the end and not run over it
        assert(at == broken + strlen(broken));
    }
    assert(Paper::width(body, "\xff") == Paper::width(body, "漢"));           // both are the box
    const char *wide = "WWWW";
    assert(Paper::fits(body, wide, 1) == wide + 1);                         // at least one, or a caller's loop never ends
}

static void folders_and_files(const char *root)
{
    files.root = root;
    assert(!files.open("/") && files.count == 6 && files.folders == 2);
    assert(!strcmp(files.entry[0].name, "deep") && !strcmp(files.entry[1].name, "two") && !strcmp(files.entry[2].name, "Apple"));
    files.order = BY_SIZE, files.sort("Apple");
    assert(!strcmp(files.entry[2].name, "long.txt") && !strcmp(files.now()->name, "Apple"));
    files.order = BY_NAME, files.hidden = true, files.again();
    assert(files.count == 7 && find(files, ".secret") >= 0 && !strcmp(files.now()->name, "Apple"));
    files.hidden = false, files.again();

    files.chosen = find(files, "pipe");
    assert(!files.now()->plain && files.read(true) == EINVAL);              // opening it would wait for ever
    files.chosen = find(files, "binary");
    assert(files.read(true) == EILSEQ && !files.length);
    files.chosen = find(files, "long.txt");
    assert(!files.read(true) && files.cut && files.length <= Browser::TEXT && files.length > Browser::TEXT - 100);
    assert(!strncmp(files.text, "line ", 5) && !strcmp(files.text + files.length - 5, "last\n"));
    assert(!files.read(false) && files.length == Browser::HEAD && !strncmp(files.text, "line 0\n", 7));

    files.chosen = find(files, "deep");
    assert(files.inside() == 2 && !files.enter() && !strcmp(files.path, "/deep"));
    assert(files.open("/no such folder") == ENOENT && !strcmp(files.path, "/deep") && files.count == 2);     // all stays
    assert(!files.up() && !strcmp(files.path, "/") && !strcmp(files.now()->name, "deep"));
    assert(!files.up() && !strcmp(files.path, "/"));

    sizes.start(files);
    while (!sizes.done()) usleep(1000);
    assert(sizes.of(find(files, "deep")) == 3500);                          // 1000 + 2500; the link to "two" and the link up are not followed
    assert(sizes.of(find(files, "two")) == 7000000000 && sizes.of(find(files, "binary")) == 300 && !sizes.of(find(files, "pipe")));
    int64_t parts = 0;
    for (int i = 0; i < sizes.part_count(); i++) if (sizes.part(i).of == find(files, "deep")) parts += sizes.part(i).size;
    assert(parts == 3500);
    sizes.stop();
    for (int i = 0; i < 200; i++) sizes.start(files);                       // stopped in the middle, again and again
    sizes.stop();
}

static void any_buttons_in_any_order(const char *root)
{
    srand(7);
    view.start(root);
    for (int i = 0; i < 6000; i++) {
        Input in = {};
        const int key = rand() % 12;
        if (key < 4) in.move = key & 1 ? 1 : -1;
        else if (key < 6) in.across = key & 1 ? 1 : -1;
        else if (key == 6) in.page = rand() & 1 ? 1 : -1;
        else if (key < 9) in.open = true;
        else if (key == 9) in.back = true;
        else if (key == 10) in.menu = true;
        else in.map = true;
        view.step(in, 0.016f);
        for (int k = rand() % 3; k; k--) view.step({}, 0.05f);
        assert(view.files.chosen >= 0 && (view.files.chosen < view.files.count || !view.files.count));
        if (!(i % 40)) view.draw(paper);
    }
    view.map.stop();
}

int main(int, char **words)
{
    blocks_fill_the_area_in_proportion();
    a_sharp_picture_lies_as_a_coarse_one_does();
    letters_of_every_kind();
    folders_and_files(words[1]);
    any_buttons_in_any_order(words[1]);
    puts("all right");
}
