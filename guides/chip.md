# Compute on the graphics chip

`apps/light/chip.h` and `chip.c`: memory for the chip, kernels, and lists of passes with a time for each. No Vulkan, no driver of ours:
the program writes the command packets itself. Kernels are OpenCL C, compiled on your computer by clang for gfx1013.
Examples: `apps/light/main.cpp` (one pass, small), `apps/island-ps5/light_view.h` (six passes, in a game).

## The smallest use

`mine.cl`:

```c
#include "kernel.h"
KERNEL(paint)                                   // runs for each pixel X, Y
{
    BUFFER(uint, 0)[tv_place(X, Y)] = 0xff000000u | (X & 255) << 8;
}
```

    bash apps/light/build_kernel.sh mine.cl kernels.h

```c
#include "chip.h"
#include "kernel.h"
#include "kernels.h"                            // gives paint_kernel
chip_open(120);                                 // an alarm ends the program after 120 s, whatever hangs
if (!chip_load(&paint_kernel)) leave(2);

Pass pass = {0};
pass.at[0] = (unsigned long)buffer;             // from chip_memory, or a buffer of the TV
struct Step step = {&paint_kernel, &pass, sizeof pass, 1920 / 8, 1080 / 8};     // groups of 8 x 8
double ms;
if (!chip_run(&step, 1, &ms)) leave(3);         // refused, or no end in 2 s
```

`struct Step` counts groups, not pixels. After the processor wrote memory that the chip reads, and before it reads what the chip wrote:
`chip_flush(from, bytes)`.

The same source runs on your computer: `apps/light/laptop.c` stands in for the console, checks each packet, and calls the kernel compiled for
the laptop. `apps/light/build.sh` runs it with seven faults (refused, silent, hot, wrong numbers, no TV, SIGTERM, alarm) before it builds.

## What we measured

One console, firmware 14.40.

- `sceAgcInit(8)` and `sceAgcDriverSubmitDcb` are enough to run compute jobs. The chip's clock counts at 100 MHz.
- In the app slot a program got 3,908 MB of direct memory. Outside it: 32 MB direct, about 512 to 800 MB flexible.
- Largest reading while the game ran: 55 C. Our rule: stop at 85 C, go on below 80 C (`apps/mind/heat.h`).

## Traps, each of which cost us a run

1. **The last write of a list can wait for the next list.** Once a picture is on the TV, the "done" mark that ends a list reached memory only when
   more work came. We saw it as "the chip's clock stands still", and as a model at half speed. Cure: add one more write that nobody reads
   (`push()` in `chip.c`). A wait packet at the end did not help: 30 pictures a second.
2. **A job that still runs when the program ends can block the chip until the console restarts.** So every way out waits up to 2 seconds
   for the running job (`apps/gpu-memory/running.h`), also for SIGTERM, an alarm and a crash. Never call `exit` yourself: call `leave(code)`.
3. **Never take the number of a loop's rounds from memory without a limit.** One wrong word there and the job never ends: see trap 2.
4. **Drop the constant cache at the start of each kernel** (`s_dcache_inv`). `build_kernel.sh` does it. Without it a kernel may read the last job's data.
5. **Ask for the largest free piece of memory first.** A request for 3.2 GB that did not fit never came back.
6. **Code and data need separate 16 KB pages** in the ELF. `scripts/check_elf.py` checks it.
