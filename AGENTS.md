# Instructions for an AI that builds PS5 homebrew with this repository

People: [README.md](README.md) is for you. This page is the same knowledge in the order an agent needs it. `CLAUDE.md` is a link to it.

You can write, run and look at a game here without a console. Do that first, and all the way.

## Start here

1. Read this page, then [guides/your-game.md](guides/your-game.md). Read another guide only when the game needs that part.
2. `cp -r apps/starter apps/NAME`. Write the game in `apps/NAME/game.h`. For a tool with text and menus copy `apps/files`, and write it in `view.h`.
3. `python3 scripts/try_laptop.py NAME`, then open the PNG files in `build/try-NAME` and look at them. Repeat until the game is right.
4. `bash apps/NAME/build.sh` writes `build/NAME/`, the folder for the console.
5. Tell the person what you saw on the computer, and that the console has not shown it yet. They copy and start it, or say that you may.

Step 3 needs gcc, g++ and python3 only (no gcc: guides/set-up.md has a way without installing). Step 4 needs the SDK and a podman image: [guides/set-up.md](guides/set-up.md).

## Rules that protect the console

A mistake here can cost the person a walk to the power button, or lock their controller out. Do not trade these for speed.

1. **Ask before you send, start or stop anything on a console.** Say in one line what could go wrong. One yes is for one run.
2. **End only through `leave(code)`**, never by `return` from `main`, `exit` or `abort`. A job of the graphics chip that outlives its program can
   block the chip until the console restarts.
3. **Never create a virtual controller, and never disconnect, bond or intercept one.** It locked a real controller out. Use only the
   calls listed in `apps/dualsense/pad.h`. `scripts/check_elf.py` refuses others: do not weaken it to make a build pass.
4. **Keep the watch thread** that ends the program when no picture came for 10 seconds, and `leave_on_signals`.
5. **Give every loop in a chip kernel a fixed limit.** Never read the number of rounds from memory. Run each kernel on the computer first.
6. **Do not raise a `MOST_...` ceiling** in `pad.h` unless a person holds the controller and asks for it.
7. **After a fault, a wrong picture or silence: stop.** Keep the log, tell the person, and do not start it again to see.
8. **Never change the system**: no updates, no system files, no settings. Write only in your own folder under `/data`.
9. This repository does not cover how a console comes to run homebrew, and has nothing for copying games. Do not add either.

## Which part, which file

| Job | Include | Calls |
|---|---|---|
| log, clean end | `apps/island-ps5/leave.h` | `in_app_slot`, `log_open`, `say`, `leave_on_signals`, `leave` |
| picture from the processor, 480 x 270 | `apps/island-ps5/video.h` | `Video`: `open`, `draw(dots)`, `flip`, `close` |
| sharp picture from the processor, 1920 x 1080 | `apps/island-ps5/video.h` | `Video`: `draw_sharp(dots)` in place of `draw` |
| sharp text, round boxes, lines | `apps/files/paper.h`, `scripts/letters.py` | `Paper`: `text`, `text_short`, `width`, `round_box`, `line`, `clip` |
| read folders and text files | `apps/files/browser.h` | `Browser`: `open`, `enter`, `up`, `read` |
| boxes, letters, numbers | `apps/starter/canvas.h` | `Canvas`: `box`, `text`, `number`, `mix` |
| your own PNG and WAV files | `apps/NAME/assets`, `scripts/assets.py` | `canvas.picture(x, y, picture_NAME)`, `&sound_NAME` in `TONES`, `tones.music`: guides/your-game.md |
| a number that is kept | `apps/starter/save.h` | `load_best`, `save_best` |
| read the controller | `apps/dualsense/pad.h` | `pad_load`, then `pad_open`, `pad_read` in `PadSystem` |
| vibration, triggers, light bar | `apps/dualsense/dualsense.h` | `ds_open`, `ds_settings`, `ds_frame` each frame, `ds_play`, `ds_level`, `ds_trigger`, `ds_light`, `ds_close` |
| sound on the TV | `playSound` in `apps/starter/main.cpp` | `out_open(0xff, 0, 0, frames, SOUND_RATE, SOUND_STEREO)`, `out_play` |
| speech to words | `apps/voice/ears.h` | `Ears`: `open`, `near`, `hold`, `heard`, `close` |
| compute on the graphics chip | `apps/light/chip.h`, `apps/light/kernel.h` | `chip_open`, `chip_memory`, `chip_load`, `chip_run`, `chip_flush` |
| 3D picture | `apps/light/gpuc.h`, `apps/light/scene.h` | a look is one function from a pixel to a colour |
| a 9B language model | `apps/mind/mind_model.h` | [guides/language-model.md](guides/language-model.md) |

There is no OpenGL, Vulkan, Unity or SDL here, and no triangles: the 3D renderer marches rays in compute kernels. Do not call what this
table does not have because you know it from another platform. Read the header first; the comments there are the reference.

Examples from small to large: `apps/starter` (picture, controller, sound, saves), `apps/spark-tug` (screens, triggers, light), `apps/files` (no game: text, menus, folders), `apps/controller-lab` (every controller effect, speech),
`apps/light` (graphics chip), `apps/island` with `apps/island-ps5` (all of it).

## What is special about the machine

- The language is C11 and C++17, compiled by clang 18 with the ps5-payload-sdk. Files, threads and clocks are the usual POSIX calls. **Sony's calls
  are found at run time** with `dlopen` and `dlsym`, and each can be missing: check for `NULL`, and go on without that part.
- The program must run in the place of an app (`in_app_slot`). Elsewhere it gets little memory and no way back to the home screen.
- `video.flip()` waits for the TV, 60 times a second. Everything in one step and one picture must fit in 16.7 ms.
- Sound calls wait too: they need their own thread, and two buffers in turn.
- The TV's memory is slow to read and its dots are not in rows. Draw in your own array and let `video.draw` copy it.
- After the processor wrote memory that the chip reads, and before it reads what the chip wrote: `chip_flush`.
- Player text that goes to the language model must go through the tokenizer in `tokens.h`, which takes marks like `<|im_end|>` as plain letters.

## How to check your work

| What | Command | Shows |
|---|---|---|
| your game | `python3 scripts/try_laptop.py NAME` | it compiles, plays, and gives everything back. Pictures to look at |
| without controller, sound | `FAULT=nopad`, `FAULT=nosound`, `FAULT=refuse` before it | the game goes on |
| the program | `bash apps/NAME/build.sh` | it builds, and `check_elf.py` accepts it |
| the parts | `uv run --no-project --with pytest --with numpy pytest -q tests/test_starter.py` | one file for each part; run those you touched. `test_island_ps5.py` plays whole games: 11 minutes on a laptop. The image has no address sanitizer: the tests use `-fsanitize=undefined` |
| before publishing | `python3 scripts/scrub_check.py` | no private addresses, names, keys, weights or programs |

**The stand-ins repeat what we believe about the console.** A pass proves your logic, and nothing about the console. In your report keep
apart: seen on the computer, seen on a console, and not seen. Numbers in the guides were measured on one console with firmware 14.40.

## When it fails on the console

1. Read the program's own log first: `/data/homebrew/NAME/log.txt`. The last line says how far it came.
2. `leaving with code N` tells who ended it. In the starter: 0 the player, 1 not in the app slot, 2 no thread, 3 no picture, 5 nothing moved
   for 10 seconds, 6 a signal or a crash.
3. No log at all: the program did not start, or its folder does not exist. Compare the path in `homebrew.js` with the place of the file.
4. "is missing" names a call that this firmware does not have. That part stays off.
5. Lines of the console's own log such as `CRASH KILL_END`, `Exit spawn failed : 0x80aa001a` and `exited on signal 12` came after every clean end of ours.
   So did `sceVideoOutUnregisterBuffers: 0x80290009` in the program's own log.
6. Look for the symptom under "Traps" in the guide of that part before you try a cure of your own.

## Style of this repository

Small files with one job, and one copy of each function: search before you write. Plain names. A comment says why, not what. Warnings
are errors. Each program has a build script that answers `--help` and sends nothing. When a run on a console teaches something, write it in
the guide of that part, with the firmware and the date.

Licences: [LICENCES.md](LICENCES.md). Do not add Sony's files, keys, model weights or built programs.
