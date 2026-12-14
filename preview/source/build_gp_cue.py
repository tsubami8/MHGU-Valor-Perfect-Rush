"""Build the native Valor LS counter confirmation at its original amplitude."""
import argparse
import struct
import zlib
from pathlib import Path

HEADER = struct.Struct("<4sHHI")
ENTRY = struct.Struct("<64s4I")
WAVE, BANK, REQUEST = 0x79C47B59, 0x15D782FB, 0x1BCC4966


def contents(path):
    data = path.read_bytes()
    magic, version, count, _ = HEADER.unpack_from(data)
    assert (magic, version) == (b"ARC\0", 17)
    items = {}
    for i in range(count):
        name, kind, size, _, pos = ENTRY.unpack_from(data, HEADER.size + i * ENTRY.size)
        items[name.rstrip(b"\0"), kind] = zlib.decompress(data[pos:pos + size])
    return items


def build(romfs, output):
    stock = contents(romfs / "nativeNX/arc/weapon/w07/snd/mat.arc")
    native = rb"sound\se\pl\wp\swo\com\snd_wp_swo_com"
    request = stock[native, REQUEST]
    # The w07_000 event for counter success selects request 0x51. Its
    # note is 0x44; looking up a sample by the request number is incorrect.
    pts = contents(romfs / "nativeNX/arc/player/quest/w07.arc")[rb"sound\pts\pl\w07_000", 0x4541367C]
    assert struct.unpack_from("<H", pts, 0x440)[0] == 0x208
    assert struct.unpack_from("<H", pts, 0x450)[0] == 0x51
    rows = [request[52+i*132:52+(i+1)*132] for i in range(struct.unpack_from("<I", request, 8)[0])]
    row, = (bytearray(r) for r in rows if struct.unpack_from("<H", r)[0] == 0x51)
    assert row[2] == 0x44 and struct.unpack_from("<I", row, 84)[0] == 0
    bank = stock[native, BANK]
    pos = 32
    voices = []
    for _ in range(struct.unpack_from("<I", bank, 12)[0]):
        end = bank.index(0, pos)
        params = bank[end+5:end+81]
        if params[71:74] == bytes([row[2]] * 3):
            voices.append((bank[pos:end], params))
        pos = end + 81
    (source, params), = voices
    assert source.endswith(rb"\swo_fx") and len(bank) - pos == 8
    wave = stock[source, WAVE]
    assert struct.unpack_from("<II", wave, 0x60) == (79870, 48000)
    name = rb"sound\se\pl\wp\one\rush\precision"
    sample = name + b"_gp"
    header = struct.pack("<4s4IHHII", b"SBKR", 4, 1, 1, 1, 0, 0x802, 0, 0)
    single_bank = header + sample + b"\0" + struct.pack("<I", WAVE) + params + bank[pos:]
    original_gain = struct.unpack_from("<2f", row, 36)
    struct.pack_into("<H", row, 0, 0)
    struct.pack_into("<h", row, 14, 0x332)  # Separate voice-limit group for JR.
    table = 52 + len(row)
    end = (table + 4 + len(name) + 1 + 15) & ~15
    req_header = struct.pack("<4s7I5I", b"SRQR", 5, 1, 0, 0, 0, 0, 0x0291DF77, table, end, end, end, end)
    single_request = (req_header + row + struct.pack("<I", table+4) + name + b"\0").ljust(end, b"\0")
    items = {(sample, WAVE): wave, (name, BANK): single_bank, (name, REQUEST): single_request}
    index = bytearray(HEADER.pack(b"ARC\0", 17, len(items), 0))
    payload = bytearray()
    for (key, kind), raw in items.items():
        packed = zlib.compress(raw, 9)
        index.extend(ENTRY.pack(key, kind, len(packed), len(raw) | 0x40000000,
                                HEADER.size + ENTRY.size * len(items) + len(payload)))
        payload.extend(packed)
    output.parent.mkdir(exist_ok=True, parents=True)
    output.write_bytes(index + payload)
    assert contents(output) == items
    print(f"Counter request 0x51, note 0x44, {source.decode()}, gain {original_gain} dB (native)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("romfs", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.romfs, args.output)
