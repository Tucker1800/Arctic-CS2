"""Read-only signature and live value checks; never modifies the game."""
import ctypes as c
import json, re, struct, sys, hashlib
from pathlib import Path
game=Path(sys.argv[1]); pid=int(sys.argv[2])
def pe(path):
    data=path.read_bytes(); p=struct.unpack_from('<I',data,0x3c)[0]
    n=struct.unpack_from('<H',data,p+6)[0]; opt=struct.unpack_from('<H',data,p+20)[0]
    sections=[struct.unpack_from('<IIII',data,p+24+opt+i*40+8) for i in range(n)]
    def rva(at):
        for vs,va,rs,raw in sections:
            if raw<=at<raw+rs:return va+at-raw
        raise ValueError('offset not in a section')
    return data,rva
modules={name:pe(game/rel/name) for name,rel in [('engine2.dll','bin/win64'),('client.dll','csgo/bin/win64')]}
def scan(module,pattern,disp=None,add=0):
    data,to_rva=modules[module]
    expr=b''.join(b'.' if x=='?' else re.escape(bytes([int(x,16)])) for x in pattern.split())
    hits=list(re.finditer(expr,data,re.DOTALL))
    if len(hits)!=1: raise ValueError(f'{module} {pattern}: {len(hits)} matches')
    at=hits[0].start()
    return (to_rva(at)+disp+4+struct.unpack_from('<i',data,at+disp)[0] if disp is not None else struct.unpack_from('<I',data,at+add)[0])
offsets={
 'build':scan('engine2.dll','89 05 ? ? ? ? 48 8D 0D ? ? ? ? FF 15 ? ? ? ? 48 8B 0D',2),
 'entities':scan('client.dll','48 89 0D ? ? ? ? E9 ? ? ? ? CC',3),
 'matrix':scan('client.dll','48 8D 0D ? ? ? ? 48 C1 E0 06',3),
 'input':scan('client.dll','48 89 05 ? ? ? ? 0F 57 C0 0F 11 05',3),
 'prediction':scan('client.dll','48 8D 05 ? ? ? ? C3 CC CC CC CC CC CC CC CC 40 53 56 41 54',3),
}
offsets['localPawn']=offsets['prediction']+scan('client.dll','4C 39 B6 ? ? ? ? 74 ? 44 88 BE',add=3)
offsets['angles']=offsets['input']+scan('client.dll','F2 42 0F 10 84 28 ? ? ? ?',add=6)
k=c.WinDLL('kernel32',use_last_error=True); ps=c.WinDLL('psapi',use_last_error=True)
k.OpenProcess.argtypes=[c.c_ulong,c.c_int,c.c_ulong];k.OpenProcess.restype=c.c_void_p
k.ReadProcessMemory.argtypes=[c.c_void_p,c.c_void_p,c.c_void_p,c.c_size_t,c.POINTER(c.c_size_t)]
k.CloseHandle.argtypes=[c.c_void_p]
ps.EnumProcessModulesEx.argtypes=[c.c_void_p,c.POINTER(c.c_void_p),c.c_ulong,c.POINTER(c.c_ulong),c.c_ulong]
ps.GetModuleBaseNameW.argtypes=[c.c_void_p,c.c_void_p,c.c_wchar_p,c.c_ulong]
h=k.OpenProcess(0x410,False,pid)
if not h:raise OSError(c.get_last_error(),'Normal read access unavailable')
def read(address,fmt):
    size=struct.calcsize(fmt);out=c.create_string_buffer(size);count=c.c_size_t()
    if not k.ReadProcessMemory(h,c.c_void_p(address),out,size,c.byref(count)) or count.value!=size:return None
    v=struct.unpack(fmt,out.raw);return v[0] if len(v)==1 else list(v)
try:
    handles=(c.c_void_p*2048)();needed=c.c_ulong()
    if not ps.EnumProcessModulesEx(h,handles,c.sizeof(handles),c.byref(needed),3):raise OSError(c.get_last_error())
    bases={}
    for module in handles[:needed.value//c.sizeof(c.c_void_p)]:
        name=c.create_unicode_buffer(256);ps.GetModuleBaseNameW(h,module,name,256)
        if name.value in modules:bases[name.value]=module
    client=bases['client.dll'];engine=bases['engine2.dll']
    pawn=read(client+offsets['localPawn'],'<Q');entities=read(client+offsets['entities'],'<Q')
    samples=[]
    if entities:
        chunk=read(entities+16,'<Q')
        if chunk:
            for i in range(1,65):
                controller=read(chunk+112*i,'<Q')
                if not controller:continue
                handle=read(controller+2348,'<I')
                if handle in (None,0,0xffffffff):continue
                pc=read(entities+16+8*((handle&0x7fff)>>9),'<Q')
                player=read(pc+112*(handle&511),'<Q') if pc else None
                if player:
                    node=read(player+816,'<Q')
                    samples.append({'health':read(player+844,'<i'),'team':read(player+999,'<B'),
                      'origin':read(node+200,'<3f') if node else None,
                      'dormant':read(node+259,'<B') if node else None})
    result={'offsets':offsets,'build':read(engine+offsets['build'],'<i'),'localPawnPresent':bool(pawn),
      'localHealth':read(pawn+844,'<i') if pawn else None,'localTeam':read(pawn+999,'<B') if pawn else None,
      'entityListPresent':bool(entities),'playerSamples':samples,'viewMatrix':read(client+offsets['matrix'],'<16f'),
      'sha256':{name:hashlib.sha256(value[0]).hexdigest() for name,value in modules.items()}}
    print(json.dumps(result,indent=2))
finally:k.CloseHandle(h)
