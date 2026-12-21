"""Text containers: Strings.N.dat, UIStringData*.mao, speech.N.sf (CSSF) and
the keyed UI table (entry #80b93434 in Fonts.baf).

speech.N.sf exists once per language. Checked on the GOG files by their
text: 1 English, 2 Japanese, 3 German, 4 French, 5 Spanish, 6 Italian,
7 Russian. SOLData.baf holds Strings.1.dat to Strings.6.dat.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass


# ---------------------------------------------------------------- Strings.N.dat
@dataclass
class StringBank:
    """``Strings.N.dat``: u16 version, u16 group count, group table, groups.

    Group table record: ``u16 gid, u16 count, u32 offset, u32 size``.
    A group is ``count`` records ``(u16 id, u16 chars, u32 byte offset)``
    followed by NUL-terminated UTF-16LE strings; offsets count from the end
    of the record table.
    """

    version: int
    groups: list[tuple[int, list[tuple[int, str]]]]

    @classmethod
    def parse(cls, b: bytes) -> "StringBank":
        ver, n = struct.unpack_from("<HH", b, 0)
        groups = []
        for i in range(n):
            gid, cnt, off, _size = struct.unpack_from("<HHII", b, 4 + 12 * i)
            items = []
            base = off + 8 * cnt
            for j in range(cnt):
                sid, ln, so = struct.unpack_from("<HHI", b, off + 8 * j)
                items.append((sid, b[base + so:base + so + 2 * ln].decode("utf-16le")))
            groups.append((gid, items))
        return cls(ver, groups)

    def items(self):
        for gid, items in self.groups:
            for sid, text in items:
                yield gid, sid, text

    def replace(self, tr: dict[tuple[int, int], str]) -> int:
        n = 0
        for gi, (gid, items) in enumerate(self.groups):
            for k, (sid, text) in enumerate(items):
                if (gid, sid) in tr:
                    items[k] = (sid, tr[(gid, sid)])
                    n += 1
        return n

    def build(self) -> bytes:
        head = struct.pack("<HH", self.version, len(self.groups))
        table = bytearray()
        body = bytearray()
        off = len(head) + 12 * len(self.groups)
        for gid, items in self.groups:
            recs = bytearray()
            strs = bytearray()
            for sid, text in items:
                enc = text.encode("utf-16le")
                if len(enc) // 2 > 0xFFFF:
                    raise ValueError(f"string {gid}/{sid} too long")
                recs += struct.pack("<HHI", sid, len(enc) // 2, len(strs))
                strs += enc + b"\0\0"
            g = recs + strs
            table += struct.pack("<HHII", gid, len(items), off + len(body), len(g))
            body += g
        return bytes(head + table + body)


# ------------------------------------------------------------ UIStringData*.mao
@dataclass
class UiStrings:
    """``UIStringData*.mao``: u16 version, u16 count, then per string
    ``u16 chars`` + UTF-16LE + u16 0."""

    version: int
    strings: list[str]

    @classmethod
    def parse(cls, b: bytes) -> "UiStrings":
        ver, n = struct.unpack_from("<HH", b, 0)
        o = 4
        out = []
        for _ in range(n):
            (ln,) = struct.unpack_from("<H", b, o)
            out.append(b[o + 2:o + 2 + 2 * ln].decode("utf-16le"))
            o += 2 + 2 * ln + 2
        if o != len(b):
            raise ValueError("trailing bytes in mao")
        return cls(ver, out)

    def build(self) -> bytes:
        out = bytearray(struct.pack("<HH", self.version, len(self.strings)))
        for s in self.strings:
            enc = s.encode("utf-16le")
            out += struct.pack("<H", len(enc) // 2) + enc + b"\0\0"
        return bytes(out)


# ----------------------------------------------------------------- speech.N.sf
def _valid_line(s: str) -> bool:
    # U+2019 occurs in the English text; FF01-FF5E are full-width forms
    # used by the Chinese translation
    return bool(s) and all(0x20 <= ord(c) < 0xD800 or c == "’" or 0xFF01 <= ord(c) <= 0xFF5E for c in s)


def split_speech_block(b: bytes) -> tuple[list[str], bytes]:
    """Split a CSSF block into its leading text lines and the binary tail.

    A block starts with 1-7 length-prefixed UTF-16LE lines (the spoken line
    and any reply choices). The tail is identical across language files
    whose text lengths differ, so lines may be rewritten with new lengths.
    """
    p = 0
    lines = []
    while p + 2 <= len(b):
        (ln,) = struct.unpack_from("<H", b, p)
        if ln == 0 or p + 2 + 2 * ln > len(b):
            break
        try:
            s = b[p + 2:p + 2 + 2 * ln].decode("utf-16le")
        except UnicodeDecodeError:
            break
        if not _valid_line(s):
            break
        lines.append(s)
        p += 2 + 2 * ln
    return lines, b[p:]


@dataclass
class SpeechFile:
    """``speech.N.sf``: 'CSSF', u16 version, u16 count, records
    ``(u16 id, u32 offset, u32 size)``, then contiguous blocks."""

    version: int
    blocks: list[tuple[int, list[str], bytes]]

    @classmethod
    def parse(cls, b: bytes) -> "SpeechFile":
        if b[:4] != b"CSSF":
            raise ValueError("not CSSF")
        ver, n = struct.unpack_from("<HH", b, 4)
        blocks = []
        for k in range(n):
            bid, off, size = struct.unpack_from("<HII", b, 8 + 10 * k)
            lines, tail = split_speech_block(b[off:off + size])
            blocks.append((bid, lines, tail))
        return cls(ver, blocks)

    def items(self):
        for bid, lines, _tail in self.blocks:
            for i, s in enumerate(lines):
                yield bid, i, s

    def replace(self, tr: dict[tuple[int, int], str]) -> int:
        n = 0
        for bid, lines, _tail in self.blocks:
            for i in range(len(lines)):
                if (bid, i) in tr:
                    new = tr[(bid, i)]
                    if not new:
                        raise ValueError(f"speech {bid}/{i}: empty line would end the text prefix")
                    lines[i] = new
                    n += 1
        return n

    def build(self) -> bytes:
        head = bytearray(b"CSSF" + struct.pack("<HH", self.version, len(self.blocks)))
        data = bytearray()
        base = len(head) + 10 * len(self.blocks)
        for bid, lines, tail in self.blocks:
            blk = bytearray()
            for s in lines:
                enc = s.encode("utf-16le")
                blk += struct.pack("<H", len(enc) // 2) + enc
            blk += tail
            head += struct.pack("<HII", bid, base + len(data), len(blk))
            data += blk
        return bytes(head + data)


# ------------------------------------------------- multi-language UI table
@dataclass
class UiTable:
    """Keyed UI texts in all languages (entry hash 0x80B93434).

    ``u16 version, u16 languages, u16 count``; per item ``u16 flag,
    u16 key length, key (ASCII)`` and per language ``u16 chars`` + UTF-16LE.
    Language 0 is English.
    """

    version: int
    languages: int
    items: list[tuple[int, str, list[str]]]

    @classmethod
    def parse(cls, b: bytes) -> "UiTable":
        ver, nl, n = struct.unpack_from("<3H", b, 0)
        p = 6
        items = []
        for _ in range(n):
            flag, k = struct.unpack_from("<HH", b, p)
            key = b[p + 4:p + 4 + k].decode("ascii")
            p += 4 + k
            row = []
            for _ in range(nl):
                (c,) = struct.unpack_from("<H", b, p)
                row.append(b[p + 2:p + 2 + 2 * c].decode("utf-16le"))
                p += 2 + 2 * c
            items.append((flag, key, row))
        if p != len(b):
            raise ValueError("trailing bytes in UI table")
        if len({k for _, k, _ in items}) != len(items):
            raise ValueError("duplicate key in UI table")
        return cls(ver, nl, items)

    def build(self) -> bytes:
        out = bytearray(struct.pack("<3H", self.version, self.languages, len(self.items)))
        for flag, key, row in self.items:
            out += struct.pack("<HH", flag, len(key)) + key.encode("ascii")
            for s in row:
                enc = s.encode("utf-16le")
                out += struct.pack("<H", len(enc) // 2) + enc
        return bytes(out)
