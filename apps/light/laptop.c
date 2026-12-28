// Laptop only: stands in for the PS5's calls and its graphics chip, so that the programs of this folder run as they are.
// It reads the packets strictly, and for each job calls the same kernel compiled for the laptop. Each submission starts with
// nonsense in all registers, as if another program's job had come in between. It proves the program and the packets' form,
// not that the PS5 takes them.   FAULT=refuse|silent|notv|hot|wrong acts out a fault; term|alarm: that signal while a job runs. DUMP=name writes name-first.ppm and name-last.ppm.
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "chip.h"
#include "kernel.h"
#include "kernels.h"
#include "shaders.h"
#include "laptop.h"

static struct { uintptr_t from, to; } areas[16];
static int area_count, exit_code = -1, working;     // working: a late job has not ended
uint32_t laptop_registers[0x400];
struct Job1 laptop_jobs[MOST_JOBS];
int laptop_job_count, laptop_submissions;

static int fault(const char *name) { const char *f = getenv("FAULT"); return f && !strcmp(f, name); }
static void need(int ok, const char *what) { if (!ok) { fprintf(stderr, "LAPTOP CHECK FAILED: %s\n", what); _exit(99); } }
static void *inside(uint64_t at, uint64_t bytes)
{
    for (int i = 0; i < area_count; i++) if (at >= areas[i].from && at + bytes <= areas[i].to) return (void *)at;
    need(0, "an address outside the memory for the chip");
    return NULL;
}

int64_t sceKernelGetDirectMemorySize(void) { return 12LL << 30; }
int32_t sceKernelAvailableDirectMemorySize(int64_t from, int64_t to, size_t alignment, int64_t *start, size_t *bytes)
{
    need(!from && to == 12LL << 30 && alignment == 0x200000, "a question for free memory");
    *start = 0x10000000, *bytes = 3000ull << 20;
    return 0;
}
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t bytes, size_t alignment, int type, int64_t *start)
{
    need(!from && to == 12LL << 30 && !(bytes % 0x200000) && alignment == 0x200000 && (type == 12 || type == 3), "a request for direct memory");
    static int64_t next = 0x10000000;
    *start = next, next += bytes;
    return 0;
}
int32_t sceKernelMapDirectMemory(void **address, size_t bytes, int rights, int flags, int64_t start, size_t alignment)
{
    static uintptr_t next = 0x200200000;
    need(rights == 0x33 && !flags && start && alignment == 0x200000 && area_count < 16, "a mapping");
    *address = mmap((void *)next, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
    need(*address != MAP_FAILED, "mmap");
    if (bytes < 64 << 20) memset(*address, 0xa5, bytes);
    areas[area_count].from = next, areas[area_count++].to = next + bytes;
    next += bytes + 0x200000;
    return 0;
}
int32_t sceKernelReleaseDirectMemory(int64_t start, size_t bytes) { (void)start, (void)bytes; return 0; }
int32_t sceKernelMapNamedFlexibleMemory(void **a, size_t b, int c, int d, const char *e) { (void)a, (void)b, (void)c, (void)d, (void)e; return -1; }
int32_t sceKernelUsleep(unsigned us) { return usleep(us); }
int sceKernelGetCpuTemperature(int *c) { *c = fault("hot") ? 90 : 45; return 0; }
int sceKernelGetSocSensorTemperature(int sensor, int *c) { (void)sensor; *c = 44; return 0; }
int32_t sceSystemServiceLoadExec(const char *path, const char *argv[]) { need(!strcmp(path, "exit") && !argv, "the way out"); need(!__atomic_load_n(&working, __ATOMIC_SEQ_CST), "no way out while a job runs"); fflush(stdout); _exit(exit_code); }
int klog_printf(const char *format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    const char *at = strstr(line, "exit path: code=");
    if (at) exit_code = atoi(at + 16);
    return 0;
}

static uint64_t ticks(void)             // 100 MHz, as the chip's clock
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 100000000 + t.tv_nsec / 10;
}

typedef void Host(const Pass *, uint, uint);
#define HOST(name) void name##_host(const Pass *pass, uint X, uint Y);
HOST_KERNELS
#undef HOST
#define HOST(name) {&name##_kernel, name##_host},
static const struct { const struct Kernel *kernel; Host *run; } hosts[] = {HOST_KERNELS};

struct Part { Host *run; const Pass *pass; uint width, from, to; };
static void *part(void *data)
{
    const struct Part *p = data;
    for (uint y = p->from; y < p->to; y++) for (uint x = 0; x < p->width; x++) p->run(p->pass, x, y);
    return NULL;
}

static void dispatch(const uint32_t *group, uint32_t how)
{
#define REG(address) laptop_registers[((address) - 0xb000) / 4]
    const uint64_t place = ((uint64_t)REG(0xb834) << 32 | REG(0xb830)) << 8;
    if (laptop_job_count >= 0 && laptop_job_count < MOST_JOBS) {    // the mind's jobs: only written down
        struct Job1 *job = &laptop_jobs[laptop_job_count++];
        memcpy(job->registers, &REG(0xb800), sizeof job->registers);
        memcpy(job->groups, group, 12);
    }
    const unsigned char *code = inside(place, 256);
    need(REG(0xb810) == 0 && REG(0xb814) == 0 && REG(0xb818) == 0 && REG(0xb858) == ~0u && REG(0xb85c) == ~0u && !REG(0xb854) && !REG(0xb8a0)
         && !REG(0xb864) && !REG(0xb868) && !REG(0xb890) && !REG(0xb894) && !REG(0xb898) && !REG(0xb89c) && how == 0x41, "a job's settings");
    if (!memcmp(code, fill_code, sizeof fill_code)) {
        uint32_t *to = inside((uint64_t)REG(0xb904) << 32 | REG(0xb900), REG(0xb908));
        for (uint32_t i = 0; i < group[0] * 64; i++) to[i] = 3 * i + 1;
        return;
    }
    for (size_t i = 0; i < sizeof hosts / sizeof *hosts; i++) {
        const struct Kernel *k = hosts[i].kernel;
        if (memcmp(code, k->code, k->bytes)) continue;
        need(REG(0xb81c) == 8 && REG(0xb820) == 8 && REG(0xb824) == 1 && group[2] == 1, "groups of 8 x 8");
        need(REG(0xb848) == k->resource1 && REG(0xb84c) == k->resource2, "the kernel's settings");
        const uint64_t *arguments = inside((uint64_t)REG(0xb900 + k->user * 4 - 4) << 32 | REG(0xb900 + k->user * 4 - 8), 16);
        need(arguments[0] % 16 == 0, "the pass on a line of 16 bytes");
        const Pass *pass = inside(arguments[0], sizeof *pass);
        enum { THREADS = 8 };
        pthread_t threads[THREADS];
        struct Part parts[THREADS];
        const uint rows = group[1] * 8;
        for (uint t = 0; t < THREADS; t++) {
            parts[t] = (struct Part){hosts[i].run, pass, group[0] * 8, rows * t / THREADS, rows * (t + 1) / THREADS};
            need(!pthread_create(&threads[t], NULL, part, &parts[t]), "a thread");
        }
        for (uint t = 0; t < THREADS; t++) pthread_join(threads[t], NULL);
        if (fault("wrong")) *(uint32_t *)inside(pass->at[2] ? pass->at[2] : pass->at[0], 4) ^= 1;
        return;
    }
    need(laptop_job_count >= 0, "a job with an unknown kernel");
}

struct Submission { uint32_t *words; uint32_t count; uint8_t flag, unused[3]; };
static void work(const struct Submission *job);
static void *work_late(void *job) { usleep(300000); work(job); __atomic_store_n(&working, 0, __ATOMIC_SEQ_CST); return NULL; }
int32_t laptop_submit(struct Submission *job)
{
    need(sizeof *job == 16 && !job->flag && job->count < 1 << 20, "a submission");
    if (fault("refuse") && ++laptop_submissions > 2) return (int32_t)0x8a6c0001;
    if (fault("silent") && ++laptop_submissions > 2) return 0;
    if ((fault("term") || fault("alarm")) && ++laptop_submissions == 3) {
        static struct Submission late;
        late = *job, working = 1;
        sigset_t all, before;               // the program's thread gets the signal, not the chip
        sigfillset(&all);
        pthread_sigmask(SIG_BLOCK, &all, &before);
        pthread_t chip;
        need(!pthread_create(&chip, NULL, work_late, &late), "a thread");
        pthread_sigmask(SIG_SETMASK, &before, NULL);
        kill(getpid(), fault("term") ? SIGTERM : SIGALRM);
        return 0;
    }
    work(job);
    return 0;
}

static void work(const struct Submission *job)
{
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&one);
    for (int i = 0; i < 0x400; i++) laptop_registers[i] = 0xdead0000 | i;
    const uint32_t *w = inside((uintptr_t)job->words, job->count * 4ull), *end = w + job->count;
    while (w < end) {
        const uint32_t head = *w++, length = (head >> 16 & 0x3fff) + 1;
        need(head >> 30 == 3 && w + length <= end, "a packet");
        if ((head & 0xffff) == 0x7600) {
            need(w[0] + length - 1 <= 0x400, "a register");
            memcpy(laptop_registers + w[0], w + 1, (length - 1) * 4);
        } else if (head == 0xc0031500) {
            dispatch(w, w[3]);
        } else if (head == 0xc0079300) {
            need(w[0] == 0x06000113 && !w[4] && w[5] == ~0u && !w[6] && w[7] == 0x40, "a wait");
            need(*(uint32_t *)inside((uint64_t)w[2] << 32 | w[1], 4) == w[3], "a wait that never ends");
        } else if (head == 0xc0064900) {
            void *to = inside((uint64_t)w[3] << 32 | w[2], 8);
            const uint64_t time = ticks();
            if (w[1] == 0x63000000) memcpy(to, &time, 8);
            else { need(w[1] == 0x20000000, "a release"); memcpy(to, w + 4, 4); }
        } else need(head == 0xc0004600 && w[0] == 0x407, "a kind of packet");
        w += length;
    }
    pthread_mutex_unlock(&one);
}

// The TV.
static uint32_t *screens[2];
static int on_screen = -2, polls;
static void dump(const char *which)
{
    const char *name = getenv("DUMP");
    if (!name || on_screen < 0) return;
    char path[400];
    snprintf(path, sizeof path, "%s-%s.ppm", name, which);
    FILE *f = fopen(path, "wb");
    need(f != NULL, "the picture's file");
    fprintf(f, "P6\n1920 1080\n255\n");
    for (uint y = 0; y < 1080; y++) for (uint x = 0; x < 1920; x++) fwrite(&screens[on_screen][laptop_tv_place(x, y)], 1, 3, f);
    fclose(f);
}
static int32_t tv_open(int32_t user, int32_t bus, int32_t index, const void *p) { need(user == 0xff && !bus && !index && !p, "tv open"); return fault("notv") ? (int32_t)0x80290001 : 7; }
static int32_t tv_close(int32_t h) { need(h == 7, "tv close"); return 0; }
static int32_t tv_rate(int32_t h, int32_t r) { need(h == 7 && !r, "tv rate"); return 0; }
static void tv_describe(void *a, uint64_t format, uint32_t tiling, uint32_t w, uint32_t h, uint64_t x, uint32_t y, uint64_t z)
{ (void)a, (void)x, (void)y, (void)z; need(format == 0x8000000022000000 && !tiling && w == 1920 && h == 1080, "tv format"); }
static int32_t tv_register(int32_t h, int32_t set, int32_t first, void *buffers, int32_t count, void *a, int32_t x, void *y)
{
    (void)set, (void)first, (void)a, (void)x, (void)y;
    need(h == 7 && count == 2, "tv buffers");
    for (int i = 0; i < 2; i++) screens[i] = inside(((uint64_t *)buffers)[i * 4], 0xa00000);
    return 0;
}
static int32_t tv_unregister(int32_t h, int32_t set) { (void)h, (void)set; return on_screen >= 0 ? (int32_t)0x80290009 : 0; }
static int32_t tv_submit(int32_t h, int32_t buffer, uint32_t mode, int64_t argument)
{
    (void)argument;
    need(h == 7 && buffer >= -1 && buffer < 2 && mode == 1, "a flip");
    if (buffer < 0) dump("last");
    const int first = on_screen == -2;
    on_screen = buffer, polls = 3;
    if (first) dump("first");
    return 0;
}
static int32_t tv_pending(int32_t h) { (void)h; return polls-- > 0; }

static int32_t init(uint32_t version) { need(version == 8, "version"); return 0; }
static int32_t hide(void) { return 0; }
void *fake_dlopen(const char *name, int mode) { (void)mode; return (void *)name; }
void *fake_dlsym(void *library, const char *name)
{
    (void)library;
    static const struct { const char *name; void *call; } calls[] = {
        {"sceAgcDriverSubmitDcb", laptop_submit}, {"sceAgcInit", init}, {"sceSystemServiceHideSplashScreen", hide}, {"sceVideoOutOpen", tv_open},
        {"sceVideoOutClose", tv_close}, {"sceVideoOutSetFlipRate", tv_rate}, {"sceVideoOutSetBufferAttribute2", tv_describe},
        {"sceVideoOutRegisterBuffers2", tv_register}, {"sceVideoOutUnregisterBuffers", tv_unregister}, {"sceVideoOutSubmitFlip", tv_submit},
        {"sceVideoOutIsFlipPending", tv_pending}};
    for (size_t i = 0; i < sizeof calls / sizeof *calls; i++) if (!strcmp(calls[i].name, name)) return calls[i].call;
    return NULL;
}
