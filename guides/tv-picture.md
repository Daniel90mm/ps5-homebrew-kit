# A picture on the TV

`apps/island-ps5/video.h`, 137 lines: opens the TV's output, and puts a picture of 480 x 270 on it, four times as large, or one of 1920 x 1080. No graphics
chip needed. Example: `apps/controller-lab/main.cpp`.

```cpp
#include "../island-ps5/video.h"
static Video video;
static uint32_t low[270 * 480];                 // 0xRRGGBB

int main(int count, char **words)
{
    if (!in_app_slot(count, words)) leave(1);   // guides/start-and-leave.md
    log_open("/data/my-game/log.txt");
    bool on = video.open();
    while (on && !finished()) {
        paint(low);
        video.draw(low);
        on = video.flip();                      // waits for the TV; false: it refused for a second
    }
    video.close();
    leave(0);
}
```

For sharp text, paint `uint32_t full[1080 * 1920]` and call `video.draw_sharp(full)`: `apps/files` does, with `paper.h` for the letters. It took 0.4 ms on a
laptop, and has not run on a console yet.

For every pixel of 1920 x 1080 at 60 pictures a second in 3D, let the graphics chip write into `video.tiles[video.next]`: guides/chip.md.

## How it works

1. `sceKernelAllocateDirectMemory`: two buffers of 0xa00000 bytes, type 3 (write combining), on a line of 2 MB.
2. `sceSystemServiceHideSplashScreen`, or the start picture stays on top.
3. `sceVideoOutOpen(0xff, 0, 0, NULL)`, `sceVideoOutSetFlipRate(handle, 0)`.
4. `sceVideoOutSetBufferAttribute2` with format `0x8000000022000000`, `sceVideoOutRegisterBuffers2`.
5. Draw into the buffer that is not shown, `sceVideoOutSubmitFlip`, wait until `sceVideoOutIsFlipPending` gives 0.

**Pixels are not in rows.** A buffer is made of blocks of 64 KB with 128 x 128 pixels, 15 blocks side by side. `tile_x(x) ^ tile_y(y)` inside
a block gives the place; `video.h` and `tv_place` in `apps/light/kernel.h` have the bits.

## What we know

- Measured on one console, firmware 14.40: this layout, two buffers, 60 pictures a second.
- The calls and the order of the pixels are those of the [PS5 driver in SDL](https://github.com/ps5-payload-dev/SDL).

## Traps

1. **Write in order, never read.** The memory is write combining: use streaming stores of 16 bytes and `_mm_sfence` at the end.
2. **A buffer that the TV shows cannot be given back** (0x80290009). Show none first; `apps/light/main.cpp` does it.
3. **While pictures are shown, the chip's last "I am done" can come late.** guides/chip.md, trap 1.
