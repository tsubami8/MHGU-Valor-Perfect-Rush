"""Read only skeletal tracks from the installed Sunbreak Sword and Shield bank."""
from pathlib import Path
import json
import struct
import sys
import types

HERE = Path(__file__).resolve().parent
RE = HERE / 'vendor/REasy'
sys.path.insert(0, str(HERE / 'vendor/mhw_anim_tools'))
def module(name, file, **symbols):
    """Load the data-only REasy modules on CPython 3.14 (upstream uses 3.15 lazy imports)."""
    obj = types.ModuleType(name)
    obj.__file__ = str(file)
    obj.__dict__.update(symbols)
    sys.modules[name] = obj
    code = "\n".join(line for line in file.read_text(encoding="utf8").splitlines() if not line.startswith("lazy "))
    exec(compile(code, str(file), "exec"), obj.__dict__)
    return obj


directory = RE / "file_handlers/motion"
codec = module("layout_codec", RE / "file_handlers/layout_codec.py", resource_path=lambda path, required: RE/path)
errors = module("motdata.errors", directory/"errors.py")
rules = module("motdata.rules", directory/"rules.py", RecordCodec=codec.RecordCodec, merged=codec.merged,
               load_table=codec.load_table)
model = module("motdata.model", directory/"model.py")
keys = module("motdata.keys", directory/"keys.py")
decode = module("motdata.decode", directory/"decode.py")


def rise_bank(file):
    b = file.read_bytes()
    reader = decode._ListReader(b)
    h = reader.header
    rows = reader.profile.records["row"].decode_table(b, h["rows"], h["count"])
    motions = {}
    skeleton = None
    for row, ptr in zip(rows, reader._pointers(h["motions"], h["count"])):
        if not ptr or b[ptr+4:ptr+8] != b"mot ":
            continue
        r = decode._MotReader(b, ptr, rules.mot_profile(struct.unpack_from("<I", b, ptr)[0]), False)
        if r.header["skeleton"] and not r.header["master_size"]:
            skeleton = r._skeleton(r.header["skeleton"], r.header["joint_count"])
        motions[row["motion_id"]] = r
    return motions, skeleton
