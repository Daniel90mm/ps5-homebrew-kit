// Laptop only: the TV's pixel order from ../island-ps5/video.h, which has shown pictures on the PS5, to check tv_place of kernel.h.
#include <stdio.h>
#include <unistd.h>
#include "../island-ps5/video.h"
#include "kernel.h"
#include "laptop.h"
uint32_t laptop_tv_place(uint32_t x, uint32_t y)
{
    const uint32_t row = (y >> 7) * (15u << 14), place = row + (Video::tile_x(x) ^ (Video::tile_y(y) - row));
    if (place != tv_place(x, y)) { fprintf(stderr, "tv_place is wrong at %u, %u\n", x, y); _exit(98); }
    return place;
}
