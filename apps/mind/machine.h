// What the engine asks of the machine it runs on: machine_ps5.h on the console, a test on the laptop. For C and C++.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum Pool { CACHED, GPU };              // CACHED: command lists and times. GPU: the model and all it works in.

struct Machine {
    uint64_t address[2];                // where the graphics chip sees each pool; on a line of 64 KB
    size_t size[2];
    void *self;                         // given back to each call
    // All return false after a failure; the engine then stops and reports it. Offsets are inside the pool.
    bool (*write)(void *self, enum Pool pool, uint64_t offset, const void *from, size_t bytes);
    bool (*read)(void *self, enum Pool pool, uint64_t offset, void *to, size_t bytes);
    bool (*load)(void *self, enum Pool pool, uint64_t offset, const char *path, uint64_t from, uint64_t bytes);  // part of a file
    // Runs the command list at an offset of the CACHED pool and waits for its end: its last packet writes 1 to the first
    // 8 bytes of that pool. False: refused, or no end within the time. Nothing may be submitted after that.
    bool (*submit)(void *self, uint64_t offset, uint32_t bytes, uint32_t timeoutMs);
    // Milliseconds the graphics chip must rest before the next list. 0: go on. Under 0: no more work, the machine says no.
    int (*rest)(void *self);
};
