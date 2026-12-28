# Island, the full example

A small 3D game: a stormy island, a dark lighthouse, and people you talk to. The graphics chip draws it, Bonsai 9B speaks for the
characters on the same chip, and the processor hears what you say. No network, no computer.

## Build

    LIGHT=1 MIND=bonsai HEARING=1 bash apps/island-ps5/build.sh         # build/island-light-hearing.elf

| Setting | What it does |
|---|---|
| `LIGHT=1` | the chip draws in 3D. Not set: a 2D picture from the processor |
| `MIND=bonsai` | the model speaks. `stand-in`: fixed answers, to try the path. Not set: the written lines |
| `HEARING=1` | hold L2 in a talk and speak; takes `small.bin` before `hearing.bin` |
| `TALKS=1` | keeps what players say, as text: read "The talk log" below first |
| `RUN_SECONDS=60` | ends by itself, for a first run |
| `ALONE_SECONDS=120` | ends by itself after this time without a controller |
| `MOST_KEPT=0` | keeps no character in memory: 2,409 MB, for a careful first run |
| `FOLDER=/data/island/test` | another place for saves and log |

Start small: first with no setting at all, then `LIGHT=1`, then the rest. **Each choice gives the program another name** (`island-ps5.elf`,
`island-light.elf`, `island-light-hearing.elf`), and the build's last line says which: write that name into `path` in `homebrew.js`, which has the last one. The model's files: guides/language-model.md. The ears:
guides/microphone.md. On the console:

| File here | Place there |
|---|---|
| `build/island-light-hearing.elf` | `/data/beaklab/island-light-hearing.elf` |
| `apps/island-ps5/homebrew.js` | `/data/homebrew/Island/homebrew.js` |
| `apps/island/icon0.png` | `/data/homebrew/Island/sce_sys/icon0.png` |

## How the parts meet

| File | Job |
|---|---|
| `apps/island/` | the game itself: rules, story, pictures, sound. Plain C++17, no calls of the console |
| `apps/island/platform.h` | what the game needs from a machine: seconds, read, show, flip, ended; and the one loop |
| `apps/island-ps5/main.cpp` | the PS5's side of it, the sound thread, the watch, the way out |
| `light_view.h` | the 3D picture: guides/renderer.md |
| `mind_voice.h` | the characters' words from `apps/mind` |
| `game_ears.h` | push to talk, in a talk and while you walk |
| `apps/island/wish.h` | sentences that make something happen ("Follow me, please."): code reads them, not the model |
| `apps/light/pages.h`, `letters.h`, `words.h` | talks, choices and menus as smooth text at 1920 x 1080 |
| `feel.h` | rain, steps, doors and a light bar by mood |
| `remote.h` | plays the game from a file, for tests while nobody sits at the console |
| `people.py` | writes each character's fixed text at build time, from `scripts/minds.py` and `scripts/minds_people.toml` |

To port your own game, start from `platform.h`: keep the game free of console calls, and test it on your computer.

## What happens when something fails

- No picture on the TV: ends. No picture for 10 seconds, whatever hangs: ends.
- No controller: tries again every 2 seconds, pauses, saves, and ends after 120 seconds.
- No sound, no vibration, no place to save, no microphone: the game goes on without.
- No model, or a slow one: the character says a written line. Drawing never waits for the model.
- What a character does or feels after an answer is applied only when the whole answer has come, one action at most.
- The chip fails or a picture takes too long: back to the 2D picture.
- Too little memory: `MOST_KEPT` 7, then 3, then 0 characters kept; the program ends if even that is refused.

The log is `/data/island/log.txt`.

## The talk log: off, and leave it off for others

Island normally writes down nothing that a player says aloud. What a player types is kept: see the end of this part. `TALKS=1` at build time changes that, for finding words that the ears get wrong.
Each recording becomes a line of text in `/data/island/talks.jsonl`, with how sure the model was, and so does each answer with the
character's name. No sound is kept, nothing is sent, and it stops at 16 MB. The file stays until you delete it.

- **Tell every player before they speak.** The program says it only in its log, not on the TV.
- **Never give such a build to others.** Its name ends in `-talks`, so that you can tell it apart; without `TALKS=1` the code is not in the program.
- Never put `talks.jsonl` in a repository. `.gitignore` and `scripts/scrub_check.py` refuse it here.

The game keeps one other thing about talks in every build with the model: each character's memory, in `/data/island/memory`.
**The last typed lines and their answers are in it, as text.** Words that came through the microphone are left out. Delete the folder to clear it.

## What we measured

One console, firmware 14.40: 60 pictures a second at 1920 x 1080 with the model speaking; 2.9 ms of the chip for a picture in a talk, 6.2 ms
at play; 55 C at most; answers as in guides/language-model.md.
