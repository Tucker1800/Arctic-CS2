#include "src/menu/Base_Menu.cpp"
#include "src/menu/CArcticMenu.hpp"
#include "src/runtime/AppActions.hpp"
#include "imgui_internal.h"
#include <cassert>
#include <iostream>
#include <cstring>
int main() {
    // Round-trip every persisted field, validate failed imports are atomic, and exercise disk storage.
    configsInitialized=true; // Never read the user's startup config in a test.
    auto initial=CaptureConfig();
    aimSettings.enabled=true;aimSettings.fov=73;espEnabled=true;espRange=88;
    miscMovement[2]=true;settingsLeft[0]=true;espPalette.box.x=.42f;
    espBoxFill=true;espBoxFillColour=ImVec4(.1f,.2f,.3f,.4f);
    auto& selection=skin_changer::Get().perWeapon["weapon_ak47"];
    selection.skinId="test-finish";selection.wear=.23f;selection.seed=999;selection.statTrak=true;
    std::strcpy(selection.nameTag,"Test tag");
    auto saved=CaptureConfig();assert(ApplyConfig(initial));assert(ApplyConfig(saved));assert(CaptureConfig()==saved);
    auto invalid=saved;invalid["settings"]["aim.fov"]=9999;
    assert(!ApplyConfig(invalid));assert(CaptureConfig()==saved);
    auto legacy=saved;legacy["settings"].erase("miscUntrustedMode");
    legacy["settings"].erase("espBoxFill");
    for(const char* channel:{"r","g","b","a"})legacy["settings"].erase(std::string("colour.boxFill.")+channel);
    for(auto it=legacy["settings"].begin();it!=legacy["settings"].end();) {
        if(it.key().find("theme.")==0)it=legacy["settings"].erase(it);else ++it;
    }
    miscUntrustedMode=true;assert(ApplyConfig(legacy));assert(!miscUntrustedMode);
    assert(!espBoxFill && espBoxFillColour.x==0 && espBoxFillColour.w==0.5f);
    assert(ApplyConfig(saved));
    invalid=saved;invalid["settings"]["espEnabled"]="yes";assert(!ApplyConfig(invalid));assert(CaptureConfig()==saved);
    invalid=saved;invalid["skins"]["selections"]["weapon_ak47"]["wear"]=-1;
    assert(!ApplyConfig(invalid));assert(CaptureConfig()==saved);
    assert(SafeConfigName("../escape").empty());assert(SafeConfigName("My config")=="My config");
    const auto testFile=std::filesystem::temp_directory_path()/"arctic-config-smoke"/"roundtrip.json";
    assert(WriteConfigFile(testFile,saved));assert(ApplyConfig(initial));assert(ReadConfigFile(testFile));assert(CaptureConfig()==saved);
    setenv("ARCTIC_CONFIG_DIR",testFile.parent_path().string().c_str(),1);
    {std::ofstream out(testFile.parent_path()/"default.txt");out<<"roundtrip";}
    assert(ApplyConfig(initial));configsInitialized=false;InitializeConfigs();
    assert(CaptureConfig()==saved);assert(selectedConfig=="roundtrip");
    assert(WriteConfigFile(testFile.parent_path()/"keep.json",initial));
    assert(!DeleteConfig("../escape"));
    assert(DeleteConfig("roundtrip"));assert(CaptureConfig()==saved);
    assert(!std::filesystem::exists(testFile));assert(!std::filesystem::exists(testFile.parent_path()/"default.txt"));
    assert(std::filesystem::exists(testFile.parent_path()/"keep.json"));assert(selectedConfig.empty());
    std::filesystem::remove_all(testFile.parent_path());assert(ApplyConfig(initial));
    configStatus.clear();selectedConfig.clear();configNames.clear();
    ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr;
    io.Fonts->AddFontDefault();
    ConfigureArcticMenuFonts(io.Fonts->Fonts[0], nullptr);
    catalogue_images::SetAssetRoot(".");
    assert(SearchEntireMenu("import clipboard").total==1);
    for(int group:{1,2})for(int idx:skin_changer::WeaponChoices(cs2_catalogue::Get(),group,"","")) {
        const auto& model=cs2_catalogue::Get().weapons[idx];
        const auto art=skin_changer::FindBaseArtwork(cs2_catalogue::Get(),model);
        assert(!art.image.empty());
        if(group==1)assert(!art.paintedReference);
    }

    unsigned char* pixels; int w,h; io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    int frames=0;
    for (auto size : {ImVec2(1920,1080),ImVec2(1280,720),ImVec2(800,600),ImVec2(480,320)}) {
        io.DisplaySize=size; io.DeltaTime=1.f/60;
        for (int tab=0;tab<5;++tab) {
            activeTab=tab;
            for(int i=0;i<6;++i) {
                ImGui::NewFrame(); GetArcticMenu()->OnRenderMenu(); ImGui::Render();
                assert(ImGui::GetDrawData()->TotalVtxCount>0);
                ArcticMenuBounds bounds; assert(GetArcticMenuBounds(bounds));
                assert(bounds.width<=size.x && bounds.height<=size.y);
                if(size.x>=880 && size.y>=660) { assert(bounds.width==860); assert(bounds.height==640); }
                assert(bounds.x>=0 && bounds.y>=0);
                assert(bounds.x+bounds.width<=size.x+1 && bounds.y+bounds.height<=size.y+1);
                ++frames;
            }
        }
    }
    // Exercise icon navigation and the Settings unload action using pointer events.
    io.DisplaySize=ImVec2(1280,800);
    bool visible=true;
    auto frame=[&]() { ImGui::NewFrame(); GetArcticMenu()->OnRenderMenu(&visible); ImGui::Render(); };
    frame(); frame();
    auto click=[&](float x,float y) {
        auto* window=ImGui::FindWindowByName("##ArcticPreview");
        io.AddMousePosEvent(window->Pos.x+x*1.f,window->Pos.y+y*1.f);
        frame(); io.AddMouseButtonEvent(0,true); frame();
        io.AddMouseButtonEvent(0,false); frame();
    };
    // Exercise navigation with real ImGui pointer events, not direct tab changes.
    for (int tab=0; tab<5; ++tab) {
        click(34, 103.f + tab*52.f);
        assert(activeTab==tab);
    }
    // Global search finds other tabs and never activates a feature or session action.
    auto smoke=SearchEntireMenu("SMOKE CHECK");
    assert(!smoke.results.empty() && smoke.results.front().tab==0 && smoke.results.front().label=="Smoke Check");
    auto seed=SearchEntireMenu("pattern seed");
    assert(!seed.results.empty() && seed.results.front().tab==2);
    auto weapon=SearchEntireMenu("ak-47");
    bool foundWeapon=false,foundFinish=false;
    for(const auto& result:weapon.results) {foundWeapon|=result.weapon>=0;foundFinish|=result.skin>=0;}
    assert(foundWeapon && foundFinish);
    assert(SearchEntireMenu("__arctic_no_match__").results.empty());
    activeTab=0;std::snprintf(menuSearchQuery,sizeof(menuSearchQuery),"visuals max distance");frame();frame();
    click(600,30);io.AddKeyEvent(ImGuiKey_Enter,true);frame();
    io.AddKeyEvent(ImGuiKey_Enter,false);frame();frame();
    assert(activeTab==1 && !menuSearchQuery[0] && !espEnabled && espRange==50.f);
    ImGuiWindow* extraCard=nullptr;
    for(ImGuiWindow* window:ImGui::GetCurrentContext()->Windows)
        if(std::strstr(window->Name,"##extraCard"))extraCard=window;
    assert(extraCard && extraCard->Scroll.y>0 && !extraCard->ScrollbarY);
    std::snprintf(menuSearchQuery,sizeof(menuSearchQuery),"unload");frame();frame();
    click(600,30);io.AddKeyEvent(ImGuiKey_Enter,true);frame();
    io.AddKeyEvent(ImGuiKey_Enter,false);frame();frame();
    assert(activeTab==4 && !ExitRequested() && !menuSearchQuery[0]);
    auto bunny=SearchEntireMenu("bunny hop");
    assert(!bunny.results.empty() && bunny.results.front().tab==3 && bunny.results.front().label=="Bunny Hop");
    for(bool enabled:miscMovement)assert(!enabled);
    for(bool enabled:miscFeatures)assert(!enabled);
    for(bool enabled:miscLogEvents)assert(!enabled);
    activeTab=3;frame();frame();
    assert(!miscUntrustedMode);
    click(426,247);assert(!miscMovement[0]);
    click(270,216);assert(miscUntrustedMode);
    click(426,247);assert(miscMovement[0] && base_ui::GetLiveMiscSettings().bunnyHop);
    click(270,216);assert(!miscUntrustedMode && miscMovement[0] && !base_ui::GetLiveMiscSettings().bunnyHop);
    click(270,216);assert(miscUntrustedMode && base_ui::GetLiveMiscSettings().bunnyHop);
    click(806,211);assert(miscFeatures[2]);
    for(int i=1;i<9;++i)assert(!miscMovement[i]);
    for(int i=0;i<8;++i)if(i!=2)assert(!miscFeatures[i]);
    click(700,362);assert(!ImGui::GetCurrentContext()->OpenPopupStack.empty());
    frame();frame();
    ImGuiWindow* events=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    assert(events && events->Active);
    const ImVec2 menuAt=ImGui::FindWindowByName("##ArcticPreview")->Pos;
    click(events->Pos.x+events->Size.x-32-menuAt.x,
        events->Pos.y+events->WindowPadding.y+9-menuAt.y);
    assert(miscLogEvents[0]);
    io.AddKeyEvent(ImGuiKey_Escape,true);frame();
    io.AddKeyEvent(ImGuiKey_Escape,false);frame();
    // Features start off; master-disabled controls reject clicks.
    assert(!aimSettings.enabled && !aimSettings.players && !aimSettings.enemiesOnly && !aimSettings.team &&
        !aimSettings.visibilityCheck && !aimSettings.smokeCheck && !aimSettings.flashCheck &&
        !aimSettings.recoilControl && !aimSettings.silentAim && !aimSettings.autoStop);
    // Check the screenshot controls using pointer and keyboard input.
    activeTab=0;frame();frame();
    click(350,240);assert(!capturingAimKey);
    click(806,211);assert(!aimSettings.players);
    click(806,411);assert(!aimSettings.autoStop);
    click(430,363);assert(aimSettings.smoothness==5.f);
    click(426,211);assert(aimSettings.enabled);
    click(281,272);frame();frame();
    assert(!ImGui::GetCurrentContext()->OpenPopupStack.empty());
    ImGuiWindow* options=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    assert(options && options->WindowRounding>0);
    io.AddKeyEvent(ImGuiKey_Escape,true);frame();io.AddKeyEvent(ImGuiKey_Escape,false);frame();
    click(200,80);frame();
    click(350,240);assert(capturingAimKey);frame();frame();
    io.AddKeyEvent(ImGuiKey_K,true);frame();
    assert(!capturingAimKey && aimSettings.key==ImGuiKey_K);
    io.AddKeyEvent(ImGuiKey_K,false);frame();
    click(350,240);assert(capturingAimKey);frame();frame();
    io.AddKeyEvent(ImGuiKey_Escape,true);frame();
    assert(!capturingAimKey && aimSettings.key==ImGuiKey_K);
    io.AddKeyEvent(ImGuiKey_Escape,false);frame();
    click(806,211);assert(aimSettings.players);
    click(806,411);assert(aimSettings.autoStop);
    click(430,363);assert(aimSettings.smoothness>9.5f && aimSettings.smoothness<=10.f);
    click(430,481);assert(aimSettings.reactionDelay>450 && aimSettings.reactionDelay<=500);
    click(426,211);assert(!aimSettings.enabled);
    click(806,211);assert(aimSettings.players);
    const float previousSmoothness=aimSettings.smoothness;
    click(200,363);assert(aimSettings.smoothness==previousSmoothness);
    // Overflowing ESP cards scroll with their scrollbar hidden.
    activeTab=1; espEnabled=false; frame(); frame();
    click(386,228);assert(!espExtras[4]);
    click(386,175);assert(espEnabled);
    click(386,228);assert(espExtras[4]);
    click(386,175);assert(!espEnabled);
    click(386,228);assert(espExtras[4]);
    // Colour menus are blocked by the master and never activate their feature.
    click(351,304);assert(ImGui::GetCurrentContext()->OpenPopupStack.empty());
    espEnabled=true;frame();frame();
    assert(!espLeft[1]);click(351,304);frame();frame();
    assert(editedColour==&espPalette.name && !ImGui::GetCurrentContext()->OpenPopupStack.empty());
    ImGuiWindow* picker=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    const ImVec4 oldNameColour=espPalette.name;
    const ImVec2 menuOrigin=ImGui::FindWindowByName("##ArcticPreview")->Pos;
    click(picker->Pos.x+50-menuOrigin.x,picker->Pos.y+80-menuOrigin.y);
    assert(espPalette.name.x!=oldNameColour.x || espPalette.name.y!=oldNameColour.y || espPalette.name.z!=oldNameColour.z);
    assert(!espLeft[1]);
    io.AddKeyEvent(ImGuiKey_Escape,true);frame();io.AddKeyEvent(ImGuiKey_Escape,false);frame();
    click(200,80);frame();assert(ImGui::GetCurrentContext()->OpenPopupStack.empty());
    ImGuiWindow* playerCard=nullptr;
    for(ImGuiWindow* window:ImGui::GetCurrentContext()->Windows)
        if(std::strstr(window->Name,"##playerCard"))playerCard=window;
    assert(playerCard && !playerCard->ScrollbarY);
    ImGui::SetScrollY(playerCard,playerCard->ScrollMax.y);frame();frame();
    assert(!playerCard->ScrollbarY);
    // The studio grid selects a finish; filtering never replaces it, and the Vanilla card clears the finish.
    activeTab=2;auto& studio=skin_changer::Get();studio.group=0;studio.weaponId="weapon_ak47";
    studio.skinSearch[0]=0;studio.scrollSkin=false;frame();frame();
    ImGuiWindow* gallery=nullptr;
    for(ImGuiWindow* window:ImGui::GetCurrentContext()->Windows)
        if(std::strstr(window->Name,"##finishGallery"))gallery=window;
    assert(gallery && gallery->ScrollMax.y>0 && !gallery->ScrollbarY);
    ImGui::SetScrollY(gallery,0);frame();frame();
    auto* studioRoot=ImGui::FindWindowByName("##ArcticPreview");
    click(gallery->Pos.x+gallery->Size.x*.3f-studioRoot->Pos.x,gallery->Pos.y+35-studioRoot->Pos.y);
    const auto selectedFinish=studio.perWeapon[studio.weaponId].skinId;assert(!selectedFinish.empty());
    std::strcpy(studio.skinSearch,"__no_matching_finish__");frame();frame();
    assert(studio.perWeapon[studio.weaponId].skinId==selectedFinish);
    studio.skinSearch[0]=0;frame();frame();
    ImGui::SetScrollY(gallery,0);frame();frame();
    click(gallery->Pos.x+gallery->Size.x*.1f-studioRoot->Pos.x,gallery->Pos.y+35-studioRoot->Pos.y);
    assert(studio.perWeapon[studio.weaponId].skinId.empty());
    activeTab=4; frame();frame();
    assert(WriteConfigFile(ConfigDirectory()/"Delete test.json",CaptureConfig()));
    selectedConfig="Delete test";RefreshConfigs();frame();frame();
    ImGuiWindow* configList=nullptr;
    for(ImGuiWindow* window:ImGui::GetCurrentContext()->Windows)
        if(std::strstr(window->Name,"##configs"))configList=window;
    assert(configList);
    const auto* menuWindow=ImGui::FindWindowByName("##ArcticPreview");
    click(configList->WorkRect.Max.x-12-menuWindow->Pos.x,configList->DC.CursorStartPos.y+12-menuWindow->Pos.y);
    assert(selectedConfig.empty());assert(!std::filesystem::exists(ConfigDirectory()/"Delete test.json"));
    std::filesystem::remove_all(ConfigDirectory());
    // Locate the actual Unload button after the expanded interface controls.
    ImGuiWindow* session=nullptr;
    for(ImGuiWindow* window:ImGui::GetCurrentContext()->Windows)
        if(std::strstr(window->Name,"##visualCard"))session=window;
    assert(session);
    click(650,session->DC.CursorMaxPos.y-menuWindow->Pos.y-14); assert(ExitRequested());
    ImGui::DestroyContext();
    std::cout << "PASS: " << frames << " frames, all five tabs at four sizes; JSON configs/defaults/validation, Misc controls/defaults, global search/navigation, master gating/colour menus, Aimbot controls/key capture, hidden-bar scrolling and Settings unload\n";
}
