"""The controller library, apps/dualsense/dualsense.h, compiled as C and as C++ against stand-ins for the console's calls.

Usage: uv run --no-project --with pytest pytest tests/test_dualsense.py     Needs gcc and g++.
The stand-ins (apps/dualsense/check.c) repeat what guides/controller.md says. They prove that our code keeps its ceilings, puts
everything back and survives refusals. They prove nothing about how the PS5 or the controller behaves."""
import subprocess
from pathlib import Path

import pytest

APP = Path(__file__).resolve().parent.parent / "apps/dualsense"
FLAGS = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O2", "-DBEAKLAB_APP_END"]


def run(*command):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=60)
    assert done.returncode == 0, done.stdout + done.stderr
    return done.stdout


@pytest.mark.parametrize("compiler", [["gcc"], ["g++", "-x", "c++"]])
def test_the_library_keeps_its_ceilings_and_puts_everything_back(tmp_path, compiler):
    run("gcc", *FLAGS, "-c", APP / "check.c", "-o", tmp_path / "check.o")
    run(*compiler, *FLAGS, "-Ddlopen=fake_dlopen", "-Ddlsym=fake_dlsym", "-c", APP / "library_check.c", "-o", tmp_path / "library.o")
    run(compiler[0], tmp_path / "library.o", tmp_path / "check.o", "-pthread", "-lm", "-o", tmp_path / "library")
    said = run(tmp_path / "library", tmp_path / "effects.raw")
    assert [line.split(":")[0] for line in said.splitlines()] == ["ranges", "sound", "thread", "thread", "refusals"]
    assert (tmp_path / "effects.raw").stat().st_size > 0
