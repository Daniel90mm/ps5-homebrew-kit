"""What apps/island-ps5/mind_voice.h reads before anybody asks. Its prompts are tested in test_island_ps5.py.

Usage: uv run --no-project --with pytest pytest tests/test_mind_voice.py     Needs g++.
"""
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


@pytest.mark.parametrize("name", ["test_mind_voice", "test_repeats"])
def test_read_ahead_and_no_repeats(tmp_path, name):
    subprocess.run([sys.executable, ROOT / "apps/island-ps5/people.py", tmp_path / "people.h"], check=True)
    subprocess.run(["g++", "-std=gnu++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O1", "-g", "-fsanitize=undefined", "-fsanitize-trap=all",
                    "-mssse3", f"-I{tmp_path}", f"-I{ROOT}/apps/island-ps5", "-isystem", ROOT / "apps/island", ROOT / f"tests/{name}.cpp",
                    "-o", tmp_path / "voice"], check=True)
    done = subprocess.run([tmp_path / "voice", tmp_path / "memory"], capture_output=True, text=True, timeout=60)
    assert done.returncode == 0 and "ALL WELL" in done.stdout, (done.returncode, done.stdout + done.stderr)
