# Starter

A whole small game to copy: lights fall, a boat catches them. Picture, controller, vibration, sound, log, and a clean end; no graphics
chip, no model files. Left stick or the arrows steer, Cross begins again, hold Options to leave.

    python3 scripts/try_laptop.py          # play it on your computer, pictures in build/try-starter
    bash apps/starter/build.sh             # build/starter, the folder for the console

| File | Change it? |
|---|---|
| `game.h` | yes: this is the game. No calls of the console |
| `tones.h` | the table `TONES`, one line for each event of the game |
| `assets` | your pictures (PNG) and sounds (WAV): the build puts them into the program |
| `laptop.h` | `played()`, the player for your computer |
| `save.h` | the best score in `best.txt`; more numbers go here |
| `homebrew.js` | the two lines of text in the launcher |
| `main.cpp` | where the game's input and events meet the console |
| `canvas.h` | boxes and letters, 480 x 270 |

How to make your own from it: [guides/your-game.md](../../guides/your-game.md).
Run on one console, firmware 14.40, 27 December 2026: 2,699 pictures in 45 seconds, the right picture, controller and sound opened, a clean way back
to the home screen. Nobody was there to play, so steering, vibration, how it sounds and saving were only checked on a computer.
The files in `assets` came after that run: seen on a computer only.
