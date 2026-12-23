import sys,struct,hashlib
from pathlib import Path
import argparse
from keystone import *
from fontTools import subset
from fontTools.ttLib import TTFont
parser=argparse.ArgumentParser(description="Generate a separate FF14 damage text overlay with JR names")
parser.add_argument("mod", type=Path, help="Original FF14 mod folder containing romfs")
parser.add_argument("font", type=Path, help="Local Chinese TTF with the necessary glyphs")
parser.add_argument("output", type=Path, help="New staging directory")
args=parser.parse_args()
base=Path('romfs/nativeNX')
plugin=base/'plugins/ff14_damage_text.nro'
font=base/'ff14dmg/ff14dmg-name.ttf'
b=bytearray((args.mod/plugin).read_bytes())
if hashlib.sha256(b).hexdigest()!='6e8447cdb1904a9667201c5467f08c72ccf193b0843a960eaabefe34f7945e40':
 raise ValueError('Unsupported FF14 plugin version. Use the original, unpatched plugin.')
names=['致命连击•'+s for s in ['一段','二段','三段','突刺']]+['升龙击','致命连击•跳跃斩','致命连击•下坠强锤','致命连击•下坠突刺']
slots={220:1,243:1,222:2,244:2,223:3,245:3,224:4,238:4,241:4,225:5,227:6,229:7,234:8,235:8,236:8,226:5,228:6,230:7,246:7,247:5,248:6,249:7,250:8}
ks=Ks(KS_ARCH_ARM,KS_MODE_ARM)
def write(a,code,n):
 c=bytes(ks.asm(code,addr=a)[0]);assert len(c)<=n
 b[a:a+len(c)]=c
assert not any(b[0xcb00:0xcd00])
# Only the HUD's private copy of a direct local SnS damage event gets a marker.
write(0x21e8,'b 0xcb00',4)
write(0xcb00,'''
push {r1,r2,r3,lr}
cmp r7,#1
bne done
ldr r1,[sp,#20]
add r2,r1,#0x3000
add r2,r2,#32
cmp r4,r2
bne done
ldr r2,[r1]
movw r3,#0xa354
movt r3,#0x194
cmp r2,r3
bne done
add r2,r1,#0x2500
ldrh r3,[r2,#6]
cmp r3,#16
ldrheq r3,[r2,#10]
cmpeq r3,#250
bne done
add r1,r1,#0x4b0
ldrh r2,[r1,#4]
movw r3,#0x5dc
sub r2,r2,r3
cmp r2,#30
bhi special
adr r1,table
ldrb r2,[r1,r2]
b mark
special:
cmn r2,#108
cmnne r2,#67
moveq r2,#6
beq mark
movw r1,#0x189
sub r2,r2,r1
cmp r2,#2
bhi done
cmp r2,#0
moveq r2,#5
movne r2,#7
mark:
cmp r2,#0
movne r0,r2
movtne r0,#0x4a52
done:
pop {r1,r2,r3,lr}
str r0,[sp,#0xa0]
b 0x21ec
table:
''',0xd8)
# the table is immediately after the unconditional branch
import capstone
a=next(i.address+4 for i in capstone.Cs(0,0).disasm(bytes(b[0xcb00:0xcbd8]),0xcb00) if i.mnemonic=='b' and i.op_str=='#0x21ec')
assert a+31<=0xcbf8
for slot,i in slots.items():b[a+slot-220]=i
write(0x550,'b 0xcbf8',4)
write(0xcbf8,'''
ldr r2,[r0]
movw r3,#1
movt r3,#0x4a52
sub r2,r2,r3
cmp r2,#7
bhi old
add r0,pc,#0x1e8
mov r3,#30
mla r0,r2,r3,r0
ldrb r1,[r0],#1
bx lr
old:
push {r4,r5,r6,r7,fp,lr}
b 0x554
strings:
''',52)
# compact records: use offsets and variable lengths
assert not any(b[0xce00:0xcf00])
for i,t in enumerate(names):
 raw=t.encode()
 assert len(raw)<30
 b[0xce00+i*30:0xce00+i*30+1+len(raw)]=bytes([len(raw)])+raw
# include the added routine in executable image
struct.pack_into('<III',b,0x24,0xd000,0xd000,0)
if hashlib.sha256(b).hexdigest()!='b7339191896008766c9e283effd56febd1941ec78169c9ee46f788720983d0f4':
 raise ValueError('Unexpected plugin build')
f=TTFont(args.font)
want=set(TTFont(args.mod/font).getBestCmap())|set(map(ord,''.join(names)))
if not want<=set(f.getBestCmap()):
 raise ValueError('Missing glyphs in the supplied font')
sub=subset.Subsetter()
sub.populate(unicodes=want)
sub.subset(f)
args.output.mkdir(parents=True,exist_ok=False)
for path in (plugin,font):
 (args.output/path).parent.mkdir(parents=True,exist_ok=True)
f.save(args.output/font)
(args.output/plugin).write_bytes(b)
print(args.output)
