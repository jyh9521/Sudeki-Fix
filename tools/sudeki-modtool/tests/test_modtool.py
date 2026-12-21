"""Offline checks of sudeki-modtool.

    python tests/test_modtool.py [<game folder>]

Without the game folder only the self-made data is checked. With it, the
original archives and text files must come out byte for byte the same after
unpacking and packing / exporting and importing.
"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from sudeki_modtool.baf import Baf, MappedBaf, entry_hash, name_hash  # noqa: E402
from sudeki_modtool.cli import main  # noqa: E402
from sudeki_modtool.sqx import DXT1, DXT5, Sqx  # noqa: E402
from sudeki_modtool.texts import SpeechFile, StringBank, UiStrings, UiTable  # noqa: E402

checks = failed = 0


def check(ok: bool, what: str) -> None:
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print("FAIL", what)


def run(*args: str) -> None:
    main([str(a) for a in args])


def texture(fmt: int, w: int, h: int, mips: int) -> bytes:
    size = 0
    for i in range(mips):
        lw, lh = max(1, w >> i), max(1, h >> i)
        size += ((lw + 3) // 4) * ((lh + 3) // 4) * (8 if fmt == DXT1 else 16)
    size += 4
    size += -size % 0x800
    word = 0x23 | fmt << 8 | mips << 16 | (w.bit_length() - 1) << 20 | (h.bit_length() - 1) << 24
    return bytes(size - 4) + word.to_bytes(4, "little")


def self_made(tmp: Path) -> None:
    # hashes, as the game and SudekiFix compute them
    check(name_hash("Strings.1.dat") == 0xFD092E42, "name hash")
    check(entry_hash("#80b93434.dat") == 0x80B93434 and entry_hash("#80B93434") == 0x80B93434, "hash file names")
    # pack, unpack, pack again
    src = tmp / "src"
    src.mkdir(parents=True)
    (src / "Text.dat").write_bytes(b"text")
    (src / "#12345678.bin").write_bytes(b"x" * 5000)
    run("pack", src, tmp / "a.baf")
    a = Baf.load(tmp / "a.baf")
    check(a.get("TEXT.DAT") == b"text" and a.get(0x12345678) == b"x" * 5000, "pack")
    run("unpack", tmp / "a.baf", tmp / "out", "--names", "none")
    check({p.name for p in (tmp / "out").iterdir()} == {f"#{name_hash('Text.dat'):08x}", "#12345678"}, "unpack names")
    run("pack", tmp / "out", tmp / "b.baf", "--base", tmp / "a.baf")
    check((tmp / "a.baf").read_bytes() == (tmp / "b.baf").read_bytes(), "pack onto the original gives the same bytes")
    # DXT textures: a picture survives encoding and decoding closely
    rng = np.random.default_rng(1)
    y, x = np.mgrid[0:64, 0:128]
    pic = np.stack([x * 2, y * 4, (x + y) % 256, np.where(x < 64, 255, y * 4)], -1).astype(np.uint8)
    pic[:8, :8] = rng.integers(0, 256, (8, 8, 4))
    for fmt in (DXT1, DXT5):
        t = Sqx(texture(fmt, 128, 64, 4))
        p = pic.copy()
        if fmt == DXT1:
            p[:, :, 3] = np.where(p[:, :, 3] < 128, 0, 255)
        t.replace(p)
        back = Sqx(t.build()).pixels()
        seen = p[8:, 8:, 3:] > 0  # colour of invisible pixels does not matter
        err = (np.abs(back[8:, 8:].astype(int) - p[8:, 8:].astype(int)) * np.concatenate([seen] * 3 + [np.ones_like(seen)], 2)).mean()
        check(err < 6, f"DXT {fmt:#x} round trip error {err:.2f}")
        check(back.shape == (64, 128, 4) and Sqx(t.build()).pixels(3).shape == (8, 16, 4), "DXT mip levels")


def with_game(game: Path, tmp: Path) -> None:
    tmp.mkdir(parents=True)
    for name in ("controller.baf", "Fonts.baf"):
        data = (game / name).read_bytes()
        check(Baf.parse(data).build() == data, f"{name} rebuilt byte for byte")
        out = tmp / name.replace(".", "_")
        run("unpack", game / name, out)
        run("pack", out, tmp / name, "--base", game / name)
        check((tmp / name).read_bytes() == data, f"{name} unpacked and packed byte for byte")
    fonts = Baf.load(game / "Fonts.baf")
    sol = MappedBaf(game / "SOLData.baf")
    files = {
        "strings": ("Strings.1.dat", fonts.get("Strings.1.dat"), StringBank),
        "uitable": ("ui.bin", fonts.get(0x80B93434), UiTable),
        "mao": ("UIStringDataENG.mao", sol.get("UIStringDataENG.mao"), UiStrings),
        "speech": ("speech.1.sf", (game / "sound/Speech/speech.1.sf").read_bytes(), SpeechFile),
    }
    for kind, (fname, data, cls) in files.items():
        check(cls.parse(data).build() == data, f"{fname} parsed and built byte for byte")
        (tmp / fname).write_bytes(data)
        run(f"{kind}-export", tmp / fname, tmp / f"{fname}.json")
        run(f"{kind}-import", tmp / fname, tmp / f"{fname}.json", tmp / f"{fname}.new")
        check((tmp / f"{fname}.new").read_bytes() == data, f"{fname} exported and imported byte for byte")
    # tagged data (stats, items, levels) through JSON
    for name in ("items.items", "character.abilities", "CombatGlobals.dat", "MON_Grotesque.sol", "PC_TAL.sol",
                 "temple_of_mo.spawns", "MON_Grotesque.Area"):
        data = sol.get(name)
        (tmp / name).write_bytes(data)
        run("data-export", tmp / name, tmp / f"{name}.json")
        run("data-import", tmp / f"{name}.json", tmp / f"{name}.new")
        check((tmp / f"{name}.new").read_bytes() == data, f"{name} through JSON byte for byte")
    # an edited value lands where it should
    import json

    from sudeki_modtool import tagged

    items = json.loads((tmp / "MON_Grotesque.sol.json").read_text(encoding="utf-8"))

    def stat(nodes, *path):
        for n in nodes:
            if n["name"] == path[0]:
                return n if len(path) == 1 else stat(n["items"], *path[1:])

    hp = stat(items, "Group", "CStats", "HitPoints", "Number Value")
    check(hp == {"name": "Number Value", "f32": 500.0}, "Grotesque has 500 hit points")
    hp["f32"] = 750.0
    (tmp / "edit.json").write_text(json.dumps(items), encoding="utf-8")
    run("data-import", tmp / "edit.json", tmp / "edit.sol")
    back = tagged.to_json(tagged.parse((tmp / "edit.sol").read_bytes()))
    check(stat(back, "Group", "CStats", "HitPoints", "Number Value")["f32"] == 750.0, "edited hit points")
    # a palette and a BGRA texture through PNG come back unchanged
    for name in ("SFE_OPTION1.SQX", "SFE_Background_Clouds1.sqx"):
        (tmp / name).write_bytes(sol.get(name))
        run("sqx2png", tmp / name, tmp / f"{name}.png")
        run("png2sqx", tmp / name, tmp / f"{name}.png", tmp / f"{name}.new")
        check((tmp / f"{name}.new").read_bytes() == sol.get(name), f"{name} through PNG unchanged")
    sol.close()


def run_all() -> int:
    with tempfile.TemporaryDirectory() as d:
        self_made(Path(d) / "self")
        if len(sys.argv) > 1:
            with_game(Path(sys.argv[1]), Path(d) / "game")
    if failed:
        print(f"{failed} of {checks} checks failed")
        return 1
    print(f"PASS modtool ({checks} checks)")
    return 0


if __name__ == "__main__":
    sys.exit(run_all())
