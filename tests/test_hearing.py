"""Hearing: the speech model (apps/voice/whisper.cpp), and talking to a villager through the real
loop of the game, all on the laptop. The microphone is a WAV (apps/dualsense/check.c). Nothing here shows that the PS5's microphone works.

Usage: uv run --no-project --with pytest --with numpy pytest tests/test_hearing.py     (about 2 minutes)
Needs g++, flite, ffmpeg, and hearing.bin in MODELS (guides/microphone.md).
"""
import os
import re
import shutil
import subprocess
import wave
from pathlib import Path

import numpy as np
import pytest

ROOT = Path(__file__).resolve().parent.parent
VOICE = ROOT / "apps/voice"
MODEL = Path(os.environ.get("MODELS", ROOT / "build/models")) / "hearing.bin"
NAMES = "Mira, Otto, Bea, Sten, Pip, Kiko, Ida, the lighthouse, the lens."
SAID = {"lens": "Good morning Mira. Have you seen the lens?", "gear": "Otto, can I have the gear please?", "thief": "I think Sten is a thief.",
        "ida": "What happened to Ida at the lighthouse?", "yes": "Yes."}
WISHES = {"follow": "Follow me, please.", "tower": "Kiko, where is the lighthouse?"}

pytestmark = pytest.mark.skipif(not (MODEL.is_file() and shutil.which("flite")), reason="needs hearing.bin and flite")


def run(*command, ok=0, **more):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=300, **more)
    assert done.returncode == ok, (done.returncode, done.stdout + done.stderr)
    return done.stdout + done.stderr


def record(path, sound):
    with wave.open(str(path), "wb") as w:
        w.setparams((1, 2, 16000, 0, "NONE", ""))
        w.writeframes((sound * 32767).astype("<i2").tobytes())


@pytest.fixture(scope="session")
def built(tmp_path_factory):
    out = tmp_path_factory.mktemp("hearing")
    for name, words in {**SAID, **WISHES}.items():
        run("flite", "-voice", "slt", "-t", words, "-o", out / "loud.wav")
        run("ffmpeg", "-v", "error", "-i", out / "loud.wav", "-ar", 16000, "-ac", 1, "-c:a", "pcm_s16le", "-bitexact", out / f"{name}.wav")
    flags = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O2"]
    fakes = ["-Ddlopen=fake_dlopen", "-Ddlsym=fake_dlsym"]
    run("g++", "-std=gnu++17", *flags, "-Wno-maybe-uninitialized", "-O3", "-mavx2", "-mfma", "-c", VOICE / "whisper.cpp", "-o", out / "whisper.o")
    run("gcc", *flags, "-DBEAKLAB_APP_END", "-c", ROOT / "apps/dualsense/check.c", "-o", out / "check.o")
    run("g++", "-std=gnu++17", *flags, VOICE / "hear_wav.cpp", out / "whisper.o", "-pthread", "-o", out / "hear_wav")
    run("g++", "-std=gnu++17", *flags, "-mssse3", *fakes, f"-I{ROOT}/apps/island-ps5", "-isystem", ROOT / "apps/island", ROOT / "tests/test_hearing_game.cpp",
        out / "whisper.o", out / "check.o", "-pthread", "-o", out / "game")
    return out


def test_sten_said_by_a_dane(tmp_path):
    """Sten, said with an accent, came out as Steen and Sting; words that only look alike stay."""
    lines = {"What does Sting do all day?": "What does Sten do all day?", "Is that Steen's bench, Stein?": "Is that Sten's bench, Sten?",
             "Do bees sting? Stinging, Stand, Einstein.": "Do bees sting? Stinging, Stand, Einstein.", "Sten": "Sten", "": ""}
    (tmp_path / "t.cpp").write_text('#include "names.h"\n#include <stdio.h>\nint main(int n, char **v) { for (int i = 1; i < n; i++) puts(rightNames(v[i]).c_str()); }')
    run("g++", "-std=gnu++17", "-Wall", "-Wextra", "-Werror", f"-I{VOICE}", tmp_path / "t.cpp", "-o", tmp_path / "t")
    assert run(tmp_path / "t", *lines).split("\n")[:-1] == list(lines.values())


def hear(built, *files):
    return run(built / "hear_wav", "-t", 4, "-s", 8, "-c", NAMES, MODEL, *files).splitlines()


def test_words_and_names(built):
    lines = hear(built, *(built / f"{n}.wav" for n in SAID))
    for line, words in zip(lines, SAID.values(), strict=True):
        assert " understood: " in line, line
        assert re.sub(r"[^a-z ]", "", line.split(": ", 1)[1].lower()) == re.sub(r"[^a-z ]", "", words.lower())


def test_noise_is_not_words(built):
    rng = np.random.default_rng(1)
    files = []
    for i in range(16):
        n = 16000 * (2 + i % 3)
        x = rng.normal(size=n)
        if i % 4 == 1:
            x = np.cumsum(x) - np.linspace(0, x.sum(), n)
        if i % 4 == 2:
            x *= np.sin(np.arange(n) / 16000 * 2 * np.pi * 3) > 0
        if i % 4 == 3:
            x = np.sin(np.arange(n) * 2 * np.pi * (100 + 20 * i) / 16000) + 0.3 * x
        files.append(built / f"noise{i}.wav")
        record(files[-1], x / np.abs(x).max() * (0.02, 0.1, 0.5)[i % 3])
    taken = [line for line in hear(built, *files) if " not sure: " not in line]
    assert not taken


def talk(built, what, name="lens", **environment):
    file = built / f"{name}.wav"
    out = run(built / "game", MODEL, 0.1 if what == "slip" else file.stat().st_size / 32000, what, env={**os.environ, "MICROPHONE": str(file), **environment})
    assert "CHECK FAILED" not in out
    end = re.search(r"END screen (\d+), typed: (.*), heard: (.*), read ahead (\d+), loudest while listening (\d+), light (\d+) frames", out)
    assert int(end[5]) < 6000, "the music is soft while it listens"
    return out, end


LENS = "Good morning, Mira, have you seen the lens?"


@pytest.mark.parametrize("what", ["send", "now"])
def test_the_villager_gets_the_words(built, what):
    out, end = talk(built, what)
    assert re.search(r"SAID TO mira: Good morning,? Mira[.,] have you seen the lens\?", out, re.I) and int(end[4]) == 1 and int(end[6]) > 100
    assert out.index("SHOWN") < out.index("SAID TO")


def test_words_spoken_while_the_villager_thinks_wait_for_the_answer(built):
    out, _ = talk(built, "wait")
    assert re.search(r"WAITS: Good morning,? Mira.*\nSAID TO mira: Good morning,? Mira", out, re.I | re.S), out


def test_who_is_ahead_hears_you_while_you_walk(built):
    out, end = talk(built, "walk")
    assert re.search(r"SAID TO mira: Good morning,? Mira", out, re.I) and int(end[4]) == 1, out


@pytest.mark.parametrize("what, name, does", [("walk", "follow", "follower 0, guide -1"), ("alone", "tower", "follower -1, guide 6")])
def test_a_spoken_wish_is_done(built, what, name, does):
    out, _ = talk(built, what, name)
    assert does in out and f"SAID TO {'mira' if what == 'walk' else 'parrot'}: " in out, out


def test_nobody_near_is_no_error(built):
    out, _ = talk(built, "alone")
    assert "NOTICE: Nobody is close enough to hear you." in out and "SAID TO" not in out and "SORRY" not in out, out


@pytest.mark.parametrize("what", ["cancel", "stop"])
def test_circle_takes_the_words_back(built, what):
    out, end = talk(built, what)
    assert "SAID TO" not in out and end[3] == "" and ("SHOWN" in out) == (what == "cancel")


@pytest.mark.parametrize("what", ["change", "keys"])
def test_the_words_go_to_the_line_you_type(built, what):
    out, end = talk(built, what)
    assert end[1] == "3" and "have you seen the lens" in end[2].lower() and "SAID TO" not in out


@pytest.mark.parametrize("what, name, sorry", [("noise", "noise", "not sure what you said"), ("silence", "silence", "Is the microphone muted"), ("slip", "yes", "as long as you talk")])
def test_it_says_so_when_it_did_not_understand(built, what, name, sorry):
    record(built / "noise.wav", np.random.default_rng(3).normal(size=32000) * 0.03)
    record(built / "silence.wav", np.zeros(32000))
    out, _ = talk(built, what, name)
    assert sorry in out and "SAID TO" not in out


def test_without_a_microphone_the_game_says_so(built):
    out, _ = talk(built, "send", FAULT="nomic", WAIT="0")
    assert "microphone was refused: 0x809b0081" in out and "The microphone is off" in out and "SAID TO" not in out
