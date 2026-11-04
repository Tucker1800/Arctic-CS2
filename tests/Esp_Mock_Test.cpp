#define ARCTIC_MOCK_MEMORY
#include "src/visuals/esp/EspOverlay.cpp"
#include <map>
#include <vector>
#include <cassert>
#include <cstring>
#include <cwchar>
#include <atomic>
std::map<uintptr_t,std::vector<unsigned char>> mem;
base_ui::LiveEspSettings settings{true,true,true,true,false,false,IM_COL32(255,0,0,255),IM_COL32(255,255,255,255),IM_COL32(0,255,0,255)};
namespace base_ui {LiveAimSettings GetLiveAimSettings(){return {};} LiveTriggerSettings GetLiveTriggerSettings(){return {};} int GetWeaponLabelMode(){return 0;} LiveEspSettings GetLiveEspSettings(){return settings;}}
namespace local_memory {
bool Read(uintptr_t address,void* dst,size_t size) {
 auto it=mem.find(address);if(it==mem.end() || it->second.size()<size) return false;
 std::memcpy(dst,it->second.data(),size);return true;
}
bool Write(uintptr_t address,const void* src,size_t size) {
 auto it=mem.find(address);if(it==mem.end() || it->second.size()<size) return false;
 std::memcpy(it->second.data(),src,size);return true;
}
}
template<class T> void put(uintptr_t addr,T value){mem[addr]=std::vector<unsigned char>(sizeof(T));std::memcpy(mem[addr].data(),&value,sizeof(T));}
extern "C" {
HANDLE CreateToolhelp32Snapshot(DWORD,DWORD){return (HANDLE)1;}
BOOL Module32FirstW(HANDLE,MODULEENTRY32W* out){out->modBaseAddr=(unsigned char*)0x10000000;std::wcscpy(out->szModule,L"client.dll");return 1;}
BOOL Module32NextW(HANDLE,MODULEENTRY32W* out){if(std::wcscmp(out->szModule,L"engine2.dll")==0)return 0;out->modBaseAddr=(unsigned char*)0x20000000;std::wcscpy(out->szModule,L"engine2.dll");return 1;}
BOOL CloseHandle(HANDLE){return 1;}
BOOL ReadProcessMemory(HANDLE,LPCVOID address,void* dst,SIZE_T count,SIZE_T* out) {
 auto it=mem.find(reinterpret_cast<uintptr_t>(address));
 if(it==mem.end()||it->second.size()<count){*out=0;return 0;}
 std::memcpy(dst,it->second.data(),count);*out=count;return 1;
}
BOOL WriteProcessMemory(HANDLE,LPVOID address,const void* src,SIZE_T count,SIZE_T* out) {
 auto it=mem.find(reinterpret_cast<uintptr_t>(address));
 if(it==mem.end()||it->second.size()<count){*out=0;return 0;}
 std::memcpy(it->second.data(),src,count);*out=count;return 1;
}
unsigned long WaitForSingleObject(HANDLE,DWORD){return WAIT_TIMEOUT;}
BOOL IsWindow(HWND){return 1;}
DWORD GetWindowThreadProcessId(HWND,DWORD* pid){*pid=44;return 1;}
HANDLE OpenProcess(DWORD,BOOL,DWORD){return (HANDLE)1;}
ULONGLONG GetTickCount64(){static std::atomic<ULONGLONG> tick{1000};return tick.fetch_add(100)+100;}

DWORD GetCurrentProcessId(){return 44;}
HMODULE GetModuleHandleW(const wchar_t* name){return (HMODULE)(std::wcscmp(name,L"client.dll")==0?0x10000000:0x20000000);}
}
int main(){
 ImGui::CreateContext(); auto& io=ImGui::GetIO();io.DisplaySize=ImVec2(1280,720);io.DeltaTime=1.f/60;io.IniFilename=nullptr;
 unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
 ImGui::NewFrame();
 ImVec2 fillCorners[8]={{10,10},{20,10},{10,30},{20,30},{15,5},{25,5},{15,25},{25,25}};
 bool fillValid[8]={true,true,true,true,true,true,true,true};
 auto* fillDraw=ImGui::GetBackgroundDrawList();
 assert(esp_style::FillBox3D(fillDraw,fillCorners,fillValid,IM_COL32(0,0,0,128)));
 const int filledVertices=fillDraw->VtxBuffer.Size;assert(filledVertices>0);
 fillValid[0]=false;assert(!esp_style::FillBox3D(fillDraw,fillCorners,fillValid,IM_COL32(0,0,0,128)));
 assert(fillDraw->VtxBuffer.Size==filledVertices);ImGui::Render();
 uintptr_t c=0x10000000,e=0x20000000,list=0x30000000,chunk=0x40000000;
 uintptr_t local=0x50000000,controller=0x60000000,pawn=0x70000000,node=0x80000000;
 put(e+kBuildNumber,build_compatibility::fixedLayoutBuild);put(c+kEntityList,list);put(c+kLocalPawn,local);
 struct Matrix{float v[16];}; Matrix mat{};mat.v[0]=.01f;mat.v[6]=.01f;mat.v[15]=1.f;put(c+kViewMatrix,mat);
 put(local+kTeam,std::uint8_t(2));put(local+kHealth,100);put(list+16,chunk);
 put(chunk+kEntityStride,controller);put(controller+kPawnHandle,std::uint32_t(2));put(chunk+kEntityStride*2,pawn);
 put(pawn+kScene,node);put(pawn+kHealth,75);put(pawn+kTeam,std::uint8_t(3));put(node+kDormant,std::uint8_t(0));put(node+kOrigin,Vec3{0,0,0});
 std::vector<unsigned char> name(127,0);std::memcpy(name.data(),"Target",6);mem[controller+kPlayerName]=name;
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(players.size()==1);assert(std::strcmp(esp_overlay::Status(),"ESP: connected")==0);assert(std::strstr(esp_overlay::Diagnostics(),"Players: 1"));assert(std::strstr(esp_overlay::Diagnostics(),"On screen: 1"));assert(ImGui::GetDrawData()->TotalVtxCount>0);
 *esp_overlay::PredictionMs()=20.f; put(node+kOrigin,Vec3{5,0,0});
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();
 assert(motion.at(node).velocity.x>0.f); assert(esp_overlay::SampleMs()>0.f);
 settings.box2d=false;settings.box3d=true;settings.name=false;settings.health=false;
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();
 assert(ImGui::GetDrawData()->TotalVtxCount>0);
 settings.box3d=false;ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();
 assert(ImGui::GetDrawData()->TotalVtxCount==0);
 uintptr_t localScene=0x90000000;put(local+kScene,localScene);put(localScene+kOrigin,Vec3{-100,0,0});
 settings.snapLines=true;settings.snapColour=IM_COL32(255,255,255,255);settings.maxDistance=1.f;
 put(node+kOrigin,Vec3{0,0,0});
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(ImGui::GetDrawData()->TotalVtxCount==0);
 settings.maxDistance=10.f;
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(ImGui::GetDrawData()->TotalVtxCount>0);
 settings.snapLines=false;settings.distanceLabel=true;settings.distanceColour=IM_COL32(255,255,255,255);
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(ImGui::GetDrawData()->TotalVtxCount>0);
 settings.distanceLabel=false;
 uintptr_t weapon=0xa0000000,weaponNode=0xb0000000,identity=0xc0000000,weaponName=0xd0000000;
 put(list+kHighestEntityIndex,65);put(chunk+kEntityStride*65,weapon);
 put(weapon+kIdentity,identity);put(identity+kDesignerName,weaponName);
 put(weapon+kOwner,std::uint32_t(0xffffffffu));put(weapon+kScene,weaponNode);
 put(weaponNode+kDormant,std::uint8_t(0));put(weaponNode+kOrigin,Vec3{0,0,0});
 std::vector<unsigned char> weaponText(63,0);std::memcpy(weaponText.data(),"weapon_ak47",11);mem[weaponName]=weaponText;
 // Valid collision bounds, rotation and safe fallback are used for world boxes.
 uintptr_t collision=0xe0000000;put(weapon+kCollision,collision);
 put(collision+kBoundsMin,Vec3{-24,-6,-3});put(collision+kBoundsMax,Vec3{24,6,8});
 put(weaponNode+kRotation,Vec3{0,0,0});
 WorldWeapon sample{weapon,weaponNode,"ak47",0};ImVec2 worldMin,worldMax;
 assert(projectWorldBounds(sample,Vec3{0,0,0},io.DisplaySize,worldMin,worldMax));
 const float unrotatedWidth=worldMax.x-worldMin.x;
 put(weaponNode+kRotation,Vec3{0,90,0});
 assert(projectWorldBounds(sample,Vec3{0,0,0},io.DisplaySize,worldMin,worldMax));
 assert(worldMax.x-worldMin.x<unrotatedWidth);
 put(weaponNode+kRotation,Vec3{0,0,0});
 put(collision+kBoundsMin,Vec3{100,100,100}); // Invalid bounds fall back safely.
 for(int kind:{0,1,3}){sample.kind=kind;assert(projectWorldBounds(sample,Vec3{0,0,0},io.DisplaySize,worldMin,worldMax));}
 const float oldW=matrix[15];matrix[15]=-1;
 assert(!projectWorldBounds(sample,Vec3{0,0,0},io.DisplaySize,worldMin,worldMax));matrix[15]=oldW;
 settings.droppedWeapons=true;settings.weaponWorldColour=IM_COL32(255,255,255,255);
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(weapons.size()==1);assert(ImGui::GetDrawData()->TotalVtxCount>40);
 put(weapon+kOwner,std::uint32_t(5));ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(ImGui::GetDrawData()->TotalVtxCount==0);
 settings.droppedWeapons=false;
 std::vector<esp_overlay::ChamsTarget> targets;
 assert(esp_overlay::ChamsTargets(targets) && targets.size()==1 && targets[0].pawn==pawn);
 settings.maxDistance=1.f;assert(esp_overlay::ChamsTargets(targets) && targets.size()==1);
 put(node+kOrigin,Vec3{10000,0,0});assert(esp_overlay::ChamsTargets(targets) && targets.size()==1);
 put(node+kOrigin,Vec3{0,0,0});settings.maxDistance=10.f;
 put(pawn+kRenderColour,std::uint32_t(0xffffffff));
 settings.experimentalTint=true;settings.tintColour=0xffaa44cc;
 ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();
 bool tinted=false;
 for(int tries=0;tries<100 && !tinted;++tries) {
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  std::lock_guard<std::mutex> guard(stateMutex);std::uint32_t value=0;std::memcpy(&value,mem[pawn+kRenderColour].data(),sizeof(value));tinted=value==settings.tintColour;
 }
 assert(tinted);
 settings.experimentalTint=false;ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();
 {std::lock_guard<std::mutex> guard(stateMutex);std::uint32_t restored=0;std::memcpy(&restored,mem[pawn+kRenderColour].data(),sizeof(restored));assert(restored==0xffffffff);}
 settings.teamCheck=true;put(pawn+kTeam,std::uint8_t(2));ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(players.size()==1);assert(std::strstr(esp_overlay::Diagnostics(),"On screen: 0"));assert(ImGui::GetDrawData()->TotalVtxCount==0);
 assert(esp_overlay::ChamsTargets(targets) && targets.empty());
 put(e+kBuildNumber,0);esp_overlay::Shutdown();ImGui::NewFrame();esp_overlay::Render((HWND)1);ImGui::Render();assert(!process);assert(std::strstr(esp_overlay::Status(),"unsupported"));
 ImGui::DestroyContext();std::puts("PASS: mock ESP, world boxes/rotation/fallback/near-plane, chams independent range, tint restoration, team filter, build mismatch");
}

