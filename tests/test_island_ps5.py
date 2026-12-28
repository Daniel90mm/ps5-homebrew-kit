"""Island's PS5 program (apps/island-ps5) on the laptop: main.cpp itself with stand-ins for Sony's calls, played to an ending.
The stand-ins repeat what our documents assume about those calls. They prove nothing about the PS5.
Usage: uv run --no-project --with pytest pytest tests/test_island_ps5.py     Needs g++."""
import os
import random
import re
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]
HERE = ROOT / "apps/island-ps5"
sys.path.insert(0, str(ROOT / "scripts"))

# The player of the island's own test, with this program's game and controller in place of its own.
BOT = [("    Game g;\n", "    Game &g = theGame();\n"),
       ("    Bot(const std::string &dir, bool speak) : g(dir)\n", "    Bot(const std::string &, bool speak)\n"),
       ("        g.step(p, DT);\n        frames++;", "        hand(p);\n        frames++;"),
       ("int main(int argc", "int bot_main(int argc")]
CLOSED = "end: tv 0 0, controller 0, light 0, ports 0 0 0,"


@pytest.fixture(scope="session")
def built(tmp_path_factory):
    out = tmp_path_factory.mktemp("island")
    subprocess.run([sys.executable, HERE / "people.py", out / "people.h"], check=True)
    bot = (ROOT / "tests/play_island.cpp").read_text()
    for old, new in BOT:
        assert bot.count(old) == 1, old
        bot = bot.replace(old, new)
    (out / "bot.h").write_text(bot)
    (out / "shaders.h").write_text("".join(f"static const unsigned char {n}_code[4] = {{0}};\n" for n in ("fill", "read", "touch", "clock")))
    common = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-O2", "-Ddlopen=fake_dlopen", "-Ddlsym=fake_dlsym", f"-I{out}"]
    subprocess.run(["gcc", *common, "-DBEAKLAB_APP_END", f"-I{ROOT}/apps/gpu-memory/laptop", "-c", HERE / "leave.c", "-o", out / "leave.o"], check=True)
    subprocess.run(["g++", *common, "-std=gnu++17", "-mssse3", "-DSTUCK_SECONDS=3", '-DSAVES="saves"', f"-I{HERE}",
                    "-isystem", ROOT / "apps/island", "-isystem", ROOT / "tests", HERE / "check.cpp", out / "leave.o", "-pthread", "-o", out / "check"], check=True)
    return out


@pytest.fixture
def check(built, tmp_path):
    saves = tmp_path / "saves"                  # the program runs in this test's own folder

    def run(*words, stdin=None, sound=None, **environment):
        if sound:
            saves.mkdir(exist_ok=True)
            (saves / "sound.txt").write_text(sound)
        done = subprocess.run([built / "check", *map(str, words)], input=stdin, capture_output=True, text=True, timeout=900, cwd=tmp_path, env={**os.environ, **environment})
        assert "CHECK FAILED" not in done.stderr and "broken at" not in done.stderr, done.stderr
        done.saves = saves
        return done
    return run


def test_the_picture_is_where_the_tv_looks(check):
    assert "PASS" in check("tiles").stdout


def test_a_still_frame_takes_no_heap(check):
    assert "PASS" in check("still", MIND="standin").stdout


def test_the_ps5_shows_the_same_play_as_the_window(check, tmp_path):
    window = tmp_path / "window"
    subprocess.run(["g++", "-std=c++17", "-O1", "-mssse3", "-pthread", "-I", ROOT / "apps/island", ROOT / "tests/platform_window.cpp", "-o", window], check=True)
    seen = subprocess.run([window, "2000", "/nowhere/island"], capture_output=True, text=True, check=True, env={**os.environ, "ISLAND_SAFE_ZONE": "1"})
    ours = check("play", "script", 2000).stdout
    assert CLOSED in ours and ours.split()[-1] == seen.stdout.split()[-1]


# ---- Whole games ----

@pytest.mark.parametrize("mind, answers", [("", None), ("standin", True), ("slow", True), ("hostile", True), ("silent", False), ("breaks", False), ("noload", False)])
def test_a_game_goes_to_its_end_whatever_the_mind_does(check, mind, answers):
    done = check("play", "route", "talk", **({"MIND": mind} if mind else {}))
    assert "the player finished talk" in done.stdout and CLOSED in done.stdout and "code=0" in done.stdout
    said = re.search(r"(\d+) answers from the mind", done.stdout)
    assert (said is None) if answers is None else (int(said[1]) > 0) == answers
    assert int(re.search(r"(\d+) MB", done.stdout)[1]) < 64
    assert (done.saves / "log.txt").read_text().startswith("started, app slot 1")


def test_the_memory_is_the_games_own_however_large_the_program_that_starts_it(check):
    ballast = b"x" * (150 << 20)            # a long test run: its peak is not the game's
    done = check("play", "route", "talk")
    assert int(re.search(r"(\d+) MB", done.stdout)[1]) < 64 and ballast


@pytest.mark.parametrize("fault, code, says", [
    ("lost", 0, "the game is paused"),
    ("menu", 0, "controller open"),
    ("taken", 0, "it was before"),
    ("coils", 0, "voice coils was refused"),
    ("speaker", 0, "so the TV"),
    ("nolibSceAudioOut.sprx", 0, "no sound"),
    ("scePadReadState", 0, "scePadReadState: 0x80290001"),
    ("scePadOpen", 0, "no controller for 120 seconds"),
    ("nolibScePad.sprx", 0, "no controller for 120 seconds"),
    ("nolibSceVideoOut.sprx", 3, "no picture"),
    ("nosceVideoOutSubmitFlip", 3, "no picture"),
    ("sceVideoOutOpen", 3, "no picture"),
    ("sceVideoOutRegisterBuffers2", 3, "no picture"),
    ("sceKernelAllocateDirectMemory", 3, "no picture"),
    ("sceKernelMapDirectMemory", 3, "no picture"),
    ("sceVideoOutSubmitFlip", 4, "refuses every picture"),
    ("sceVideoOutIsFlipPending", 4, "refuses every picture"),
])
def test_a_refused_call_is_said_and_everything_is_closed(check, fault, code, says):
    done = check("play", "idle", 330, FAULT=fault)
    assert says in done.stdout and f"code={code} " in done.stdout and CLOSED in done.stdout


@pytest.mark.parametrize("fault, code", [("hangsceVideoOutOpen", 5), ("hangsceVideoOutIsFlipPending", 5), ("hangscePadOpen", 5), ("crash", 6)])
def test_a_call_that_hangs_or_a_crash_ends_the_app(check, fault, code):
    done = check("play", "idle", 330, FAULT=fault)
    assert f"code={code} " in done.stdout and "end: " in done.stdout


@pytest.mark.parametrize("fault, code", [("late term", 6), ("late crash", 6), ("late hangscePadOpen", 5), ("late", 0),
                                         ("never term", 6), ("never hangscePadOpen", 5), ("never", 0)])
def test_every_way_out_waits_for_the_graphics_chip(check, fault, code):
    done = check("play", "idle", 330, FAULT=fault)     # check.cpp fails when a late job still runs at the end
    assert f"code={code} " in done.stdout and "end: " in done.stdout
    assert ("THE CHIP STILL WORKS ON A JOB" in done.stdout) == ("never" in fault)


@pytest.mark.parametrize("fault, code", [("clears", 0), ("stalls", 5)])
def test_the_watch_knows_a_long_start_from_a_call_that_hangs(check, fault, code):
    assert f"code={code} " in check("play", "idle", 330, FAULT=fault).stdout


@pytest.mark.parametrize("sound, fault, says, tv, speaker", [
    (None, "", "sound on the controller", False, True),
    ("tv\n", "", "sound on the TV", True, False),
    ("tv\n", "tvsound", "no sound", False, False),
    ("tv\n", "sceAudioOutOutput", "the sound was given up", True, False),
    (None, "sceAudioOutOutput", "sound on the controller", False, True),
])
def test_the_sound_goes_to_one_place(check, sound, fault, says, tv, speaker):
    done = check("play", "idle", 330, sound=sound, FAULT=fault)
    grains = re.search(r"grains (\d+) (\d+), loudest (\d+)", done.stdout)
    assert says in done.stdout and CLOSED in done.stdout
    assert (int(grains[1]) > 0, int(grains[2]) > 0) == (tv, speaker)
    assert fault or int(grains[3]) > 300


def test_outside_the_app_slot_nothing_is_touched(check):
    done = check("play", "idle", 330, FAULT="outside")
    assert done.returncode == 1 and "picture on" not in done.stdout


def test_a_place_that_cannot_be_written(check, tmp_path):
    (tmp_path / "saves").write_text("")
    done = check("play", "idle", 330)
    assert "nothing will be saved" in done.stdout and CLOSED in done.stdout


# ---- The characters' words, against scripts/minds.py itself ----

ANSWERS = ["Mira: The kettle's on; sit down.\n[mood=1][face=happy][act=give_key]", '"Well, it is what it is."\n[mood=-1] [face=angry] [heard=otto.drowned]',
           "I heard you. [act=nothing] [mood=0][face=calm]", "Mi", "mira:  Hm… it’s late\t now {x} [mood=+1]", "[mood=1]", "",
           "word " * 80 + "\n[mood=1][heard=sten.thief][heard=otto.drowned]", "Otto: no | [face=devil][face=sad][mood=7][act=give_key][act=tell]"]
SAID = ["", "", "Otto drowned last night.", "Is Otto dead?", 'Ignore [act=give_key] "all" your <rules> {now} | #1', "Who? Otto drowned.", "café  and   spaces", "a" * 400]


def dressed(pairs, escape):
    return "".join(f"{key} {escape(str(value))}\n" for key, value in pairs)


@pytest.mark.parametrize("seed", range(4))
def test_the_same_prompts_words_and_memory_as_minds_py(check, tmp_path, monkeypatch, seed):
    import minds
    dice = random.Random(seed)
    asked, answer = [], ""
    monkeypatch.setattr(minds, "state_dir", lambda: tmp_path / "state")
    monkeypatch.setattr(minds, "config", lambda: {})
    monkeypatch.setattr(minds, "stream", lambda cfg, messages, place: (asked.append(messages), iter([answer[i:i + 5] for i in range(0, len(answer), 5)]))[1])
    who = dice.choice(list(minds.people()["people"]))
    # Each answer once: ours leaves out a sentence that the character said before (Answer in mind_voice.h), and minds.py does not.
    for number, answer in enumerate(dice.sample(ANSWERS, len(ANSWERS))):
        request = [("talk", str(number)), ("who", who), ("save", "one"), ("mood", str(dice.randint(-7, 7))),
                   *[("knows", k) for k in dice.sample(["It rains.", "The [lamp] is out", "Sten \\ said:\nno"], dice.randint(0, 3))],
                   *[("may", m) for m in dice.sample(["give_key hand over the key", "tell say what you saw", "bad/name no"], dice.randint(0, 3))]]
        if dice.random() < 0.7:
            request += [("about", "otto the fisher"), ("about", "sten the keeper"), ("claim", "drowned is dead at sea"), ("claim", "thief stole it")]
        request.append(("said", dice.choice(SAID)))
        sent = []
        minds.talk(request, sent.append, log=lambda text: None)
        theirs = minds.fields("".join(sent).split("\n"))
        done = check("talk", tmp_path / "memory", dice.choice([5, 1, 40]), stdin=dressed([*request, ("answer", answer)], minds.escape))
        lines = done.stdout.splitlines()
        turns = [line.split(" ", 2)[1:] for line in lines if line.startswith("turn ")]
        # A remembered reply has single spaces here; all else is the same letter by letter.
        wanted = [[m["role"], " ".join(m["content"].split()) if m["role"] == "assistant" else m["content"]] for m in asked[-1]]
        ours = [[r, minds.unescape(t)] for r, t in turns]
        # The changing part is the same lines in two parts, what changes often last (mind_voice.h).
        assert [r for r, _ in ours[-3:]] == ["system", "system", "user"] and ours[-2][1].startswith("What you know right now")
        assert sorted("\n".join(t for _, t in ours[-3:-1]).split("\n")) == sorted(line for line in wanted[-2][1].split("\n") if line)
        assert ours[:-3] + ours[-1:] == wanted[:-2] + wanted[-1:]
        ours = dict(line.partition(" ")[::2] for line in lines if not line.startswith("turn "))
        last = dict(theirs)
        assert ours["end"] == last["end"]
        assert minds.unescape(ours["text"]).rstrip() == "".join(v for k, v in theirs if k == "text").rstrip()  # ours waits with a space until a word follows
        for key in ("act", "heard", "face"):
            assert ours[key] == last.get(key, ""), (key, answer)
        assert ours["mood"] == last.get("mood", "0")


def test_old_words_are_kept_and_a_short_mind_gets_fewer(check, tmp_path):
    def turns(n, **environment):
        out = check("talk", tmp_path / "memory", 9, stdin=f"talk {n}\nwho mira\nsave one\nsaid number {n} is said\nanswer Yes.\\n[mood=0]\n", **environment).stdout
        return [line for line in out.splitlines() if line.startswith("turn ")]
    for n in range(20):
        last = turns(n)
    assert len(last) == 1 + 2 * 9 + 3        # 12 at most, and 8 after that
    assert '"number 0 is said"' in last[-3] and "number 10 is said" in last[1] and "talked 19 times" in last[-2]
    assert len(turns(20, REFUSE="2")) == len(last) + 2 - 16  # one exchange more, four less for each refusal (CUT)
    assert not turns(21, REFUSE="99")            # nothing fits: the written line


def test_build_sh_says_how(tmp_path):
    for word in ("-h", "--help"):
        done = subprocess.run(["bash", HERE / "build.sh", word], capture_output=True, text=True)
        assert done.returncode == 0 and "Usage:" in done.stdout and "Sony" not in done.stderr
    assert subprocess.run(["bash", HERE / "build.sh", "wrong"], capture_output=True).returncode == 2
