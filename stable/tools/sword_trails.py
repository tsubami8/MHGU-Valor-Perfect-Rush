"""Bind GU's native sword trails to the private SnS motion bank."""
import struct
import zlib

from arc import ARC_ENTRY, ARC_HEADER, resources


PSL = (rb"effect\psl\player\mot\w01\w01", 0x254309C9)
PEL = (rb"effect\pel\pl\w01_000", 0x5A525C16)
MOTION = (rb"player\mot\w01\w01", 0x76820D81)

TRAILS = {}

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
        masks = [0]*(frames-1)
        for i, (frame, effect_id) in enumerate(events):
            struct.pack_into("<H", params, 4 + 2 * i, effect_id-650)
            struct.pack_into("<I", params, 68 + 4 * i, 2)
            struct.pack_into("<I", params, 196 + 4 * i, int(effect_id in (832,833,1001)))
            duration={831:19,830:14,833:2}.get(effect_id,1)
            assert frame+duration<=len(masks)
            for f in range(frame,frame+duration):
                masks[f]|=1<<i
        from itertools import groupby
        keys=[(mask,len(list(group))) for mask,group in groupby(masks)]
        struct.pack_into("<II", params, 324, len(keys), len(data) + len(params))
        data.extend(params)
        for mask, duration in keys:
            data.extend(struct.pack("<2I", mask, duration))
    return data
