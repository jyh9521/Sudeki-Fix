"""Tagged data files: items.items, character.abilities, CombatGlobals.dat and
other entries written by the game's serializer.

A node is ``u32 size`` (counting the whole node), a NUL-terminated ASCII
name, then either child nodes or, when bit 31 of the size is set, a value of
``size - 4 - len(name) - 1`` bytes. A file is a list of nodes. Strings are
stored as a ``length`` value followed by a ``string`` value without NUL.
The value types are not written down; ``guess`` shows a value as an integer,
a float or text, and ``raw`` keeps the bytes so that a file can be rebuilt
byte for byte.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field

LEAF = 0x80000000


@dataclass
class Node:
    name: str
    value: bytes | None = None  # leaves
    children: list["Node"] = field(default_factory=list)

    def find(self, name: str) -> "Node | None":
        return next((c for c in self.children if c.name == name), None)


def looks_tagged(b: bytes) -> bool:
    if len(b) < 8:
        return False
    (size,) = struct.unpack_from("<I", b, 0)
    end = b.find(b"\0", 4, 4 + 128)
    return 4 + 1 < (size & ~LEAF) and end > 4 and all(0x20 <= c < 0x7F for c in b[4:end])


def parse(b: bytes, start: int = 0, stop: int | None = None) -> list[Node]:
    stop = len(b) if stop is None else stop
    out = []
    o = start
    while o < stop:
        (size,) = struct.unpack_from("<I", b, o)
        leaf = bool(size & LEAF)
        size &= ~LEAF
        end = b.index(b"\0", o + 4)
        name = b[o + 4:end].decode("latin-1")
        if size < end + 1 - o or o + size > stop:
            raise ValueError(f"node {name!r} at {o:#x}: bad size {size:#x}")
        if leaf:
            out.append(Node(name, bytes(b[end + 1:o + size])))
        else:
            out.append(Node(name, None, parse(b, end + 1, o + size)))
        o += size
    return out


def build(nodes: list[Node]) -> bytes:
    out = bytearray()
    for n in nodes:
        name = n.name.encode("latin-1") + b"\0"
        body = n.value if n.value is not None else build(n.children)
        size = 4 + len(name) + len(body)
        out += struct.pack("<I", size | (LEAF if n.value is not None else 0)) + name + body
    return bytes(out)


def _f32(v: bytes) -> float:
    """The shortest decimal that gives the same 32-bit float back."""
    (f,) = struct.unpack("<f", v)
    for p in range(1, 18):
        g = float(f"{f:.{p}g}")
        try:
            if struct.pack("<f", g) == v:
                return g
        except OverflowError:
            pass
    return f


def _floats(nodes: list[Node], parent: str = "", out: set | None = None) -> set:
    """(parent, name) of 4-byte values that are floats somewhere in the file,
    so that a 0 there is shown as 0.0 too."""
    out = set() if out is None else out
    for n in nodes:
        if n.value is None:
            _floats(n.children, n.name, out)
        elif len(n.value) == 4 and "f32" in _typed(n.name, n.value):
            out.add((parent, n.name))
    return out


def _typed(name: str, v: bytes, is_float: bool = False) -> dict:
    """A leaf as JSON. The type is a guess from the size and the name; any
    type writes back the same bytes."""
    if len(v) == 1:
        return {"name": name, "u8": v[0]}
    if len(v) == 2:
        return {"name": name, "i16": struct.unpack("<h", v)[0]}
    if len(v) == 4:
        (i,) = struct.unpack("<i", v)
        if name.endswith("ResourceHash") or name.endswith("Hash"):
            return {"name": name, "hash": f"{i & 0xFFFFFFFF:08x}"}
        f = _f32(v)
        if is_float and i == 0:
            return {"name": name, "f32": 0.0}
        if -0x100000 < i < 0x100000 or not (f == f and 1e-6 < abs(f) < 1e7):
            return {"name": name, "i32": i}
        return {"name": name, "f32": f}
    return {"name": name, "hex": v.hex()}


def _is_text(n: Node) -> bool:
    k = n.children
    if n.value is not None or len(k) != 2 or k[0].name != "length" or k[1].name != "string":
        return False
    if k[0].value is None or len(k[0].value) != 4 or k[1].value is None or not k[1].value.endswith(b"\0"):
        return False
    return struct.unpack("<I", k[0].value)[0] == len(k[1].value) and b"\0" not in k[1].value[:-1]


def to_json(nodes: list[Node], floats: set | None = None, parent: str = "") -> list:
    """Editable form: containers {"name", "items"}, texts {"name", "text"}
    (the length is worked out again), values {"name", <type>: value}."""
    floats = _floats(nodes) if floats is None else floats
    out = []
    for n in nodes:
        if _is_text(n):
            out.append({"name": n.name, "text": n.children[1].value[:-1].decode("latin-1")})
        elif n.value is None:
            out.append({"name": n.name, "items": to_json(n.children, floats, n.name)})
        else:
            out.append(_typed(n.name, n.value, (parent, n.name) in floats))
    return out


def from_json(items: list) -> list[Node]:
    out = []
    for d in items:
        name = d["name"]
        if "items" in d:
            out.append(Node(name, None, from_json(d["items"])))
        elif "text" in d:
            s = d["text"].encode("latin-1") + b"\0"
            out.append(Node(name, None, [Node("length", struct.pack("<I", len(s))), Node("string", s)]))
        elif "u8" in d:
            out.append(Node(name, bytes([d["u8"] & 0xFF])))
        elif "i16" in d:
            out.append(Node(name, struct.pack("<h", d["i16"])))
        elif "i32" in d:
            out.append(Node(name, struct.pack("<i", d["i32"])))
        elif "f32" in d:
            out.append(Node(name, struct.pack("<f", d["f32"])))
        elif "hash" in d:
            out.append(Node(name, struct.pack("<I", int(d["hash"], 16))))
        elif "hex" in d:
            out.append(Node(name, bytes.fromhex(d["hex"])))
        else:
            raise ValueError(f"{name}: no value")
    return out
