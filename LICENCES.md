# Licences

**Our own code is under the GNU General Public License, version 3 or, at your option, any later version.** The text is in [LICENSE](LICENSE).
You may use, change and pass it on; who passes on a changed version or a built program offers its source under the same terms.

Why this one: every program here has the SDK's start code (GPL 3 or later) linked in, and our packets for the graphics chip follow
PS5_Vulkan (GPL 3 or later).

## Not in this repository, needed to build or run

| Part | Licence | What it asks of us |
|---|---|---|
| [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) | GPL 3 or later; files in `include/freebsd` BSD | its start code is in every ELF: who gives away an ELF offers the source too, under the GPL |
| libc++ headers in the SDK | Apache 2.0 with the LLVM exception | nothing for programs built with it |
| clang and lld 18, LLVM's library | Apache 2.0 with the LLVM exception | nothing: tools only |
| [websrv, Homebrew Launcher](https://github.com/ps5-payload-dev/websrv) | GPL 3 or later | nothing: it only starts our programs |
| whisper-tiny weights, [openai/whisper-tiny](https://huggingface.co/openai/whisper-tiny) | the model card says Apache 2.0, OpenAI's [code](https://github.com/openai/whisper) is MIT | who gives away `hearing.bin` keeps the licence text and says that the file was changed |
| whisper-small weights, from [Systran/faster-whisper-small](https://huggingface.co/Systran/faster-whisper-small), converted from openai/whisper-small | the model card says MIT | the same, for `small.bin` |
| [Ternary Bonsai 2 9B](https://huggingface.co/prism-ml/Ternary-Bonsai-2-9B-gguf) weights, by PrismML, from Qwen3.5-9B | Apache 2.0, with a `NOTICE.txt` | who gives away the `.beak` files keeps `LICENSE` and `NOTICE.txt` and says that they were changed |
| numpy (BSD 3), tokenizers (Apache 2.0), pytest (MIT) | as named | nothing: fetched by `uv`, not included |

## In our sources, from the work of others

We wrote these sources. By their own notes, these places rest on what others published:

| Where | From | Licence there | What we took |
|---|---|---|---|
| `apps/gpu-memory/gpu.h`, `apps/light/chip.c`, `model/ps5lab.py` | [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) | GPL 3 or later | the words of the packets that it recorded on a PS5, and how the library is called. **This is why our code is under the GPL** |
| `apps/island-ps5/video.h`, `tv_place` in `apps/light/kernel.h` | [SDL for the PS5](https://github.com/ps5-payload-dev/SDL) | zlib | the calls, their numbers and the order of the pixels; the code is ours. Zlib asks that a changed copy does not pass for the original |
| `apps/dualsense/pad.h` | [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) `pad.h` (GPL 3); Valve's `isteamdualsense.h`; Linux `hid-playstation.c` (GPL 2); SDL (zlib) | as named | names and places of fields, trigger modes, the size of the touchpad |
| the same, and `apps/voice/ears.h` | [ProsperoLight](https://github.com/BlackBearRevived/ProsperoLight), [XPSemu](https://github.com/ZiZc3/XPSemu), [PS5_RetroArch](https://github.com/mihawk-99/PS5_RetroArch), [ps5upload](https://github.com/phantomptr/ps5upload) | GPL 3 | numbers of sound ports and arguments of calls |
| `apps/voice/whisper.cpp` | OpenAI's description and weights of Whisper | MIT | the shape of the model; the code is ours |
| `model/bonsai_decode.c`, `model/bonsai_gguf.py` | PrismML's fork of [llama.cpp](https://github.com/ggml-org/llama.cpp) | MIT | the format of the ternary blocks |
| `model/gfx10_port.py`, `model/gfx10_check.py` | LLVM's `GCNHazardRecognizer` | Apache 2.0 with the LLVM exception | the rules for waits, in our words |
| `model/beaklab.py`, `model/ps5lab.py` | AMD's public register documents; Mesa's `sid.h` (MIT); compared with OpenGNM and shadPS4 | as named | numbers of registers and bits |

We regard calls, numbers and layouts as facts about the console. Whether that is right is a legal question that this file does not
answer. No line by line comparison with those projects was made.

The talk screens of Island use the font Spectral, copyright 2017 The Spectral Project Authors, under the SIL Open Font License 1.1:
`apps/light/words_font.h` is made from it by `words_font.py`, and `apps/light/OFL.txt` is its licence, which must stay beside it.

`apps/files` uses the fonts Red Hat Display and Red Hat Text, copyright 2021 Red Hat, Inc., with Reserved Font Name Red Hat, under the same licence:
`letters.h` and `assets/letters.png` there are made from them by `scripts/letters.py`, and `apps/files/OFL.txt` must stay beside them.

The game's pictures, other letters, sound and story are our own: the asset files are `apps/island/icon0.png` and `apps/starter/assets`, also ours.

"PlayStation", "PS5" and "DualSense" are trademarks of Sony Interactive Entertainment. This project has no link to Sony.
