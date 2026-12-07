"""Bind GU's native sword trails to the private SnS motion bank."""
import struct
import zlib

from arc import ARC_ENTRY, ARC_HEADER, resources


PSL = (rb"effect\psl\player\mot\w01\w01", 0x254309C9)
PEL = (rb"effect\pel\pl\w01_000", 0x5A525C16)
MOTION = (rb"player\mot\w01\w01", 0x76820D81)

# Each event pairs an authored contact frame with a native SnS PEL effect ID.
# The visual event begins with the matching hit window in the Forge plugin.
TRAILS = {
    220: ((52, 6),),             # Leaping slash
    222: ((24, 1), (48, 3)),     # Two sword swings following the shield hit
    224: ((26, 16),),            # Final thrust
    227: ((11, 17),),            # Descending slash after Scaling Slash
}


def append_effects(stock_pel):
    if struct.unpack_from("<4sIII", stock_pel) != (b"PEL\0", 15, 0, 37):
        raise ValueError("Unexpected GU sword and shield effect list")

    # Give the thrust a compact arc around the extended blade. The airborne
    # slash uses the native downstroke with a different pitch and height.
    first_private = 16 + 184 * 16
    data = bytearray(stock_pel[:first_private])
    for source, effect_id, position, rotation, scale in (
        (4, 16, (-18, 100, 115), (90, 0, 85), (0.42, 0.42, 0.60)),
        (6, 17, (-12, 85, 30), (15, -12, -18), (0.82, 0.82, 0.82)),
    ):
        start = 16 + 184 * source
        record = bytearray(stock_pel[start:start + 184])
        params = 1 + record[0]
        if struct.unpack_from("<H", record, params + 50)[0] != source:
            raise ValueError(f"Missing stock sword effect {source}")
        struct.pack_into("<11f", record, params + 2, *position, 0, *rotation, 0, *scale)
        struct.pack_into("<H", record, params + 50, effect_id)
        data.extend(record)
    data.extend(stock_pel[first_private:])
    struct.pack_into("<I", data, 12, 37 + (len(data) - len(stock_pel)) // 184)
    return data


def append_trails(stock_psl, motion):
    if struct.unpack_from("<4sHH", stock_psl) != (b"PSL\0", 2, 256):
        raise ValueError("Unexpected GU sword and shield effect table")
    data = bytearray(stock_psl)
    for slot, events in TRAILS.items():
        offset = 8 + 4 * slot
        if struct.unpack_from("<I", data, offset)[0] != 0:
            raise ValueError(f"Stock effect table already uses motion slot {slot}")
        motion_offset, = struct.unpack_from("<I", motion, offset)
        frames, = struct.unpack_from("<I", motion, motion_offset + 8)
        if not motion_offset or not 0 < events[-1][0] < frames - 1:
            raise ValueError(f"Missing or shortened sword motion {slot}")

        record_offset = len(data)
        struct.pack_into("<I", data, offset, record_offset)
        data.extend(struct.pack("<4I", frames, 0x200000, record_offset + 16, 0))

        # A parameter record references up to 32 effect IDs. The trailing
        # keys step through waits and single-frame triggers for those IDs.
        params = bytearray(332)
        struct.pack_into("<I", params, 0, (1 << len(events)) - 1)
        keys = []
        end = 0
        for i, (frame, effect_id) in enumerate(events):
            struct.pack_into("<H", params, 4 + 2 * i, effect_id)
            struct.pack_into("<I", params, 68 + 4 * i, 2)
            keys.extend(((0, frame - end), (1 << i, 1)))
            end = frame + 1
        keys.append((0, frames - end - 1))
        struct.pack_into("<II", params, 324, len(keys), len(data) + len(params))
        data.extend(params)
        for mask, duration in keys:
            data.extend(struct.pack("<2I", mask, duration))
    return data


def build(bank, stock):
    entries = list(resources(bank.read_bytes()))
    keys = {entry[:2] for entry in entries}
    if {PSL, PEL} <= keys:
        return
    if stock is None:
        raise ValueError("Upgrading an older mod requires --romfs pointing to MHGU Recomp data/romfs.")
    entries = [entry for entry in entries if entry[:2] not in (PSL, PEL)]
    motion, = (zlib.decompress(raw) for name, kind, _, raw in entries if (name, kind) == MOTION)
    stock_entries = {(name, kind): (flags, packed)
                     for name, kind, flags, packed in resources(stock.read_bytes())}
    psl = append_trails(zlib.decompress(stock_entries[PSL][1]), motion)
    pel = append_effects(zlib.decompress(stock_entries[PEL][1]))
    for key, data in ((PSL, psl), (PEL, pel)):
        flags, _ = stock_entries[key]
        entries.append((*key, (flags & 0xC0000000) | len(data), zlib.compress(data, 9)))

    header = bytearray(ARC_HEADER.pack(b"ARC\0", 17, len(entries), 0))
    payload = bytearray()
    payload_start = (ARC_HEADER.size + ARC_ENTRY.size * len(entries) + 255) & ~255
    for name, kind, flags, packed in entries:
        header.extend(ARC_ENTRY.pack(name, kind, len(packed), flags, payload_start + len(payload)))
        payload.extend(packed)
    bank.write_bytes(header.ljust(payload_start, b"\0") + payload)
