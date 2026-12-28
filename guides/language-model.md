# A language model on the console

`apps/mind`: a program asks, text comes back while the game goes on drawing. The model is Ternary Bonsai 2 9B; it runs on the graphics chip.
Your computer prepares the files once and is not needed after that. Example: `apps/mind/main.cpp`, two questions; in a game:
`apps/island-ps5/mind_voice.h`.

## Make the model's files

Needs about 10 GB of disk, `gcc`, `podman` with the image of guides/set-up.md, and LLVM's shared library.
Get `Ternary-Bonsai-2-9B-PQ2_0-MTP-Q8_0.gguf` (2,675,410,720 bytes) from
[prism-ml/Ternary-Bonsai-2-9B-gguf](https://huggingface.co/prism-ml/Ternary-Bonsai-2-9B-gguf) into `build/models`, then:

    RUN="uv run --no-project --with numpy --with tokenizers<1 python"       # bash; in zsh write the words out
    $RUN model/bonsai_convert.py convert build/models/Ternary-Bonsai-2-9B-PQ2_0-MTP-Q8_0.gguf
    $RUN model/bonsai_bundle.py
    $RUN model/bonsai_keep.py
    $RUN model/bonsai_prompt.py
    $RUN model/bonsai_vocab.py

| File, to `/data/beak` on the console | Size | What it is |
|---|---|---|
| `...Q8_0.beak`, `...Q8_0.mtp.beak` | 2,054 MB, 108 MB | the weights, in the order the chip reads them; the second guesses a token ahead |
| `mind.bundle` | 15.4 MB | shaders and command lists, ready to send |
| `mind.keep` | 1.3 KB | lets it keep the start of a character's text |
| `mind.wide` | 0.4 MB | reads up to 16 tokens at once; 82 MB more memory |
| `mind.vocab` | 5.6 MB | the words |

`mind.keep` and `mind.wide` belong to one bundle: make them again after it. With another bundle they are ignored without a message.

## The smallest use

```cpp
#include "machine_ps5.h"
#include "mind_model.h"

machine_end_on_signals(9);                               // first
size_t need[2];
Machine machine;
if (!engine::Engine::needs("/data/beak", need)) use_the_stand_in();      // mind_stand_in.h: no chip, no files
machine_open(&machine, need[CACHED], need[GPU], 120, app_slot);          // ends the program if there is no memory
mind::Model m(machine);
m.open("/data/beak");                                    // returns at once; go on drawing

// each frame
char text[256];
mind::News news = m.poll(text, sizeof text);             // new text, whole letters; news.finished once an answer

// when somebody speaks and news.status is mind::READY
mind::Turn turns[] = {{mind::SYSTEM, "You are Runa, a sailor. Answer in one sentence."}, {mind::USER, "Hello!"}};
m.ask(turns, 2, 60);                                     // the whole talk so far, and the most tokens
```

Call all of it from one thread. `machine_open` also sets an alarm that ends the program after the seconds given: call `alarm(0)` once it works.

- One answer at a time. All characters share the model.
- Text and answer together: at most 2,048 tokens. `ask` returns false if it is longer: leave old turns out.
- The same question gives the same answer. Put something new in the text (time of day, mood) to get another.
- **Reading is the wait, so read ahead.** `prepare` reads the turns that are sure before the player speaks. A first SYSTEM turn is kept in
  memory, so the next talk with the same character starts quickly.
- When the picture is drawn by the chip too, call `chip_share(&machine)`: the model's lists then go out in slices of 128 jobs.

## What we measured

One console, firmware 14.40, 26 December 2026, inside Island at 1920 x 1080 and 60 pictures a second unless said.

| What | Number |
|---|---|
| Writing | 180 to 194 tokens a second |
| Reading, without `mind.wide` | about 330 tokens a second |
| Reading, with `mind.wide` (a program that only reads) | 627 to 636 tokens a second |
| First hello, 1,065 tokens to read | 2.42 s |
| Hello to a character that is kept | 0.75 s |
| Next question in the same talk | 0.10 s |
| Memory of the chip: nobody kept, 1, 3, 7 characters | 2,409, 2,643, 2,848, 3,257 MB |
| The same with `mind.wide`, 7 characters | 3,338 MB |
| Longest slice of 128 jobs | 2.13 ms |

## How it works

1. `model/bonsai_engine.py` writes the step lists of the model. The shaders are assembly for an older chip (gfx704); `gfx10_port.py` translates
   them to gfx1013, and `gfx10_check.py` proves instruction by instruction that the translation asks for the same.
2. `model/bonsai_bundle.py` runs that against a recorder. It records twice, for two pairs of memory addresses, to find the place of
   each of the 27,750 addresses in the lists.
3. `apps/mind/engine.h` puts in the real addresses, sends a list, waits, and reads the new tokens. `tokens.h` is the tokenizer.
   `mind_model.h` adds the thread and the conversation.

## Traps

1. Read guides/chip.md, traps 1 to 5. The first one halved our speed.
2. **Always have an answer without the model.** It may be missing, slow, hot or out of memory. Island then says its written line.
3. **What a player types must not act as a mark of the conversation.** `tokens.h` reads `<|im_end|>` in a turn as plain letters.
4. **A character invents facts about people it was not told about.** Ours knew nothing of a neighbour until you had met them, and made things up.
   Give every character the list of who lives there, what they do and where (`knows()` in `apps/island/game.h`). In a comparison on a computer,
   "What does Sten do all day?" went from 0 right answers of 4 to 4 of 4.
5. **Small models repeat themselves.** `mind_voice.h` has our rules against it.
