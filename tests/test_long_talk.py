"""25 questions to one villager, 5 seconds apart: what is read after each question stays short, also when the talk is full.

Usage: uv run --no-project --with pytest pytest tests/test_long_talk.py
Needs g++, and mind.bundle, mind.keep and mind.vocab in MODELS (guides/language-model.md). Takes 20 seconds; nothing goes to a console.
"""
import os
import re
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
MIND = Path(os.environ.get("MODELS", ROOT / "build/models"))
VOICE = Path(os.environ.get("VOICE", ROOT / "apps/island-ps5"))     # the folder of another mind_voice.h, to compare


@pytest.mark.skipif(not (MIND / "mind.keep").exists(), reason="the model is not on this machine")
def test_a_long_talk_reads_little_after_a_question(tmp_path):
    subprocess.run([sys.executable, ROOT / "apps/island-ps5/people.py", tmp_path / "people.h"], check=True)
    subprocess.run(["g++", "-std=gnu++17", "-O2", "-mssse3", f"-I{tmp_path}", f"-I{VOICE}", "-isystem", ROOT / "apps/island",
                    ROOT / "tests/test_long_talk.cpp", "-pthread", "-o", tmp_path / "talk"], check=True)
    (tmp_path / "mind").mkdir()
    for one in MIND.iterdir():
        if one.is_file() and one.name != "mind.wide":      # the made-up chip does not know that list
            (tmp_path / "mind" / one.name).symlink_to(one)
    done = subprocess.run([tmp_path / "talk", tmp_path / "mind", tmp_path / "memory", "25"], capture_output=True, text=True, timeout=200)
    print(done.stdout)
    assert done.returncode == 0, done.stdout + done.stderr
    # The first two come before all is read. Later the player's words are about 36 tokens; when old words are left out, the
    # talk is read again once, and a quick question may meet that.
    read = [int(n) for n in re.findall(r"question \d+: (-?\d+) of", done.stdout)][2:]
    assert len(read) == 23 and min(read) > 0 and sum(n > 60 for n in read) <= 3 and max(read) < 700, done.stdout
