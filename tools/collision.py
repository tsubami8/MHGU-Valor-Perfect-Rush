"""Add wrist sweeps for the private action, preserving all native shape rows."""
from arc import resources, ARC_ENTRY, ARC_HEADER
from pathlib import Path
import re
import struct
import zlib

def build(bank, stock, headers):
    entries = [e for e in resources(bank.read_bytes()) if e[1] != 0x5653c1b0]
    name,kind,flags,packed = next(e for e in resources(stock.read_bytes()) if e[1]==0x5653c1b0)
    src = zlib.decompress(packed)
    count, = struct.unpack_from("<I",src,8)
    assert count == 19 and src[:4] == b'HTS\0'
    table = bytearray(src[:16])
    # Preserve regular and Valor native shapes, including the stock 14/15
    # sweeps seen on action 66. All private shapes are weapon-class constants.
    def capsule(joint, start, end, radius):
        _, base = struct.unpack_from("<II", src, 16)
        record = bytearray(src[base:base+48])
        struct.pack_into("<2H",record,0,joint,joint)
        struct.pack_into("<f",record,12,radius)
        struct.pack_into("<3f",record,16,*start)
        struct.pack_into("<3f",record,32,*end)
        return record

    # A second sweep near the body covers the interior of the swing while the
    # wrist crosses it, including parts above and below the leading edge.
    interior = capsule(0,(0,-45,45),(0,100,120),152)
    profiles = [
        [capsule(12,(0,0,-10),(0,10,130),115), interior],
        [capsule(8,(8,-1,-8),(8,18,176),108), interior],
    ]
    # Use the same wrist-space rotation and pivot as the rendered sword.
    # The flip takes ten frames; each pose keeps its own native sweep row.
    curve=(headers/"plunge_grip.h").read_text().split("grip_118",1)[0]
    poses=[tuple(map(float,re.findall(r"(-?[0-9]+\.[0-9]+)f",row)))
           for row in curve.splitlines() if row.startswith("    {")]
    assert len(poses)==90
    def transform(v,q):
        x,y,z,w,dx,dy,dz=q
        a,b,c=v
        tx,ty,tz=2*(y*c-z*b),2*(z*a-x*c),2*(x*b-y*a)
        return (a+w*tx+y*tz-z*ty+dx,b+w*ty+z*tx-x*tz+dy,c+w*tz+x*ty-y*tx+dz)
    for frame in (18,0,9,10,11,12,13,14,15,16):
        q=poses[frame]
        profiles.append([capsule(8,transform((8,-1,-6),q),transform((8,-1,176),q),108),interior])
    # The first follow-up swings the wrist back before the next forward step.
    # Give continuations extra coverage at the edge of the opening hit.
    continuation = capsule(0,(0,-70,50),(0,125,125),184)
    profiles.extend([
        [capsule(12,(0,0,-10),(0,10,155),135),continuation],
        [capsule(8,(8,-1,-8),(8,18,184),122),continuation],
    ])
    assert count+len(profiles)==33
    struct.pack_into("<I",table,8,count+len(profiles))
    body = bytearray(src[16+8*count:])
    for i in range(count):
        n,offset=struct.unpack_from("<II",src,16+8*i)
        table.extend(struct.pack("<II",n,offset+8*len(profiles)))
    for shapes in profiles:
        table.extend(struct.pack("<II",len(shapes),16+8*(count+len(profiles))+len(body)))
        body.extend(b"".join(shapes))
    raw=table+body
    entries.append((name,kind,(flags&0xc0000000)|len(raw),zlib.compress(raw,9)))
    record=bytearray(ARC_HEADER.pack(b"ARC\0",17,len(entries),0))
    payload=bytearray()
    for n,t,f,c in entries:
        record.extend(ARC_ENTRY.pack(n,t,len(c),f,256+len(payload)))
        payload.extend(c)
    bank.write_bytes(record.ljust(256,b"\0")+payload)
    check=zlib.decompress(next(e[3] for e in resources(bank.read_bytes()) if e[1]==kind))
    for i in range(count):
        n,offset=struct.unpack_from("<II",src,16+i*8)
        new_n,new_offset=struct.unpack_from("<II",check,16+i*8)
        assert n==new_n and src[offset:offset+n*48]==check[new_offset:new_offset+n*48]
    print("Preserved 19 stock hit shapes, added weapon-class sweeps and animated plunge orientations")
