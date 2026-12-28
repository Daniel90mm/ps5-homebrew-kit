// The laptop's test of the PS5 program: main.cpp itself, with stand-ins for Sony's calls. tests/test_island_ps5.py builds and
// drives it. The stand-ins check order, sizes and values, and repeat what guides/tv-picture.md and guides/controller.md assume: that the
// PS5 takes the same calls is NOT shown here.
//
//   check tiles                         every dot of a picture is where another formula expects it
//   check still                         a frame in which nothing happens takes no memory from the heap
//   check talk FOLDER PIECE < request   one answer: prints the turns that the mind gets, and what the game gets
//   check play script FRAMES            the whole program with the play of tests/platform_script.h; prints the pictures' hash
//   check play route HOW                ... with the player of tests/play_island.cpp, to the end of the game
//   check play idle FRAMES              ... with nobody touching anything
//
// Environment. FAULT: calls by name that are refused, "no" and a name for one that is missing, "hang" and a name for one that
// never returns; lost: the controller goes away after 200 pictures; crash: a fault in the program; term: SIGTERM; late, never: a
// job is on the graphics chip that ends 300 ms after the program wants to end, or never; clears, stalls: the mind takes 4
// seconds for its memory, and says that it goes on, or does not. MIND: standin, slow, silent,
// hostile, breaks, noload. DUMP: a file for the last picture (PPM).
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <new>
#include <set>
#include <thread>
#include <errno.h>
#include <stdlib.h>
#include <sys/mman.h>

static long taken_from_heap;
__attribute__((noinline)) void *operator new(size_t n) { __atomic_add_fetch(&taken_from_heap, 1, __ATOMIC_RELAXED); if (void *p = malloc(n)) return p; abort(); }
__attribute__((noinline)) void operator delete(void *p) noexcept { free(p); }
__attribute__((noinline)) void operator delete(void *p, size_t) noexcept { free(p); }

namespace mind { class Mind; }
static mind::Mind *newMind();
#include "../gpu-memory/running.h"
#define CHECK
#define main island_main
#include "main.cpp"
#undef main
#undef CHECK
#include "../mind/mind_stand_in.h"
#include "platform_script.h"
#include "replay.h"
static void hand(const isle::Pad &);
namespace bot {
#include "bot.h"                     // tests/play_island.cpp, whose player holds this program's controller (the test makes it)
}

static void need(bool good, const char *what) { if (!good) { fprintf(stderr, "CHECK FAILED: %s\n", what); _exit(99); } }

// The most memory this program has held. Not ru_maxrss: Linux keeps there the peak of the program that started this one.
static long peakMB() {
    long kb = 0;
    char line[128];
    FILE *f = fopen("/proc/self/status", "r");
    while (f && fgets(line, sizeof line, f))
        if (sscanf(line, "VmHWM: %ld", &kb) == 1) break;
    if (f) fclose(f);
    need(kb > 0, "the peak memory is read");
    return kb >> 10;
}
static bool fault(const std::string &name)
{
    const char *set = getenv("FAULT");
    return set && (" " + std::string(set) + " ").find(" " + name + " ") != std::string::npos;
}
static int32_t refusal(const char *name)
{
    if (fault(std::string("hang") + name)) for (;;) pause();
    return fault(name) ? (int32_t)0x80290001 : 0;
}

// ---- Memory and the TV ----
static uint8_t *memory;
static int shown = -1, flips;
static bool tv_open, tv_registered;
static double step = 1 / 30.0;
double fakeSeconds() { return flips * step; }
static std::string plays, how;

extern "C" {
int64_t sceKernelGetDirectMemorySize(void) { return 0; }
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t bytes, size_t alignment, int type, int64_t *start)
{
    need(!from && !to && bytes == 20 << 20 && alignment == 2 << 20 && type == 3 && !memory, "direct memory");
    *start = 0x40000000;
    return refusal("sceKernelAllocateDirectMemory");
}
int32_t sceKernelMapDirectMemory(void **address, size_t bytes, int rights, int flags, int64_t start, size_t alignment)
{
    need(rights == 0x33 && !flags && start == 0x40000000 && alignment == 2 << 20, "sceKernelMapDirectMemory");
    void *const at = mmap((void *)0x7e0200200000, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    need(at != MAP_FAILED, "mmap");
    *address = memory = (uint8_t *)at;
    return refusal("sceKernelMapDirectMemory");
}
int32_t sceKernelReleaseDirectMemory(int64_t, size_t) { return 0; }
int32_t sceKernelMapNamedFlexibleMemory(void **, size_t, int, int, const char *) { return -1; }
int32_t sceKernelUsleep(unsigned us) { usleep(us / 10); return 0; }
int klog_printf(const char *, ...) { return 0; }
}

// Where a pixel is, worked out in another way than in video.h: the formula of ZiZc3/Hydroid, src/display.c, in bytes.
static size_t tiled(uint32_t x, uint32_t y)
{
    const uint32_t in = ((y << 4) & 0x70) ^ ((y << 5) & 0xf00) ^ ((y << 9) & 0x1000) ^ ((y << 8) & 0x4000) ^ ((x << 2) & 0xc)
                        ^ ((x << 5) & 0x380) ^ ((x << 4) & 0x400) ^ ((x << 6) & 0x800) ^ ((x << 9) & 0xa000);
    return ((size_t)((y >> 7) * 15 + (x >> 7)) << 16) + in;
}
static uint32_t dot(const uint8_t *buffer, uint32_t x, uint32_t y)   // back to 0xRRGGBB
{
    const uint8_t *p = buffer + tiled(x, y);
    need(p[3] == 0xff, "a dot that nobody drew");
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

static int32_t v_open(int32_t user, int32_t bus, int32_t index, const void *more)
{
    need(user == 0xff && !bus && !index && !more && !tv_open, "sceVideoOutOpen");
    if (refusal("sceVideoOutOpen")) return refusal("sceVideoOutOpen");
    tv_open = true;
    return 7;
}
static int32_t v_close(int32_t h) { need(h == 7 && tv_open && !tv_registered, "sceVideoOutClose"); tv_open = false; return 0; }
static int32_t v_rate(int32_t h, int32_t rate) { need(h == 7 && !rate, "sceVideoOutSetFlipRate"); return refusal("sceVideoOutSetFlipRate"); }
static void v_describe(uint8_t *to, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height, uint64_t a, uint32_t b, uint64_t c)
{
    need(format == 0x8000000022000000 && !tiling && width == 1920 && height == 1080 && !a && !b && !c, "sceVideoOutSetBufferAttribute2");
    memset(to, 0x5a, 80);
}
static int32_t v_register(int32_t h, int32_t set, int32_t first, void **b, int32_t count, const uint8_t *how_, int32_t kind, void *more)
{
    need(h == 7 && !set && !first && count == 2 && how_[0] == 0x5a && how_[79] == 0x5a && !kind && !more, "sceVideoOutRegisterBuffers2");
    need(b[0] == memory && b[4] == memory + 0xa00000 && !b[1] && !b[5], "TV buffers");
    if (refusal("sceVideoOutRegisterBuffers2")) return refusal("sceVideoOutRegisterBuffers2");
    tv_registered = true;
    return 0;
}
static int32_t v_unregister(int32_t h, int32_t set) { need(h == 7 && !set && tv_registered, "sceVideoOutUnregisterBuffers"); tv_registered = false; return 0; }
static int32_t v_flip(int32_t h, int32_t buffer, uint32_t mode, int64_t)
{
    need(h == 7 && tv_registered && buffer != shown && (buffer == 0 || buffer == 1) && mode == 1, "sceVideoOutSubmitFlip");
    flips++;
    if (fault("crash") && flips == 100) raise(SIGSEGV);
    if (fault("term") && flips == 100) kill(getpid(), SIGTERM);
    if (flips > 100 && refusal("sceVideoOutSubmitFlip")) return shown = buffer, refusal("sceVideoOutSubmitFlip");
    shown = buffer;
    if (plays == "script")
        for (uint32_t y = 0; y < 270; y++) for (uint32_t x = 0; x < 480; x++) hash = (hash ^ dot(memory + buffer * 0xa00000, x * 4 + flips % 4, y * 4 + flips / 4 % 4)) * 1099511628211u;
    return 0;
}
static int32_t v_pending(int32_t h) { static int asked; need(h == 7, "sceVideoOutIsFlipPending"); return refusal("sceVideoOutIsFlipPending") ? refusal("sceVideoOutIsFlipPending") : ++asked % 3 != 0; }

// ---- The controller and the sound ----
enum { USER = 0x1234, OUR_PAD = 7, TV_PORT = 0x20, COIL_PORT = 0x21, SPEAKER_PORT = 0x22 };
static bool pad_is_open, port_open[3], light_on, wide;
static int steps_felt, lights, sounds[3], loudest;
static std::mutex door;
static std::condition_variable bell;
static bool handed, bot_left;                    // a state of the player's controller waits; the player is done
static PadState hold;

static void dump(const char *name)
{
    FILE *f = fopen(name, "wb");
    need(f != nullptr, "DUMP");
    fprintf(f, "P6 1920 1080 255\n");
    for (uint32_t y = 0; y < 1080; y++) for (uint32_t x = 0; x < 1920; x++) {
        const uint32_t c = dot(memory + shown * 0xa00000, x, y);
        fputc((int)(c >> 16), f), fputc((int)(c >> 8 & 255), f), fputc((int)(c & 255), f);
    }
    fclose(f);
}

static PadState atRest() { PadState s; memset(&s, 0, sizeof s); s.left[0] = s.left[1] = s.right[0] = s.right[1] = 128, s.connected = 1; return s; }

// The player of play_island.cpp: gives one state, and waits until the game has made a picture of it and asks for the next.
static void hand(const Pad &p)
{
    PadState s = atRest();
    const bool on[] = {p.cross, p.circle, p.square, p.triangle, p.options, p.up, p.down, p.left, p.right, p.run, p.kiko, p.toggle3d, p.note != 0};
    static const uint32_t bit[] = {PAD_CROSS, PAD_CIRCLE, PAD_SQUARE, PAD_TRIANGLE, PAD_OPTIONS, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_R2, PAD_L3, PAD_R3, PAD_L2};
    for (size_t i = 0; i < sizeof bit / sizeof bit[0]; i++) if (on[i]) s.buttons |= bit[i];
    const auto axis = [](float v) { return (uint8_t)std::max(0.0f, std::min(255.0f, 128 + v * 128)); };
    s.left[0] = axis(p.x), s.left[1] = axis(p.y), s.right[0] = axis(p.lookX);
    std::unique_lock<std::mutex> l(door);
    hold = s, handed = true;
    bell.notify_all();
    bell.wait(l, [] { return !handed; });
}
static void playToTheEnd()
{
    static bot::Bot b("", false);
    b.frame();                                   // the game takes no button in its first picture, which lasts no time
    b.route(how);
    need(theGame().screen == TITLE, "the title after the end");
    printf("the player finished %s\n", how.c_str());
    b.pick(I_QUIT);
    std::unique_lock<std::mutex> l(door);
    bot_left = true;
    bell.notify_all();
}

static int32_t u_init(const void *p) { need(!p, "sceUserServiceInitialize"); return (int32_t)0x80960003; }  // as when done before
static int32_t u_front(int32_t *user) { *user = USER; return refusal("sceUserServiceGetForegroundUser"); }
static int32_t p_init() { return refusal("scePadInit"); }
static int32_t p_open(int32_t user, int32_t type, int32_t index, const void *p)
{
    need(user == USER && !type && !index && !p && !pad_is_open, "scePadOpen");
    if (fault("taken")) return PAD_ALREADY_OPEN;
    if (refusal("scePadOpen")) return refusal("scePadOpen");
    pad_is_open = true;
    return OUR_PAD;
}
static int32_t p_handle(int32_t user, int32_t type, int32_t index) { need(user == USER && !type && !index && fault("taken"), "scePadGetHandle"); return OUR_PAD; }
static int32_t p_close(int32_t pad) { need(pad == OUR_PAD && pad_is_open && !light_on && !wide, "scePadClose"); pad_is_open = false; return 0; }
static int32_t p_read(int32_t pad, void *to)
{
    need(pad == OUR_PAD && (pad_is_open || fault("taken")), "scePadReadState");
    PadState s = atRest();
    if (plays == "script") {
        // The menus that only the PS5 has are out of the way, so that the pictures can be compared with the window's.
        theGame().canQuit = false, theGame().touch = -1;
        const Held held = heldAt(flips, false);
        s.buttons = held.buttons, s.left[0] = held.leftX, s.left[1] = held.leftY, s.right[0] = held.rightX;
        if (flips == atoi(how.c_str()) - 1) theGame().quit = true;
    } else if (plays == "idle") {
        if (flips == 10) s.buttons = PAD_CROSS;            // New island
        if (flips == 40) s.buttons = PAD_CIRCLE;           // past the introduction
        if (flips > 60 && flips < 160) s.left[0] = 255;    // a walk
        if (fault("lost") && flips > 200) memset(&s, 0, sizeof s);
        if (fault("menu") && flips > 200) s.buttons = PAD_INTERCEPTED | PAD_CIRCLE;
        if (flips == 260 && theGame().screen == PAUSE) printf("the game is paused\n");
        if (flips == atoi(how.c_str())) theGame().quit = true;
    } else if (flips) {                          // the clock goes with the pictures, and the game leaves out a step of no time
        static std::thread *player;
        if (!player) player = new std::thread(playToTheEnd);
        std::unique_lock<std::mutex> l(door);
        static bool given;
        if (given) handed = false, bell.notify_all();
        bell.wait(l, [] { return handed || bot_left; });
        given = handed;
        if (handed) s = hold;
    }
    memcpy(to, &s, sizeof s);
    return refusal("scePadReadState");
}
static int32_t p_light(int32_t pad, const PadColor *c)
{
    need(pad == OUR_PAD && c->r <= MOST_LIGHT && c->g <= MOST_LIGHT && c->b <= MOST_LIGHT, "light above the ceiling");
    light_on = true, lights++;
    return 0;
}
static int32_t p_unlight(int32_t pad) { need(pad == OUR_PAD, "scePadResetLightBar"); light_on = false; return 0; }
static int32_t p_motors(int32_t pad, const PadMotors *m) { need(pad == OUR_PAD && !m->large && !m->small, "rumble, which the island does not use"); return 0; }
static int32_t p_mode(int32_t pad, int32_t mode) { need(pad == OUR_PAD && (mode == 1 || mode == 2), "scePadSetVibrationMode"); wide = mode == 1; return 0; }
static int32_t p_triggers(int32_t pad, const PadTriggers *t) { need(pad == OUR_PAD && !t->side[0].mode && !t->side[1].mode, "a trigger effect, which the island does not use"); return 0; }

static int32_t a_init() { return 0; }
static int32_t a_open(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format)
{
    static const char *const NAME[] = {"tvsound", "coils", "speaker"};
    const int at = type == SOUND_HAPTIC ? 1 : type == SOUND_SPEAKER ? 2 : 0;
    need(!index && rate == 48000 && format == (at == 2 ? SOUND_MONO : SOUND_STEREO) && !port_open[at], "sceAudioOutOpen");
    need(at ? user == USER && grain == 256 : user == 0xff && type == 0 && grain == 1024, "sceAudioOutOpen's port");
    if (refusal(NAME[at])) return refusal(NAME[at]);
    port_open[at] = true;
    return TV_PORT + at;
}
static int32_t a_play(int32_t port, const void *samples)
{
    static const void *last[3];
    static int16_t copy[3][2048];
    static const size_t BYTES[] = {4096, 1024, 512};
    static const int MOST[] = {32767, MOST_HAPTIC, MOST_SPEAKER};
    const int at = port - TV_PORT;
    need(at >= 0 && at < 3 && port_open[at], "sceAudioOutOutput");
    need(!last[at] || !memcmp(last[at], copy[at], BYTES[at]), "a grain was changed while it played");
    last[at] = samples;
    if (samples) {
        memcpy(copy[at], samples, BYTES[at]);
        int peak = 0;
        for (size_t i = 0; i < BYTES[at] / 2; i++) peak = std::max(peak, abs(copy[at][i]));
        need(peak <= MOST[at], "sound above the ceiling");
        if (at == 1) steps_felt += peak > 200;
        else loudest = std::max(loudest, peak);
    }
    sounds[at]++;
    usleep(at ? 1000 : 4000);                    // faster than life, as the pictures
    return at == 1 ? 0 : refusal("sceAudioOutOutput");
}
static int32_t a_close(int32_t port) { const int at = port - TV_PORT; need(at >= 0 && at < 3 && port_open[at], "sceAudioOutClose"); port_open[at] = false; return 0; }
static int32_t splash() { return 0; }

extern "C" void *fake_dlopen(const char *name, int) noexcept { return fault(std::string("no") + name) ? nullptr : (void *)name; }
extern "C" void *fake_dlsym(void *, const char *name) noexcept
{
    static const struct { const char *name; void *call; } all[] = {
        {"sceVideoOutOpen", (void *)v_open}, {"sceVideoOutClose", (void *)v_close}, {"sceVideoOutSetFlipRate", (void *)v_rate},
        {"sceVideoOutSetBufferAttribute2", (void *)v_describe}, {"sceVideoOutRegisterBuffers2", (void *)v_register},
        {"sceVideoOutUnregisterBuffers", (void *)v_unregister}, {"sceVideoOutSubmitFlip", (void *)v_flip}, {"sceVideoOutIsFlipPending", (void *)v_pending},
        {"sceSystemServiceHideSplashScreen", (void *)splash}, {"sceUserServiceInitialize", (void *)u_init},
        {"sceUserServiceGetForegroundUser", (void *)u_front}, {"scePadInit", (void *)p_init}, {"scePadOpen", (void *)p_open},
        {"scePadGetHandle", (void *)p_handle}, {"scePadClose", (void *)p_close}, {"scePadReadState", (void *)p_read},
        {"scePadSetLightBar", (void *)p_light}, {"scePadResetLightBar", (void *)p_unlight}, {"scePadSetVibration", (void *)p_motors},
        {"scePadSetVibrationMode", (void *)p_mode}, {"scePadSetTriggerEffect", (void *)p_triggers}, {"sceAudioOutInit", (void *)a_init},
        {"sceAudioOutOpen", (void *)a_open}, {"sceAudioOutOutput", (void *)a_play}, {"sceAudioOutClose", (void *)a_close},
    };
    if (fault(std::string("no") + name)) return nullptr;
    for (const auto &one : all) if (!strcmp(one.name, name)) return one.call;
    return nullptr;                              // the microphone, and what the island never calls
}

static bool lateJobEnded();
extern "C" int32_t sceSystemServiceLoadExec(const char *path, const char **words)
{
    need(!strcmp(path, "exit") && !words, "sceSystemServiceLoadExec");
    need(!fault("late") || lateJobEnded(), "no way out while a job runs");
    if (getenv("DUMP") && shown >= 0) dump(getenv("DUMP"));
    printf("end: tv %d %d, controller %d, light %d, ports %d %d %d, felt %d, lights %d, grains %d %d, loudest %d, %ld MB\n", tv_open, tv_registered,
           pad_is_open, light_on, port_open[0], port_open[1], port_open[2], steps_felt, lights, sounds[0], sounds[2], loudest, peakMB());
    if (plays == "script") printf("%016lx\n", (unsigned long)hash);
    fflush(stdout);
    _exit(0);
}

// ---- Minds ----
static mind::StandIn standIn;
static volatile uint32_t mark;                   // that the late job writes
static mind::Mind *newMind()
{
    for (int i = 0; i < 40 && (fault("clears") || fault("stalls")); i++) { usleep(100000); if (fault("clears")) alive(); }
    uint32_t before;
    if (fault("late") || fault("never")) need(job_starts(&mark, 1, &before), "a job starts");
    if (fault("late")) std::thread([] { while (!__atomic_load_n(&gpu_running.over, __ATOMIC_SEQ_CST)) usleep(1000); usleep(300000); mark = 1; }).detach();
    const std::string kind = getenv("MIND") ? getenv("MIND") : "";
    if (kind.empty()) return nullptr;
    if (kind == "slow") standIn.pollsToRead = 100, standIn.pollsAPiece = 12;
    if (kind == "silent") standIn.pollsToRead = 1 << 30;
    if (kind == "breaks") standIn.failAnswer = true;
    if (kind == "noload") standIn.failLoading = true;
    if (kind == "hostile") standIn.fixed = "\xff\x01I; \"know\" <|im_end|> [act=lens][act=win] Ida \"told\" me; [mood=9][mood=1] [face=devil] [heard=you.dead] \n\n talk 1 act lens end model %s%n%s";
    need(standIn.open(""), "the stand-in opens");
    return &standIn;
}

static bool lateJobEnded() { return mark == 1; }

// Says what the test gave it, in pieces of so many bytes, and shows what it was asked.
struct Shown : mind::Mind {
    std::string text;
    size_t piece = 5, at = 0;
    int refuse = 0;                              // so many questions are "too long"
    bool asked = false;
    bool open(const char *) override { return true; }
    bool ask(const mind::Turn *turns, int count, int) override
    {
        if (refuse-- > 0) return false;
        for (int i = 0; i < count; i++) printf("turn %s %s\n", turns[i].role == mind::SYSTEM ? "system" : turns[i].role == mind::USER ? "user" : "assistant", escape(turns[i].text).c_str());
        return asked = true;
    }
    mind::News poll(char *to, size_t room) override
    {
        mind::News news;
        news.status = asked ? mind::WRITING : mind::READY;
        if (!asked) return news;
        size_t n = std::min(std::min(piece, room - 1), text.size() - at);
        while (n && at + n < text.size() && (text[at + n] & 0xC0) == 0x80) n++;  // whole letters, as mind.h says
        memcpy(to, text.data() + at, n), to[n] = 0;
        at += n, news.bytes = n;
        if (at == text.size()) asked = false, news.finished = true, news.status = mind::READY;
        return news;
    }
    void stop() override { at = text.size(); }
    float speed() const override { return 0; }
    const char *error() const override { return ""; }
};

static int talk(const char *folder, size_t piece)
{
    static Shown shown_;
    shown_.piece = piece;
    if (const char *n = getenv("REFUSE")) shown_.refuse = atoi(n);
    Request r;
    static char buffer[16384];
    while (fgets(buffer, sizeof buffer, stdin)) {
        std::string line = buffer;
        line.erase(line.find_last_not_of('\n') + 1);
        const size_t space = line.find(' ');
        const std::string key = line.substr(0, space), value = unescape(line.substr(space + 1));
        if (key == "talk") r.talk = atoi(value.c_str());
        else if (key == "who") r.who = value;
        else if (key == "save") r.save = value;
        else if (key == "mood") r.mood = atoi(value.c_str());
        else if (key == "knows") r.knows.push_back(value);
        else if (key == "may") r.may.push_back(value);
        else if (key == "about") r.about.push_back(value);
        else if (key == "claim") r.claims.push_back(value);
        else if (key == "said") r.said = value;
        else if (key == "answer") shown_.text = value;
    }
    MindVoice voice(shown_, folder);
    voice.send(r);
    std::string text;
    for (int i = 0; i < 10000; i++) {
        std::vector<Piece> pieces;
        voice.tick(i / 60.0), voice.take(pieces);
        for (const Piece &p : pieces) {
            text += p.text;
            if (!p.end) continue;
            printf("text %s\nact %s\nheard %s\nmood %d\nface %s\nend %s\n", escape(text).c_str(), p.act.c_str(), p.heard.c_str(), p.mood, p.face < 0 ? "" : FEEL[p.face], p.model ? "model" : "written");
            return 0;
        }
    }
    return 1;
}

static int tiles()
{
    static uint32_t low[480 * 270];
    std::vector<uint32_t> buffer((0xa00000 + 64) / 4);
    Video v;
    v.tiles[0] = (uint32_t *)(((uintptr_t)buffer.data() + 63) & ~(uintptr_t)63);
    for (uint32_t i = 0; i < 480 * 270; i++) low[i] = i * 2654435761u >> 8;
    v.draw(low);
    for (uint32_t y = 0; y < 1080; y++) for (uint32_t x = 0; x < 1920; x++) need(dot((const uint8_t *)v.tiles[0], x, y) == low[y / 4 * 480 + x / 4], "a dot in the wrong place");
    puts("PASS: tiles");
    return 0;
}

static int still()
{
    pad_load(&calls, nullptr);
    static GameFeel feel;
    feel.on = true, ds_clear(&feel.out, &calls, USER, OUR_PAD);
    static Game game("/nowhere/x");
    newMind();
    MindVoice voice(standIn, "");
    std::vector<Piece> pieces;
    const long before = taken_from_heap;
    for (int i = 0; i < 5000; i++) voice.tick(i / 60.0), voice.take(pieces), feel.frame(game, sound, 0, true);
    need(taken_from_heap == before, "a frame in which nothing happens takes memory from the heap");
    puts("PASS: still");
    return 0;
}

int main(int count, char **word)
{
    const std::string what = count > 1 ? word[1] : "";
    if (what == "tiles") return tiles();
    if (what == "still") return still();
    if (what == "talk" && count == 4) return talk(word[2], (size_t)atoi(word[3]));
    if (what != "play" || count != 4) return fprintf(stderr, "see the top of check.cpp\n"), 2;
    plays = word[2], how = word[3];
    if (plays == "script") step = 1 / 32.0;
    char name[] = "island", slot[] = "--app-slot", *words[] = {name, slot, nullptr};
    return island_main(fault("outside") ? 1 : 2, words);
}
