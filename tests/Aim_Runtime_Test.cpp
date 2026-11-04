#define ARCTIC_MOCK_MEMORY
#include <cstdint>
int MockAimBone(uintptr_t,uintptr_t,const char*);
#define ARCTIC_MOCK_BONE_LOOKUP MockAimBone
#include "aim_win32_mocks/Extras.hpp"
#include "src/visuals/esp/EspOverlay.cpp"
#include <map>
#include <cassert>
#include <cstdio>
std::map<uintptr_t,std::vector<unsigned char>> aimMemory;
int aimWrites=0;
base_ui::LiveAimSettings aimConfig;
namespace base_ui {
LiveAimSettings GetLiveAimSettings(){return aimConfig;}
LiveEspSettings GetLiveEspSettings(){return {};}
}
int MockAimBone(uintptr_t,uintptr_t,const char*){return 6;}
template<class T> void Store(uintptr_t address,const T& value){auto& bytes=aimMemory[address];bytes.resize(sizeof(value));std::memcpy(bytes.data(),&value,sizeof(value));}
namespace local_memory {
bool Read(uintptr_t address,void* out,size_t count){auto it=aimMemory.find(address);if(it==aimMemory.end()||it->second.size()<count)return false;std::memcpy(out,it->second.data(),count);return true;}
bool Write(uintptr_t address,const void* in,size_t count){auto it=aimMemory.find(address);if(it==aimMemory.end()||it->second.size()<count)return false;std::memcpy(it->second.data(),in,count);++aimWrites;return true;}
}
extern "C" {
HANDLE CreateToolhelp32Snapshot(DWORD,DWORD){return (HANDLE)1;}
BOOL Module32FirstW(HANDLE,MODULEENTRY32W* e){e->modBaseAddr=(unsigned char*)0x10000000;std::wcscpy(e->szModule,L"client.dll");return 1;}
BOOL Module32NextW(HANDLE,MODULEENTRY32W* e){if(std::wcscmp(e->szModule,L"engine2.dll")==0)return 0;e->modBaseAddr=(unsigned char*)0x20000000;std::wcscpy(e->szModule,L"engine2.dll");return 1;}
BOOL CloseHandle(HANDLE){return 1;}
BOOL ReadProcessMemory(HANDLE,LPCVOID a,void* out,SIZE_T count,SIZE_T* bytes){bool ok=local_memory::Read((uintptr_t)a,out,count);*bytes=ok?count:0;return ok;}
BOOL WriteProcessMemory(HANDLE,LPVOID a,const void* in,SIZE_T count,SIZE_T* bytes){bool ok=local_memory::Write((uintptr_t)a,in,count);*bytes=ok?count:0;return ok;}
unsigned long WaitForSingleObject(HANDLE,DWORD){return WAIT_TIMEOUT;}
BOOL IsWindow(HWND){return 1;}
DWORD GetWindowThreadProcessId(HWND,DWORD* pid){*pid=44;return 1;}
HANDLE OpenProcess(DWORD,BOOL,DWORD){return (HANDLE)1;}
ULONGLONG GetTickCount64(){static ULONGLONG tick=1000;return tick+=16;}
DWORD GetCurrentProcessId(){return 44;}
HMODULE GetModuleHandleW(const wchar_t* name){return reinterpret_cast<HMODULE>(std::wcscmp(name,L"client.dll")==0?uintptr_t(0x10000000):std::wcscmp(name,L"engine2.dll")==0?uintptr_t(0x20000000):uintptr_t(0x33000000));}
}
int main(){
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1280,720};io.DeltaTime=1.f/60;
 unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
 auto offsets=std::make_shared<runtime_offsets::Snapshot>();offsets->client=0x10000000;offsets->engine=0x20000000;offsets->schema=0x33000000;offsets->build=14194;offsets->espReady=true;
 offsets->globals={{"dwBuildNumber",kBuildNumber},{"dwEntityList",kEntityList},{"dwLocalPlayerPawn",kLocalPawn},{"dwViewMatrix",kViewMatrix},{"dwViewAngles",kViewAngles},{"dwGameEntitySystem_highestEntityIndex",kHighestEntityIndex}};
 for(const auto& name:std::vector<const char*>{"C_BaseEntity::m_iHealth","C_BaseEntity::m_iTeamNum","C_BaseEntity::m_pGameSceneNode","CGameSceneNode::m_vecAbsOrigin","CGameSceneNode::m_bDormant","CCSPlayerController::m_hPlayerPawn","CBasePlayerController::m_iszPlayerName","CEntityInstance::m_pEntity","CEntityIdentity::m_designerName","C_BaseEntity::m_hOwnerEntity","C_BaseModelEntity::m_clrRender","C_BaseEntity::m_pCollision","CCollisionProperty::m_vecMins","CCollisionProperty::m_vecMaxs","CGameSceneNode::m_angAbsRotation","C_BasePlayerPawn::m_pWeaponServices","CPlayer_WeaponServices::m_hActiveWeapon","C_BasePlayerPawn::m_pItemServices","CCSPlayer_ItemServices::m_bHasDefuser"})offsets->fields[name]=1;
 offsets->fields["C_BaseEntity::m_iHealth"]=kHealth;offsets->fields["C_BaseEntity::m_iTeamNum"]=kTeam;offsets->fields["C_BaseEntity::m_pGameSceneNode"]=kScene;offsets->fields["CGameSceneNode::m_vecAbsOrigin"]=kOrigin;offsets->fields["CGameSceneNode::m_bDormant"]=kDormant;offsets->fields["CCSPlayerController::m_hPlayerPawn"]=kPawnHandle;offsets->fields["CBasePlayerController::m_iszPlayerName"]=kPlayerName;
 offsets->fields["C_BaseModelEntity::m_vecViewOffset"]=0x4100;offsets->fields["C_BaseEntity::m_lifeState"]=0x4000;offsets->fields["C_CSPlayerPawn::m_bGunGameImmunity"]=0x4001;
 std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(offsets));
 const uintptr_t c=offsets->client,e=offsets->engine,list=0x30000000,chunk=0x40000000,local=0x50000000,controller=0x60000000,pawn=0x70000000,node=0x80000000,localNodeAddress=0x90000000,bones=0xa0000000;
 Store(e+kBuildNumber,14194);Store(c+kEntityList,list);Store(c+kLocalPawn,local);Store(list+16,chunk);Store(chunk+kEntityStride,controller);Store(controller+kPawnHandle,std::uint32_t(2));Store(chunk+2*kEntityStride,pawn);
 Store(local+kScene,localNodeAddress);Store(localNodeAddress+kOrigin,Vec3{0,0,0});Store(local+kHealth,100);Store(local+kTeam,std::uint8_t(2));Store(local+0x4000,std::uint8_t(0));
 Store(pawn+kScene,node);Store(pawn+kHealth,100);Store(pawn+kTeam,std::uint8_t(3));Store(node+kOrigin,Vec3{100,6,0});Store(node+kDormant,std::uint8_t(0));Store(pawn+0x4000,std::uint8_t(0));Store(pawn+0x4001,std::uint8_t(0));Store(node+0x1c0,bones);Store(bones+6*32,Vec3{100,6,64});
 Store(local+0x4110,0.f);Store(local+0x4118,0.f);Store(local+0x4120,64.f);Store(c+kViewAngles,Vec3{0,0,17});
 aimConfig.enabled=aimConfig.players=true;aimConfig.fov=20;aimConfig.smoothness=1;
 auto frame=[&](bool blocked=false){ImGui::NewFrame();esp_overlay::UpdateAim((HWND)1,blocked);ImGui::Render();};
 io.AddMouseButtonEvent(1,true);frame();assert(aimWrites==1);Vec3 out{};local_memory::Read(c+kViewAngles,&out,sizeof(out));assert(out.y>3 && out.y<4 && out.z==17);
 int before=aimWrites;frame(true);assert(aimWrites==before);
 Store(pawn+0x4001,std::uint8_t(1));frame();assert(aimWrites==before);Store(pawn+0x4001,std::uint8_t(0));
 Store(pawn+kTeam,std::uint8_t(2));frame();assert(aimWrites==before);Store(pawn+kTeam,std::uint8_t(3));
 aimConfig.fov=1;Store(c+kViewAngles,Vec3{0,0,0});frame();assert(aimWrites==before);aimConfig.fov=20;
 Store(local+kHealth,0);frame();assert(aimWrites==before);Store(local+kHealth,100);
 aimConfig.visibilityCheck=true;frame();assert(aimWrites==before);aimConfig.visibilityCheck=false;
 io.AddMouseButtonEvent(1,false);frame();assert(aimWrites==before);
 io.AddMouseButtonEvent(1,true);aimConfig.reactionDelay=100;for(int i=0;i<6;++i)frame();assert(aimWrites==before);for(int i=0;i<3;++i)frame();assert(aimWrites>before);
 // A nearer challenger must not steal a valid lock; invalid locks reacquire.
 const uintptr_t secondController=0xb0000000,secondPawn=0xc0000000,secondNode=0xd0000000,secondBones=0xe0000000;
 Store(chunk+3*kEntityStride,secondController);Store(secondController+kPawnHandle,std::uint32_t(4));Store(chunk+4*kEntityStride,secondPawn);
 Store(secondPawn+kScene,secondNode);Store(secondPawn+kHealth,100);Store(secondPawn+kTeam,std::uint8_t(3));Store(secondNode+kOrigin,Vec3{100,2,0});Store(secondNode+kDormant,std::uint8_t(0));Store(secondPawn+0x4000,std::uint8_t(0));Store(secondPawn+0x4001,std::uint8_t(0));Store(secondNode+0x1c0,secondBones);Store(secondBones+6*32,Vec3{100,2,64});
 aimConfig.reactionDelay=0;aimConfig.targetLock=true;pollAt=0;Store(c+kViewAngles,Vec3{0,0,0});frame();assert(aimGate.target==2);
 Store(pawn+0x4001,std::uint8_t(1));Store(c+kViewAngles,Vec3{0,0,0});frame();assert(aimGate.target==4);
 Store(pawn+0x4001,std::uint8_t(0));Store(secondPawn+kHealth,0);Store(c+kViewAngles,Vec3{0,0,0});frame();assert(aimGate.target==2);
 aimConfig.targetLock=false;Store(secondPawn+kHealth,100);pollAt=0;Store(c+kViewAngles,Vec3{0,0,0});frame();assert(aimGate.target==4);
 auto updated=std::make_shared<runtime_offsets::Snapshot>(*offsets);
 updated->build=14195;updated->fields["CSkeletonInstance::m_modelState"]=0x140;
 Store(chunk+5*kEntityStride,uintptr_t(0xf0000000));Store(0xf0000000+kPawnHandle,std::uint32_t(6));Store(chunk+6*kEntityStride,local);
 Store(e+kBuildNumber,14195);Store(c+kViewAngles,Vec3{0,0,17});
 std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(updated));
 before=aimWrites;frame();assert(aimWrites==before+1);
 before=aimWrites;auto wrongBuild=std::make_shared<runtime_offsets::Snapshot>(*offsets);wrongBuild->build=14196;Store(e+kBuildNumber,14196);std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(wrongBuild));frame();assert(aimWrites==before);
 ImGui::DestroyContext();std::puts("PASS: mocked aiming writes, ESP independence, FOV/team/immunity/death/key/menu/advanced/build gates and reaction delay");
}
