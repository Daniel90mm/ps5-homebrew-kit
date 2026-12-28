// See chip.h. In C because gpu.h is.
#ifndef NAME
#define NAME "light"
#endif
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include "../gpu-memory/gpu.h"
#include "../mind/machine.h"
#include "chip.h"

#ifndef SLICE_JOBS
#define SLICE_JOBS 128             // about 1 ms: the mind's 2,062 jobs of two passes take about 15 ms
#endif
// In gpu.h's control memory, after what gpu.h uses itself.
enum { LIST = SUMS, DATA = 0x110000, DATA_BYTES = 0x10000, TIMES = 0x120000, FENCE = 0x120400, SLICES = 0x140000, SLICE_BYTES = 0x40000,
       SPARE = 0x120500, SLICE_TIMES = 0x1c0000, SLICE_DONE = 0x1c0100, KERNELS = 0x200000 };
enum { REGISTERS = 0xb800, REGISTER_COUNT = 0x100, WAIT_SECONDS = 2 };

int sceKernelGetCpuTemperature(int *celsius);
int sceKernelGetSocSensorTemperature(int sensor, int *celsius);

static FILE *book;
static uint32_t kernels_end = KERNELS, fence;
static pthread_mutex_t sending = PTHREAD_MUTEX_INITIALIZER;     // it is not known that two threads may submit at once

int log_open(const char *path) { return (book = fopen(path, "w")) != NULL; }

void say(const char *format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    SAY("%s", text);
    if (book) fprintf(book, "%s\n", text), fflush(book);
}

int in_app_slot(int count, char **words)
{
    app_slot_mode = getenv("BEAKLAB_APP_SLOT") != NULL || sceKernelGetDirectMemorySize() > 0;
    for (int i = 1; i < count; i++) app_slot_mode |= !strcmp(words[i], "--app-slot");
    return app_slot_mode;
}

void leave(int code)
{
    say(jobs_end() ? "no job runs any more" : "THE CHIP STILL WORKS ON A JOB: ending anyway");
    app_end(code);
}

void leave_on_signals(int code, void (*before)(int number)) { end_on_signals(code, before); }

void chip_flush(const void *from, size_t bytes)
{
    const size_t before = (uintptr_t)from % 64;     // flush() goes in steps of 64 bytes from where it starts
    flush((const char *)from - before, bytes + before);
}

void *chip_memory(size_t bytes)
{
    bytes = (bytes + LARGE_PAGE - 1) / LARGE_PAGE * LARGE_PAGE;
    void *const memory = map(bytes);
    if (memory) memset(memory, 0, bytes), flush(memory, bytes);     // untouched memory may not be there yet for the chip
    return memory;
}

void chip_open(unsigned seconds)
{
    begin(seconds);
    uint32_t user[4];
    uint32_t *const words = (uint32_t *)(control + DATA);
    buffer(user, words, FIRST);
    run(&(struct Job){FILL, 4, 64, FIRST / GROUP_WRITES, user, 4}, 1, NULL);
    check_fill(words, FIRST);
    say("the chip answers");
}

bool chip_load(struct Kernel *kernel)
{
    const uint32_t user = kernel->resource2 >> 1 & 31, local = kernel->resource2 >> 15 & 511;
    const uint32_t allowed = (31u << 1) | (7u << 7) | (3u << 11) | (511u << 15);
    const uint32_t vgprs = ((kernel->resource1 & 0x3Fu) + 1) * 4;
    if (!kernel->code || !kernel->bytes || kernel->bytes & 3u || kernels_end > CONTROL
        || kernel->bytes > CONTROL - kernels_end || (kernel->resource1 & ~0x3Fu) != 0x602C0000u
        || vgprs < 1 || vgprs > 256 || (kernel->resource2 & ~allowed)
        || user < 2 || user > 6 || user != kernel->user || local > 64) {
        say("bad kernel %s", kernel->name);
        return false;
    }
    memcpy(control + kernels_end, kernel->code, kernel->bytes);
    flush(control + kernels_end, kernel->bytes);
    kernel->place = (uintptr_t)control + kernels_end;
    kernels_end = (kernels_end + kernel->bytes + 255) / 256 * 256;
    return true;
}

// at: where the chip writes the number when it is done, FENCE for the pictures' steps, SLICE_DONE for the mind's slices.
static bool send(uint32_t *words, uint32_t count, int at, uint32_t number)
{
    volatile uint32_t *const mark = (volatile uint32_t *)(control + at);
    uint32_t before;
    flush(words, count * 4);
    struct Submission job = {words, count, 0, {0}};
    if (!job_starts(mark, number, &before)) return false;
    pthread_mutex_lock(&sending);
    const int32_t error = submit(&job);
    pthread_mutex_unlock(&sending);
    if (error) job_note(mark, before), say("a job was refused: 0x%08x", (unsigned)error);
    return !error;
}

static bool wait_for(volatile uint32_t *marker, uint32_t value, double limit)
{
    for (const double start = now();; sceKernelUsleep(100)) {
        flush((const void *)marker, 4);
        if ((int32_t)(*marker - value) >= 0) return true;
        if (now() - start > limit) { jobs_stop(); say("a job did not end in %g s, nothing more is sent", limit); return false; }
    }
}

// Ends what came before, writes back and drops the caches, and holds the list until that is done (WAIT as in ps5lab.py).
static uint32_t *barrier(uint32_t *w)
{
    void *const at = control + FENCE;
    w = when_done(wait_for_shaders(w), 0x20000000, at, ++fence);
    const uint32_t packet[9] = {0xc0079300, 0x06000113, (uint32_t)(uintptr_t)at, (uint32_t)((uintptr_t)at >> 32), fence, 0, 0xffffffff, 0, 0x40};
    memcpy(w, packet, sizeof packet);
    return w + 9;
}

// Every list ends with this write that nobody reads. Once a picture is on the TV, the last when_done of a list reaches memory only
// with the next one, up to a picture later, so the number that we wait for must not be the last (PS5, 26 December 2026).
static uint32_t *push(uint32_t *w) { return when_done(w, 0x63000000, control + SPARE, 0); }

// As add_job in gpu.h, for a kernel of build_kernel.sh: groups of 8 x 8 threads in two directions. The arguments are one address.
static uint32_t *add_step(uint32_t *w, const struct Step *step, uint64_t arguments)
{
    const struct Kernel *k = step->kernel;
    const uint32_t size[3] = {8, 8, 1}, all[2] = {0xffffffff, 0xffffffff};
    const uint32_t place[2] = {(uint32_t)(k->place >> 8), (uint32_t)(k->place >> 40)}, resources[2] = {k->resource1, k->resource2};
    uint32_t user[6] = {0};
    user[k->user - 2] = (uint32_t)arguments;
    user[k->user - 1] = (uint32_t)(arguments >> 32);
    w = set(w, 0xb810, 3, NULL);
    w = set(w, 0xb81c, 3, size);
    w = set(w, 0xb830, 2, place);
    w = set(w, 0xb848, 2, resources);
    w = set(w, 0xb854, 1, NULL);
    w = set(w, 0xb8a0, 1, NULL);
    w = set(w, 0xb900, k->user, user);
    w = set(w, 0xb858, 2, all);
    w = set(w, 0xb864, 2, NULL);
    w = set(w, 0xb890, 4, NULL);
    *w++ = 0xc0031500; *w++ = step->across; *w++ = step->down; *w++ = 1; *w++ = 0x41;
    return w;
}

bool chip_run(const struct Step *steps, int count, double *ms)
{
    uint32_t *const list = (uint32_t *)(control + LIST), *w = list;
    volatile uint64_t *times = (uint64_t *)(control + TIMES);
    unsigned char *data = control + DATA;
    if (count < 1 || count > MOST_STEPS) { say("%d steps", count); return false; }
    w = when_done(w, 0x63000000, control + TIMES, 0);
    for (int i = 0; i < count; i++) {
        const struct Step *step = &steps[i];
        if (!step->kernel->place || step->bytes > DATA_BYTES - 16 || (!step->data && step->bytes)) {
            say("step %d is not loaded or too large", i);
            return false;
        }
        const uint32_t room = (uint32_t)((16 + (size_t)step->bytes + 63) / 64 * 64);
        if ((size_t)(data - (control + DATA)) + room > DATA_BYTES) { say("step %d is not loaded or too large", i); return false; }
        const uint64_t at = (uintptr_t)data + 16;       // first its address, which is the kernel's one argument, then the data
        memcpy(data, &at, 8);
        memcpy(data + 16, step->data, step->bytes);
        w = when_done(wait_for_shaders(add_step(w, step, (uintptr_t)data)), 0x63000000, control + TIMES + 8 * (i + 1), 0);
        w = barrier(w);
        data += room;
    }
    w = push(w);
    flush(control + DATA, (size_t)(data - (control + DATA)));
    const double sent = now();
    if (!send(list, (uint32_t)(w - list), FENCE, fence) || !wait_for((uint32_t *)(control + FENCE), fence, WAIT_SECONDS)) return false;
    // The times are written before the last fence, but not in the same place.
    const double start = now();
    uint64_t t[MOST_STEPS + 1];
    static uint64_t last;
    do {
        flush(control + TIMES, sizeof t);
        for (int i = 0; i <= count; i++) t[i] = times[i];
    } while ((t[count] < t[0] || t[0] <= last) && now() - start < 0.01);
    // The steps have ended, the fence says so. Without the chip's times the processor's time stands in, all of it under the first step.
    static uint32_t bad;
    const bool good = t[count] >= t[0] && t[0] > last;
    if (!good && bad++ < 5)
        for (int i = 0; i <= count; i++) say("the chip's clock is wrong: time %d of %d is %lld from the last one, %.2f ms by the processor", i, count, (long long)(t[i] - last), (start - sent) * 1e3);
    for (int i = 0; ms && i < count; i++) ms[i] = good ? (double)(t[i + 1] - t[i]) * 1e-5 : i ? 0 : (start - sent) * 1e3;
    last = t[count] > t[0] ? t[count] : t[0];
    return true;
}

int chip_celsius(void)
{
    int hottest = 0, one = 0;
    if (!sceKernelGetCpuTemperature(&one) && one > 0 && one < 130) hottest = one;
    one = 0;
    if (!sceKernelGetSocSensorTemperature(0, &one) && one > hottest && one < 130) hottest = one;
    return hottest;
}

// The mind's lists in slices.
static unsigned char *shared;
static size_t shared_bytes;
static struct Slices slices;            // under sending

static bool send_slices(void *self, uint64_t at, uint32_t bytes, uint32_t limit)
{
    (void)self;
    static uint32_t number;
    static uint32_t value[REGISTER_COUNT];
    static bool known[REGISTER_COUNT];
    if (at % 4 || bytes % 4 || !bytes || at > shared_bytes || bytes > shared_bytes - at) return false;
    volatile uint64_t *const label = (volatile uint64_t *)shared;
    volatile uint32_t *const done = (volatile uint32_t *)(control + SLICE_DONE);
    volatile uint64_t *const times = (volatile uint64_t *)(control + SLICE_TIMES);      // two for each of the two places
    const double most = limit * 1e-3;
    const uint32_t *from = (const uint32_t *)(shared + at), *const end = from + bytes / 4;
    *label = 0;
    flush((const void *)label, 8);
    memset(known, 0, sizeof known);
    uint32_t sent = 0;
    while (from < end) {
        const uint32_t slot = ++number & 1;
        sent++;
        if (number > 2 && !wait_for(done, number - 2, most)) return false;     // the slice that had this place
        if (sent > 2) {
            flush((const void *)times, 32);
            const double ms = (double)(times[slot * 2 + 1] - times[slot * 2]) * 1e-5;
            pthread_mutex_lock(&sending);
            slices.count++, slices.ms += ms;
            if (ms > slices.worst) slices.worst = ms;
            pthread_mutex_unlock(&sending);
        }
        uint32_t *const list = (uint32_t *)(control + SLICES + slot * SLICE_BYTES), *w = list, *const room = list + SLICE_BYTES / 4 - 64;
        w = when_done(w, 0x63000000, (const void *)&times[slot * 2], 0);
        // A picture may have come in between: what the list has set so far is set again.
        for (uint32_t i = 0, n; i < REGISTER_COUNT; i += n + 1) {
            for (n = 0; i + n < REGISTER_COUNT && known[i + n]; n++) {}
            if (n) w = set(w, REGISTERS + i * 4, n, value + i);
        }
        for (int jobs = 0; from < end && jobs < SLICE_JOBS;) {
            const uint32_t count = (from[0] >> 16 & 0x3fff) + 2, first = from[1] - (REGISTERS - 0xb000) / 4;
            if (from[0] >> 30 != 3 || count > (size_t)(end - from) || count > (size_t)(room - w)) { say("a list of the mind cannot be cut"); return false; }
            if ((from[0] >> 8 & 0xff) == 0x76) {
                if (first >= REGISTER_COUNT || count - 2 > REGISTER_COUNT - first) { say("a list of the mind sets register 0x%x", from[1]); return false; }
                for (uint32_t i = 0; i < count - 2; i++) value[first + i] = from[2 + i], known[first + i] = true;
            }
            jobs += (from[0] >> 8 & 0xff) == 0x15;
            memcpy(w, from, count * 4);
            w += count, from += count;
        }
        w = when_done(wait_for_shaders(w), 0x63000000, (const void *)&times[slot * 2 + 1], 0);
        w = push(when_done(w, 0x20000000, (const void *)done, number));
        if (!send(list, (uint32_t)(w - list), SLICE_DONE, number)) return false;
    }
    if (!wait_for(done, number, most)) return false;
    if (sent) {
        flush((const void *)times, 32);
        const uint32_t pending = sent < 2 ? sent : 2;
        pthread_mutex_lock(&sending);
        for (uint32_t k = pending; k > 0; k--) {
            const uint32_t s = (number - k + 1) & 1;
            const double ms = (double)(times[s * 2 + 1] - times[s * 2]) * 1e-5;
            slices.count++, slices.ms += ms;
            if (ms > slices.worst) slices.worst = ms;
        }
        pthread_mutex_unlock(&sending);
    }
    flush((const void *)label, 8);
    if (*label != 1) say("the mind's list ended without its mark");
    return *label == 1;
}

void chip_share(struct Machine *machine)
{
    shared = (unsigned char *)(uintptr_t)machine->address[CACHED];
    shared_bytes = machine->size[CACHED];
    machine->submit = send_slices;
}

struct Slices chip_slices(void)
{
    pthread_mutex_lock(&sending);
    const struct Slices s = slices;
    slices = (struct Slices){0, 0, 0};
    pthread_mutex_unlock(&sending);
    return s;
}
