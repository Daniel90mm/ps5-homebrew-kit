"""The mind takes less memory when the PS5 refuses the most (machine_open_any in apps/mind/machine_ps5.c), on the laptop.

Usage: uv run --no-project --with pytest pytest tests/test_mind_memory.py
A refusal only: that the PS5 refuses at all, and does not hang, is not shown here.
"""
import os
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FLAGS = "-Wall -Wextra -Werror -Wno-unused-function -O2 -DBEAKLAB_APP_END -DBLIND_SECONDS=0.05".split()


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    work = tmp_path_factory.mktemp("memory")
    (work / "shaders.h").write_text("".join(f"static const unsigned char {name}_code[4] = {{0}};\n" for name in ("fill", "read", "touch", "clock")))
    fakes = ["-I", work, "-I", ROOT / "apps/gpu-memory/laptop", "-Ddlopen=fake_dlopen", "-Ddlsym=fake_dlsym"]
    subprocess.run(["gcc", *FLAGS, *fakes, "-c", ROOT / "apps/mind/machine_ps5.c", "-o", work / "machine.o"], check=True)
    subprocess.run(["g++", "-std=gnu++17", *FLAGS, ROOT / "tests/test_mind_memory.cpp", work / "machine.o", "-pthread", "-o", work / "memory"], check=True)
    return work / "memory"


@pytest.mark.parametrize("free, line", [(45, "GOT 0, 40 MB"), (35, "GOT 1, 30 MB"), (25, "GOT 2, 20 MB"), (10, "no memory for pool 1, 20 MB")])
def test_the_first_size_that_is_not_refused(program, free, line):
    done = subprocess.run([program], capture_output=True, text=True, timeout=30, env=os.environ | {"DIRECT_MB": str(free)})
    assert done.returncode == 0 and line in done.stderr and done.stderr.endswith("END ASKED FOR\n"), done.stderr
