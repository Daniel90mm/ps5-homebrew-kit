// Laptop stand-in for the PS5's system and graphics library under apps/mind/main.cpp, for apps/mind/build.sh. Its chip is
// test_mind_chip.h, plus the fill job of the self-test. That the PS5 takes the same calls is known from Beak Lab's logs;
// the two temperature calls are an assumption. FAULT names what goes wrong:
//   nomemory, nolibrary, refuse (every job), hang (the 20th list), hot (90 C for a second), blind (no temperature)
//   term, alarm (that signal while the 20th list runs, which then takes 300 ms)
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <atomic>
#include <thread>
#include "test_mind_chip.h"
#include "../apps/mind/tokens.h"

struct Submission { uint32_t *words; uint32_t count; };
static uint8_t *pool[3];                    // as they are asked for: control, shared, graphics
static int pools;
static Chip chip;
static std::atomic<bool> works;             // the late list still runs

static bool fault(const char *name) { const char *set = getenv("FAULT"); return set && !strcmp(set, name); }
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

extern "C" {
int64_t sceKernelGetDirectMemorySize(void) { return 0; }
int32_t sceKernelAvailableDirectMemorySize(int64_t, int64_t, size_t, int64_t *, size_t *) { return 0x80020023; }
int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t, size_t, int, int64_t *) { return 0x80020023; }
int32_t sceKernelMapDirectMemory(void **, size_t, int, int, int64_t, size_t) { return 0x80020023; }
int32_t sceKernelReleaseDirectMemory(int64_t, size_t) { return 0; }
int32_t sceKernelMapNamedFlexibleMemory(void **address, size_t bytes, int, int, const char *)
{
    static uintptr_t next = 0x7e0200200000;
    if (pools == 3 || (fault("nomemory") && bytes > 100 << 20)) return 0x80020023;
    *address = mmap((void *)next, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (*address == MAP_FAILED) return 0x80020023;
    pool[pools++] = (uint8_t *)*address;
    next += (bytes + 0x3fffff) & ~(uintptr_t)0x1fffff;
    return 0;
}
int32_t sceKernelUsleep(unsigned us) { return usleep(us); }
int32_t sceSystemServiceLoadExec(const char *, const char **) { fputs(works ? "A JOB IS LEFT\n" : "END ASKED FOR\n", stderr); _exit(0); }
int sceKernelGetCpuTemperature(int *celsius)
{
    static double start;
    if (!start) start = now();
    *celsius = fault("hot") && now() - start < 1 ? 90 : 61;
    return fault("blind") ? 0x80020001 : 0;
}
int sceKernelGetSocSensorTemperature(int, int *celsius) { *celsius = 60; return fault("blind") ? 0x80020001 : 0; }
int klog_printf(const char *format, ...)
{
    va_list all;
    va_start(all, format);
    const int n = vfprintf(stderr, format, all);
    va_end(all);
    return n;
}

// machine_ps5.c sends a copy of a list, with one more write after its marker (pushed). Returns where the list itself lies.
static uint8_t *original(Submission *job)
{
    const uint32_t *const words = (const uint32_t *)job->words, *const tail = words + (job->count -= 8);
    static const void *before;
    const uint32_t want[8] = {0xc0064900, 0x0030c528, 0x63000000, tail[3], tail[4], 0, 0, 0};
    uint8_t *const spare = (uint8_t *)(tail[3] | (uint64_t)tail[4] << 32), *found = pool[1] + 65536;
    if (memcmp(tail, want, sizeof want) || words == before || spare < pool[1] + 65536 || spare >= (uint8_t *)words) { fputs("A WRONG END OF A LIST\n", stderr); abort(); }
    before = words;
    while (found < spare && memcmp(found, words, job->count * 4)) found += 4;
    if (found >= spare) { fputs("NOT A COPY OF A LIST\n", stderr); abort(); }
    return found;
}

static int32_t submit(Submission *job)
{
    if (fault("refuse")) return 0x80000001;
    if (pools == 3 && (uint8_t *)job->words >= pool[1] && (uint8_t *)job->words < pool[1] + (4 << 20)) {
        uint8_t *const words = original(job);
        if (chip.script.empty()) {
            const char *folder = getenv("MIND_FOLDER");
            tokens::Tokens vocabulary;
            if (!chip.open(folder) || !vocabulary.open((std::string(folder) + "/mind.vocab").c_str())) return 0x80000002;
            chip.script = vocabulary.encode("I am Runa. Good m\xC3\xB8rning!", false);
            if (fault("hang")) chip.failAt = 20;
        }
        usleep(2000);
        static int lists;
        if (++lists == 20 && (fault("term") || fault("alarm"))) {
            works = true;
            const Submission late = *job;
            sigset_t all, before;               // the program's threads get the signal
            sigfillset(&all);
            pthread_sigmask(SIG_BLOCK, &all, &before);
            std::thread([late, words] { usleep(300000); chip.run(pool[1], pool[2], words - pool[1], late.count * 4), works = false; }).detach();
            pthread_sigmask(SIG_SETMASK, &before, nullptr);
            kill(getpid(), fault("term") ? SIGTERM : SIGALRM);
            return 0;
        }
        chip.run(pool[1], pool[2], words - pool[1], job->count * 4);
        return 0;
    }
    // The self-test: 64 KB of 3 * i + 1, and the marker that the list's last packet writes.
    for (uint32_t i = 0; i < 1 << 14; i++) ((uint32_t *)pool[2])[i] = 3 * i + 1;
    for (uint32_t i = 0; i + 7 < job->count; i++)
        if (job->words[i] == 0xC0064900 && job->words[i + 2] == 0x20000000)
            *(uint32_t *)(job->words[i + 3] | (uint64_t)job->words[i + 4] << 32) = job->words[i + 5];
    return 0;
}
static int32_t start(uint32_t) { return 0x8a6c002f; }           // as the PS5 answers
void *fake_dlopen(const char *, int) { return fault("nolibrary") ? NULL : &pools; }
void *fake_dlsym(void *, const char *name)
{
    return !strcmp(name, "sceAgcDriverSubmitDcb") ? (void *)submit : !strcmp(name, "sceAgcInit") ? (void *)start : NULL;
}
}
