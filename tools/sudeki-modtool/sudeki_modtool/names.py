"""Entry names.

The archives keep only a hash of each name. Names are found back by hashing
words that occur in the game: in SUDEKI.exe, in the loose Data\\*.gex files
and inside the entries themselves (models name their textures, scripts name
models and sounds), alone and with the usual extensions.
"""
from __future__ import annotations

import re
from pathlib import Path
from typing import Iterable

from .baf import name_hash

EXTENSIONS = ("", ".sqx", ".hom", ".sol", ".sph", ".ani", ".xsb", ".xml", ".uidata", ".cls", ".area", ".cst", ".gel",
              ".mao", ".dat", ".data", ".gex", ".lst", ".anm", ".pdo", ".inf", ".nam", ".cfg")
# Each level (named like the *.baf strings in SUDEKI.exe, e.g. temple_of_mo)
# has these entries.
LEVEL_EXTENSIONS = (".hom", ".sph", ".sol", ".ai", ".aid", ".cameras", ".zoneinfo", ".clusters", ".puzzles", ".audio",
                    ".spawns")
_ASCII = re.compile(rb"[A-Za-z0-9_][\x21-\x7e]{2,95}")
_WIDE = re.compile(rb"(?:[A-Za-z0-9_.\-\\/]\x00){3,96}")
# what a real name looks like; random bytes that happen to hash right do not
_NAME = re.compile(r"[A-Za-z][A-Za-z0-9_\-]*(?:[ .][A-Za-z0-9_\-]+)*")


def words(data: bytes) -> set[str]:
    out = set()
    for m in _ASCII.finditer(data):
        out.add(m.group().decode("ascii"))
    for m in _WIDE.finditer(data):
        out.add(m.group().decode("utf-16le"))
    more = set()
    for w in out:
        for part in re.split(r"[\\/ ,;:=\"'()<>\[\]{}]", w):
            if len(part) >= 3:
                more.add(part)
                stem = part.rsplit(".", 1)[0]
                if stem != part and len(stem) >= 3:
                    more.add(stem)
    return out | more


def levels(exe: bytes) -> set[str]:
    """Level names with their data extensions."""
    out = set()
    for m in re.finditer(rb"([a-z_]{4,})\.baf", exe):
        for ext in LEVEL_EXTENSIONS:
            out.add(m.group(1).decode() + ext)
    return out


def find(hashes: set[int], candidates: Iterable[str]) -> dict[int, str]:
    found: dict[int, str] = {}
    for w in candidates:
        for ext in EXTENSIONS:
            name = w + ext
            if not _NAME.fullmatch(name):
                continue
            h = name_hash(name)
            if h in hashes and h not in found:
                found[h] = name
    return found


def load(path: Path) -> dict[int, str]:
    """A names file: one name per line, or ``#hash name``."""
    out = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith(";"):
            continue
        if line.startswith("#") and " " in line:
            h, name = line[1:].split(" ", 1)
            out[int(h, 16)] = name.strip()
        else:
            out[name_hash(line)] = line
    return out


def save(path: Path, names: dict[int, str]) -> None:
    lines = [f"#{h:08x} {n}" for h, n in sorted(names.items(), key=lambda x: x[1].lower())]
    Path(path).write_text("\n".join(lines) + "\n", encoding="utf-8")
