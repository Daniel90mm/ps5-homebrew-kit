// The graphics chip for a program in the app slot: memory, kernels from build_kernel.sh, and lists of passes with a time for each.
// chip.c. The packets are those of ../gpu-memory/gpu.h, with groups in two directions. One thread calls all of this; only
// the mind's thread also sends jobs, through chip_share.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../island-ps5/leave.h"        // say, leave, log_open

struct Machine;
#ifdef __cplusplus
extern "C" {
#endif

struct Kernel { const char *name; const unsigned char *code; uint32_t bytes, resource1, resource2, user; uint64_t place; };
// data: what the kernel gets, copied for each run. across, down: groups.
struct Step { const struct Kernel *kernel; const void *data; uint32_t bytes, across, down; };
enum { MOST_STEPS = 32 };

enum { ENDED = 9 };                     // the code of light for leave_on_signals (leave.h)

// Loads the graphics library, tries one small job and leaves with a line in the log if that fails. An alarm ends the
// program after the seconds given (0: none).
void chip_open(unsigned seconds);
void *chip_memory(size_t bytes);                    // for both chips, on a line of 2 MB; NULL: none
void chip_flush(const void *from, size_t bytes);    // after the processor wrote, and before it reads
bool chip_load(struct Kernel *kernel);              // once for each kernel
// Runs the steps one after another and waits for the end. ms: the chip's time for each step. False: refused, or no end in
// 2 seconds; then nothing is sent any more, by the mind neither.
bool chip_run(const struct Step *steps, int count, double *ms);
int chip_celsius(void);                             // the hottest sensor that answers; 0: none

// Makes the mind's machine (../mind/machine.h) send its lists in slices of SLICE_JOBS jobs, two slices ahead, so that a
// picture waits for two slices at most and not for a whole list.
void chip_share(struct Machine *machine);
struct Slices { uint32_t count; double ms, worst; };
struct Slices chip_slices(void);                    // since the last call

#ifdef __cplusplus
}
#endif
