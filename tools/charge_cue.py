"""Package a 210 ms excerpt of GU's greatsword charge flash in its own native bank."""
import struct
import zlib
from pathlib import Path
from arc import resources, ARC_HEADER, ARC_ENTRY

def contents(path):
    return {(name, kind): zlib.decompress(data) for name, kind, _, data in resources(path.read_bytes())}

def build(weapons, out):
    source = contents(weapons / "w00/snd/mat_i.arc")
    wave = next(v for (name, kind), v in source.items() if name.endswith(b"\\two_flash") and kind == 0x79c47b59)
    samples, rate = struct.unpack_from("<2I", wave, 0x60)
    frames = round(rate * .21 / 14)
    count = frames * 14
    header = bytearray(wave[:0x78])
    assert count < samples and rate == 48000
    struct.pack_into("<If", header, 8, frames * 8, count / rate)
    struct.pack_into("<6I", header, 0x60, count, rate, 0, 0, count - 1, 0)
    flash = header + wave[0x78:0x78 + frames*8] + bytes((-frames*8)%256)
    template = contents(weapons / "w07/snd/mat.arc")
    base = b"sound\\se\\pl\\wp\\swo\\com\\snd_wp_swo_com"
    bank = template[base, 0x15d782fb]
    params = bytearray(bank[bank.index(0, 32)+5:bank.index(0, 32)+81])
    assert params[71:74] == bytes([61]*3)
    params[1], params[5] = 1, 127
    name = b"sound\\se\\pl\\wp\\one\\rush\\cue"
    media = name + b"_flash"
    bank = struct.pack("<4s4IHHII",b"SBKR",4,1,1,1,0,0x802,0,0) + media + b"\0" + struct.pack("<I",0x79c47b59) + params + struct.pack("<f",1.0) + bank[-4:]
    row = bytearray(template[base,0x1bcc4966][52+3*132:52+4*132])
    struct.pack_into("<HB",row,0,0,61)
    struct.pack_into("<h",row,14,0x331)
    struct.pack_into("<2f2i",row,36,-3.,-3.,0,0)
    stab = 52+len(row)
    end = (stab+4+len(name)+1+15)&~15
    request = (struct.pack("<4s7I5I",b"SRQR",5,1,0,0,0,0,0x0291df77,stab,end,end,end,end)+row+struct.pack("<I",stab+4)+name+b"\0").ljust(end,b"\0")
    entries = [(media,0x79c47b59,flash),(name,0x15d782fb,bank),(name,0x1bcc4966,request)]
    table = bytearray(ARC_HEADER.pack(b"ARC\0",17,3,0))
    data = bytearray()
    for path,kind,raw in entries:
        blob = zlib.compress(raw,9)
        table.extend(ARC_ENTRY.pack(path,kind,len(blob),len(raw)|0x40000000,252+len(data)))
        data.extend(blob)
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_bytes(table+data)
    assert all(contents(out)[n,k]==v for n,k,v in entries)
    print(f"GU charge cue: {count} samples, {count/rate:.3f}s")
