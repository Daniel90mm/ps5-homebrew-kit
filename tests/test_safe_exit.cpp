// Laptop only: every way out of a program of ours, while the graphics chip works on a job that ends late or never.
// Real: machine_ps5.c, chip.c, gpu.h, running.h. Stand-in: the chip, a thread that does a list LATE milliseconds after it was
// sent (below 0: never), by writing what the list's packets say. tests/test_safe_exit.py drives it.
//   safe_exit JOB WAY     JOB: first (gpu.h's small job), list (the mind's), slices (the mind's through chip.c), picture (chip_run),
//                         both (slices and pictures from two threads, without end)
//                         WAY: term, alarm, fault (these three as signals), sent (SIGTERM to the thread that waits), end, leave, finish
// Prints "END late=N after=M": jobs that still ran at the end, and jobs that were sent after the wait had begun.
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../apps/gpu-memory/running.h"
#include "../apps/light/chip.h"
#include "../apps/mind/machine_ps5.h"

struct Submission { uint32_t *words; uint32_t count; };
static std::mutex door;
static std::deque<Submission> queue_;
static std::atomic<int> works{0}, sent{0}, after{0}, slow_from{1 << 30};    // slow_from: the first job that is late
static int late_ms;
static std::string job, way;

static void obey(const Submission &s)
{
    uint32_t *fill = nullptr;                   // where gpu.h's small job writes its 64 KB
    for (uint32_t i = 0; i < s.count; i += (s.words[i] >> 16 & 0x3fff) + 2) {
        const uint32_t *w = s.words + i;
        if (w[0] == 0xc0047600 && w[1] == 0x240 && w[4] == 65536) fill = (uint32_t *)(w[2] | (uint64_t)w[3] << 32);
        if (w[0] == 0xc0031500 && fill) for (uint32_t n = 0; n < 65536 / 4; n++) fill[n] = 3 * n + 1;
        if (w[0] != 0xc0064900) continue;
        void *const to = (void *)(w[3] | (uint64_t)w[4] << 32);
        timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        const uint64_t ticks = t.tv_sec * 100000000ull + t.tv_nsec / 10;
        if (w[2] == 0x63000000) memcpy(to, &ticks, 8); else memcpy(to, w + 5, 4);
    }
}
static void chip()
{
    for (;; usleep(20)) {
        Submission s;
        { std::lock_guard<std::mutex> l(door); if (queue_.empty()) continue; s = queue_.front(); }
        static int done;
        if (done++ >= slow_from) { if (late_ms < 0) for (;;) pause(); usleep(late_ms * 1000); }
        obey(s);
        std::lock_guard<std::mutex> l(door);
        queue_.pop_front(), works--;
    }
}

extern "C" {
int64_t sceKernelGetDirectMemorySize(void) { return 0; }
int32_t sceKernelAvailableDirectMemorySize(int64_t, int64_t, size_t, int64_t *, size_t *) { return -1; }
int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t, size_t, int, int64_t *) { return -1; }
int32_t sceKernelMapDirectMemory(void **, size_t, int, int, int64_t, size_t) { return -1; }
int32_t sceKernelReleaseDirectMemory(int64_t, size_t) { return 0; }
int32_t sceKernelMapNamedFlexibleMemory(void **address, size_t bytes, int, int, const char *)
{
    static uintptr_t next = 0x7e0200200000;
    *address = mmap((void *)next, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    next += bytes + 0x200000;
    return *address == MAP_FAILED ? -1 : 0;
}
int32_t sceKernelUsleep(unsigned us) { return usleep(us); }
int sceKernelGetCpuTemperature(int *c) { return *c = 50, 0; }
int sceKernelGetSocSensorTemperature(int, int *c) { return *c = 50, 0; }
int32_t sceSystemServiceLoadExec(const char *, const char **) { fprintf(stderr, "END late=%d after=%d\n", works.load(), after.load()); _exit(0); }
int klog_printf(const char *format, ...) { va_list all; va_start(all, format); const int n = vfprintf(stderr, format, all); va_end(all); return n; }

static int32_t submit(Submission *s)
{
    if (__atomic_load_n(&gpu_running.since, __ATOMIC_SEQ_CST)) after++;
    works++, sent++;
    std::lock_guard<std::mutex> l(door);
    queue_.push_back(*s);
    return 0;
}
static int32_t start(uint32_t) { return 0; }
void *fake_dlopen(const char *, int) { return &works; }
void *fake_dlsym(void *, const char *name) { return !strcmp(name, "sceAgcDriverSubmitDcb") ? (void *)submit : !strcmp(name, "sceAgcInit") ? (void *)start : nullptr; }
}

static Machine machine;
static unsigned char no_code[256];
static Kernel kernel = {"none", no_code, sizeof no_code, 0x602C0000, 4 << 1, 4, 0};     // chip_load wants proven settings
static void said(int number) { say("signal %d: leaving", number); }

// A list as the engine makes them: jobs, then the mark in the first 8 bytes of the pool.
static uint32_t make_list()
{
    std::vector<uint32_t> w;
    for (int i = 0; i < 400; i++) w.insert(w.end(), {0xc0017600, 0x240, (uint32_t)i, 0xc0031500, 1, 1, 1, 0x41});
    w.insert(w.end(), {0xc0004600, 0x407, 0xc0064900, 0x0030c528, 0x20000000, (uint32_t)machine.address[0], (uint32_t)(machine.address[0] >> 32), 1, 0, 0});
    machine.write(nullptr, CACHED, 4096, w.data(), w.size() * 4);
    return w.size() * 4;
}
static void *lists(void *bytes) { while (machine.submit(nullptr, 4096, (uint32_t)(uintptr_t)bytes, 5000)) {} return nullptr; }
static void *pictures(void *) { const uint64_t data = 0; const Step step = {&kernel, &data, 8, 1, 1}; while (chip_run(&step, 1, nullptr)) {} return nullptr; }

int main(int count, char **words)
{
    if (count != 3) { puts("Usage: safe_exit JOB WAY"); return 2; }
    job = words[1], way = words[2], late_ms = atoi(getenv("LATE"));
    char slot[] = "--app-slot", *mine[] = {words[0], slot};
    in_app_slot(2, mine);
    sigset_t all, before;                       // the signals go to the program's threads, not to the chip's
    sigfillset(&all);
    pthread_sigmask(SIG_BLOCK, &all, &before);
    std::thread(chip).detach();
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
    pthread_t worker = pthread_self(), painter;
    bool other = false;                         // another thread waits for the chip
    leave_on_signals(9, said);
    if (job == "first") {
        slow_from = 0;
        std::thread([] { while (!sent) usleep(50); usleep(5000); if (way == "end") machine_end(9); else if (way == "leave") leave(9); else kill(getpid(), way == "alarm" ? SIGALRM : SIGTERM); }).detach();
        machine_open(&machine, 1 << 20, 1 << 20, 0, true);
        for (;;) pause();
    }
    machine_open(&machine, 1 << 20, 1 << 20, 0, true);
    if (job != "list") {
        chip_open(0);
        if (!chip_load(&kernel)) return 1;
    }
    const uint32_t bytes = make_list();
    if (job == "slices" || job == "both") chip_share(&machine);
    slow_from = sent + 5;
    if (job != "picture") other = !pthread_create(&worker, nullptr, lists, (void *)(uintptr_t)bytes);
    if (job == "picture" || job == "both") other = !pthread_create(&painter, nullptr, pictures, nullptr);
    if (job == "picture") worker = painter;
    while (sent <= slow_from) usleep(50);       // the late one is on the chip
    usleep(5000);
    if (!other) return 1;
    if (way == "term") kill(getpid(), SIGTERM);
    if (way == "alarm") kill(getpid(), SIGALRM);
    if (way == "sent") pthread_kill(worker, SIGTERM);
    if (way == "fault") raise(SIGSEGV);
    if (way == "end") machine_end(9);
    if (way == "leave") leave(9);
    if (way == "finish") { machine_finish(); fprintf(stderr, "FINISHED late=%d\n", works.load()); machine_end(9); }
    for (;;) pause();
}
