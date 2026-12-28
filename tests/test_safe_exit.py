"""No way out of our PS5 programs leaves a job on the graphics chip: machine_ps5.c, chip.c and gpu.h on the laptop, against
test_safe_exit.cpp in the place of the PS5. A job that ends late is waited for; one that never ends holds the program for 2
seconds and is named in the log. Not that a real chip that is stuck comes back: nothing here can do that.

Usage: uv run --no-project --with pytest pytest tests/test_safe_exit.py
"""
import os
import re
import subprocess
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[1]
FLAGS = "-Wall -Wextra -Werror -Wno-unused-function -O2 -DBEAKLAB_APP_END -Ddlopen=fake_dlopen -Ddlsym=fake_dlsym".split()
WAYS = [(job, way) for job in ("list", "slices", "picture", "both") for way in ("term", "alarm", "fault", "sent", "end", "leave", "finish")]
WAYS += [("first", way) for way in ("term", "alarm", "end", "leave")]


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    work = tmp_path_factory.mktemp("exit")
    (work / "shaders.h").write_text("".join(f"static const unsigned char {name}_code[4] = {{0}};\n" for name in ("fill", "read", "touch", "clock")))
    flags = [*FLAGS, "-I", work, "-I", ROOT / "apps/gpu-memory/laptop"]
    for name, source in (("machine", "apps/mind/machine_ps5.c"), ("chip", "apps/light/chip.c")):
        subprocess.run(["gcc", *flags, "-c", ROOT / source, "-o", work / f"{name}.o"], check=True)
    subprocess.run(["g++", "-std=gnu++17", *flags, ROOT / "tests/test_safe_exit.cpp", work / "machine.o", work / "chip.o", "-pthread", "-o", work / "exit"], check=True)

    def run(job, way, late):
        begun = time.monotonic()
        done = subprocess.run([work / "exit", job, way], capture_output=True, text=True, timeout=20, env=os.environ | {"LATE": str(late)})
        end = re.search(r"END late=(\d+) after=(\d+)\n$", done.stderr)
        assert done.returncode == 0 and end, (done.returncode, done.stderr[-3000:])
        assert "exit path: code=9 " in done.stderr, done.stderr[-3000:]
        return done.stderr, int(end[1]), int(end[2]), time.monotonic() - begun
    return run


@pytest.mark.parametrize("job, way", WAYS)
def test_a_late_job_is_waited_for(program, job, way):
    said, running, after, _ = program(job, way, 300)
    assert running == 0 and after == 0 and "STILL WORKS" not in said, said[-2000:]
    if way == "finish":
        assert "FINISHED late=0" in said


@pytest.mark.parametrize("job, way", WAYS)
def test_a_job_that_never_ends_is_named_and_holds_nobody_for_long(program, job, way):
    said, running, after, took = program(job, way, -1)
    assert running and after == 0 and "THE CHIP STILL WORKS ON A JOB" in said and took < 5, (took, said[-2000:])
