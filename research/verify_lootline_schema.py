import ctypes as c,struct,json,re,sys
from pathlib import Path
k=c.WinDLL('kernel32',use_last_error=True);ps=c.WinDLL('psapi');k.OpenProcess.argtypes=[c.c_ulong,c.c_int,c.c_ulong];k.OpenProcess.restype=c.c_void_p;k.ReadProcessMemory.argtypes=[c.c_void_p,c.c_void_p,c.c_void_p,c.c_size_t,c.POINTER(c.c_size_t)];k.CloseHandle.argtypes=[c.c_void_p];ps.EnumProcessModulesEx.argtypes=[c.c_void_p,c.POINTER(c.c_void_p),c.c_ulong,c.POINTER(c.c_ulong),c.c_ulong];ps.GetModuleBaseNameW.argtypes=[c.c_void_p,c.c_void_p,c.c_wchar_p,c.c_ulong]
h=k.OpenProcess(0x410,0,int(sys.argv[1]));assert h

def blob(a,n):
 b=c.create_string_buffer(n);got=c.c_size_t()
 return b.raw if k.ReadProcessMemory(h,a,b,n,c.byref(got)) and got.value==n else b''
def val(a,fmt):
 b=blob(a,struct.calcsize(fmt));return struct.unpack(fmt,b)[0] if b else 0
def text(a):return blob(a,128).split(b'\0')[0].decode(errors='replace')
mods=(c.c_void_p*2048)();needed=c.c_ulong();assert ps.EnumProcessModulesEx(h,mods,c.sizeof(mods),c.byref(needed),3)
base=0
for m in mods[:needed.value//8]:
 name=c.create_unicode_buffer(256);ps.GetModuleBaseNameW(h,m,name,256)
 if name.value=='client.dll':base=m
assert base,'client.dll unavailable'
pe=val(base+60,'<I');head=blob(base+pe,512);n=struct.unpack_from('<H',head,6)[0];opt=struct.unpack_from('<H',head,20)[0];sec=[]
for i in range(n):
 s=blob(base+pe+24+opt+i*40,40);vs,va=struct.unpack_from('<II',s,8);name=s[:8].rstrip(b'\0')
 if name in [b'.data',b'.rdata']:sec.append((base+va,blob(base+va,vs)))
classes=['C_EconEntity','C_EconItemView','C_AttributeContainer','CAttributeList','CPlayer_WeaponServices','C_BasePlayerPawn','C_BaseEntity','C_CSPlayerPawn','CCSPlayerController','CGameSceneNode'];out={}
for cls in classes:
 for sb,data in sec:
  for match in re.finditer(re.escape(cls.encode()+b'\0'),data):
   ptr=struct.pack('<Q',sb+match.start())
   for rb,refs in sec:
    for ref in re.finditer(re.escape(ptr),refs):
     info=rb+ref.start()-8;count=val(info+0x24,'<h');fields=val(info+0x30,'<Q')
     if not 1<=count<=1024 or not fields:continue
     parsed={}
     for i in range(count):
      fd=blob(fields+i*32,24)
      if not fd:break
      name=text(struct.unpack_from('<Q',fd)[0]);off=struct.unpack_from('<I',fd,16)[0]
      if not name or not name[0].isalpha() or off>0x100000:break
      parsed[name]=off
     if len(parsed)==count:out[cls]=parsed
# Inspect the registered Source2Client constructor and its econ-system method, read-only.
from capstone import Cs,CS_ARCH_X86,CS_MODE_64
for sb,data in sec:
 for m in re.finditer(re.escape(b'Source2Client002\0'),data):
  for rb,refs in sec:
   for r in re.finditer(re.escape(struct.pack('<Q',sb+m.start())),refs):
    create=val(rb+r.start()-8,'<Q');code=blob(create,32)
    instructions=list(Cs(CS_ARCH_X86,CS_MODE_64).disasm(code,create))
    if instructions and instructions[0].mnemonic=='lea' and code[:3]==b'\x48\x8d\x05':
     obj=create+7+struct.unpack_from('<i',code,3)[0];vt=val(obj,'<Q');econ=val(vt+129*8,'<Q')
     if blob(econ,1)==b'\xe9': econ=econ+5+val(econ+1,'<i')
     print('Source2Client002 econ slot129:',[(i.mnemonic,i.op_str) for i in Cs(CS_ARCH_X86,CS_MODE_64).disasm(blob(econ,32),econ)][:6])
Path('research/lootline-schema-14194.json').write_text(json.dumps(out,indent=2));print(json.dumps({key:len(fields) for key,fields in out.items()}));k.CloseHandle(h)
