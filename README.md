# PS5 homebrew kit

Building blocks for PS5 homebrew in C and C++: DualSense haptics and triggers, microphone input with speech to text, 1080p video output,
GPU compute, a ray marching renderer, and a 9B language model that runs locally on the console.

![Island: a lighthouse at dusk, rendered on the PS5's GPU](docs/pictures/title.jpg)

*Island, a 3D game rendered in GPU compute kernels. Its characters are driven by the language model on the console.*

## Requirements

- A PS5 that runs homebrew ELF programs, with Homebrew Launcher
- Linux with `podman` and `python3`
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)

Tested on one console with firmware 14.40. Other firmware is untested.

## Quick start

Run the starter game on a computer, no console needed:

    python3 scripts/try_laptop.py

Build it for the console:

    podman build -t ps5-homebrew:clang-18 -f Containerfile .
    bash scripts/get_sdk.sh "$HOME/ps5-payload-sdk"        # SDK with firmware 14.40 support, which release v0.50 lacks
    export PS5_SDK="$HOME/ps5-payload-sdk"
    bash apps/starter/build.sh                             # output: build/starter

[guides/set-up.md](guides/set-up.md) covers installing it on the console. To write a game, copy `apps/starter` and follow
[guides/your-game.md](guides/your-game.md).

## Components

| Guide | Code | Contents |
|---|---|---|
| [Your own game](guides/your-game.md) | `apps/starter`, `scripts/try_laptop.py` | game template: picture, controller, sound, PNG and WAV assets |
| [A tool with text and menus](apps/files/README.md) | `apps/files`, `scripts/letters.py` | file browser, text rendering at 1080p from any font |
| [Set up, build, start](guides/set-up.md) | `scripts/kit.sh`, `Containerfile` | toolchain, SDK, first program on the console |
| [Start and leave](guides/start-and-leave.md) | `apps/island-ps5/leave.h` | launcher entry, logging, clean exit |
| [Controller](guides/controller.md) | `apps/dualsense` | haptics, adaptive triggers, light bar, touchpad |
| [Microphone](guides/microphone.md) | `apps/voice` | speech to text from the controller's microphone |
| [Picture on the TV](guides/tv-picture.md) | `apps/island-ps5/video.h` | 1920 x 1080 output drawn by the CPU |
| [GPU compute](guides/chip.md) | `apps/light/chip.h`, `apps/gpu-memory` | compute kernels on the GPU |
| [3D renderer](guides/renderer.md) | `apps/light` | ray marching in compute kernels, 60 fps |
| [Language model](guides/language-model.md) | `apps/mind`, `model` | 9B model, about 180 tokens/s while rendering |
| [Island](guides/island.md) | `apps/island`, `apps/island-ps5` | 3D game that uses all of the parts |

`apps/gpu-memory` is the memory and command layer under everything that uses the GPU. `model` contains the tools that convert the
language model, `scripts` the shared build tools, and `tests` the tests that run without a console.

![Dialogue with a character in Island](docs/pictures/talk.jpg)

## Example programs

| Program | Description |
|---|---|
| `apps/starter` | minimal game, meant to be copied |
| `apps/spark-tug` | small game with a title screen, adaptive triggers and light bar |
| `apps/controller-lab` | plays each DualSense effect; speech to text with a [separately downloaded model](guides/microphone.md) |
| `apps/files` | file browser with log viewer and disk usage map, 1920 x 1080. Tested on a computer only |
| `apps/island`, `apps/island-ps5` | 3D game with characters that talk |

![Starter game](docs/pictures/starter.png)

![Disk usage map in the file browser](docs/pictures/files-map.png)

## Documentation

The guides state what was measured on the console, what was only tested on a computer, and known problems. [AGENTS.md](AGENTS.md) has the API
overview and safety rules for coding agents; [llms.txt](llms.txt) is an index of the documentation.

## Tests

    uv run --no-project --with pytest --with numpy pytest -q tests
    python3 scripts/scrub_check.py             # checks for private data, keys, weights and binaries before publishing

## Licence

GPL 3 or later, see [LICENSE](LICENSE). Third-party components and downloads are listed in [LICENCES.md](LICENCES.md).
The repository contains no Sony code, keys or model weights. System libraries are resolved at run time.
