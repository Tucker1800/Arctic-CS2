import re, struct, json
from pathlib import Path
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
root=Path(r'E:\SteamLibrary\steamapps\common\Counter-Strike Global Offensive\game\bin\win64')
for name,pattern in [('scenesystem.dll','48 8D 05 ? ? ? ? 48 89 07 48 8B 7C 24 48'),('materialsystem2.dll','48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 48 89 7C 24 ? 41 56 48 81 EC ? ? ? ? 48 8B 05 ? ? ? ? 48 8B F2')]:
 d=(root/name).read_bytes();p=struct.unpack_from('<I',d,0x3c)[0];n=struct.unpack_from('<H',d,p+6)[0];opt=struct.unpack_from('<H',d,p+20)[0];base=struct.unpack_from('<Q',d,p+48)[0]
 sections=[struct.unpack_from('<IIII',d,p+24+opt+i*40+8) for i in range(n)]
 def rva(a):
  for vs,va,rs,raw in sections:
   if raw<=a<raw+rs:return va+a-raw
 def raw(a):
  for vs,va,rs,o in sections:
   if va<=a<va+rs:return o+a-va
 expr=b''.join(b'.' if x=='?' else re.escape(bytes([int(x,16)])) for x in pattern.split())
 hits=list(re.finditer(expr,d,re.DOTALL));assert len(hits)==1
 at=hits[0].start();target=rva(at)
 print(name,'timestamp',hex(struct.unpack_from('<I',d,p+8)[0]),'size',hex(struct.unpack_from('<I',d,p+24+56)[0]))
 if name=='scenesystem.dll':
  vt=rva(at)+7+struct.unpack_from('<i',d,at+3)[0]
  target=struct.unpack_from('<Q',d,raw(vt+0x20))[0]-base
  col=struct.unpack_from('<Q',d,raw(vt-8))[0]-base
  typ=struct.unpack_from('<I',d,raw(col)+12)[0]
  print('vtable',hex(vt),'type',d[raw(typ)+16:raw(typ)+100].split(b'\0')[0],'slot4',hex(target))
 print('function',hex(target))
 asm=list(Cs(CS_ARCH_X86,CS_MODE_64).disasm(d[raw(target):raw(target)+0x2000],base+target))
 for index,i in enumerate(asm):
  if index<45 or any(s in i.op_str for s in ['0xc0','0x70','0x18]','0x20]','0xc]','0x10]']):print(hex(i.address-base),i.mnemonic,i.op_str)
