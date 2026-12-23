from struct import Struct
ARC_HEADER = Struct("<4sHHI")
ARC_ENTRY = Struct("<64s4I")
def resources(archive):
    magic, version, entry_count, _ = ARC_HEADER.unpack_from(archive)
    if (magic, version) != (b"ARC\0", 17):
        raise ValueError("Expected a MHGU ARC v17 archive")
    for i in range(entry_count):
        at = ARC_HEADER.size + i * ARC_ENTRY.size
        name, type_id, compressed_size, flags_and_size, start = ARC_ENTRY.unpack_from(archive, at)
        if start < ARC_HEADER.size + entry_count * ARC_ENTRY.size or start + compressed_size > len(archive):
            raise ValueError("ARC entry points outside the payload")
        yield name.rstrip(b"\0"), type_id, flags_and_size, archive[start:start + compressed_size]
