# Start from Homebrew Launcher, and leave cleanly

## The entry

Homebrew Launcher (from [websrv](https://github.com/ps5-payload-dev/websrv)) looks in `/data/homebrew/NAME`:

    /data/homebrew/MyGame/homebrew.js
    /data/homebrew/MyGame/sce_sys/icon0.png         a square PNG; ours are 512 x 512

```js
async function main() {
    return {
        mainText: "My game",
        secondaryText: "One line about it",
        onclick: async () => ({
            path: "/data/my-game/my-game.elf",
            env: { BEAKLAB_APP_SLOT: "1" },
            cwd: "/"
        })
    };
}
```

`BEAKLAB_APP_SLOT` is our own variable: `in_app_slot` reads it. It says that the program runs in the place of an app, with an app's memory and
a way back to the home screen. `in_app_slot` is also true when the system reports direct memory, or with the word `--app-slot`.

Without `homebrew.js` the launcher starts `eboot.elf` in that folder; the program then does not get the variable.

## The program

`apps/island-ps5/leave.h`, five calls:

```cpp
#include "leave.h"
static void failed(int number) { /* save what must be saved; the chip is idle by now */ }

int main(int count, char **words)
{
    const bool slot = in_app_slot(count, words);        // first
    log_open("/data/my-game/log.txt");                  // a new file for each start
    if (!slot) say("not in the app slot"), leave(1);
    leave_on_signals(6, failed);                        // SIGTERM, the alarm and crashes
    ...
    leave(0);                                           // never return from main, never exit()
}
```

Compile with `-DBEAKLAB_APP_END` and link `leave.c` with `-lSceSystemService` (see `apps/controller-lab/build.sh`). If you use the graphics
chip, link `apps/light/chip.c` instead: it contains `leave.c`.

## What leave does

1. Lets no new job of the graphics chip start, and waits up to 2 seconds for the one that runs.
2. Writes `leaving with code ...` to the log.
3. Asks the system to close the app: `sceSystemServiceLoadExec("exit", NULL)`.
4. Sleeps until the system ends it.

Measured on one console, firmware 14.40: the home screen comes back, and the next program starts.

## Traps

1. **A job of the chip that outlives its program can block the chip until the console restarts.** It happened to us once. Hence step 1.
2. **Close things first**: `ds_close`, `ears.close`, `video.close`, then `leave`.
3. **Have a watch.** A thread that ends the program when no picture came for 10 seconds saves a walk to the console:
   `watch` in `apps/controller-lab/main.cpp`.
4. **Give a first run an end.** `RUN_SECONDS=60` makes Island end by itself.
5. **Look calls up at run time** (`dlopen`, `dlsym`), and say in the log which one is missing. A missing call then costs one feature and not the program.
6. **Write a log file.** `say` writes to a file, to the program's output and to the console's log.
