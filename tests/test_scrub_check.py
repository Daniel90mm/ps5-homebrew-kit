"""scripts/scrub_check.py finds each kind of thing that must not be published, and passes a clean folder.

Usage: uv run --no-project --with pytest pytest tests/test_scrub_check.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

SCRIPT = Path(__file__).resolve().parent.parent / "scripts/scrub_check.py"
PLANTED = {     # in two pieces, or this file would not pass the check itself
    "private address": "192.168" + ".1.20", "MAC address": "0a:1b:2c" + ":3d:4e:5f", "home folder": "/home" + "/somebody/x",
    "e-mail address": "somebody" + "@example.org", "PSN data": "psn_id" + ": Somebody", "serial number": "serial number" + ": AB1234",
    "key or token": "ghp" + "_" + "a1" * 18, "name": "Thank you, WALTER" + "INE!",
}


@pytest.fixture
def check(tmp_path):
    (tmp_path / "scripts").mkdir()
    shutil.copy(SCRIPT, tmp_path / "scripts")
    subprocess.run(["git", "init", "-q", tmp_path], check=True)
    subprocess.run(["git", "-C", tmp_path, "config", "user.name", "Nobody"], check=True)

    def run(name, data):
        (tmp_path / name).write_bytes(data)
        done = subprocess.run([sys.executable, tmp_path / "scripts/scrub_check.py", "--names", "walter" + "ine"], capture_output=True, text=True)
        return done.returncode, done.stdout
    return run


def test_a_clean_folder_passes(check):
    code, said = check("a.txt", b"version 10.1, 127.0.0.1, 0x80920004, 12:34:56\n")
    assert code == 0, said


def test_a_plain_sound_passes(check):
    code, said = check("a.wav", b"RIFF\0\0\0\0WAVEfmt \2\0\0\0\0\0data\3\0\0\0\0\1\2\0")
    assert code == 0, said


@pytest.mark.parametrize("kind", PLANTED)
def test_each_kind_of_text_is_found(check, kind):
    code, said = check("a.txt", f"first line\n{PLANTED[kind]}\n".encode())
    assert code == 1 and f"a.txt:2: {kind}" in said, said


@pytest.mark.parametrize("name, data, what", [
    ("model.gguf", b"x", "model weights"), ("talks.jsonl", b"{}", "a log"), ("a", b"\x7fELF", "a program"), ("a.dat", b"a\0b", "a binary file"), ("a.txt", b"x" * (2 << 20), "2.1 MB"),
    ("a.wav", b"RIFF\0\0\0\0WAVELIST\4\0\0\0abcd", "a sound with notes inside"),
    ("a.jpg", b"\xff\xd8\xff\xe1\x00\x04ab\xff\xda", "an image with text")])
def test_each_kind_of_file_is_found(check, name, data, what):
    code, said = check(name, data)
    assert code == 1 and what in said, said
