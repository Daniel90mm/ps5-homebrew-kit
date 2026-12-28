"""The starter game (apps/starter) and the tool that plays it (scripts/try_laptop.py), against stand-ins for the console's calls.

Usage: uv run --no-project --with pytest pytest tests/test_starter.py
Needs gcc and g++."""
import shutil
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from try_laptop import play  # noqa: E402

pytestmark = pytest.mark.skipif(not shutil.which("g++"), reason="needs g++")


def test_plays_loses_begins_again_and_leaves(tmp_path):
    code, said = play("starter", 16, tmp_path / "out")
    assert not code, said
    assert "over: " in said and "is missing" not in said
    best = int(said.split("best: ")[1].split(",")[0])
    assert best >= 2, said
    pictures = sorted((tmp_path / "out").glob("*.png"))
    assert len(pictures) >= 15 and len({p.read_bytes() for p in pictures}) == len(pictures)


@pytest.mark.parametrize("fault, says", [("nopad", "no controller"), ("nosound", "no sound")])
def test_goes_on_without(tmp_path, monkeypatch, fault, says):
    monkeypatch.setenv("FAULT", fault)
    code, said = play("starter", 2, tmp_path / "out")
    assert not code and says in said, said


def test_the_best_score_is_there_again_and_a_save_that_fails_does_not_stop_it(tmp_path):
    out = tmp_path / "out"
    code, said = play("starter", 6, out)
    best = int((out / "best.txt").read_text())
    assert not code and "best so far: 0" in said and best > 0 and not (out / "best.txt.new").exists(), said
    assert said.count("leaving with code 0") == 1, said
    code, said = play("starter", 2, out)
    assert not code and f"best so far: {best}" in said and int((out / "best.txt").read_text()) >= best, said
    (out / "best.txt").unlink()
    (out / "best.txt/in the way").mkdir(parents=True)
    code, said = play("starter", 6, out)
    assert not code and "cannot save" in said, said


def test_spark_tug_reaches_its_screens(tmp_path):
    code, said = play("spark-tug", 16, tmp_path / "out")
    assert not code and "over: " in said, said


def test_a_game_that_does_not_compile_fails_and_says_why(tmp_path, monkeypatch):
    import try_laptop
    copy = tmp_path / "release"
    shutil.copytree(ROOT / "apps", copy / "apps", ignore=shutil.ignore_patterns("*.elf"))
    (copy / "apps/starter/game.h").write_text("not a game")
    monkeypatch.setattr(try_laptop, "ROOT", copy)
    code, said = play("starter", 2, tmp_path / "out")
    assert code and "game.h" in said
