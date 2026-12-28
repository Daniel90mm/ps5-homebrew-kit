"""The file browser (apps/files): its parts, then the whole program against stand-ins for the console's calls.

Usage: uv run --no-project --with pytest pytest tests/test_files.py
Needs gcc and g++."""
import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import assets  # noqa: E402
from try_laptop import play  # noqa: E402

pytestmark = pytest.mark.skipif(not shutil.which("g++"), reason="needs g++")


def test_the_parts(tmp_path):
    disk = tmp_path / "disk"
    (disk / "deep/er").mkdir(parents=True)
    (disk / "two").mkdir()
    (disk / "deep/a").write_bytes(bytes(1000))
    (disk / "deep/er/b").write_bytes(bytes(2500))
    (disk / "deep/er/link").symlink_to(disk / "two")
    (disk / "deep/er/up").symlink_to(disk)
    with open(disk / "two/large", "wb") as f:
        f.truncate(7_000_000_000)                # takes no room here
    (disk / "Apple").write_text("a")
    (disk / ".secret").write_text("s")
    (disk / "binary").write_bytes(bytes(300))
    (disk / "long.txt").write_text("".join(f"line {i}\n" for i in range(90000)) + "last\n")
    os.mkfifo(disk / "pipe")
    assets.pack(ROOT / "apps/files/assets", tmp_path)
    done = subprocess.run(["g++", "-std=gnu++17", "-O1", "-g", "-mssse3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-maybe-uninitialized", "-DBEAKLAB_APP_END",
                           "-fsanitize=undefined", "-fsanitize-undefined-trap-on-error", f"-I{tmp_path}", ROOT / "tests/test_files.cpp", "-pthread", "-o", tmp_path / "parts"], capture_output=True, text=True)
    assert not done.returncode, done.stderr
    before = sorted((p, p.lstat().st_mtime_ns, p.lstat().st_size) for p in disk.rglob("*"))
    done = subprocess.run([tmp_path / "parts", disk], capture_output=True, text=True, timeout=120)
    assert done.stdout == "all right\n", done.stderr
    assert before == sorted((p, p.lstat().st_mtime_ns, p.lstat().st_size) for p in disk.rglob("*"))      # it only reads


def test_goes_through_every_screen_and_leaves(tmp_path):
    code, said = play("files", 90, tmp_path / "out")
    assert not code and "is missing" not in said and "leaving with code 0" in said, said
    assert len({p.read_bytes() for p in (tmp_path / "out").glob("*.png")}) > 20


def test_goes_on_without_a_controller(tmp_path, monkeypatch):
    monkeypatch.setenv("FAULT", "nopad")
    code, said = play("files", 2, tmp_path / "out")
    assert not code and "no controller" in said, said
