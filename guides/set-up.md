# Set up, build, start

You need a console that already runs homebrew ELF programs, and Homebrew Launcher on it. How a console gets there is not covered here.

## On your computer

1. Linux with `python3` (3.11 or later), `gcc` and `g++`: enough to play a game on your computer. For the console also `podman`, `git`, `curl`
   and `unzip`. For the tests also `uv`, for the model's tools also LLVM's library.
2. The image with the compilers, once:

       podman build -t ps5-homebrew:clang-18 -f Containerfile .

3. The [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), the same one that we used:

       bash scripts/get_sdk.sh "$HOME/ps5-payload-sdk"
       export PS5_SDK="$HOME/ps5-payload-sdk"

   It is release v0.50 with `crt1.o`, the start of each program, built from commit dfcd88c. Release v0.50 alone does not know firmware 14.40:
   that came into the SDK on 23 December 2026. A later release may have it; we have not tried one.

4. The first program:

       bash apps/controller-lab/build.sh       # writes build/controller-lab.elf

| Variable | Without it | What it is |
|---|---|---|
| `PS5_SDK` | `$PS5_PAYLOAD_SDK`, then `/opt/ps5-payload-sdk` | the SDK |
| `PS5_IMAGE` | `ps5-homebrew:clang-18` | the podman image |
| `MODELS` | `build/models` | the folder with `hearing.bin` and the language model's files |

Builds have no network and send nothing. Each build script answers `--help`.
`scripts/check_elf.py` runs at the end of each: it fails if code and data share a 16 KB page, or if the program names a
controller or sound call that is not in `apps/dualsense/pad.h`, or any Bluetooth, Mbus or HID call.

## On the console

A game made from the starter is one folder: copy `build/NAME` to `/data/homebrew/NAME`, and that is all. The older programs here have fixed places.
**Make the folders first**: a program that cannot write its log runs without one and does not complain.
Copy two or three files ("Copy a game, and read its log" below has the commands):

| File here | Place on the console |
|---|---|
| `build/controller-lab.elf` | `/data/beaklab/controller-lab.elf` |
| `apps/controller-lab/homebrew.js` | `/data/homebrew/ControllerLab/homebrew.js` |
| `hearing.bin` (guides/microphone.md), only for the words | `/data/beak/hearing.bin` |

Open Homebrew Launcher and choose Controller Lab. An icon is a square PNG at `sce_sys/icon0.png` beside `homebrew.js`.
The program writes `/data/beak/lab.txt`: read it first when something does not work.

## Copy a game, and read its log

Two small servers from the makers of the SDK do this. Start them on the console the way you start other ELF programs:
[ftpsrv](https://github.com/ps5-payload-dev/ftpsrv/releases) (files, port 2121) and [klogsrv](https://github.com/ps5-payload-dev/klogsrv/releases) (the console's own log, port 3232).
`CONSOLE` is the console's address in your home network. **Leave the game on the console before you copy a new one over it.**

    CONSOLE=192.168.x.x
    # the whole folder build/my-game to /data/homebrew/my-game; makes the folders too
    cd build && find my-game -type f -exec curl -sS --ftp-create-dirs -T '{}' "ftp://$CONSOLE:2121/data/homebrew/{}" ';' ; cd ..
    # the game's log, and the console's (Ctrl-C ends it)
    curl -sS "ftp://$CONSOLE:2121/data/homebrew/my-game/log.txt"
    nc "$CONSOLE" 3232

FileZilla does the same with a window: the address, port 2121, no name and no password.

- No message from `curl` means that it was copied. "Connection refused": ftpsrv does not run, start it again after each restart of the console.
- websrv, which comes with Homebrew Launcher, also shows files in a browser: `http://CONSOLE:8080/fs/data/homebrew/my-game/log.txt`.
- Anyone in your network can use these servers while they run, and can change every file. Never open their ports to the internet.
- Tried 28 December 2026: the two `curl` commands against another FTP server on a computer, not yet against ftpsrv on a console.

## No gcc, and no right to install it

Two small files named `gcc` and `g++`, in a folder that comes first in `PATH`, do the same through `uv` (tried 27 December 2026):

    #!/bin/sh
    exec uvx --from ziglang==0.17.1 python -m ziglang cc "$@"         # in g++: c++ in place of cc

## Tests on your computer

    uv run --no-project --with pytest --with numpy pytest -q tests

They run the real programs against stand-ins for the console's calls. A stand-in repeats what we believe about the console,
so a pass proves the program's logic and not the console. Tests without their model files or tools are skipped and say why.
