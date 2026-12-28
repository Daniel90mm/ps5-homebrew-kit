// A pass over the picture for two machines: KERNEL(name) { ... } runs for each pixel X, Y. On the PS5's graphics chip it is a
// compute kernel in groups of 8 x 8 (build_kernel.sh, chip.h); on the laptop a function name_host that check.cpp calls.
#pragma once
#include "gpuc.h"

typedef struct Pass { unsigned long at[4]; Frame frame; } Pass;     // at: addresses of the buffers a pass reads and writes
#define BUFFER(type, number) ((GLOBAL type *)pass->at[number])

#ifdef __OPENCL_C_VERSION__
#define KERNEL(name) \
    FN void name##_pixel(CONSTANT Pass *restrict pass, const uint X, const uint Y); \
    __attribute__((reqd_work_group_size(8, 8, 1))) kernel void name(CONSTANT Pass *restrict pass) \
    { \
        name##_pixel(pass, __builtin_amdgcn_workgroup_id_x() * 8 + __builtin_amdgcn_workitem_id_x(), \
                     __builtin_amdgcn_workgroup_id_y() * 8 + __builtin_amdgcn_workitem_id_y()); \
    } \
    FN void name##_pixel(CONSTANT Pass *restrict pass, const uint X, const uint Y)
#else
#define KERNEL(name) \
    void name##_host(const Pass *pass, const uint X, const uint Y); \
    void name##_host(const Pass *pass, const uint X, const uint Y)
#endif

// Where a pixel is in the TV's buffer, as tile_x and tile_y in ../island-ps5/video.h: blocks of 128 x 128 pixels, 15 side by side.
FN uint tv_place(uint x, uint y)
{
    const uint across = (x & 3) | (x >> 2 & 1) << 5 | (x >> 3 & 1) << 6 | (x >> 4 & 1) * 0x880 | (x >> 5 & 1) << 9 | (x >> 6 & 1) * 0x2100;
    const uint down = (y & 7) << 2 | (y >> 3 & 1) * 0x440 | (y >> 4 & 1) << 7 | (y >> 5 & 1) << 8 | (y >> 6 & 1) * 0x1200;
    return (((y >> 7) * 15 + (x >> 7)) << 14) + (across ^ down);
}
