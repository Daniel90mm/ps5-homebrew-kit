# Your own game, from a copy of the starter

`apps/starter` is a whole game in one small folder. Copy it, change `game.h`, and look at the pictures on your computer until it is
right. The console comes last.

## 1. Copy

    cp -r apps/starter apps/my-game            # letters, digits and - only: the name becomes the program's and the folder's

## 2. Write the game in game.h

`main.cpp` is built on these four things from it:

| Name | What |
|---|---|
| `struct Input` | what the player does in this step. `main.cpp` fills it from the controller |
| `Game::step(input, seconds)` | moves everything on by so many seconds, 0.05 at most. Gives one `Event` |
| `Game::draw(canvas)` | paints all 480 x 270 dots, each time |
| `Game::Event` | what is heard and felt. `NOTHING` is first and `EVENTS` last; each has its line in `TONES` in `tones.h`, in the same order. The compiler counts them |

`main.cpp` also names `lives`, `best`, `score`, `boat`, `CAUGHT`, `MISSED` and `OVER` in the block "The game, and what it asks for": change
that block with your game. Rules that keep it easy to test:

- No calls of the console, no files opened, no clock and no `rand()` in `game.h`. Time comes in as `seconds`, chance from `random()`.
- Fixed arrays instead of `new` in each step.
- Multiply each speed by `seconds`. The TV shows 60 pictures a second, but a step can be longer.

`Input` has the left stick or the arrows (`x`, `y`), both triggers (`l2`, `r2`) and Cross (`go`). More buttons: add a field and fill it beside
`in.go`. `buttons & ~was` is "went down now", `buttons` is "is held". The names are in `enum PadButton` in `apps/dualsense/pad.h`. The right stick
(`room.state.right`) and the touchpad (`room.state.touch`): fill them beside `in.x`, above `played()`, or they replace what your computer's player set.

Letters are capitals, digits and `: . ! -`; `x` below 0 puts a line in the middle. `step` gives one event, so for something that lasts, such as a
held trigger, give an event when it begins, and set the vibration from `main.cpp` in every picture.

**A second example is `apps/spark-tug`**: a title, play and game-over screen, both triggers with resistance, light and vibration that follow the game. An AI
(DeepSeek) wrote it from these pages alone, and what stood in its way was then changed here.

**Not a game?** Copy `apps/files` in place of the starter: a list, a menu and a text reader with sharp letters. Its screens are in `view.h`, and its
[README](../apps/files/README.md) says what each file does.

### Your own pictures and sounds

Put them in `apps/my-game/assets`. The build puts them inside the program, so there is nothing more to copy, and nothing that can be missing on the console.

| File | Its name in the code | Use it |
|---|---|---|
| `assets/boat.png` | `picture_boat` | `canvas.picture(x, y, picture_boat)` in `Game::draw`; `true` as fourth value mirrors it. `picture_boat.w` and `.h` are its size |
| `assets/catch.wav` | `sound_catch` | `{0, 0, 0, &sound_catch}` as the event's line in `TONES` |
| `assets/song.wav` | `sound_song` | `tones.music = &sound_song;` in `main.cpp`, above the line that starts `playSound`: it goes round at half its loudness |

- **Names**: small letters, digits and `_`.
- **PNG**: up to 8 bits a channel, not interlaced. See-through parts work. One dot of the picture is one of the 480 x 270, so it is four times as large on the TV:
  draw small.
- **WAV**: 16 bits, 48000 Hz, one or two channels. From anything else, MP3 too:
  `ffmpeg -i in.mp3 -ar 48000 -c:a pcm_s16le -map_metadata -1 -fflags +bitexact catch.wav`. The options at the end leave out titles and other notes.
- A file that does not fit stops the build and says what to do.
- A minute of stereo sound makes the program 11.5 MB larger. We have not tried how large a program may be.
- One event sound at a time: a new one ends the last.
- Use your own work, or work whose licence allows it, and name it in your README.

A program that must open pictures it does not know beforehand, such as a viewer, needs a decoder on the console:
[stb_image.h](https://github.com/nothings/stb) is the usual one. We have not tried it there.

## 3. Play it on your computer

    python3 scripts/try_laptop.py my-game --seconds 20

It compiles the real `main.cpp`, plays with `played()` from `laptop.h`, and writes a PNG for each second and `log.txt` to
`build/try-my-game`. **Look at the pictures.** Change `played()` so that it reaches every screen of your game: the start, the end, and
what comes after. Your saves in that folder stay for the next run. Also try `FAULT=nopad` and `FAULT=nosound` in front of the command: the game must go on without them. A save that fails:
`rm -f build/try-my-game/best.txt; mkdir -p build/try-my-game/best.txt/x` before the run, and remove that folder after it.

## 4. Build for the console

    bash apps/my-game/build.sh                 # guides/set-up.md: the SDK and the image

It writes `build/my-game/` with `my-game.elf` and `homebrew.js`. For an icon, put a square PNG at `apps/my-game/sce_sys/icon0.png`
first. Copy that folder to `/data/homebrew/my-game` and choose it in Homebrew Launcher. The log is `/data/homebrew/my-game/log.txt`.
[set-up.md](set-up.md#copy-a-game-and-read-its-log) has the commands for both.

First run: build with `RUN_SECONDS=60` in front, so that the program ends by itself after a minute. Have the controller in your hand, and hold
Options to leave. The program ends by itself when no picture came for
10 seconds, and when no controller is there for 120.

## 5. Add a part

One part at a time, and a run on the computer after each.

| You want | Start from | Changes in the build |
|---|---|---|
| triggers with resistance, rain in the hands, a touchpad | guides/controller.md | none, it is in the starter |
| the player's speech as words | guides/microphone.md, `apps/controller-lab` | `whisper.cpp` with `-O3 -mavx2 -mfma`, as in `apps/controller-lab/build.sh` |
| 1920 x 1080 from the graphics chip | guides/chip.md, `apps/light/main.cpp` | `chip.c` in place of `leave.c`, and your kernels, as in `apps/light/build.sh` |
| a 3D world | guides/renderer.md | the same |
| characters that talk | guides/language-model.md | about 2.4 GB of the chip's memory and the model's files |
| saves | `save.h`, which keeps the best score in `best.txt` beside the program | none. Call it from `main.cpp`, not from `game.h` |

## What we know

- The starter ran on one console, firmware 14.40, 27 December 2026: 60 pictures a second for 45 seconds, the right picture, controller and the TV's
  sound port opened, a clean end. `apps/spark-tug` did the same with its title screen. Nobody held the controller or listened,
  so the starter's `save.h` has not written a file on a console yet.
- That was before the starter had `assets`. The boat's picture and the sound of a catch, 28 December 2026, were seen and tested on a computer only.
- The same log had `sceVideoOutUnregisterBuffers: 0x80290009` at the end. It is normal: the TV still shows the last picture (guides/tv-picture.md, trap 2).
