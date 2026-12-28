# The microphone and speech to text

`apps/voice`: hold a button, speak into the controller, get the words. It runs on the processor, needs no network, and never
writes or sends the sound. The model is OpenAI's whisper-tiny, or whisper-small; the program around it is our own C++17.
Example: `apps/controller-lab`; in a game: `apps/island-ps5/game_ears.h`.

## Make hearing.bin (43.6 MB)

Get [openai/whisper-tiny](https://huggingface.co/openai/whisper-tiny) from Hugging Face: `model.safetensors`, `config.json`, `vocab.json`,
`generation_config.json` and `preprocessor_config.json`. Then:

    uv run --no-project --with numpy python apps/voice/whisper_file.py --model FOLDER       # writes build/models/hearing.bin

Copy it to `/data/beak/hearing.bin` on the console.

**Fewer words wrong: small.bin (268 MB).** Get `model.bin` of [Systran/faster-whisper-small](https://huggingface.co/Systran/faster-whisper-small)
too, and add `--small` with its folder: the tool then writes `build/models/small.bin`. Island takes `/data/beak/small.bin` first when it is there;
in your program, give its path to `open`.

| Model | Words wrong, clean | Words wrong, noisy room | Time on the console |
|---|---|---|---|
| `hearing.bin` (tiny) | 7.0 % | 46.7 % | 0.12 s, 4 threads |
| `small.bin` | 4.6 % | 19.1 % | 0.56 s, 5 threads |

The words were counted in 45 synthesised sentences, not in people's speech.

## The smallest use

```cpp
#include "../voice/ears.h"
static Ears ears;                                       // static: its thread uses it
ears.open("/data/beak/hearing.bin", calls, say);        // calls: PadSystem of pad.h, loaded

// each frame
std::string words;
ears.near(true);                                        // opens the microphone; false closes it
ears.hold(button_is_down);
switch (ears.heard(words)) {
case Ears::WORDS:   use(words); break;
case Ears::SLIP:    break;                              // under 0.3 s: a slip of the finger
case Ears::SILENCE: tell("the microphone gave nothing"); break;     // ears.silent() has the system's reason
case Ears::UNSURE:  tell("say that again"); break;
case Ears::NOT_YET: break;
}

ears.close();                                           // before the program ends
```

Compile `whisper.cpp` with `-O3 -mavx2 -mfma` (see `apps/controller-lab/build.sh`). For a recording instead of the microphone use
`Whisper::open` and `Whisper::hear` in `whisper.h`; `hear_wav.cpp` does it for WAV files on your computer.
Change `EARS_NAMES` in `ears.h` to the names of your game: the model then hears them as names. A name that still comes out as another word
("Sten", said with an accent, became "Steen" and "Sting") goes into `names.h`: only spellings you have seen, or you break ordinary words.

## What we measured on the console

One console, firmware 14.40, 26 December 2026.

- **Use the general port.** `sceAudioInOpen(user, 1, 0, 256, 16000, 0)` gave the voice. The voice chat port (type 0) opened too, but its
  silent state stayed 2 ("something else goes first") and every sample was zero. `ears.h` tries 1, then 0, then 5.
- `dlopen("libSceAudioIn.sprx")` works in the app slot.
- With `hearing.bin` the words came about 0.32 s after the button was let go, for a short sentence.
- With `small.bin`, real speech in the game: 3.0 s of it took 565 ms, and 4.3 s took 570 ms.

## What we measured on a laptop, with hearing.bin

- About 41 MB for the model and up to 45 MB to work in.
- 24 of 24 recordings of noise were refused, and 11 of 12 synthesised sentences taken, with `speech` at least 0.6 and `sure` at least 0.35.
- It reads 8 s at least, where the model learned with 30: much quicker, and nearly the same text on our recordings.
- "Ida" can be heard as "I'd". Danish is poor.

## Traps

1. **A port that opens is not a port that hears.** Look at the samples and at `sceAudioInGetSilentState`: 1 no device, 2 something else goes
   first, 4 muted.
2. **The read can hang when the controller goes away.** Keep it on its own thread, and do not wait for that thread without a limit.
3. **People press too late and let go too early.** `ears.h` keeps a quarter of a second from before the button, and 8 pieces of 16 ms after it.
   So it listens all the time that `near(true)` holds: call `near(false)` when no talk goes on. Older sound is thrown away.
4. **The game's own sound gets into the microphone.** Island turns its music down to 30 % while you speak (`sound.h`, `WHILE_YOU_SPEAK`).
5. **The model writes words for noise.** Ask `understood()` before you use them.
