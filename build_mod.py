"""Build the installable Valor Perfect Rush mod from local game resources."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile
import zlib

ROOT = Path(__file__).resolve().parent
TOOLS = ROOT / "tools"
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(ROOT / "source"))
from arc import resources
import sword_trails

MOD = "ValorPerfectRushPreview"
PLUGIN = Path("romfs/nativeNX/plugins/valor_perfect_rush.nro")
ARC = Path("romfs/nativeNX/arc")
HEADERS = ("rush_flash.h", "rise_lift.h", "plunge_grip.h")
ARCHIVES = ("player/quest/w01.arc", "forge/valor_rush_cue.arc", "forge/valor_rush_gp.arc")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def find_files(directory, names):
    result = {}
    for name in names:
        paths = sorted(directory.rglob(name))
        if not paths:
            raise ValueError(f"Missing {name} under {directory}")
        if len(paths) > 1:
            raise ValueError(f"Multiple copies of {name}. Select a single extraction directory.")
        result[name] = paths[0]
    return result


def make_plugin(headers):
    data = bytearray((TOOLS / "plugin-template.bin").read_bytes())
    for field in json.loads((TOOLS / "plugin-layout.json").read_text()):
        table = (headers / field["header"]).read_text(encoding="ascii")
        match = re.search(r"\b" + field["name"] + r"\[[^=]*= \{(.*?)\};", table, re.S)
        if not match:
            raise ValueError(f"Missing plugin table {field['name']}")
        is_float = field["format"] == "f"
        numbers = re.findall(r"(-?\d+\.\d+)f" if is_float else r"\d+", match[1])
        values = list(map(float if is_float else int, numbers))
        if len(values) != field["count"]:
            raise ValueError(f"Unexpected table length for {field['name']}")
        struct.pack_into(f"<{len(values)}{field['format']}", data, field["offset"], *values)
    return data


def generate(args, stage, mod):
    import charge_cue
    import collision
    import flash
    import grip
    import motions
    from build_gp_cue import build as build_gp

    bank_name = "plw_ShortSword_100.motlist.528"
    rise = find_files(args.rise, [bank_name, *(name for name, _ in flash.TEXTURES.values())])
    world = find_files(args.world, ["w01_00.lmt", "m_body001_0000.mod3"])
    arc = args.romfs / "nativeNX/arc"
    armor = (arc / "player/com/m/001/body.arc").read_bytes()
    model, = (zlib.decompress(raw) for name, _, _, raw in resources(armor)
              if name == rb"player\mod\m\pl001\m_body001" and zlib.decompress(raw)[:4] == b"MOD\0")
    target = stage / "gu-bind.mod"
    target.write_bytes(model)
    source = mod / "source"
    motion_out = mod / ARC / ARCHIVES[0]
    bank, skeleton = motions.rise_bank(rise[bank_name])
    motions.build(bank, skeleton, arc / ARCHIVES[0], target, world["m_body001_0000.mod3"],
                  world["w01_00.lmt"], motion_out, source)
    grip.build(bank, source)
    collision.build(motion_out, arc / ARCHIVES[0], source)
    flash.build(rise, source)
    charge_cue.build(arc / "weapon", mod / ARC / ARCHIVES[1])
    build_gp(args.romfs, mod / ARC / ARCHIVES[2])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--romfs", type=Path, help="MHGU Recomp data/romfs")
    parser.add_argument("--world", type=Path, help="Extracted Iceborne resources")
    parser.add_argument("--rise", type=Path, help="Extracted Sunbreak resources")
    parser.add_argument("--upgrade-from", type=Path, help="Installed mod directory (v0.9.3 or later)")
    parser.add_argument("--out", type=Path, default=Path("ValorPerfectRush-v1.1.5.zip"))
    args = parser.parse_args()
    if args.upgrade_from and (args.world or args.rise):
        parser.error("--world and --rise are only for a fresh build.")
    if not args.upgrade_from and not all((args.romfs, args.world, args.rise)):
        parser.error("A fresh build requires --romfs, --world and --rise.")
    if args.out.exists():
        parser.error("Output already exists. Choose a new --out path.")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    manifest = json.loads((TOOLS / "release-hashes.json").read_text())
    with tempfile.TemporaryDirectory(dir=args.out.parent) as temporary:
        stage = Path(temporary)
        mod = stage / MOD
        shutil.copytree(ROOT / "source", mod / "source", ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        shutil.copyfile(ROOT / "使用说明.md", mod / "使用说明.md")
        if args.upgrade_from:
            for rel in [*(ARC / a for a in ARCHIVES), *(Path("source") / h for h in HEADERS)]:
                (mod / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(args.upgrade_from / rel, mod / rel)
        else:
            generate(args, stage, mod)
        stock = args.romfs / "nativeNX/arc" / ARCHIVES[0] if args.romfs else None
        sword_trails.build(mod / ARC / ARCHIVES[0], stock)
        (mod / PLUGIN).parent.mkdir(parents=True, exist_ok=True)
        (mod / PLUGIN).write_bytes(make_plugin(mod / "source"))
        for rel, expected in manifest.items():
            raw = (mod / rel).read_bytes()
            if isinstance(expected, dict):
                actual = {f"{n.decode()}:{k:x}": sha(zlib.decompress(v)) for n,k,_,v in resources(raw)}
            else:
                actual = sha(raw)
            if actual != expected:
                raise ValueError(f"Game data/build mismatch: {rel}")
        zip_path = stage / "result.zip"
        with ZipFile(zip_path, "w", ZIP_DEFLATED, compresslevel=9) as archive:
            for file in sorted(mod.rglob("*")):
                if file.is_file():
                    archive.write(file, file.relative_to(stage).as_posix())
        with ZipFile(zip_path) as archive:
            if archive.testzip() is not None:
                raise ValueError("Archive verification failed.")
        # Create the destination exclusively, even if another build finished meanwhile.
        with args.out.open("xb") as dest, zip_path.open("rb") as src:
            shutil.copyfileobj(src, dest)
    print(f"Verified installation package: {args.out.resolve()}")


if __name__ == "__main__":
    main()
