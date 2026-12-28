// Which jobs the graphics chip still has, for all files of one program together, and the wait before the program ends.
// On 26 December 2026 the PS5's graphics chip was stuck on a job of ours after a program had ended, and the console started
// nothing more until a restart. So: every submission is noted here first, and app_end (gpu.h) waits for all that are noted.
// A job has ended when the 32-bit word that its last packet writes, its mark, has reached the wanted number.
// No lock and no print, because all of this also runs in signal handlers.
#pragma once
#include <immintrin.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif
int32_t sceKernelUsleep(unsigned microseconds);

enum { RUNNING_PLACES = 8, END_SECONDS = 2 };       // END_SECONDS: for the jobs that run when the program wants to end
struct Running {
    volatile uint32_t *mark[RUNNING_PLACES];
    uint32_t wanted[RUNNING_PLACES];
    uint32_t over, ending;                          // no new job may start; a thread is past the wait, on its way out
    uint64_t since;                                 // when the wait began, in nanoseconds
};
__attribute__((weak)) struct Running gpu_running;   // weak: one for the program, though several files have this line

// Returns what was wanted before. A mark that is set back to 0 needs job_note(mark, 0) first, or it looks like a job.
static inline uint32_t job_note(volatile uint32_t *mark, uint32_t wanted)
{
    for (int i = 0; i < RUNNING_PLACES; i++) {
        volatile uint32_t *there = NULL;
        if (__atomic_compare_exchange_n(&gpu_running.mark[i], &there, mark, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) || there == mark)
            return __atomic_exchange_n(&gpu_running.wanted[i], wanted, __ATOMIC_SEQ_CST);
    }
    __builtin_trap();                               // a ninth mark: a mistake in the program, seen on the laptop
}

// Right before a submission. False: the program ends, or a job hangs, so do not submit. If the submission is refused, note *before.
static inline bool job_starts(volatile uint32_t *mark, uint32_t wanted, uint32_t *before)
{
    *before = job_note(mark, wanted);               // first the note, then the look at over: jobs_end does it the other way round
    if (!__atomic_load_n(&gpu_running.over, __ATOMIC_SEQ_CST)) return true;
    job_note(mark, *before);
    return false;
}

static inline void jobs_stop(void) { __atomic_store_n(&gpu_running.over, 1, __ATOMIC_SEQ_CST); }     // no new job, no wait

// Lets no new job start and waits for those that run. False: one still runs END_SECONDS after the first call.
static inline bool jobs_end(void)
{
    jobs_stop();
    bool any = false;
    for (int i = 0; i < RUNNING_PLACES; i++) {
        volatile uint32_t *const mark = __atomic_load_n(&gpu_running.mark[i], __ATOMIC_SEQ_CST);
        if (!mark) continue;
        any = true;
        for (;; sceKernelUsleep(100)) {
            _mm_mfence();
            _mm_clflush((const void *)mark);
            _mm_mfence();
            if ((int32_t)(*mark - __atomic_load_n(&gpu_running.wanted[i], __ATOMIC_SEQ_CST)) >= 0) break;
            struct timespec t;
            clock_gettime(CLOCK_MONOTONIC, &t);
            const uint64_t at = (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
            uint64_t begun = 0;
            if (__atomic_compare_exchange_n(&gpu_running.since, &begun, at, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) begun = at;
            if (at > begun + END_SECONDS * 1000000000ull) return false;
        }
    }
    if (any) sceKernelUsleep(20000);                // the last packets of a list may come just after its mark
    return true;
}
#ifdef __cplusplus
}
#endif
