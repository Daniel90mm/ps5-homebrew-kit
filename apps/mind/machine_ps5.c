// See machine_ps5.h. In C because gpu.h is.
#define NAME "mind"
#include <fcntl.h>
#include "../gpu-memory/gpu.h"
#include "heat.h"
#include "machine_ps5.h"

// In the toolkit's list of libkernel, and used by its sample "hwinfo". Not yet tried from an app slot.
int sceKernelGetCpuTemperature(int *celsius);
int sceKernelGetSocSensorTemperature(int sensor, int *celsius);

static unsigned char *base[2];
static size_t size[2];
static struct Heat heat;
enum { CLEARED = 64 << 20 };               // bytes between two calls of alive

static void flush_lines(const void *from, size_t bytes)     // flush() goes in steps of 64 bytes from where it starts
{
    const size_t before = (uintptr_t)from % 64;
    flush((const char *)from - before, bytes + before);
}

static bool inside(enum Pool pool, uint64_t at, uint64_t bytes)
{
    const bool fits = (pool == CACHED || pool == GPU) && at <= size[pool] && bytes <= size[pool] - at;
    if (!fits) SAY("%llu bytes at 0x%llx are outside pool %d", (unsigned long long)bytes, (unsigned long long)at, pool);
    return fits;
}

static bool write_memory(void *self, enum Pool pool, uint64_t at, const void *from, size_t bytes)
{
    (void)self;
    if (!inside(pool, at, bytes)) return false;
    memcpy(base[pool] + at, from, bytes);
    flush_lines(base[pool] + at, bytes);
    return true;
}

static bool read_memory(void *self, enum Pool pool, uint64_t at, void *to, size_t bytes)
{
    (void)self;
    if (!inside(pool, at, bytes)) return false;
    flush_lines(base[pool] + at, bytes);
    memcpy(to, base[pool] + at, bytes);
    return true;
}

static bool load_file(void *self, enum Pool pool, uint64_t at, const char *path, uint64_t from, uint64_t bytes)
{
    (void)self;
    static unsigned char block[1 << 20];    // graphics memory never goes straight to the file system
    if (!inside(pool, at, bytes)) return false;
    const int file = open(path, O_RDONLY);
    if (file < 0 || lseek(file, (off_t)from, SEEK_SET) != (off_t)from) {
        SAY("cannot open %s at %llu", path, (unsigned long long)from);
        if (file >= 0) close(file);
        return false;
    }
    uint64_t done = 0;
    while (done < bytes) {
        const ssize_t n = read(file, block, bytes - done < sizeof block ? bytes - done : sizeof block);
        if (n <= 0) break;
        memcpy(base[pool] + at + done, block, (size_t)n);
        done += (uint64_t)n;
    }
    close(file);
    flush_lines(base[pool] + at, done);
    if (done < bytes) SAY("read %llu of %llu bytes of %s", (unsigned long long)done, (unsigned long long)bytes, path);
    return done == bytes;
}

// Once a picture is on the TV, the last when_done of a list reaches memory only with the next one, up to a picture later (measured
// with ../light, 26 December 2026; push() there). The marker is the last of the mind's lists, so a list runs from a copy with
// one more write after it, which nobody reads. Two places, because the chip may still be at the end of the list before.
enum { COPIES = 1 << 20, COPY = COPIES / 2 - 64, TAIL = 8 };      // bytes after the pool that others see, bytes of a place, words
static struct Submission pushed(uint64_t at, uint32_t bytes)
{
    static uint32_t number;
    unsigned char *const spare = base[CACHED] + size[CACHED];
    uint32_t *const list = (uint32_t *)(spare + 64 + (++number & 1) * COPY);
    memcpy(list, base[CACHED] + at, bytes);
    when_done(list + bytes / 4, 0x63000000, spare, 0);
    flush_lines(list, bytes + TAIL * 4);
    return (struct Submission){list, bytes / 4 + TAIL, 0, {0}};
}

// It sleeps while it waits: a game needs the processor.
static bool run_list(void *self, uint64_t at, uint32_t bytes, uint32_t limit)
{
    (void)self;
    if (at % 4 || bytes % 4 || !bytes || bytes > COPY - TAIL * 4 || !inside(CACHED, at, bytes)) return false;
    volatile uint64_t *const label = (volatile uint64_t *)base[CACHED];
    struct Submission job = pushed(at, bytes);
    volatile uint32_t *const mark = (volatile uint32_t *)label;
    job_note(mark, 0);
    *label = 0;
    flush((const void *)label, sizeof *label);
    uint32_t before;
    if (!job_starts(mark, 1, &before)) return false;
    const double start = now();
    const int32_t error = submit(&job);
    if (error) { job_note(mark, before); SAY("job refused: 0x%08x", (unsigned)error); return false; }
    for (;;) {
        flush((const void *)label, sizeof *label);
        if (*label) break;
        if ((now() - start) * 1000 > limit) { jobs_stop(); SAY("a job did not end in %u ms, nothing more is submitted", limit); return false; }
        sceKernelUsleep(100);
    }
    job_note(mark, 0);
    heat.worked += now() - start;
    return true;
}

void machine_finish(void)
{
    const double start = now();
    if (jobs_end()) SAY("the graphics chip is idle after %.1f ms", (now() - start) * 1000);
}

static void say_signal(int number) { SAY("signal %d: leaving", number); }
void machine_end_on_signals(int code) { end_on_signals(code, say_signal); }

int machine_celsius(void)
{
    int hottest = 0, one = 0;
    if (!sceKernelGetCpuTemperature(&one) && one > 0 && one < 130) hottest = one;
    one = 0;
    if (!sceKernelGetSocSensorTemperature(0, &one) && one > hottest && one < 130) hottest = one;
    return hottest;
}

static int rest(void *self)
{
    (void)self;
    static double read_at;
    static int celsius;
    const bool was = heat.cooling;
    if (!read_at || now() - read_at > 0.25) { celsius = machine_celsius(); read_at = now(); }
    const int ms = heat_rest(&heat, celsius);
    if (heat.cooling != was) SAY("%d C: %s", celsius, heat.cooling ? "the graphics chip rests" : "it goes on");
    if (ms < 0) SAY("no temperature, and %g seconds of work are done: no more", (double)BLIND_SECONDS);
    return ms;
}

void machine_say(const char *line) { SAY("%s", line); }
void machine_end(int code) { app_end(code); }

void machine_open(struct Machine *machine, size_t shared, size_t graphics, unsigned seconds, bool app_slot)
{
    machine_open_any(machine, shared, &graphics, 1, seconds, app_slot, NULL);
}

int machine_open_any(struct Machine *machine, size_t shared, const size_t *graphics, int count, unsigned seconds, bool app_slot, void (*alive)(void))
{
    app_slot_mode = app_slot || sceKernelGetDirectMemorySize() > 0;
    begin(seconds);
    int which = 0;
    for (int pool = CACHED; pool <= GPU; pool++) {
        for (int i = 0; i < (pool == GPU ? count : 1) && !base[pool]; i++) {
            size[pool] = ((pool == GPU ? graphics[i] : shared + COPIES) + LARGE_PAGE - 1) / LARGE_PAGE * LARGE_PAGE;
            base[pool] = map(size[pool]);
            which = i;
        }
        if (!base[pool]) { SAY("no memory for pool %d, %zu MB", pool, size[pool] >> 20); stop(NO_MEMORY); }
        // Memory that was never touched may not be there yet for the graphics chip. In pieces, because 3 GB may take seconds.
        for (size_t at = 0, n; at < size[pool]; at += n) {
            n = size[pool] - at < CLEARED ? size[pool] - at : CLEARED;
            memset(base[pool] + at, 0, n);
            flush(base[pool] + at, n);
            if (alive) alive();
        }
    }
    size[CACHED] -= COPIES;
    uint32_t user[4];
    buffer(user, base[GPU], FIRST);
    const double took = run(&(struct Job){FILL, 4, 64, FIRST / GROUP_WRITES, user, 4}, 1, NULL);
    check_fill((const uint32_t *)base[GPU], FIRST);
    SAY("a first small job is right, %.1f us", took * 1e6);
    memset(base[GPU], 0, FIRST);
    flush(base[GPU], FIRST);
    // Whoever started this program may stop reading it, and printf would wait: from here on only the log.
    const int nowhere = open("/dev/null", O_WRONLY);
    if (nowhere >= 0) dup2(nowhere, 1);
    *machine = (struct Machine){{(uintptr_t)base[0], (uintptr_t)base[1]}, {size[0], size[1]}, NULL,
                                write_memory, read_memory, load_file, run_list, rest};
    return which;
}
