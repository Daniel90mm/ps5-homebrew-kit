"""Fuzz the game's talk path with mumbling, hostile and cut-off voices (tests/voice_fuzz.cpp).
Needs g++ with the game headers; no network and no model."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]


def test_voice_fuzz(tmp_path):
    if not shutil.which("g++"):
        pytest.skip("needs g++")
    program = tmp_path / "voice_fuzz"
    done = subprocess.run(["g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-variable", "-fsanitize=undefined",
                           "-fsanitize-trap=all", ROOT / "tests/voice_fuzz.cpp", "-o", program], capture_output=True, text=True)
    assert done.returncode == 0, done.stderr[-4000:]
    run = subprocess.run([program, tmp_path / "save"], capture_output=True, text=True, timeout=60)
    assert run.returncode == 0 and "ALL WELL" in run.stdout, run.stdout + run.stderr
