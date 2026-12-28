"""The Controller Lab (apps/controller-lab) on the laptop: its main.cpp with stand-ins for the PS5's calls, the real speech model, and a
recording as microphone. It shows that the program works, not that the PS5's microphone does. Pictures: LAB_PICTURES=folder.

Usage: uv run --no-project --with pytest pytest tests/test_controller_lab.py
Needs g++, flite, ffmpeg and hearing.bin in MODELS (guides/microphone.md)."""
import os
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]
MODEL = Path(os.environ.get("MODELS", ROOT / "build/models")) / "hearing.bin"
pytestmark = pytest.mark.skipif(not (MODEL.is_file() and shutil.which("flite") and shutil.which("ffmpeg")), reason="needs hearing.bin, flite and ffmpeg")


def run(*command, **more):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=300, **more)
    assert done.returncode == 0, done.stdout + done.stderr
    return done.stdout + done.stderr


@pytest.fixture(scope="module")
def lab(tmp_path_factory):
    out = tmp_path_factory.mktemp("lab")
    (out / "hearing.bin").symlink_to(MODEL)
    run("flite", "-voice", "slt", "-t", "Good morning Mira. Have you seen the lens?", "-o", out / "loud.wav")
    run("ffmpeg", "-v", "error", "-i", out / "loud.wav", "-ar", 16000, "-ac", 1, "-c:a", "pcm_s16le", "-bitexact", out / "words.wav")
    (out / "shaders.h").write_text("".join(f"static const unsigned char {n}_code[4] = {{0}};\n" for n in ("fill", "read", "touch", "clock")))
    flags = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O2"]
    run("g++", "-std=gnu++17", *flags, "-Wno-maybe-uninitialized", "-O3", "-mavx2", "-mfma", "-c", ROOT / "apps/voice/whisper.cpp", "-o", out / "whisper.o")
    run("gcc", *flags, "-DBEAKLAB_APP_END", "-c", ROOT / "apps/dualsense/check.c", "-o", out / "check.o")
    run("gcc", *flags, "-DBEAKLAB_APP_END", f"-I{out}", f"-I{ROOT}/apps/gpu-memory/laptop", "-c", ROOT / "apps/island-ps5/leave.c", "-o", out / "leave.o")
    run("g++", "-std=gnu++17", *flags, "-mssse3", "-DCHECK", "-Ddlopen=fake_dlopen", "-Ddlsym=fake_dlsym", f'-DFOLDER="{out}"', "-isystem", ROOT / "apps/island",
        ROOT / "apps/controller-lab/main.cpp", out / "whisper.o", out / "check.o", out / "leave.o", "-pthread", "-o", out / "lab")
    return out


def test_words_effects_marks_and_a_clean_end(lab):
    said = run(lab / "lab", env={**os.environ, "MICROPHONE": str(lab / "words.wav")})
    assert "CHECK FAILED" not in said and "fake: all put back" in said
    assert "voice coils: yes" in said and ": words" in said
    log = (lab / "lab.txt").read_text()
    assert log.count(": FELT") == 10 and log.count(": NOTHING") == 4
    assert "touchpad: 2 fingers at once, 1 clicks" in log
    assert "Mira" not in log                     # the words stay on the TV
    if os.environ.get("LAB_PICTURES"):
        for picture in lab.glob("lab-*.ppm"):
            shutil.copy(picture, os.environ["LAB_PICTURES"])


@pytest.mark.parametrize("fault, says", [("nomic", "the microphone was refused"), ("nosound", "simple rumble"), ("nolibrary", "no talking")])
def test_it_goes_on_when_a_part_is_refused(lab, fault, says):
    said = run(lab / "lab", env={**os.environ, "FAULT": fault})
    assert "CHECK FAILED" not in said and says in said and "fake: all put back" in said
