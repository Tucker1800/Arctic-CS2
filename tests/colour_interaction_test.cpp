#include "imgui.h"
#include "imgui_internal.h"
#include "base_menu.cpp"
#include <cassert>
#include <cstdio>
namespace catalogue_images {
void SetMetalDevice(void*) {}
ImTextureID Get(const char*) {return ImTextureID();}
ImTextureID GetLocalPreview() {return ImTextureID();}
ImTextureID GetESPPreview() {return ImTextureID(1);}
ImTextureID GetESPPreviewMask() {return ImTextureID(1);}
bool GetSize(const char*,float*,float*) {return false;}
void Shutdown() {}
}
void frame(){ImGui::NewFrame();bool visible=true,stop=false;base_ui::Render(&visible,&stop);ImGui::Render();}
void click(float x,float y){auto& io=ImGui::GetIO();io.AddMousePosEvent(x,y);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();frame();}
int main(){
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.DisplaySize=ImVec2(1280,800);io.DeltaTime=1.f/60;io.IniFilename=nullptr;
    base_ui::Configure();unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    frame();frame();auto* menu=ImGui::FindWindowByName("##ArcticPreview");assert(menu);
    ImVec2 origin=menu->Pos;
    auto& g=*ImGui::GetCurrentContext();
    int passed=0;
    auto verify=[&](const char* name,float x,float y,ImVec4& colour,bool& enabled) {
        const ImVec4 before=colour;
        click(origin.x+x*1.f,origin.y+y*1.f);
        assert(!g.OpenPopupStack.empty());
        auto* popup=g.OpenPopupStack.back().Window;assert(popup && popup->Active);
        click(popup->Pos.x+35,popup->Pos.y+100);
        const bool changed=before.x!=colour.x || before.y!=colour.y || before.z!=colour.z;
        if(!changed || !enabled) {std::fprintf(stderr,"FAIL %s: changed=%d enabled=%d\n",name,changed,enabled);std::abort();}
        click(origin.x+20,origin.y+90);frame();
        assert(g.OpenPopupStack.empty());
        const ImU32 expected=ImGui::ColorConvertFloat4ToU32(colour)&0x00ffffff;
        bool previewUsesColour=false;
        auto* draw=ImGui::FindWindowByName("##ArcticPreview")->DrawList;
        for(const auto& vertex:draw->VtxBuffer) if(vertex.pos.x>origin.x+487*1.f && vertex.pos.x<origin.x+883*1.f && vertex.pos.y>origin.y+216*1.f && vertex.pos.y<origin.y+599*1.f && (vertex.col&0x00ffffff)==expected) previewUsesColour=true;
        if(!previewUsesColour) {std::fprintf(stderr,"FAIL %s: preview draw commands do not use edited RGB\n",name);std::abort();}
        ++passed;
    };
    espLeft[0]=false;verify("Box off -> visible",449,259,espPalette.box,espLeft[0]);
    espLeft[3]=true;espLeft[0]=false;verify("3D box",449,259,espPalette.box3d,espLeft[3]);espLeft[3]=false;espLeft[0]=true;
    espLeft[1]=false;verify("Name",449,311,espPalette.name,espLeft[1]);
    espLeft[2]=false;verify("Health",449,338,espPalette.health,espLeft[2]);
    espExtras[1]=false;verify("Skeleton",449,365,espPalette.skeleton,espExtras[1]);
    espExtras[3]=false;verify("Distance",449,392,espPalette.distance,espExtras[3]);
    for(int i=0;i<4;i++) {espRight[i]=false;verify("World",449,505+i*27,espPalette.world[i],espRight[i]);}
    espExtras[0]=false;verify("Snap lines",1058,230,espPalette.snap,espExtras[0]);
    espExtras[2]=false;verify("Weapon label",1058,256,espPalette.weapon,espExtras[2]);
    for(int i=0;i<5;i++) {espDetails[i]=false;verify("Extra",1058,282+i*26,espPalette.details[i],espDetails[i]);}
    chamsMode=2;chamsInView=false;verify("Chams in view",1058,564,chamsVisible,chamsInView);assert(chamsMode==2);
    chamsMode=2;chamsBehindWalls=false;verify("Chams behind walls",1058,592,chamsOccluded,chamsBehindWalls);assert(chamsMode==2);
    std::printf("PASS: %d colour pickers changed live RGB values, activated the corresponding preview and updated its actual draw colours; both box modes and Chams-from-Off checked\n",passed);
    ResetValues();assert(!chamsBehindWalls && chamsMode==0 && espLeft[0] && !espLeft[3]);
    auto settings=base_ui::GetLiveEspSettings();
    assert(settings.enabled && settings.box2d && settings.name && settings.health && !settings.teamCheck);
    assert(settings.boxColour==ImGui::ColorConvertFloat4ToU32(espPalette.box));
    espLeft[0]=false;espLeft[3]=true;espExtras[4]=true;espEnabled=false;
    settings=base_ui::GetLiveEspSettings();
    assert(!settings.enabled && !settings.box2d && settings.teamCheck);

    ImGui::DestroyContext();
}
