"""``.SQX`` textures.

Pixels of all mip levels come first, largest level first, then (format 0x0b)
a palette of 256 BGRA colours. The entry is padded to 0x800 and its last u32
describes the texture: bits 0-7 0x23, 8-15 format, 16-19 mip levels, 20-23
and 24-27 log2 of width and height.

Formats found in SOLData.baf (count of textures):

====  =====  =========================================
0x0c   3903  DXT1 (4x4 blocks of 8 bytes)
0x0b   1860  256 colours, palette after the pixels
0x0f   1328  DXT5 (4x4 blocks of 16 bytes)
0x06     63  BGRA, 8 bits each
0x07     48  BGRX (the fourth byte is not used as alpha)
0x00     20  unknown, not supported
====  =====  =========================================
"""
from __future__ import annotations

import struct

import numpy as np

PALETTE, BGRA, BGRX, DXT1, DXT5 = 0x0B, 0x06, 0x07, 0x0C, 0x0F
NAMES = {PALETTE: "palette", BGRA: "BGRA", BGRX: "BGRX", DXT1: "DXT1", DXT5: "DXT5"}


def describe(data: bytes) -> tuple[int, int, int, int] | None:
    """(format, width, height, mips) if the data looks like a texture."""
    if len(data) < 4:
        return None
    return describe_word(len(data), struct.unpack_from("<I", data, len(data) - 4)[0])


def describe_word(size: int, w: int) -> tuple[int, int, int, int] | None:
    """The same from the size of an entry and its last u32."""
    if size < 0x800 or size % 0x800:
        return None
    if w & 0xFF != 0x23 or w >> 28:
        return None
    mips = w >> 16 & 15
    if not mips:
        return None
    return w >> 8 & 0xFF, 1 << (w >> 20 & 15), 1 << (w >> 24 & 15), mips


def _level_size(fmt: int, w: int, h: int) -> int:
    if fmt in (DXT1, DXT5):
        return ((w + 3) // 4) * ((h + 3) // 4) * (8 if fmt == DXT1 else 16)
    return w * h * (1 if fmt == PALETTE else 4)


# ------------------------------------------------------------------ DXT
def _rgb565(c: np.ndarray) -> np.ndarray:
    c = c.astype(np.uint32)
    r, g, b = c >> 11 & 31, c >> 5 & 63, c & 31
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.int32)


def _blocks(rgba: np.ndarray) -> tuple[np.ndarray, int, int]:
    """(n, 16, 4) blocks of a picture padded to multiples of 4."""
    h, w = rgba.shape[:2]
    bh, bw = (h + 3) // 4, (w + 3) // 4
    pad = np.zeros((bh * 4, bw * 4, 4), np.uint8)
    pad[:h, :w] = rgba
    pad[:h, w:] = rgba[:, -1:]  # repeat the edge into the padding
    pad[h:] = pad[h - 1:h]
    return pad.reshape(bh, 4, bw, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4), bh, bw


def _unblocks(px: np.ndarray, bh: int, bw: int, h: int, w: int) -> np.ndarray:
    return px.reshape(bh, bw, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(bh * 4, bw * 4, 4)[:h, :w]


def _decode_colour(raw: np.ndarray, dxt1: bool) -> np.ndarray:
    c0 = raw[:, 0].astype(np.uint32) | raw[:, 1].astype(np.uint32) << 8
    c1 = raw[:, 2].astype(np.uint32) | raw[:, 3].astype(np.uint32) << 8
    bits = raw[:, 4].astype(np.uint32) | raw[:, 5].astype(np.uint32) << 8 | raw[:, 6].astype(np.uint32) << 16 | raw[:, 7].astype(np.uint32) << 24
    a, b = _rgb565(c0), _rgb565(c1)
    four = (c0 > c1) | (not dxt1)
    pal = np.empty((len(raw), 4, 4), np.int32)
    pal[:, 0, :3], pal[:, 1, :3] = a, b
    pal[:, 2, :3] = np.where(four[:, None], (2 * a + b) // 3, (a + b) // 2)
    pal[:, 3, :3] = np.where(four[:, None], (a + 2 * b) // 3, 0)
    pal[:, :, 3] = 255
    pal[:, 3, 3] = np.where(four, 255, 0)
    idx = (bits[:, None] >> (2 * np.arange(16, dtype=np.uint32))) & 3
    return np.take_along_axis(pal, idx[:, :, None].astype(np.int64).repeat(4, 2), 1).astype(np.uint8)


def _decode_alpha(raw: np.ndarray) -> np.ndarray:
    a0, a1 = raw[:, 0].astype(np.int32), raw[:, 1].astype(np.int32)
    bits = np.zeros(len(raw), np.uint64)
    for i in range(6):
        bits |= raw[:, 2 + i].astype(np.uint64) << np.uint64(8 * i)
    k = np.arange(8)
    eight = (a0 > a1)[:, None]
    lerp8 = ((7 - k[None, 1:7]) * a0[:, None] + k[None, 1:7] * a1[:, None]) // 7
    lerp6 = ((5 - k[None, 1:5]) * a0[:, None] + k[None, 1:5] * a1[:, None]) // 5
    pal = np.empty((len(raw), 8), np.int32)
    pal[:, 0], pal[:, 1] = a0, a1
    pal[:, 2:8] = np.where(eight, lerp8, np.concatenate([lerp6, np.zeros((len(raw), 1), np.int32), np.full((len(raw), 1), 255)], 1))
    idx = (bits[:, None] >> (np.uint64(3) * np.arange(16, dtype=np.uint64))) & np.uint64(7)
    return np.take_along_axis(pal, idx.astype(np.int64), 1).astype(np.uint8)


def _encode_colour(px: np.ndarray, dxt1: bool) -> np.ndarray:
    rgb = px[:, :, :3].astype(np.int32)
    clear = (px[:, :, 3] < 128) if dxt1 else np.zeros(px.shape[:2], bool)
    weight = (~clear)[:, :, None]
    big = np.where(weight, rgb, -1).max(1)
    small = np.where(weight, rgb, 256).min(1)
    empty = clear.all(1)
    big[empty], small[empty] = 0, 0
    # inset the box a little, as common encoders do
    inset = (big - small) // 16
    big, small = np.clip(big - inset, 0, 255), np.clip(small + inset, 0, 255)

    def to565(c):
        return (c[:, 0] >> 3) << 11 | (c[:, 1] >> 2) << 5 | (c[:, 2] >> 3)

    c0, c1 = to565(big).astype(np.uint32), to565(small).astype(np.uint32)
    punch = clear.any(1)
    # four colours need c0 > c1; three colours and transparency need c0 <= c1
    swap = np.where(punch, c0 > c1, c0 < c1)
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    # c0 == c1 decodes as three colours; ties pick index 0, which is right
    four = ~punch & (c0 != c1)
    raw = np.zeros((len(px), 8), np.uint8)
    raw[:, 0], raw[:, 1], raw[:, 2], raw[:, 3] = c0 & 255, c0 >> 8, c1 & 255, c1 >> 8
    a, b = _rgb565(c0), _rgb565(c1)
    pal = np.empty((len(px), 4, 3), np.int32)
    pal[:, 0], pal[:, 1] = a, b
    pal[:, 2] = np.where(four[:, None], (2 * a + b) // 3, (a + b) // 2)
    pal[:, 3] = np.where(four[:, None], (a + 2 * b) // 3, 0)
    d = ((rgb[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(3)
    d[:, :, 3] = np.where(four[:, None], d[:, :, 3], 1 << 30)
    idx = d.argmin(2).astype(np.uint32)
    idx = np.where(clear, 3, idx)
    bits = (idx << (2 * np.arange(16, dtype=np.uint32))).sum(1).astype(np.uint32)
    for i in range(4):
        raw[:, 4 + i] = bits >> (8 * i) & 255
    return raw


def _encode_alpha(px: np.ndarray) -> np.ndarray:
    a = px[:, :, 3].astype(np.int32)
    a0, a1 = a.max(1), a.min(1)
    k = np.arange(8)
    pal = np.empty((len(px), 8), np.int32)
    pal[:, 0], pal[:, 1] = a0, a1
    pal[:, 2:] = ((7 - k[None, 1:7]) * a0[:, None] + k[None, 1:7] * a1[:, None]) // 7
    idx = np.abs(a[:, :, None] - pal[:, None, :]).argmin(2).astype(np.uint64)
    idx = np.where((a0 == a1)[:, None], np.uint64(0), idx)
    bits = (idx << (np.uint64(3) * np.arange(16, dtype=np.uint64))).sum(1, dtype=np.uint64)
    raw = np.zeros((len(px), 8), np.uint8)
    raw[:, 0], raw[:, 1] = a0, a1
    for i in range(6):
        raw[:, 2 + i] = (bits >> np.uint64(8 * i)) & np.uint64(255)
    return raw


# --------------------------------------------------------------- texture
class Sqx:
    def __init__(self, data: bytes):
        info = describe(data)
        if info is None:
            raise ValueError("not a texture")
        self.data = bytearray(data)
        self.format, self.width, self.height, self.mips = info
        if self.format not in NAMES:
            raise ValueError(f"texture format {self.format:#x} is not supported")
        self.levels = []  # (offset, width, height)
        o = 0
        for i in range(self.mips):
            w, h = max(1, self.width >> i), max(1, self.height >> i)
            self.levels.append((o, w, h))
            o += _level_size(self.format, w, h)
        self.palette_offset = o
        if o + (1024 if self.format == PALETTE else 0) + 4 > len(data):
            raise ValueError("texture data is too short")

    def _palette(self) -> np.ndarray:
        p = np.frombuffer(bytes(self.data[self.palette_offset:self.palette_offset + 1024]), np.uint8)
        return p.reshape(256, 4)[:, [2, 1, 0, 3]]

    def pixels(self, level: int = 0) -> np.ndarray:
        """RGBA array (height, width, 4)."""
        o, w, h = self.levels[level]
        raw = np.frombuffer(bytes(self.data[o:o + _level_size(self.format, w, h)]), np.uint8)
        if self.format == PALETTE:
            return self._palette()[raw].reshape(h, w, 4)
        if self.format in (BGRA, BGRX):
            px = raw.reshape(h, w, 4)[:, :, [2, 1, 0, 3]].copy()
            if self.format == BGRX:
                px[:, :, 3] = 255
            return px
        bh, bw = (h + 3) // 4, (w + 3) // 4
        if self.format == DXT1:
            px = _decode_colour(raw.reshape(-1, 8), True)
        else:
            blocks = raw.reshape(-1, 16)
            px = _decode_colour(blocks[:, 8:], False)
            px[:, :, 3] = _decode_alpha(blocks[:, :8])
        return _unblocks(px, bh, bw, h, w)

    def _store(self, level: int, rgba: np.ndarray) -> None:
        o, w, h = self.levels[level]
        n = _level_size(self.format, w, h)
        if self.format in (BGRA, BGRX):
            self.data[o:o + n] = rgba[:, :, [2, 1, 0, 3]].tobytes()
            return
        if self.format in (DXT1, DXT5):
            px, _bh, _bw = _blocks(rgba)
            if self.format == DXT1:
                raw = _encode_colour(px, True)
            else:
                raw = np.concatenate([_encode_alpha(px), _encode_colour(px, False)], 1)
            self.data[o:o + n] = raw.tobytes()
            return
        raw = np.frombuffer(bytes(self.data[o:o + n]), np.uint8).reshape(h, w).copy()
        changed = (self.pixels(level) != rgba).any(axis=2)
        if changed.any():
            pal = self._palette().astype(np.int32)
            px = rgba[changed].astype(np.int32)
            a = px[:, None, 3:] / 255.0
            d = ((px[:, None, :3] * a - pal[None, :, :3] * (pal[None, :, 3:] / 255.0)) ** 2).sum(2)
            d += 3 * (px[:, None, 3] - pal[None, :, 3]) ** 2
            raw[changed] = d.argmin(1)
        self.data[o:o + n] = raw.tobytes()

    def replace(self, rgba: np.ndarray) -> None:
        """Store a new picture of the same size and rebuild every mip level.
        A palette texture keeps its palette (colours are matched to it). The
        same picture as before leaves the texture unchanged."""
        if rgba.shape != (self.height, self.width, 4):
            raise ValueError(f"picture is {rgba.shape[1]}x{rgba.shape[0]}, texture is {self.width}x{self.height}")
        if np.array_equal(self.pixels(0), rgba):
            return  # unchanged: keep the file as it is
        self._store(0, rgba)
        level = rgba.astype(np.float64)
        level[:, :, :3] *= level[:, :, 3:] / 255.0
        for i in range(1, self.mips):
            h, w = level.shape[:2]
            if h > 1 and w > 1:
                level = level.reshape(h // 2, 2, w // 2, 2, 4).mean(axis=(1, 3))
            elif h > 1:
                level = level.reshape(h // 2, 2, w, 4).mean(axis=1)
            elif w > 1:
                level = level.reshape(h, w // 2, 2, 4).mean(axis=2)
            a = level[:, :, 3:]
            colour = np.divide(level[:, :, :3] * 255.0, a, out=np.zeros_like(level[:, :, :3]), where=a > 0)
            self._store(i, np.clip(np.rint(np.concatenate([colour, a], axis=2)), 0, 255).astype(np.uint8))

    def build(self) -> bytes:
        return bytes(self.data)
