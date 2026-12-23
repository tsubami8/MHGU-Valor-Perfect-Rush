from unicorn import *
from unicorn.arm_const import *
from pathlib import Path
from struct import pack
import sys
b=Path(sys.argv[1]).read_bytes()
u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
u.mem_map(0x10000,0x40000);u.mem_write(0x10000,b)
for slot,num in [(220,1),(243,1),(222,2),(244,2),(223,3),(245,3),(224,4),(238,4),(241,4),(225,5),(227,6),(112,6),(153,6),(153,0),(226,5),(228,6),(230,7),(246,7),(247,5),(248,6),(249,7),(250,8),(251,0),(229,7),(234,8),(235,8),(236,8),(0x265,5),(0x266,7),(0x267,7),(0x265,0),(78,0),(220,0)]:
 p=0x30000;sp=0x40000
 u.mem_write(p,pack('<I',0x194a354));u.mem_write(p+0x2506,pack('<HHH',16,0,250 if num or slot in (78,251) else 21))
 u.mem_write(p+0x4b4,pack('<H',0x500+slot));u.mem_write(sp+4,pack('<I',p))
 for r,v in [(UC_ARM_REG_SP,sp),(UC_ARM_REG_R4,p+0x3020),(UC_ARM_REG_R7,1),(UC_ARM_REG_R0,1234)]:u.reg_write(r,v)
 u.emu_start(0x121e8,0x121ec,count=100)
 assert u.mem_read(sp+0xa0,4)==pack('<I',0x4a520000+num if num else 1234)
 u.reg_write(UC_ARM_REG_R0,sp+0xa0);u.reg_write(UC_ARM_REG_LR,0x20000)
 u.emu_start(0x10550,0x20000 if num else 0x10554,count=30)
 if num:
  ptr=u.reg_read(UC_ARM_REG_R0);n=u.reg_read(UC_ARM_REG_R1)
  assert ptr==0x1ce01+30*(num-1),(hex(ptr),num)
  print(slot,u.mem_read(ptr,n).decode())
 else:assert u.reg_read(UC_ARM_REG_PC)==0x10554
