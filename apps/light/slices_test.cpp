// Laptop only: the mind's real command lists (mind.bundle), whole and cut into slices by chip.c, must give the same jobs with the
// same registers, though laptop.c puts nonsense in all registers before each slice. Usage: slices_test FOLDER-WITH-mind.bundle
#define private public
#include "../mind/engine.h"
#undef private
#include "chip.h"
#include "laptop.h"

extern "C" {
int64_t sceKernelGetDirectMemorySize(void);
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t bytes, size_t alignment, int type, int64_t *start);
int32_t sceKernelMapDirectMemory(void **address, size_t bytes, int rights, int flags, int64_t start, size_t alignment);
}

static Machine machine;
static bool put(void *, Pool p, uint64_t at, const void *from, size_t n) { memcpy((char *)machine.address[p] + at, from, n); return true; }
static bool get(void *, Pool p, uint64_t at, void *to, size_t n) { memcpy(to, (char *)machine.address[p] + at, n); return true; }
static bool load(void *, Pool, uint64_t, const char *, uint64_t, uint64_t) { return true; }
struct Submission { void *words; uint32_t count; uint8_t flag, unused[3]; };
static bool whole(void *, uint64_t at, uint32_t bytes, uint32_t)
{
    int32_t (*submit)(Submission *) = (int32_t (*)(Submission *))fake_dlsym(nullptr, "sceAgcDriverSubmitDcb");
    Submission job = {(char *)machine.address[CACHED] + at, bytes / 4, 0, {}};
    return !submit(&job);
}
static int rest(void *) { return 0; }

int main(int count, char **words)
{
    if (count != 2) { puts("Usage: slices_test FOLDER-WITH-mind.bundle"); return 2; }
    in_app_slot(count, words);
    laptop_job_count = -1;
    chip_open(300);
    size_t need[2];
    if (!engine::Engine::needs(words[1], need)) { puts("no bundle"); return 1; }
    for (int p = 0; p < 2; p++) {
        machine.size[p] = (need[p] + 0x1fffff) / 0x200000 * 0x200000;
        int64_t start;                      // not chip_memory: that writes to all of it
        void *at;
        if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), machine.size[p], 0x200000, 12, &start)
            || sceKernelMapDirectMemory(&at, machine.size[p], 0x33, 0, start, 0x200000)) return 1;
        machine.address[p] = (uint64_t)at;
    }
    machine.write = put, machine.read = get, machine.load = load, machine.submit = whole, machine.rest = rest;
    engine::Engine e;
    if (!e.open(machine, words[1])) { puts(e.error.c_str()); return 1; }
    static Job1 wanted[MOST_JOBS];
    for (size_t i = 0; i < e.lists.size(); i++) for (int skip = 0; skip < (i < 2 ? 1 : 2); skip++) {
        const auto &one = e.lists[i];
        const uint64_t at = one.at + skip * one.each;
        const uint32_t bytes = one.whole - skip * one.each;
        laptop_job_count = 0;
        *(uint64_t *)machine.address[CACHED] = 0;
        if (!whole(nullptr, at, bytes, 1000) || *(uint64_t *)machine.address[CACHED] != 1) { puts("the whole list fails"); return 1; }
        const int jobs = laptop_job_count;
        memcpy(wanted, laptop_jobs, sizeof(Job1) * jobs);
        laptop_job_count = 0;
        Machine cut = machine;
        chip_share(&cut);
        chip_slices();
        if (!cut.submit(nullptr, at, bytes, 1000)) { puts("the cut list fails"); return 1; }
        if (laptop_job_count != jobs || memcmp(wanted, laptop_jobs, sizeof(Job1) * jobs)) { printf("list %zu, skip %d: other jobs\n", i, skip); return 1; }
        printf("list %zu from pass %d: %d jobs, the same in slices\n", i, skip, jobs);
    }
    puts("PASS: slices");
    return 0;
}
