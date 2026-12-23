from sword_trails import *
from pathlib import Path
import hashlib
import argparse
parser=argparse.ArgumentParser(description="Build the JR overlay from the v1.2.0 release and an original GU archive")
parser.add_argument('overlay', type=Path)
parser.add_argument('stock', type=Path)
parser.add_argument('output', type=Path)
args=parser.parse_args()
if args.output.resolve() in (args.overlay.resolve(),args.stock.resolve()):
 raise ValueError("Use a separate output path")
path=args.overlay
if hashlib.sha256(path.read_bytes()).hexdigest()!='0accefcde23bda9ac0dad8d58a48756554adb11de5796bff93379ba83e03201d':
 raise ValueError("Expected JR v1.2.0 w01.arc")
entries=list(resources(path.read_bytes()))
stock=list(resources(args.stock.read_bytes()))
def read(k,es=entries):return bytearray(zlib.decompress(next(c for n,t,f,c in es if (n,t)==k)))
def u(b,i):return struct.unpack_from('<I',b,i)[0]
def w(b,i,v):struct.pack_into('<I',b,i,v)
l=read(MOTION);p=read(PSL);sa=read((MOTION[0]+b'_sa',MOTION[1]),stock)
def copyclip(dst,src,i):
 a=u(src,8+4*i);h=len(l)
 l.extend(src[a:a+64]);w(l,8+4*dst,h)
 # Do not copy native action events. JR owns translation, hit windows and branching.
 w(l,h+52,0);w(l,h+56,0);w(l,h+60,0)
 t=u(src,a);n=u(src,a+4);w(l,h,len(l))
 l.extend(src[t:t+36*n])
 for j in range(36*n//36):
  for k in (12,32):
   addr=u(src,t+36*j+k)
   if addr:w(l,h+64+36*j+k,addr+base if src is sa else addr)
 l.extend(bytes(-len(l)%16))
# Preserve original Rise clips and effect timelines before installing GU variants.
for dst,src in enumerate((225,227,229,234),247):
 for buf in (l,p):
  assert not u(buf,8+4*dst) and u(buf,8+4*src)
  w(buf,8+4*dst,u(buf,8+4*src))
base=len(l);l.extend(sa)
copyclip(225,sa,101);copyclip(229,sa,102);copyclip(227,l,150)
# Slot 234 remains live. Each slot needs its own header and relocation table.
copyclip(250,l,234)
assert u(l,8+4*250)!=u(l,8+4*234)
assert u(l,u(l,8+4*250))!=u(l,u(l,8+4*234))
import sword_trails as st
st.TRAILS={220:((51,802),),222:((10,803),(24,804),(48,805)),223:((14,809),),224:((26,806),),225:((41,831),(58,808),(60,830)),227:((10,807),),229:((16,809),(24,833)),234:((19,807),(32,808),(44,805)),238:((28,806),)}
for i,j in [(243,220),(244,222),(245,223),(241,238)]:st.TRAILS[i]=st.TRAILS[j]
for i in st.TRAILS:w(p,8+i*4,0)
pel=read(PEL)
arts=read((PEL[0][:-3]+b'800',PEL[1]),stock)
records={}
for j in range(14):
 r=arts[16+182*j:198+182*j]
 key=struct.unpack_from('<H',r,70)[0]
 struct.pack_into('<H',r,70,key-650)
 records[key]=r
keys=sorted({v for events in st.TRAILS.values() for _,v in events})
pel[7920:7920]=b''.join(records[k] for k in keys)
w(pel,12,u(pel,12)+len(keys))
p=append_trails(p,l)
for i,(n,t,f,c) in enumerate(entries):
 if (n,t) in (MOTION,PSL,PEL):
  b=l if (n,t)==MOTION else p if (n,t)==PSL else pel
  entries[i]=(n,t,f&0xc0000000|len(b),zlib.compress(b,9))
header=bytearray(ARC_HEADER.pack(b'ARC\0',17,len(entries),0))
payload=bytearray()
start=(12+80*len(entries)+255)&~255
for n,t,f,c in entries:
 header.extend(ARC_ENTRY.pack(n,t,len(c),f,start+len(payload)));payload.extend(c)
out=args.output;out.write_bytes(header.ljust(start,b'\0')+payload)
assert list(resources(out.read_bytes()))==entries
print('bank',out.stat().st_size)
