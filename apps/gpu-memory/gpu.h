// Shared by the programs in this folder: loads the PS5's graphics library, gets memory and runs shaders.
// The packets are the ones PS5_Vulkan recorded on a real PS5 (golden/c0/c0-dispatch-1.json and ps5vk_query.c there).
// Define NAME, the program's name in the PS5's log, before including this file.
#pragma once
#include <dlfcn.h>
#include <immintrin.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <ps5/klog.h>
#include "running.h"
#include "shaders.h"  // the shaders as bytes, made by build.sh

enum Result { NO_LIBRARY = 1, NO_MEMORY, NO_START, NOT_SUBMITTED, NO_ANSWER, WRONG_DATA, ALL_GOOD = 10 };
enum { FIRST = 64 << 10, GROUP_WRITES = 256, GROUP_READS = 64 << 10 };
enum { STREAM = 0, FILL = 0x10000, READ = 0x11000, TOUCH = 0x13000, CLOCK = 0x14000, STAMPS = 0x20000, MARKER = 0x20100, SUMS = 0x100000, CONTROL = 0x400000 };
enum { CPU_AND_GPU = 0x33, DIRECT_TYPE = 12, LARGE_PAGE = 0x200000 };

int64_t sceKernelGetDirectMemorySize(void);
int32_t sceKernelAvailableDirectMemorySize(int64_t from, int64_t to, size_t alignment, int64_t *start, size_t *bytes);
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t bytes, size_t alignment, int type, int64_t *start);
int32_t sceKernelMapDirectMemory(void **address, size_t bytes, int rights, int flags, int64_t start, size_t alignment);
int32_t sceKernelReleaseDirectMemory(int64_t start, size_t bytes);
int32_t sceKernelMapNamedFlexibleMemory(void **address, size_t bytes, int rights, int flags, const char *name);
int32_t sceKernelUsleep(unsigned microseconds);

struct Submission { void *words; uint32_t count; uint8_t flag, unused[3]; };
static int32_t (*start_graphics)(uint32_t version);
static int32_t (*submit)(struct Submission *);
static int32_t (*suspend_point)(void);
static unsigned char *control;
static uint32_t jobs;
static int app_slot_mode;
#ifdef BEAKLAB_APP_END
int32_t sceSystemServiceLoadExec(const char *path, const char *argv[]);
#endif

// To the caller's screen and to the PS5's log, which keeps the last line if the console stops.
#define SAY(format, ...) do { printf(NAME ": " format "\n", ##__VA_ARGS__); klog_printf(NAME ": " format "\n", ##__VA_ARGS__); } while (0)

// Every way out of the program ends here. It waits for the graphics chip first, whichever file sent the job.
_Noreturn static void app_end(int code)
{
    const bool idle = jobs_end();
    if (__atomic_exchange_n(&gpu_running.ending, 1, __ATOMIC_SEQ_CST)) for (;;) sceKernelUsleep(100000);    // another thread is here already
    if (!idle) SAY("THE CHIP STILL WORKS ON A JOB: ending anyway");
    SAY("exit path: code=%d app_slot=%d", code, app_slot_mode);
#ifdef BEFORE_END
    BEFORE_END;  // Beak Lab closes its picture on the TV here
#endif
    fflush(stdout);
    fflush(stderr);
    if (app_slot_mode) {
        alarm(0);
#ifdef BEAKLAB_APP_END
        SAY("asking shell to close via sceSystemServiceLoadExec(\"exit\", NULL)");
        fflush(stdout);
        const int32_t rc = sceSystemServiceLoadExec("exit", NULL);
        SAY("sceSystemServiceLoadExec(\"exit\", NULL) returned 0x%08x; sleeping forever", (unsigned)rc);
        fflush(stdout);
#endif
        for (;;) sceKernelUsleep(100000);
    }
    exit(code);
}

// SIGTERM, the alarm and faults take the way out above too, with this code. before: what else is to be done, with the signal's
// number, once the chip is idle. Not allowed in a signal handler by the book, but the other choice is a job left on the chip.
static int signal_code;
static void (*signal_before)(int number);
static void signalled(int number)
{
    if (__atomic_load_n(&gpu_running.ending, __ATOMIC_SEQ_CST)) {
        if (number != SIGTERM && number != SIGINT && number != SIGHUP && number != SIGALRM) signal(number, SIG_DFL);   // or a fault comes back for ever
        return;
    }
    jobs_end();
    signal(SIGALRM, SIG_DFL);           // should a line below wait for ever, for a lock that this thread had: the chip is idle by now
    alarm(5);
    if (signal_before) signal_before(number);
    app_end(signal_code);
}
static void end_on_signals(int code, void (*before)(int number))
{
    static const int numbers[] = {SIGTERM, SIGINT, SIGHUP, SIGALRM, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    signal_code = code, signal_before = before;
    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++) signal(numbers[i], signalled);
}

_Noreturn static void stop(enum Result result)
{
    app_end((int)result);
}

static void *symbol(void *library, const char *name)
{
    void *found = library ? dlsym(library, name) : NULL;
    if (!found) { SAY("%s is missing", name); stop(NO_LIBRARY); }
    return found;
}

static void *map(size_t bytes)
{
    void *address = NULL;
    int64_t start = 0;
    size_t free_ = 0;
    const int32_t asked = sceKernelAvailableDirectMemorySize(0, sceKernelGetDirectMemorySize(), LARGE_PAGE, &start, &free_);
    SAY("asking for %zu MB, largest free piece %zu MB (0x%08x)", bytes >> 20, free_ >> 20, (unsigned)asked);  // the last line when the PS5 never answers
    if (!asked && bytes > (size_t)512 << 20 && free_ < bytes) return NULL;  // on 26 December a request for 3.2 GB never came back
    start = 0;
    int32_t direct = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), bytes, LARGE_PAGE, DIRECT_TYPE, &start);
    if (!direct) {
        direct = sceKernelMapDirectMemory(&address, bytes, CPU_AND_GPU, 0, start, LARGE_PAGE);
        if (direct) sceKernelReleaseDirectMemory(start, bytes);
    }
    if (!direct) { SAY("%zu MB direct memory at %p", bytes >> 20, address); return address; }
    if (bytes > (size_t)512 << 20) { SAY("%zu MB direct memory: 0x%08x", bytes >> 20, (unsigned)direct); return NULL; }  // flexible memory is not that large
    address = NULL;
    int32_t flexible = sceKernelMapNamedFlexibleMemory(&address, bytes, CPU_AND_GPU, 0, "gpu-memory");
    SAY("%zu MB: direct memory 0x%08x, flexible memory 0x%08x at %p", bytes >> 20, (unsigned)direct, (unsigned)flexible, address);
    return flexible ? NULL : address;
}

static void flush(const void *from, size_t bytes)
{
    _mm_mfence();
    for (size_t i = 0; i < bytes; i += 64) _mm_clflush((const char *)from + i);
    _mm_mfence();
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static uint32_t *set(uint32_t *w, uint32_t address, uint32_t count, const uint32_t *values)
{
    *w++ = 0xc0007600 | count << 16;
    *w++ = (address - 0xb000) / 4;
    for (uint32_t i = 0; i < count; i++) *w++ = values ? values[i] : 0;
    return w;
}

// Earlier work done and caches written back: then write a value (select 0x20000000) or the 100 MHz clock (0x63000000).
static uint32_t *when_done(uint32_t *w, uint32_t select, const void *to, uint32_t value)
{
    const uint64_t at = (uintptr_t)to;
    const uint32_t packet[8] = {0xc0064900, 0x0030c528, select, (uint32_t)at, (uint32_t)(at >> 32), value, 0, 0};
    memcpy(w, packet, sizeof packet);
    return w + 8;
}

// Raw 32-bit words, no stride, gfx10 layout, every access checked against the size.
static void buffer(uint32_t *v, const void *at, uint32_t bytes)
{
    const uint64_t address = (uintptr_t)at;
    v[0] = (uint32_t)address; v[1] = (uint32_t)(address >> 32); v[2] = bytes; v[3] = 0x31016fac;
}

struct Job { int code; uint32_t registers, wave, groups; const uint32_t *user; uint32_t user_count; };

static uint32_t *add_job(uint32_t *w, const struct Job *job)
{
    if (job->registers < 1 || job->registers > 256 || (job->wave != 32 && job->wave != 64)
        || job->user_count < 1 || job->user_count > 16 || !job->user || !job->groups) {
        SAY("job out of range: registers=%u wave=%u groups=%u user=%u",
            job->registers, job->wave, job->groups, job->user_count);
        stop(NOT_SUBMITTED);
    }
    const uint64_t program = (uintptr_t)(control + job->code);
    const uint32_t size[3] = {64, 1, 1}, all[2] = {0xffffffff, 0xffffffff};
    const uint32_t place[2] = {(uint32_t)(program >> 8), (uint32_t)(program >> 40)};
    // Vector registers are handed out in fours to a wave of 64 threads and in eights to one of 32.
    const uint32_t step = job->wave == 32 ? 8 : 4;
    const uint32_t resources[2] = {0x602c0000 | ((job->registers + step - 1) / step - 1), job->user_count << 1 | 1 << 7};
    w = set(w, 0xb810, 3, NULL);
    w = set(w, 0xb81c, 3, size);
    w = set(w, 0xb830, 2, place);
    w = set(w, 0xb848, 2, resources);
    w = set(w, 0xb854, 1, NULL);
    w = set(w, 0xb8a0, 1, NULL);
    w = set(w, 0xb900, job->user_count, job->user);
    w = set(w, 0xb858, 2, all);
    w = set(w, 0xb864, 2, NULL);
    w = set(w, 0xb890, 4, NULL);
    *w++ = 0xc0031500; *w++ = job->groups; *w++ = 1; *w++ = 1; *w++ = job->wave == 32 ? 0x8041 : 0x41;
    return w;
}

static uint32_t *wait_for_shaders(uint32_t *w)
{
    *w++ = 0xc0004600; *w++ = 0x407;
    return w;
}

// Runs a job the given number of times, then "after" once if there is one, all in one submission.
// Returns the seconds the graphics chip took for the first part.
static double run(const struct Job *job, int times, const struct Job *after)
{
    uint32_t *const stream = (uint32_t *)(control + STREAM), *w = stream;
    volatile uint64_t *stamps = (uint64_t *)(control + STAMPS);
    volatile uint32_t *marker = (uint32_t *)(control + MARKER);
    stamps[0] = stamps[1] = 0;
    job_note(marker, 0);
    *marker = 0;
    w = when_done(w, 0x63000000, control + STAMPS, 0);
    for (int i = 0; i < times; i++) {
        // The shaders follow the commands. 256 words are more than this job and all that comes after the loop.
        if (w + 256 > stream + FILL / 4) { SAY("%d times do not fit in one submission", times); stop(NOT_SUBMITTED); }
        w = add_job(w, job);
    }
    w = wait_for_shaders(w);
    w = when_done(w, 0x63000000, control + STAMPS + 8, 0);
    if (after) w = wait_for_shaders(add_job(w, after));
    w = when_done(w, 0x20000000, control + MARKER, ++jobs);
    flush(control, SUMS);

    struct Submission submission = {stream, (uint32_t)(w - stream), 0, {0}};
    const double begun = now();
    SAY("submit job %u: stream=%p words=%u marker_at=%p", jobs, (void *)stream, submission.count, (void *)marker);
    uint32_t before;
    if (!job_starts(marker, jobs, &before)) { SAY("job %u: the program ends", jobs); stop(NOT_SUBMITTED); }
    int32_t error = submit(&submission);
    if (error) job_note(marker, before);
    SAY("sceAgcDriverSubmitDcb job %u rc=0x%08x", jobs, (unsigned)error);
    if (error) { SAY("job %u refused: 0x%08x", jobs, (unsigned)error); stop(NOT_SUBMITTED); }
    SAY("job %u: skipping sceAgcSuspendPoint (Option A)", jobs);
    for (;;) {
        flush(control + STAMPS, 0x200);
        if (*marker == jobs) break;
        if (now() - begun > 2) {
            // Another exit already waiting in jobs_end() must keep its own exit code instead of racing stop(NO_ANSWER).
            const uint64_t since = __atomic_load_n(&gpu_running.since, __ATOMIC_SEQ_CST);
            if (since) {
                struct timespec t;
                clock_gettime(CLOCK_MONOTONIC, &t);
                const uint64_t at = (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
                if (at < since + (END_SECONDS + 1) * 1000000000ull) { sceKernelUsleep(1000); continue; }
            }
            SAY("job %u timeout: marker=0x%08x expected=0x%08x stamps=%llu..%llu",
                jobs, (unsigned)*marker, (unsigned)jobs,
                (unsigned long long)stamps[0], (unsigned long long)stamps[1]);
            stop(NO_ANSWER);
        }
        sceKernelUsleep(200);
    }
    SAY("job %u done: marker=0x%08x stamps=%llu..%llu (%.1f us)",
        jobs, (unsigned)*marker,
        (unsigned long long)stamps[0], (unsigned long long)stamps[1],
        (double)(stamps[1] - stamps[0]) * 0.01);
    return (double)(stamps[1] - stamps[0]) * 1e-8;
}

// The XOR of what the shader's threads stored.
static uint32_t sum_of(const uint32_t *sums, uint32_t threads)
{
    flush(sums, threads * 4);
    uint32_t sum = 0;
    for (uint32_t i = 0; i < threads; i++) sum ^= sums[i];
    return sum;
}

static void check_fill(const uint32_t *data, size_t bytes)
{
    flush(data, bytes);
    for (uint32_t i = 0; i < bytes / 4; i++)
        if (data[i] != 3 * i + 1) { SAY("word %u is %u, not %u", i, data[i], 3 * i + 1); stop(WRONG_DATA); }
}

// Loads the library and gets the control memory with the shaders in it. The system ends the program after the seconds given.
static void begin(unsigned seconds_allowed)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    alarm(seconds_allowed);
    SAY("start");
    const int64_t dmem_size = sceKernelGetDirectMemorySize();
    SAY("dmem size: 0x%llx (%lld MB)", (unsigned long long)dmem_size, (long long)(dmem_size >> 20));
#ifdef RTLD_NOLOAD
    void *driver_pre = dlopen("libSceAgcDriver.sprx", RTLD_LAZY | RTLD_NOLOAD);
    void *agc_pre = dlopen("libSceAgc.sprx", RTLD_LAZY | RTLD_NOLOAD);
    SAY("dlopen NOLOAD: driver=%p agc=%p", driver_pre, agc_pre);
#endif
    void *driver = dlopen("libSceAgcDriver.sprx", RTLD_LAZY), *agc = dlopen("libSceAgc.sprx", RTLD_LAZY);
    SAY("dlopen LAZY: driver=%p agc=%p", driver, agc);
    submit = (int32_t (*)(struct Submission *))symbol(driver, "sceAgcDriverSubmitDcb");
    start_graphics = agc ? (int32_t (*)(uint32_t))dlsym(agc, "sceAgcInit") : NULL;
    suspend_point = agc ? (int32_t (*)(void))dlsym(agc, "sceAgcSuspendPoint") : NULL;
    SAY("symbols: submit=%p init=%p suspend=%p",
        (void *)(uintptr_t)submit, (void *)(uintptr_t)start_graphics, (void *)(uintptr_t)suspend_point);
    control = map(CONTROL);
    if (!control) stop(NO_MEMORY);
    SAY("control mapped at %p (%u bytes)", (void *)control, (unsigned)CONTROL);
    memset(control, 0, CONTROL);
    memcpy(control + FILL, fill_code, sizeof fill_code);
    memcpy(control + READ, read_code, sizeof read_code);
    memcpy(control + TOUCH, touch_code, sizeof touch_code);
    memcpy(control + CLOCK, clock_code, sizeof clock_code);
    flush(control, CONTROL);
    if (start_graphics) {
        const int32_t error = start_graphics(8);
        SAY("graphics start (sceAgcInit): 0x%08x%s", (unsigned)error, error ? " (non-fatal for Option A test, continuing)" : "");
    } else {
        SAY("graphics start (sceAgcInit): symbol missing (non-fatal for Option A test, continuing)");
    }
}
