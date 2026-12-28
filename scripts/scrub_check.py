#!/usr/bin/env python3
"""Look for what must not be published: run it before every push.

  scrub_check.py [--names NAME,NAME] [--history]     exit code 0: nothing found, 1: something found
  scrub_check.py -h                                  this text

Fails on private network addresses, MAC addresses, home folders, names of people, e-mail addresses, PSN data, console serial
numbers, keys and tokens, logs of talks, model weights, programs, other binary files, and files over 1 MB. Images may be PNG or JPEG, without
text or camera data inside, and sounds WAV, without a title or other notes inside.

It reads what git would publish: tracked files, and new ones that are not ignored. --history reads every file of every commit too,
and who made the commits. Names: your user name, the name of your home folder and the name in your git settings are always looked for;
--names adds others.
A pass means that these patterns were not found, not that the files are clean: read the list of files yourself too.
"""
import argparse
import getpass
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MOST_BYTES = 1 << 20
OCTET = r"(?:25[0-5]|2[0-4]\d|1?\d?\d)"
PATTERNS = {
    "private address": rf"(?<![\d.])(?:10\.{OCTET}|192\.168|172\.(?:1[6-9]|2\d|3[01])|100\.(?:6[4-9]|[7-9]\d|1[01]\d|12[0-7])|169\.254)\.{OCTET}(?:\.{OCTET})?(?![\d.])",
    "MAC address": r"(?i)(?<![0-9a-f:-])[0-9a-f]{2}(?:([:-])[0-9a-f]{2})(?:\1[0-9a-f]{2}){4}(?![0-9a-f:-])",
    "home folder": r"(?:/home/|/Users/|[A-Z]:\\Users\\)[A-Za-z0-9._-]+",
    "e-mail address": r"(?i)\b(?!noreply@)[a-z0-9._%+-]+@(?!users\.noreply\.)[a-z0-9-]+(?:\.[a-z0-9-]+)*\.[a-z]{2,}\b",
    "PSN data": r"(?i)\b(?:psn|online)[ _-]?(?:id|name|user|account)\b\s*[:=]\s*\S+|\baccount[ _-]?id\b\s*[:=]\s*\S+",
    "serial number": r"(?i)\bserial(?:[ _-]?(?:number|no))?\b\s*[:=]\s*\S+|\b[A-Z]\d{2}[A-Z0-9]\d{2}[A-Z0-9]{3}\d{8}\b",
    "key or token": r"-----BEGIN [A-Z ]*PRIVATE KEY|\bgh[pousr]_[A-Za-z0-9]{20,}|\bgithub_pat_\w{20,}|\bsk-[A-Za-z0-9_-]{20,}|\bhf_[A-Za-z0-9]{20,}"
                    r"|\bAKIA[A-Z0-9]{16}\b|\bAIza[\w-]{30,}|\bxox[abprs]-[\w-]{10,}|(?i:\b(?:password|passwd|secret|api[_-]?key|token)\b\s*[:=]\s*['\"][^'\"\s]{8,}['\"])"
                    r"|(?<![0-9a-fA-F])(?:[0-9a-f]{32}|[0-9A-F]{32}|[0-9a-f]{64}|[0-9A-F]{64})(?![0-9a-fA-F])",
}
# Looked at by hand: the font table of the talk screens, and the public checksums of that font, its licence and the SDK's release.
LARGE = {"apps/light/words_font.h"}
CHECKSUMS = {"c89021dc20720c8d0dcf40b0b2f6e00c13665fa8041717f581396f51b8c78f5d", "501d6ceca8e552630fe3aa9442b9a818565680a1a2f79f3fb8c13d6f309a9e98",
             "2993a69e52fea04a32bf1753318fc60b3f918ab635bdf946870e7d1849557bb2"}
WEIGHTS = {".bin", ".beak", ".gguf", ".safetensors", ".bundle", ".keep", ".vocab", ".wide", ".npy", ".npz", ".pt", ".pth", ".onnx", ".ggml"}
PROGRAMS = {".elf", ".self", ".sprx", ".prx", ".pkg", ".so", ".o", ".a", ".dll", ".exe", ".pup"}


def git(*words):
    done = subprocess.run(["git", "-C", ROOT, *words], capture_output=True)
    if done.returncode:
        raise SystemExit(f"git {words[0]}: {done.stderr.decode().strip()}")
    return done.stdout


def names(more):
    asked = subprocess.run(["git", "-C", ROOT, "config", "user.name"], capture_output=True, text=True).stdout
    found = {part.lower() for text in (asked, getpass.getuser(), Path.home().name) for part in re.findall(r"[^\W\d_]{3,}", text)}
    return found - {"root", "user", "runner", "admin", "model"} | {n.strip().lower() for n in more.split(",") if n.strip()}


def image_extras(data):
    """The parts of a PNG or JPEG that hold text or camera data."""
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        at, found = 8, []
        while at + 8 <= len(data):
            kind = data[at + 4:at + 8]
            if kind in (b"tEXt", b"iTXt", b"zTXt", b"eXIf", b"tIME"):
                found.append(kind.decode())
            at += 12 + int.from_bytes(data[at:at + 4], "big")
        return found
    at, found = 2, []
    while at + 4 <= len(data) and data[at] == 0xFF and data[at + 1] != 0xDA:
        if data[at + 1] in (0xE1, 0xED, 0xFE):       # Exif and XMP, Photoshop, a comment
            found.append(f"part {data[at + 1]:#x}")
        at += 2 + int.from_bytes(data[at + 2:at + 4], "big")
    return found


def look(where, data, patterns):
    """(place, what) for each find in one file."""
    ending = Path(where).suffix.lower()
    if ending in WEIGHTS:
        yield where, "model weights"
    if ending in PROGRAMS or data[:4] == b"\x7fELF":
        yield where, "a program"
    if ending in (".jsonl", ".log"):
        yield where, "a log: it may hold what people said"
    if len(data) > MOST_BYTES and where not in LARGE:
        yield where, f"{len(data) / 1e6:.1f} MB"
    if data[:8] == b"\x89PNG\r\n\x1a\n" or data[:3] == b"\xff\xd8\xff":
        for extra in image_extras(data):
            yield where, f"an image with text or camera data inside: {extra}"
        return
    if data[:4] == b"RIFF" and data[8:12] == b"WAVE":
        at = 12
        while at + 8 <= len(data):
            if data[at:at + 4] not in (b"fmt ", b"data"):
                yield where, f"a sound with notes inside: {data[at:at + 4].decode('latin-1')}"
            at += 8 + (int.from_bytes(data[at + 4:at + 8], "little") + 1 & ~1)
        return
    if b"\0" in data:
        yield where, "a binary file"
        return
    for number, line in enumerate((where + "\n" + data.decode("utf-8", "replace")).split("\n")):
        for kind, pattern in patterns.items():
            for match in pattern.finditer(line):
                if match[0] in CHECKSUMS:
                    continue
                yield f"{where}:{number}" if number else where, f"{kind}: {match[0][:12]}{'...' if len(match[0]) > 12 else ''}"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--names", default="")
    parser.add_argument("--history", action="store_true")
    args = parser.parse_args()
    people = names(args.names)
    patterns = {kind: re.compile(p) for kind, p in PATTERNS.items()}
    if people:
        patterns["name"] = re.compile(r"(?i)(?<![^\W\d_])(?:" + "|".join(map(re.escape, sorted(people))) + r")(?![^\W\d_])")
    files = [f for f in git("ls-files", "-co", "--exclude-standard", "-z").decode().split("\0") if f and (ROOT / f).is_file()]
    if not files:
        raise SystemExit("git lists no files here")
    found = [hit for f in files for hit in look(f, (ROOT / f).read_bytes(), patterns)]
    read = len(files)
    if args.history:
        for line in git("rev-list", "--objects", "--all").decode().splitlines():
            thing, _, path = line.partition(" ")
            if path and git("cat-file", "-t", thing) == b"blob\n":
                found += [(f"{thing[:10]} {place}", what) for place, what in look(path, git("cat-file", "blob", thing), patterns)]
                read += 1
        for line in git("log", "--all", "--format=%h %an %ae %cn %ce %B").decode().splitlines():
            found += [(f"commit: {line[:60]}", f"{kind}: {m[0][:12]}") for kind, p in patterns.items() for m in p.finditer(line)]
    for place, what in dict.fromkeys(found):
        print(f"{place}: {what}")
    print(f"{'FAIL' if found else 'PASS'}: {read} files, {len(set(found))} finds")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
