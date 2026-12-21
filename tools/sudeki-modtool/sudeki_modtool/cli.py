"""sudeki-modtool: list, unpack and pack .baf archives, convert textures and
text tables of Sudeki. Run ``python sudeki-modtool.py -h``."""
from __future__ import annotations

import argparse
import fnmatch
import json
import sys
from pathlib import Path

from . import names as names_mod
from .baf import Baf, MappedBaf, entry_hash, name_hash
from .texts import SpeechFile, StringBank, UiStrings, UiTable

BUNDLED_NAMES = Path(__file__).with_name("names.txt")
KINDS = {  # first bytes -> kind, for entries without a known name
    b"HOM\x05": "hom",
    b"SSBN": "xsb",
    b"DWIA": "dwia",
    b"<!--": "xml",
    b"<?xm": "xml",
    b"CSSF": "sf",
    b"\xff\xfe": "utf16 text",
}


def load_names(arg: str | None) -> dict[int, str]:
    if arg == "none":
        return {}
    path = Path(arg) if arg else BUNDLED_NAMES
    return names_mod.load(path) if path.exists() else {}


def kind(head: bytes, size: int, last: int, name: str | None) -> str:
    """Type of an entry from its name, or from its first bytes, size and last u32."""
    from .sqx import NAMES, describe_word

    info = describe_word(size, last)
    if info:
        f, w, h, _mips = info
        return f"sqx {NAMES.get(f, hex(f))} {w}x{h}"
    if name and "." in name:
        return name.rsplit(".", 1)[1].lower()
    from . import tagged

    if tagged.looks_tagged(head):
        return "data"
    return next((v for m, v in KINDS.items() if head.startswith(m)), "")


def file_name(h: int, name: str | None) -> str:
    """The name a mod uses for this entry (see docs/MODDING.md)."""
    if name and all(c not in name for c in '\\/:*?"<>|'):
        return name
    return f"#{h:08x}"


def open_archive(path: str):
    return MappedBaf(Path(path))


# ------------------------------------------------------------------- baf
def cmd_list(a) -> None:
    arc = open_archive(a.archive)
    names = load_names(a.names)
    for off, size, h in arc.records:
        n = names.get(h)
        if a.pattern and not any(fnmatch.fnmatch((n or f"#{h:08x}").lower(), p.lower()) for p in a.pattern):
            continue
        k = ""
        if not a.fast and size >= 4:
            last = int.from_bytes(arc.data[off + size - 4:off + size], "little")
            k = kind(bytes(arc.data[off:off + min(size, 256)]), size, last, n)
        print(f"#{h:08x}  {size:>10}  {k:<22} {n or ''}")
    print(f"{len(arc.records)} entries, {sum(1 for *_x, h in arc.records if h in names)} with known names", file=sys.stderr)


def cmd_unpack(a) -> None:
    arc = open_archive(a.archive)
    names = load_names(a.names)
    out = Path(a.outdir)
    out.mkdir(parents=True, exist_ok=True)
    n = 0
    for off, size, h in arc.records:
        nm = names.get(h)
        label = nm or f"#{h:08x}"
        if a.pattern and not any(fnmatch.fnmatch(label.lower(), p.lower()) for p in a.pattern):
            continue
        (out / file_name(h, nm)).write_bytes(arc.data[off:off + size])
        n += 1
    print(f"{n} entries written to {out}")


def cmd_pack(a) -> None:
    src = Path(a.dir)
    if a.base:
        arc = Baf.load(Path(a.base))
    else:
        arc = Baf()
    replaced = added = 0
    for f in sorted(p for p in src.iterdir() if p.is_file()):
        h = entry_hash(f.name)
        if arc.put(h, f.read_bytes()):
            replaced += 1
        else:
            added += 1
    _out(a.out).write_bytes(arc.build())
    print(f"{a.out}: {len(arc.entries)} entries ({replaced} replaced, {added} added)")


def cmd_hash(a) -> None:
    for n in a.names:
        print(f"#{entry_hash(n) if n.startswith('#') else name_hash(n):08x}  {n}")


def cmd_names(a) -> None:
    game = Path(a.game)
    arcs = [MappedBaf(p) for p in sorted(game.glob("*.baf"))]
    hashes = set()
    for arc in arcs:
        hashes |= {h for *_x, h in arc.records}
    cand: set[str] = set()
    cand |= names_mod.levels((game / "SUDEKI.exe").read_bytes())
    for p in [game / "SUDEKI.exe", *sorted((game / "Data").glob("*"))]:
        if p.is_file():
            cand |= names_mod.words(p.read_bytes())
    for arc in arcs:
        for off, size, _h in arc.records:
            cand |= names_mod.words(bytes(arc.data[off:off + min(size, 1 << 20)]))
    found = names_mod.find(hashes, cand)
    names_mod.save(Path(a.out), found)
    print(f"{len(found)} of {len(hashes)} names found, written to {a.out}")


# ------------------------------------------------------------------- sqx
def cmd_sqx_png(a) -> None:
    from PIL import Image

    from .sqx import NAMES, Sqx

    t = Sqx(Path(a.sqx).read_bytes())
    Image.fromarray(t.pixels(a.level), "RGBA").save(a.png)
    print(f"{a.png}: {t.width}x{t.height}, {NAMES[t.format]}, {t.mips} mip levels")


def cmd_png_sqx(a) -> None:
    import numpy as np
    from PIL import Image

    from .sqx import Sqx

    t = Sqx(Path(a.original).read_bytes())
    img = np.asarray(Image.open(a.png).convert("RGBA"))
    t.replace(img)
    _out(a.out).write_bytes(t.build())
    print(f"{a.out}: {t.width}x{t.height}, mip levels rebuilt")


# ------------------------------------------------------------------ texts
def _out(path: str) -> Path:
    p = Path(path)
    p.parent.mkdir(parents=True, exist_ok=True)
    return p


def _write_json(path: str, obj) -> None:
    _out(path).write_text(json.dumps(obj, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


def _read_json(path: str):
    return json.loads(Path(path).read_text(encoding="utf-8-sig"))


def cmd_strings_export(a) -> None:
    bank = StringBank.parse(Path(a.input).read_bytes())
    _write_json(a.json, [{"key": f"{g}/{i}", "text": t} for g, i, t in bank.items()])
    print(f"{a.json}: {sum(1 for _ in bank.items())} strings")


def cmd_strings_import(a) -> None:
    bank = StringBank.parse(Path(a.original).read_bytes())
    tr = {tuple(int(x) for x in e["key"].split("/")): e["text"] for e in _read_json(a.json)}
    n = bank.replace(tr)
    _out(a.out).write_bytes(bank.build())
    print(f"{a.out}: {n} strings replaced")


def cmd_speech_export(a) -> None:
    sf = SpeechFile.parse(Path(a.input).read_bytes())
    _write_json(a.json, [{"key": f"{b}/{i}", "text": t} for b, i, t in sf.items()])
    print(f"{a.json}: {sum(1 for _ in sf.items())} lines")


def cmd_speech_import(a) -> None:
    sf = SpeechFile.parse(Path(a.original).read_bytes())
    tr = {tuple(int(x) for x in e["key"].split("/")): e["text"] for e in _read_json(a.json)}
    n = sf.replace(tr)
    _out(a.out).write_bytes(sf.build())
    print(f"{a.out}: {n} lines replaced")


def cmd_ui_export(a) -> None:
    t = UiTable.parse(Path(a.input).read_bytes())
    _write_json(a.json, [{"key": k, "flag": f, "texts": row} for f, k, row in t.items])
    print(f"{a.json}: {len(t.items)} keys, {t.languages} languages")


def cmd_ui_import(a) -> None:
    t = UiTable.parse(Path(a.original).read_bytes())
    new = {e["key"]: e["texts"] for e in _read_json(a.json)}
    n = 0
    for i, (f, k, row) in enumerate(t.items):
        if k in new:
            if len(new[k]) != t.languages:
                raise SystemExit(f"{k}: {len(new[k])} texts, the table has {t.languages} languages")
            t.items[i] = (f, k, list(new[k]))
            n += 1
    _out(a.out).write_bytes(t.build())
    print(f"{a.out}: {n} keys replaced")


def cmd_mao_export(a) -> None:
    m = UiStrings.parse(Path(a.input).read_bytes())
    _write_json(a.json, [{"key": str(i), "text": s} for i, s in enumerate(m.strings)])
    print(f"{a.json}: {len(m.strings)} strings")


def cmd_mao_import(a) -> None:
    m = UiStrings.parse(Path(a.original).read_bytes())
    n = 0
    for e in _read_json(a.json):
        m.strings[int(e["key"])] = e["text"]
        n += 1
    _out(a.out).write_bytes(m.build())
    print(f"{a.out}: {n} strings replaced")


def cmd_tagged_export(a) -> None:
    from . import tagged

    _write_json(a.json, tagged.to_json(tagged.parse(Path(a.input).read_bytes())))
    print(f"{a.json} written")


def cmd_tagged_import(a) -> None:
    from . import tagged

    data = tagged.build(tagged.from_json(_read_json(a.json)))
    _out(a.out).write_bytes(data)
    print(f"{a.out}: {len(data)} bytes")


# ------------------------------------------------------------------- main
def main(argv: list[str] | None = None) -> int:
    for s in (sys.stdout, sys.stderr):
        if hasattr(s, "reconfigure"):
            s.reconfigure(encoding="utf-8")
    p = argparse.ArgumentParser(prog="sudeki-modtool", description="Sudeki 模组工具 / mod tool")
    sub = p.add_subparsers(dest="cmd", required=True)
    names_help = "名字表（默认自带的 names.txt；none 不用）/ names file (default: bundled; none: no names)"

    q = sub.add_parser("list", help="列出封包条目 / list the entries of an archive")
    q.add_argument("archive")
    q.add_argument("pattern", nargs="*", help="只列匹配的名字，如 *.sqx / only matching names")
    q.add_argument("--names", help=names_help)
    q.add_argument("--fast", action="store_true", help="不判断类型 / skip the type column")
    q.set_defaults(fn=cmd_list)

    q = sub.add_parser("unpack", help="解包 / write entries to a folder")
    q.add_argument("archive")
    q.add_argument("outdir")
    q.add_argument("pattern", nargs="*", help="只解匹配的条目 / only matching entries")
    q.add_argument("--names", help=names_help)
    q.set_defaults(fn=cmd_unpack)

    q = sub.add_parser("pack", help="打包 / build an archive from a folder")
    q.add_argument("dir", help="条目文件，文件名为条目名或 #哈希 / entry files named by name or #hash")
    q.add_argument("out")
    q.add_argument("--base", help="在这个封包的基础上替换和添加 / start from this archive")
    q.set_defaults(fn=cmd_pack)

    q = sub.add_parser("hash", help="条目名的哈希 / hash of entry names")
    q.add_argument("names", nargs="+")
    q.set_defaults(fn=cmd_hash)

    q = sub.add_parser("names", help="从游戏文件找回条目名 / find entry names in the game files")
    q.add_argument("game", help="游戏目录 / game folder")
    q.add_argument("out")
    q.set_defaults(fn=cmd_names)

    q = sub.add_parser("sqx2png", help="贴图转 PNG / texture to PNG")
    q.add_argument("sqx")
    q.add_argument("png")
    q.add_argument("--level", type=int, default=0, help="mip 级别 / mip level")
    q.set_defaults(fn=cmd_sqx_png)

    q = sub.add_parser("png2sqx", help="PNG 写回贴图（尺寸须相同）/ PNG into a texture of the same size")
    q.add_argument("original", help="原贴图，决定格式 / original texture, gives the format")
    q.add_argument("png")
    q.add_argument("out")
    q.set_defaults(fn=cmd_png_sqx)

    for name, what, exp, imp in (
        ("strings", "Strings.N.dat", cmd_strings_export, cmd_strings_import),
        ("speech", "speech.N.sf", cmd_speech_export, cmd_speech_import),
        ("uitable", "UI 文字表 / UI table #80b93434", cmd_ui_export, cmd_ui_import),
        ("mao", "UIStringData*.mao", cmd_mao_export, cmd_mao_import),
    ):
        q = sub.add_parser(f"{name}-export", help=f"{what} → JSON")
        q.add_argument("input")
        q.add_argument("json")
        q.set_defaults(fn=exp)
        q = sub.add_parser(f"{name}-import", help=f"JSON → {what}")
        q.add_argument("original", help="原文件 / the original file")
        q.add_argument("json")
        q.add_argument("out")
        q.set_defaults(fn=imp)

    q = sub.add_parser("data-export", help="数值数据 → JSON（.sol .items .abilities CombatGlobals.dat 等）/ tagged data → JSON")
    q.add_argument("input")
    q.add_argument("json")
    q.set_defaults(fn=cmd_tagged_export)
    q = sub.add_parser("data-import", help="JSON → 数值数据 / JSON → tagged data")
    q.add_argument("json")
    q.add_argument("out")
    q.set_defaults(fn=cmd_tagged_import)

    a = p.parse_args(argv)
    a.fn(a)
    return 0
