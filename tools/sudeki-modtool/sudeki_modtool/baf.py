"""Sudeki .baf archives (read by SUDEKI.exe at 0x5bde70).

* Entry data, each block starting on a 0x800 boundary, zero padded.
* Index of 256 buckets in order: ``u32 count`` and ``count`` records
  ``(u32 offset, u32 size, u32 hash)``; the bucket is ``hash & 0xff`` and the
  records of a bucket are sorted by hash.
* Header at ``file size - 0x80c``: ``'baf' + u8 version, u32 index size,
  u32 entry count``. Three u32 follow (aligned end, a flag, another value),
  then filler bytes. The game does not read them; they are kept.

Rebuilding an original archive from its entries gives the same bytes.
"""
from __future__ import annotations

import mmap
import struct
from dataclasses import dataclass, field
from pathlib import Path

ALIGN = 0x800
TAIL = 0x80C


def name_hash(name: str) -> int:
    """Hash of an entry name (SUDEKI.exe 0x43a4a0): over the upper-case name,
    add the odd letters and multiply by the even ones."""
    h = 0
    for i, c in enumerate(name.upper().encode("latin-1")):
        h = (h * c if i & 1 else h + c) & 0xFFFFFFFF
    return h


def entry_hash(file_name: str) -> int:
    """Hash for a file name in a mod's archive folder: ``#80b93434`` or
    ``#80b93434.dat`` is the hash itself, any other name is hashed."""
    if file_name.startswith("#"):
        digits = file_name[1:].split(".", 1)[0]
        if len(digits) != 8:
            raise ValueError(f"{file_name}: a hash name needs 8 hex digits")
        return int(digits, 16)
    if not file_name.isascii():
        raise ValueError(f"{file_name}: entry names must be ASCII")
    return name_hash(file_name)


@dataclass
class Entry:
    hash: int
    data: bytes


@dataclass
class Baf:
    version: int = 4
    entries: list[Entry] = field(default_factory=list)  # data order
    flag: int = 1
    check: int = 0
    filler: int = 0x69

    def find(self, key: str | int) -> Entry | None:
        h = key if isinstance(key, int) else name_hash(key)
        return next((e for e in self.entries if e.hash == h), None)

    def get(self, key: str | int) -> bytes:
        e = self.find(key)
        if e is None:
            raise KeyError(key)
        return e.data

    def put(self, key: str | int, data: bytes) -> bool:
        """Replace an entry (True) or add it (False)."""
        h = key if isinstance(key, int) else name_hash(key)
        e = self.find(h)
        if e:
            e.data = bytes(data)
            return True
        self.entries.append(Entry(h, bytes(data)))
        return False

    @staticmethod
    def read_index(buf) -> tuple[int, int, int, int, list[tuple[int, int, int]]]:
        f = len(buf) - TAIL
        magic, isz, count = struct.unpack_from("<4sII", buf, f)
        if magic[:3] != b"baf":
            raise ValueError("not a baf archive")
        _end, flag, check = struct.unpack_from("<III", buf, f + 12)
        o = f - isz
        recs = []
        for _bucket in range(256):
            (n,) = struct.unpack_from("<I", buf, o)
            o += 4
            for _ in range(n):
                recs.append(struct.unpack_from("<III", buf, o))
                o += 12
        if o != f or len(recs) != count:
            raise ValueError("index size mismatch")
        recs.sort(key=lambda r: r[0])
        return magic[3], flag, check, buf[-1], recs

    @classmethod
    def parse(cls, buf: bytes) -> "Baf":
        version, flag, check, filler, recs = cls.read_index(buf)
        return cls(version, [Entry(h, bytes(buf[off:off + size])) for off, size, h in recs], flag, check, filler)

    @classmethod
    def load(cls, path: Path) -> "Baf":
        return cls.parse(Path(path).read_bytes())

    def build(self) -> bytes:
        out = bytearray()
        recs = []
        for e in self.entries:
            off = len(out)
            out += e.data
            out += b"\0" * (-len(out) % ALIGN)
            recs.append((off, len(e.data), e.hash))
        buckets: list[list[tuple[int, int, int]]] = [[] for _ in range(256)]
        for r in recs:
            buckets[r[2] & 0xFF].append(r)
        index = bytearray()
        for b in buckets:
            b.sort(key=lambda r: r[2])
            index += struct.pack("<I", len(b))
            for r in b:
                index += struct.pack("<III", *r)
        end = len(out) + len(index) + 12
        end += -end % ALIGN + ALIGN
        out += b"\0" * (end - 12 - len(index) - len(out))
        out += index
        out += struct.pack("<4sII", b"baf" + bytes([self.version]), len(index), len(recs))
        out += struct.pack("<III", end, self.flag, self.check)
        out += bytes([self.filler]) * (end + ALIGN - len(out))
        return bytes(out)


class MappedBaf:
    """Reads entries of a large archive (SOLData.baf is 800 MB) on demand."""

    def __init__(self, path: Path):
        self._file = open(path, "rb")
        self.data = mmap.mmap(self._file.fileno(), 0, access=mmap.ACCESS_READ)
        self.version, self.flag, self.check, self.filler, self.records = Baf.read_index(self.data)
        self._by_hash = {h: (off, size) for off, size, h in self.records}

    def __contains__(self, key: str | int) -> bool:
        return (key if isinstance(key, int) else name_hash(key)) in self._by_hash

    def get(self, key: str | int) -> bytes:
        off, size = self._by_hash[key if isinstance(key, int) else name_hash(key)]
        return bytes(self.data[off:off + size])

    def close(self) -> None:
        self.data.close()
        self._file.close()
