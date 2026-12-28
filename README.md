# PS5 homebrew kit

Small, separate parts for your own PS5 homebrew: controller effects, the microphone with speech to text, a picture on the TV,
compute on the graphics chip, a 3D renderer, and a 9B language model that runs on the console. Two finished programs show them at
work: Controller Lab (small) and Island (a talking 3D game).

![Island: a lighthouse at dusk, drawn by the PS5's graphics chip](docs/pictures/title.jpg)

**You need**: a console that already runs homebrew ELF programs, with Homebrew Launcher; Linux with `podman` and `python3`; the
[ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk).

**Before you start a program on a console**: this is unofficial. It may break Sony's terms and cost you the account or the console's access to
PSN, a fault can need a walk to the power button, and nobody but us has tried these programs. On 27 December 2026 our console went off the
network after a program had ended cleanly; we do not know why yet. There is no warranty.

**Make your own game**: copy `apps/starter`, a whole small game, and play it on your computer without a console:
`python3 scripts/try_laptop.py`. [guides/your-game.md](guides/your-game.md) goes on from there. **Working with an AI?** Let it read
[AGENTS.md](AGENTS.md) first; [llms.txt](llms.txt) is the list of pages.

![The starter: a boat catches falling lights](docs/pictures/starter.png)

`apps/spark-tug` is a second one, with a title screen, triggers and light. An AI wrote it from the guides here.

**Not a game?** `apps/files` is a file browser with a menu, a reader for logs and a map of what takes the space, in sharp letters at 1920 x 1080.
Copy it for a tool of your own. It has run on a laptop only, not on a console yet.

![Files: the map of a folder, larger blocks take more space](docs/pictures/files-map.png)

**For the console**, build the starter first:

    podman build -t ps5-homebrew:clang-18 -f Containerfile .
    bash scripts/get_sdk.sh "$HOME/ps5-payload-sdk"        # the SDK with firmware 14.40; release v0.50 alone does not know it
    export PS5_SDK="$HOME/ps5-payload-sdk"
    bash apps/starter/build.sh                             # build/starter, the folder for the console

Then Controller Lab (`apps/controller-lab`): press Cross to feel each effect. With a speech model that you fetch
([guides/microphone.md](guides/microphone.md)), hold L2, speak, and read your words on the TV.

[guides/set-up.md](guides/set-up.md) takes you from there to the console.

## The parts

| Guide | Code | What you get |
|---|---|---|
| [Your own game](guides/your-game.md) | `apps/starter`, `scripts/try_laptop.py` | a game to copy, with picture, controller, sound, and room for your own PNG and WAV files |
| [A tool with text and menus](apps/files/README.md) | `apps/files`, `scripts/letters.py` | a file browser to copy, and sharp letters from any font |
| [Set up, build, start](guides/set-up.md) | `scripts/kit.sh`, `Containerfile` | the first program on the console |
| [Start and leave](guides/start-and-leave.md) | `apps/island-ps5/leave.h` | a launcher entry, a log, a clean end |
| [Controller](guides/controller.md) | `apps/dualsense` | vibration by voice coils, triggers, light bar, touchpad |
| [Microphone](guides/microphone.md) | `apps/voice` | words from the controller's microphone |
| [Picture on the TV](guides/tv-picture.md) | `apps/island-ps5/video.h` | 1920 x 1080 from the processor |
| [Graphics chip](guides/chip.md) | `apps/light/chip.h`, `apps/gpu-memory` | your own compute kernels |
| [3D renderer](guides/renderer.md) | `apps/light` | ray marching at 60 pictures a second |
| [Language model](guides/language-model.md) | `apps/mind`, `model` | about 180 tokens a second beside the picture |
| [Island](guides/island.md) | `apps/island`, `apps/island-ps5` | all of it in one game |

`model` holds the tools that prepare the language model on your computer, `tests` what runs without a console, and `scripts` what the
builds share. `apps/gpu-memory` is the code below everything that uses the graphics chip.

![A talk with the parrot in the rain](docs/pictures/talk.jpg)

## What to know before you rely on it

- **Everything was measured on one console, firmware 14.40, in December 2026.** Other firmware is not tested. Each guide says what was
  measured, what is only from a laptop, and which traps we hit.
- Sony's calls are looked up at run time. No Sony code, no keys and no model weights are in here.
- Weights: you get them from their makers, and the tools here turn them into the console's files. [LICENCES.md](LICENCES.md) lists every part.
- Not included: the emulator that checks the model's shaders on a laptop, a test of the chip's hardware ray tracing, and a spoken voice for the
  characters. They are not finished enough to teach from.

## Licence

GPL 3 or later: [LICENSE](LICENSE). What rests on the work of others, and what you fetch yourself: [LICENCES.md](LICENCES.md).

## Tests and the check before publishing

    uv run --no-project --with pytest --with numpy pytest -q tests
    python3 scripts/scrub_check.py             # private addresses, names, keys, weights, programs: exit code 1
