#!/usr/bin/env python3
"""Check a program for the PS5 before it goes there. The build scripts run it.

  check_elf.py ELF      code and data must not share a 16 KB page, and every controller, sound and user call that the
                        program names must be listed in apps/dualsense/pad.h. Bluetooth, Mbus and HID calls are refused altogether
  check_elf.py -h       this text

The second check keeps out calls that take the controller from the system or change its settings for good: pad.h has the
reasons. It reads names only: a name put together at run time, or a change of the process's rights through the SDK's own
kernel functions, passes. Needs readelf.
"""
import re
import subprocess
import sys
from pathlib import Path

PAD_H = Path(__file__).resolve().parent.parent / "apps/dualsense/pad.h"
PAGE = 0x4000


def shared_pages(elf):
    text = subprocess.run(["readelf", "-lW", elf], capture_output=True, text=True, check=True).stdout
    parts = []
    for words in map(str.split, text.splitlines()):
        if words[:1] == ["LOAD"]:
            at, size, rights = int(words[2], 16), int(words[5], 16), "".join(words[6:-1])
            parts.append((at // PAGE, (at + size - 1) // PAGE, rights))
    if len({rights for *_, rights in parts}) < 2:
        return "code and data are in one part"
    if any(a[1] >= b[0] and a[2] != b[2] for a, b in zip(parts, parts[1:])):
        return "parts with different rights share a 16 KB page"
    return ""


def unlisted_calls(data):
    listed = set(re.findall(r'"(sce\w+)"', PAD_H.read_text()))
    named = {n.decode() for n in re.findall(rb"sce(?:Pad|AudioOut|AudioIn|UserService)[A-Z]\w+", data)}
    refused = {n.decode() for n in re.findall(rb"sce(?:Bluetooth|Mbus|Hid)[A-Z]\w+", data)}
    return sorted(named - listed | refused)


def main(words):
    if words in (["-h"], ["--help"]):
        print(__doc__)
        return 0
    if len(words) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    wrong = [shared_pages(words[0]), *(f"not in pad.h: {name}" for name in unlisted_calls(Path(words[0]).read_bytes()))]
    for line in filter(None, wrong):
        print(f"FAIL: {line}", file=sys.stderr)
    return 1 if any(wrong) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
