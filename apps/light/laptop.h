// Laptop only: what laptop.c shares with the tests.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { MOST_JOBS = 8192 };
struct Job1 { uint32_t registers[0x100], groups[3]; };
extern struct Job1 laptop_jobs[MOST_JOBS];      // the jobs so far, for a test that sets the count to 0; below 0: none are kept
extern int laptop_job_count, laptop_submissions;
uint32_t laptop_tv_place(uint32_t x, uint32_t y);   // from ../island-ps5/video.h, in slices_test.cpp or place.cpp
void *fake_dlopen(const char *name, int mode);
void *fake_dlsym(void *library, const char *name);
#ifdef __cplusplus
}
#endif
