// The picture on the TV: the game's 480 x 270 dots, each 4 x 4 of the TV's, written straight into the TV's own order.
// The calls, their numbers and the order of the dots are those of SDL's driver for the PS5 (zlib licence: LICENCES.md;
// guides/tv-picture.md). No buffer in between and no heap.
#pragma once
#include <dlfcn.h>
#include <stdint.h>
#include <tmmintrin.h>
#include "leave.h"

extern "C" {
int64_t sceKernelGetDirectMemorySize(void);
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t bytes, size_t alignment, int type, int64_t *start);
int32_t sceKernelMapDirectMemory(void **address, size_t bytes, int rights, int flags, int64_t start, size_t alignment);
int32_t sceKernelUsleep(unsigned microseconds);
}

struct Video {
    enum { WIDTH = 1920, HEIGHT = 1080, DOT = 4, BUFFERS = 2, BUFFER_BYTES = 0xa00000, LARGE_PAGE = 0x200000, WRITE_COMBINING = 3, MOST_REFUSED = 60 };
    struct Buffer { void *data; uint64_t unused[3]; };
    struct Attribute { uint8_t bytes[80]; };
    int32_t (*open_)(int32_t user, int32_t bus, int32_t index, const void *);
    int32_t (*close_)(int32_t);
    int32_t (*rate)(int32_t, int32_t rate);
    void (*describe)(Attribute *, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height, uint64_t, uint32_t, uint64_t);
    int32_t (*register_)(int32_t, int32_t set, int32_t first, Buffer *, int32_t count, Attribute *, int32_t, void *);
    int32_t (*unregister)(int32_t, int32_t set);
    int32_t (*submit)(int32_t, int32_t buffer, uint32_t mode, int64_t argument);
    int32_t (*pending)(int32_t);

    int handle = -1, next = 0, refused = 0;  // refused: flips in a row
    bool registered = false, told = false;
    int64_t pictures = 0;
    uint32_t *tiles[BUFFERS] = {};

    static bool fail(const char *what, int32_t error) { say("no picture: %s 0x%08x", what, (unsigned)error); return false; }
    template <class Call> static bool find(Call &call, void *library, const char *name)
    {
        call = library ? (Call)dlsym(library, name) : nullptr;
        return call || fail(name, 0);
    }

    bool open()
    {
        void *system = dlopen("libSceSystemService.sprx", RTLD_LAZY), *library = dlopen("libSceVideoOut.sprx", RTLD_LAZY);
        if (!find(open_, library, "sceVideoOutOpen") || !find(close_, library, "sceVideoOutClose")
            || !find(rate, library, "sceVideoOutSetFlipRate") || !find(describe, library, "sceVideoOutSetBufferAttribute2")
            || !find(register_, library, "sceVideoOutRegisterBuffers2") || !find(unregister, library, "sceVideoOutUnregisterBuffers")
            || !find(submit, library, "sceVideoOutSubmitFlip") || !find(pending, library, "sceVideoOutIsFlipPending")) return false;
        int64_t place = 0;
        void *memory = nullptr;
        int32_t error = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), (size_t)BUFFERS * BUFFER_BYTES, LARGE_PAGE, WRITE_COMBINING, &place);
        if (error) return fail("sceKernelAllocateDirectMemory", error);
        error = sceKernelMapDirectMemory(&memory, (size_t)BUFFERS * BUFFER_BYTES, 0x33, 0, place, LARGE_PAGE);
        if (error) return fail("sceKernelMapDirectMemory", error);
        int32_t (*hide_splash)(void) = system ? (int32_t (*)(void))dlsym(system, "sceSystemServiceHideSplashScreen") : nullptr;
        if (hide_splash) hide_splash();
        handle = open_(0xff, 0, 0, nullptr);
        if (handle < 0) return fail("sceVideoOutOpen", handle);
        if ((error = rate(handle, 0)) < 0) return fail("sceVideoOutSetFlipRate", error);
        Attribute attribute = {};
        Buffer buffers[BUFFERS] = {};
        for (int i = 0; i < BUFFERS; i++) buffers[i].data = tiles[i] = (uint32_t *)((uint8_t *)memory + i * (size_t)BUFFER_BYTES);
        describe(&attribute, 0x8000000022000000, 0, WIDTH, HEIGHT, 0, 0, 0);
        if ((error = register_(handle, 0, 0, buffers, BUFFERS, &attribute, 0, nullptr)) < 0) return fail("sceVideoOutRegisterBuffers2", error);
        registered = true;
        say("picture on: %d x %d", (int)WIDTH, (int)HEIGHT);
        return true;
    }

    void close()
    {
        int32_t error;
        if (registered && (error = unregister(handle, 0)) < 0) say("sceVideoOutUnregisterBuffers: 0x%08x", (unsigned)error);
        if (handle >= 0 && (error = close_(handle)) < 0) say("sceVideoOutClose: 0x%08x", (unsigned)error);
        registered = false, handle = -1;
    }

    // Where a pixel is in a buffer: blocks of 64 KB with 128 x 128 pixels, 15 of them side by side.
    static uint32_t tile_x(uint32_t x)
    {
        return (x >> 7) << 14 | (x & 3) | (x >> 2 & 1) << 5 | (x >> 3 & 1) << 6 | (x >> 4 & 1) * 0x880 | (x >> 5 & 1) << 9 | (x >> 6 & 1) * 0x2100;
    }
    static uint32_t tile_y(uint32_t y)
    {
        return (y >> 7) * (15 << 14) + ((y & 7) << 2 | (y >> 3 & 1) * 0x440 | (y >> 4 & 1) << 7 | (y >> 5 & 1) << 8 | (y >> 6 & 1) * 0x1200);
    }

    // 4 pixels side by side and 8 such rows below each other lie in one piece: two dots of the game, one above the other.
    void draw(const uint32_t *low)               // 0xRRGGBB
    {
        const __m128i order = _mm_setr_epi8(2, 1, 0, 3, 2, 1, 0, 3, 2, 1, 0, 3, 2, 1, 0, 3), solid = _mm_set1_epi32((int)0xff000000);
        const int across = WIDTH / DOT;
        for (int y = 0; y < HEIGHT; y += 8, low += 2 * across) {
            // Adding the block row and mixing the rest: bits of the block row never meet bits of x inside a block.
            const uint32_t block_row = (uint32_t)(y >> 7) * (15u << 14), inside = tile_y((uint32_t)y) - block_row;
            for (int x = 0; x < across; x++) {
                __m128i *line = (__m128i *)(tiles[next] + block_row + (tile_x((uint32_t)x * DOT) ^ inside));
                for (int dot = 0; dot < 2; dot++) {
                    const __m128i color = _mm_or_si128(_mm_shuffle_epi8(_mm_cvtsi32_si128((int)low[x + dot * across]), order), solid);
                    for (int i = 0; i < DOT; i++) _mm_stream_si128(line++, color);
                }
            }
        }
        _mm_sfence();
    }

    // The same for a picture that has all of the TV's 1920 x 1080 pixels: eight rows of four lie together.
    void draw_sharp(const uint32_t *full)        // 0xRRGGBB
    {
        const __m128i order = _mm_setr_epi8(2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15), solid = _mm_set1_epi32((int)0xff000000);
        for (int y = 0; y < HEIGHT; y += 8, full += 8 * WIDTH) {
            const uint32_t block_row = (uint32_t)(y >> 7) * (15u << 14), inside = tile_y((uint32_t)y) - block_row;
            for (int x = 0; x < WIDTH; x += 4) {
                __m128i *line = (__m128i *)(tiles[next] + block_row + (tile_x((uint32_t)x) ^ inside));
                for (int row = 0; row < 8; row++)
                    _mm_stream_si128(line++, _mm_or_si128(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(full + row * WIDTH + x)), order), solid));
            }
        }
        _mm_sfence();
    }

    // Shows what was drawn, and waits until the TV has let go of the other buffer, 200 ms at most.
    // False: the TV has refused for a second, so the game ends.
    bool flip()
    {
        int32_t error = submit(handle, next, 1, ++pictures);
        for (int i = 0; error >= 0 && i < 400; i++) {
            if ((error = pending(handle)) == 0) break;
            sceKernelUsleep(500);
        }
        if (error && !told) say("the TV does not take a picture: 0x%08x", (unsigned)error), told = true;
        if (error < 0) sceKernelUsleep(16667);
        refused = error ? refused + 1 : 0;
        next ^= 1;
        return refused < MOST_REFUSED;
    }
};
