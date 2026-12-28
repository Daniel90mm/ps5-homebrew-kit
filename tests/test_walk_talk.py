"""Speaking to somebody while you walk (tests/walk_talk.cpp), and the sentences that make something happen (apps/island/wish.h)."""
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FLAGS = ["g++", "-std=gnu++17", "-Wall", "-Wextra", "-Wno-unused-function", "-O1", "-mssse3", "-D_GLIBCXX_ASSERTIONS", f"-I{ROOT}/apps/island"]


def test_you_speak_while_you_walk(tmp_path):
    subprocess.run([*FLAGS, ROOT / "tests/walk_talk.cpp", "-o", tmp_path / "walk"], check=True)
    done = subprocess.run([tmp_path / "walk", tmp_path / "save"], capture_output=True, text=True, timeout=120)
    assert done.returncode == 0 and "ALL WELL" in done.stdout, done.stdout + done.stderr
    kept = "".join(p.read_text(errors="replace") for p in (tmp_path / "save").iterdir())
    assert "umpel" not in kept and "sea cold" not in kept     # no file has the spoken words


COME, STAY, SHOW, FETCH = 1, 2, 3, 4
SAID = {
    "Follow me, please.": COME, "Can you come with me, Otto?": COME, "Hello Mira. Would you follow me to the lighthouse, please?": COME, "Yes, come along then.": COME,
    "Wait here.": STAY, "Otto, stop following me.": STAY, "Please don't follow me.": STAY,
    "Where is the lighthouse, Kiko?": SHOW, "Show me the way to Bea's shop.": SHOW, "Take me to Stan, please.": SHOW, "Show me where Pip is.": SHOW, "Where's Otto?": SHOW, "Kiko, whereas the lighthouse.": SHOW,
    "Kiko, fetch!": FETCH, "Go get it.": FETCH,
    # Nothing of this is a wish.
    "": 0, "...": 0, "Please.": 0, "Follow": 0, "Me.": 0, "Otto followed me to the lighthouse.": 0, "He told me to wait here.": 0, "Don't come with me.": 0,
    "Will you follow me if I pay?": 0, "Follow me. No.": 0, "Follow me. Wait here.": 0, "Never mind. Follow me.": 0, "Follow me to the moon.": 0, "Where is the lens?": 0,
    "Where is": 0, "Did you wait here for me yesterday?": 0, "Why do you follow me?": 0, "I saw the lighthouse.": 0, "Can you": 0, "Why is the lighthouse dark?": 0,
}


@pytest.fixture(scope="module")
def wishes(tmp_path_factory):
    out = tmp_path_factory.mktemp("wish")
    (out / "wish.cpp").write_text('#include <stdio.h>\n#include "wish.h"\nint main(int n, char **v) { for (int i = 1; i < n; i++) '
                                  'printf("%d %d\\n", isle::wish(v[i]).kind, isle::calledFirst(v[i])); }')
    subprocess.run([*FLAGS, out / "wish.cpp", "-o", out / "wish"], check=True)
    return lambda *words: [tuple(map(int, line.split())) for line in subprocess.run([out / "wish", *words], capture_output=True, text=True, check=True).stdout.splitlines()]


def test_only_a_whole_plain_sentence_is_a_wish(wishes):
    assert dict(zip(SAID, (kind for kind, _ in wishes(*SAID)), strict=True)) == SAID


def test_a_name_calls_somebody_only_when_it_is_a_call(wishes):
    said = {"Otto, did you take it?": 1, "Hey Mira are you there": 0, "Kiko what do you see?": 5, "Otto took the gear.": -1, "I like Otto.": -1, "Sten?": 3}
    assert dict(zip(said, (who for _, who in wishes(*said)), strict=True)) == said


def test_every_place_can_be_walked_to(tmp_path):
    (tmp_path / "way.cpp").write_text('#include <stdio.h>\n#include "wish.h"\nusing namespace isle;\nint main() { static World w; Spot next; for (const Place &p : PLACES) '
                                      'if (w.way({30, 24}, p.at, next) < 0) return puts(p.name), 1; }')
    subprocess.run([*FLAGS, tmp_path / "way.cpp", "-o", tmp_path / "way"], check=True)
    assert subprocess.run([tmp_path / "way"], capture_output=True, text=True).stdout == ""
