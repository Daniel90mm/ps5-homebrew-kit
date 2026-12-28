# Files

A file browser for the TV, and the example here that is no game: lists, a menu, text, and a map of what takes the space, all in sharp letters
at 1920 x 1080. It only reads: it cannot delete, move or change anything.

![The map: larger blocks take more space](../../docs/pictures/files-map.png)

    python3 scripts/try_laptop.py files --seconds 90       # goes through every screen, pictures in build/try-files
    bash apps/files/build.sh                                # build/files, the folder for the console

| Button | List | Map | Reader |
|---|---|---|---|
| arrows, left stick | up and down, a page | to the next block | a line, a page |
| Cross | open a folder, read a text file | the same | |
| Circle | the folder above | the same | back |
| Triangle | menu: order, hidden files, places, USB disks | | to the end, to the start |
| Square | the map | the list | |
| L1, R1 | a page | | a page |

Hold Options to leave.

| File | What it does |
|---|---|
| `browser.h` | reads folders and files. Paints nothing |
| `sizes.h` | counts what each folder holds, in a thread of its own |
| `paper.h` | smooth letters, round boxes and lines on 1920 x 1080 dots |
| `look.h` | the colors, the places and the button signs |
| `view.h`, `map.h` | the screens |
| `main.cpp` | where the console's calls meet `view.h` |
| `laptop.h` | the small disk and the player for your computer |
| `letters.h`, `assets/letters.png` | made by `scripts/letters.py` from a font |

## What to know

- **Not run on a console yet** (28 December 2026). On a laptop a screen takes 1 to 3 ms of the 16.7.
- A large file opens at its last 512 KB, because in a log the end matters. A folder shows its first 4,096 things.
- The map counts the length of files. It follows no links and stays on the disk where each folder begins. "Largest first" in the menu puts files in order,
  not folders: only the map knows how large those are.
- What a program may see depends on how the console runs homebrew. A folder that may not be opened says so.

The letters come from Red Hat Display and Red Hat Text, copyright 2021 Red Hat, Inc., under the SIL Open Font License 1.1: [OFL.txt](OFL.txt).
The command that made them, from the repository's own folder. Your own fonts work too:

    uv run --no-project --with pillow scripts/letters.py apps/files title=RedHatDisplay-Bold.otf:72 body=RedHatText-Medium.otf:34 small=RedHatText-Regular.otf:27
