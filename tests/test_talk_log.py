"""The talk log writes lines that any JSON reader takes, keeps nothing without a path, and is not in a normal build.

Usage: uv run --no-project --with pytest pytest tests/test_talk_log.py
"""
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROGRAM = r"""
#include "talk_log.h"
int main(int, char **a)
{
    talkLog.heard("words", "lost", 1, 1, 1, 1);          // no path: nothing is kept
    talkLog.path = a[1];
    talkLog.heard("words", "Say \"hi\" \\ to\n Otto", 0.99f, 0.9f, 3.1, 0.5);
    talkLog.answer("otto", "Say hi", "Hm. Hi.", "", -1, true);
}
"""


def test_lines_are_read_back(tmp_path):
    (tmp_path / "a.cpp").write_text(PROGRAM)
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-I{ROOT / 'apps/island-ps5'}", tmp_path / "a.cpp", "-o", tmp_path / "a"], check=True)
    subprocess.run([tmp_path / "a", tmp_path / "talks"], check=True)
    heard, answer = map(json.loads, (tmp_path / "talks").read_text().splitlines())
    assert heard["kind"] == "heard" and heard["text"] == 'Say "hi" \\ to  Otto'
    assert answer["who"] == "otto" and answer["mood"] == -1


def test_every_use_is_behind_the_build_setting():
    for name in ("apps/island-ps5/main.cpp", "apps/island-ps5/mind_voice.h", "apps/voice/ears.h"):
        inside, uses = [], 0
        for line in (ROOT / name).read_text().splitlines():
            if line.startswith("#if"):
                inside.append("KEEP_TALKS" in line)
            elif line.startswith("#endif"):
                inside.pop()
            elif any(word in line for word in ("talkLog", "talk_log", "ears.told", "(*told)", "told(NAME")):
                uses += 1
                assert any(inside), f"{name}: {line}"
        assert uses, name
