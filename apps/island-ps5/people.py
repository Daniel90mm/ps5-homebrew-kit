"""Writes people.h: each character's fixed part of the prompt, made by scripts/minds.py.

  python3 people.py OUT.h
"""
import json
import sys
from pathlib import Path


def fixed(minds, who, sheet, world):
    nothing = {"talks": 0, "older": [], "offered": [], "recent": []}
    return minds.prompt(sheet, world, [], 0, {}, "", nothing)[0]["content"]


def main(words):
    if words in (["-h"], ["--help"]):
        print(__doc__)
        return 0
    if len(words) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
    import minds
    cast = minds.people()
    lines = ["// Made by people.py from scripts/minds_people.toml. Change it there.", "#pragma once",
             "struct Person { const char *id, *name, *fixed; };", "static const Person PEOPLE[] = {"]
    for who, sheet in cast["people"].items():
        text = fixed(minds, who, sheet, cast["world"])
        assert text.isascii() and text.isprintable() or not set(text) - set(map(chr, range(32, 127))) - {"\n"}, f"{who}: a letter outside ASCII"
        lines.append(f"    {{{json.dumps(who)}, {json.dumps(sheet['name'])}, {json.dumps(text)}}},")
    Path(words[0]).write_text("\n".join(lines + ["};", ""]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
