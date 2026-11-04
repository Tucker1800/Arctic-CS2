#define ARCTIC_MOCK_MEMORY
#include "src/movement/BunnyHop.cpp"
#include <cassert>
#include <cstring>
#include <cwchar>
#include <iostream>
#include <vector>

namespace {
std::map<uintptr_t,std::vector<unsigned char>> memory;
unsigned writes=0, forwarded=0, disabled=0;
bool held=true;
HWND foreground=reinterpret_cast<HWND>(1);
using Callback=void(*)(uintptr_t,unsigned,uintptr_t);
Callback callback=nullptr;
template<class T> void Put(uintptr_t at,T value) {
    auto& bytes=memory[at];bytes.resize(sizeof(value));std::memcpy(bytes.data(),&value,sizeof(value));
}
std::uint32_t Button(uintptr_t at) { std::uint32_t value=0;std::memcpy(&value,memory.at(at).data(),sizeof(value));return value; }
void GameCreateMove(uintptr_t self,unsigned slot,uintptr_t cmd) { assert(self==42 && slot==0 && cmd==84);++forwarded; }
}
namespace local_memory {
bool Read(uintptr_t at,void* output,size_t size) {
    const auto it=memory.find(at);if(it==memory.end() || it->second.size()<size)return false;
    std::memcpy(output,it->second.data(),size);return true;
}
bool Write(uintptr_t at,const void* input,size_t size) {
    auto it=memory.find(at);if(it==memory.end() || it->second.size()<size)return false;
    std::memcpy(it->second.data(),input,size);++writes;return true;
}
}
extern "C" HMODULE GetModuleHandleW(const wchar_t* name) {
    return reinterpret_cast<HMODULE>(std::wcscmp(name,L"client.dll")==0?uintptr_t(0x10000000):
        std::wcscmp(name,L"engine2.dll")==0?uintptr_t(0x20000000):uintptr_t(0x30000000));
}
HWND GetForegroundWindow(){return foreground;}
short GetAsyncKeyState(int){return held?short(0x8000):0;}
SIZE_T VirtualQuery(const void*,MEMORY_BASIC_INFORMATION* out,SIZE_T){out->State=MEM_COMMIT;out->Protect=PAGE_EXECUTE_READ;return sizeof(*out);}
extern "C" MH_STATUS MH_CreateHook(LPVOID,LPVOID detour,LPVOID* original) {
    callback=reinterpret_cast<Callback>(detour);*original=reinterpret_cast<void*>(GameCreateMove);return MH_OK;
}
extern "C" MH_STATUS MH_EnableHook(LPVOID){return MH_OK;}
extern "C" MH_STATUS MH_RemoveHook(LPVOID){return MH_OK;}
extern "C" MH_STATUS MH_DisableHook(LPVOID){++disabled;return MH_OK;}
int main() {
    auto snapshot=std::make_shared<runtime_offsets::Snapshot>();
    snapshot->client=0x10000000;snapshot->engine=0x20000000;snapshot->schema=0x30000000;
    snapshot->build=14194;snapshot->bhopReady=true;
    snapshot->globals={{"dwBuildNumber",0x100},{"dwCreateMove",0x200},{"dwLocalPlayerPawn",0x300},
        {"dwNetworkGameClient",0x400},{"dwNetworkGameClient_clientTickCount",0x398}};
    snapshot->fields={{"C_BaseEntity::m_iHealth",0x10},{"C_BaseEntity::m_fFlags",0x20},{"C_BaseEntity::m_MoveType",0x30}};
    std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(snapshot));
    constexpr uintptr_t pawn=0x40000000,clock=0x50000000;
    const auto button=snapshot->client+build_compatibility::jumpButtonOffset;
    Put(snapshot->engine+0x100,14194);Put(snapshot->client+0x300,pawn);Put(snapshot->engine+0x400,clock);
    Put(pawn+0x10,100);Put(pawn+0x20,std::uint32_t(1));Put(pawn+0x30,std::uint8_t(2));Put(clock+0x398,1);Put(button,std::uint32_t(0));
    bunny_hop::SetContext(foreground,true,false);bunny_hop::Maintain();assert(callback);
    callback(42,0,84);assert(Button(button)==0x10001 && forwarded==1);
    const auto once=writes;callback(42,0,84);assert(writes==once && forwarded==2);
    Put(clock+0x398,2);Put(pawn+0x20,std::uint32_t(0));callback(42,0,84);assert(Button(button)==0x100);
    Put(clock+0x398,3);Put(pawn+0x20,std::uint32_t(1));callback(42,0,84);assert(Button(button)==0x10001);
    bunny_hop::SetContext(foreground,true,true);assert(Button(button)==0x100);
    callback(42,0,84);assert(Button(button)==0x100);
    bunny_hop::SetContext(foreground,true,false);held=false;callback(42,0,84);assert(Button(button)==0x100);
    held=true;foreground=nullptr;callback(42,0,84);assert(Button(button)==0x100);
    foreground=reinterpret_cast<HWND>(1);memory.erase(pawn+0x10);callback(42,0,84);assert(Button(button)==0x100);
    Put(pawn+0x10,100);Put(pawn+0x30,std::uint8_t(9));callback(42,0,84);assert(Button(button)==0x100);
    Put(pawn+0x30,std::uint8_t(2));callback(42,0,84);assert(Button(button)==0x10001);
    auto frameSnapshot=std::make_shared<runtime_offsets::Snapshot>(*snapshot);
    frameSnapshot->build=14195;
    frameSnapshot->globals.erase("dwCreateMove");
    Put(snapshot->engine+0x100,14195);
    std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(frameSnapshot));
    Put(button,std::uint32_t(0x200000));
    bunny_hop::SetContext(foreground,true,false);assert(Button(button)==0x210001);
    Put(pawn+0x20,std::uint32_t(0));
    bunny_hop::SetContext(foreground,true,false);assert(Button(button)==0x200100);
    Put(pawn+0x20,std::uint32_t(1));
    bunny_hop::SetContext(foreground,true,false);assert(Button(button)==0x210001);
    held=false;bunny_hop::SetContext(foreground,true,false);assert(Button(button)==0x200100);
    held=true;Put(snapshot->engine+0x100,14194);
    std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(snapshot));
    Put(button,std::uint32_t(0));
    callback(42,0,84);assert(Button(button)==0x10001);
    assert(bunny_hop::Stop() && disabled==1 && Button(button)==0x100);
    callback(42,0,84);assert(Button(button)==0x100);
    std::cout<<"Bunny-hop adapter checks passed (mock hook/memory)\n";
}
