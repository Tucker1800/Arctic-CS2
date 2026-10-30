#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif
#include "base_menu.h"
#include "ArcticUiControls.hpp"
#include "skin_changer.h"
#include "imgui.h"
#include "CsgoWeaponIcons.h"
#include "EspVisualStyle.hpp"
#include <algorithm>
#include <fstream>
#include <string>
#include <cstdlib>
#include <cstdio>
#include <sstream>
#include <vector>
#include <filesystem>
#include <cmath>
#include "third_party/json.hpp"

namespace {
    // Five pages in the same order as the sidebar and icon switch.
    int activeTab = 1;
    int activeProfile = 0;
    bool profileSaved = false;
    std::string menuTitle = "CS2";
    std::string menuSubtitle = "EXTERNAL";
    ImFont* gTitleFont = nullptr;

    const char* tabs[5] = { "Aimbot", "ESP", "Skin Changer", "Misc", "Settings" };

    // Boolean flags
    bool espEnabled = false;
    bool espLeft[4] = { false, false, false, false };
    bool espRight[4] = { false, false, false, false };
    bool espExtras[5] = { false, false, false, false, false };
    bool espDetails[5] = { false, false, false, false, false };
    float espRange = 50.f;
    int chamsMode = 0; // Material style: Off, Flat, Shaded, Glow.
    int weaponLabelMode = 0; // 0 = Off, 1 = Text, 2 = Icons.
    bool chamsInView = false;
    bool chamsBehindWalls = false;
    int handsChams=0,heldWeaponChams=0;
    ImVec4 handsChamsColour=ImVec4(.25f,.85f,1.f,1.f),heldWeaponChamsColour=ImVec4(.75f,.32f,1.f,1.f);
    ImVec4 chamsVisibleGlow=ImVec4(.25f,.85f,1.f,1.f),chamsHiddenGlow=ImVec4(.25f,.85f,1.f,1.f);
    ImVec4 chamsVisible = ImVec4(.22f, .65f, 1.f, 1.f);
    ImVec4 chamsOccluded = ImVec4(.75f, .32f, 1.f, 1.f);
    // Menu configuration only; no aiming or input automation is performed here.
    struct AimSettings {
        bool enabled = false;
        ImGuiKey key = ImGuiKey_MouseRight;
        int mode = 0, bone = 0;
        float smoothness = 5.f, fov = 120.f;
        int reactionDelay = 0;
        bool players = false, enemiesOnly = false, team = false;
        bool visibilityCheck = false, smokeCheck = false, flashCheck = false;
        bool recoilControl = false, silentAim = false, autoStop = false;
    };
    AimSettings aimSettings;
    bool capturingAimKey = false;
    int aimCaptureFrame = 0;

    const char* AimKeyName(ImGuiKey key) {
        switch(key) {
        case ImGuiKey_MouseLeft: return "Mouse 1";
        case ImGuiKey_MouseRight: return "Mouse 2";
        case ImGuiKey_MouseMiddle: return "Mouse 3";
        case ImGuiKey_MouseX1: return "Mouse 4";
        case ImGuiKey_MouseX2: return "Mouse 5";
        default: return ImGui::GetKeyName(key);
        }
    }
    const char* miscMovementLabels[]={"Bunny Hop","Air Strafe","Jump Bug","No Fall Damage",
        "Standalone Quick Stop","Strafe Assist","Edge Jump","Slow Walk","Fast Ladder"};
    const char* miscFeatureLabels[]={"Quick Switch","Super Toss","Prevent AFK Kick","Unlock Loadout","Hit Sound",
        "Automatic Purchase","Automatic Grenade Release","Auto-Accept Matchmaking"};
    const char* miscLogLabels[]={"Hits","Misses","Damage","Purchases","Round Events"};
    bool miscMovement[9]{},miscFeatures[8]{},miscLogEvents[5]{};
    bool settingsLeft[4] = { false, false, false, false };
    bool settingsRight[4] = { false, false, false, false };


    struct MenuSearchResult {
        int tab;
        std::string section, label, keywords;
        int weapon = -1, skin = -1;
    };
    struct MenuSearchResponse {
        std::vector<MenuSearchResult> results;
        int total = 0;
    };
    char menuSearchQuery[96]{};
    std::string searchRevealLabel;
    int searchRevealTab = -1;
    bool searchNeedsScroll = false;
    double searchHighlightUntil = 0;

    MenuSearchResponse SearchEntireMenu(const std::string& query) {
        static const MenuSearchResult settings[] = {
            {0,"Targeting","Enable Aimbot","master aim"},{0,"Targeting","Aim Key","bind hotkey mouse keyboard"},
            {0,"Targeting","Aim Mode","hold toggle"},{0,"Targeting","Target Bone","head neck chest stomach pelvis"},
            {0,"Targeting","Smoothness","smooth aim slider"},{0,"Targeting","FOV","field of view"},
            {0,"Targeting","Reaction Delay","reaction time milliseconds"},
            {0,"Filters & Tweaks","Target Players",""},{0,"Filters & Tweaks","Target Enemies Only",""},
            {0,"Filters & Tweaks","Target Team","teammates"},{0,"Filters & Tweaks","Visibility Check","visible"},
            {0,"Filters & Tweaks","Smoke Check",""},{0,"Filters & Tweaks","Flash Check","flashbanged"},
            {0,"Filters & Tweaks","Recoil Control",""},{0,"Filters & Tweaks","Silent Aim",""},{0,"Filters & Tweaks","Auto Stop",""},
            {1,"Players & world","ESP enabled","master overlay"},{1,"Players & world","Team check","team filter"},
            {1,"Players & world","Box","2d 3d player boxes"},{1,"Players & world","Player name","names"},
            {1,"Players & world","Health bar","hp"},{1,"Players & world","Skeleton","bones"},
            {1,"Players & world","Distance label","range metres"},
            {1,"World","Weapons","dropped weapons"},{1,"World","Chickens",""},{1,"World","Hostages",""},
            {1,"World","Other entities",""},{1,"Chams","Style","chams material flat shaded glow"},
            {1,"Chams","Visible","chams in view colour"},{1,"Chams","Behind walls","chams occluded colour"},
            {1,"Extra","Snap lines",""},{1,"Extra","Weapon","text icons weapon label"},
            {1,"Extra","Radar (2D)","radar"},{1,"Extra","Grenade prediction","trajectory"},
            {1,"Extra","Defuse kit",""},{1,"Extra","Dropped bomb","c4"},
            {1,"Extra","Spectator list","spectators"},{1,"Extra","Max distance","range metres slider"},
            {2,"Finish settings","Float / Wear","float wear slider factory new minimal wear field tested well worn battle scarred"},{2,"Finish settings","Pattern Seed","seed pattern slider"},
            {2,"Finish settings","StatTrak preview","stat trak kills counter"},{2,"Finish settings","Name Tag","name"},
            {2,"Finish settings","Remove skin","vanilla default finish"},
            {2,"Catalogue","Weapons","guns"},{2,"Catalogue","Knives","knife"},{2,"Catalogue","Gloves","glove"},
            {2,"Catalogue","Other",""},
            {3,"Movement","Bunny Hop","bhop jump"},{3,"Movement","Air Strafe","autostrafe"},
            {3,"Movement","Jump Bug",""},{3,"Movement","No Fall Damage","jumpbug fall"},
            {3,"Movement","Standalone Quick Stop","stop movement"},{3,"Movement","Strafe Assist",""},
            {3,"Movement","Edge Jump",""},{3,"Movement","Slow Walk",""},{3,"Movement","Fast Ladder",""},
            {3,"Features","Quick Switch","weapon switch"},{3,"Features","Super Toss","grenade"},
            {3,"Features","Prevent AFK Kick","anti afk"},{3,"Features","Unlock Loadout","inventory loadout unlock"},
            {3,"Features","Hit Sound","hitsound audio"},
            {3,"Features","Automatic Purchase","auto buy autobuy"},{3,"Features","Automatic Grenade Release",""},
            {3,"Features","Auto-Accept Matchmaking","auto accept queue"},
            {3,"Features","Log Events","hits misses damage purchases round events logs"},
            {4,"Configurations","Save","json config profile"},{4,"Configurations","Load","json config profile"},
            {4,"Configurations","Set Default","startup config profile"},{4,"Configurations","Export to Clipboard","json config copy"},
            {4,"Configurations","Import from Clipboard","json config paste"},
            {4,"Interface","Enable animations",""},{4,"Interface","Compact mode",""},{4,"Interface","Debug layout",""},
            {4,"Interface","Extra borders",""},{4,"Appearance & session","Blue accents","colours colors theme"},
            {4,"Appearance & session","Preview grid",""},{4,"Appearance & session","Show status",""},
            {4,"Appearance & session","Extra markers",""},{4,"Session","Unload","close exit quit"}
        };
        std::string lowered=query;
        std::transform(lowered.begin(),lowered.end(),lowered.begin(),[](unsigned char c){return char(std::tolower(c));});
        std::vector<std::string> tokens;
        std::istringstream words(lowered);std::string token;
        while(words>>token)tokens.push_back(token);
        MenuSearchResponse response;
        if(tokens.empty())return response;
        auto add=[&](const MenuSearchResult& result) {
            std::string text=std::string(tabs[result.tab])+" "+result.section+" "+result.label+" "+result.keywords;
            std::transform(text.begin(),text.end(),text.begin(),[](unsigned char c){return char(std::tolower(c));});
            for(const auto& word:tokens)if(text.find(word)==std::string::npos)return;
            ++response.total;
            if(response.results.size()<100)response.results.push_back(result);
        };
        for(const auto& setting:settings)add(setting);
        const auto& catalogue=cs2_catalogue::Get();
        for(int i=0;i<int(catalogue.weapons.size());++i) {
            const auto& weapon=catalogue.weapons[i];
            add({2,"Weapons",weapon.name,weapon.category,i,-1});
        }
        for(int i=0;i<int(catalogue.skins.size());++i) {
            const auto& skin=catalogue.skins[i];
            add({2,"Finishes",skin.name,skin.phase+" "+skin.collections,-1,i});
        }
        return response;
    }

    void NavigateSearchResult(const MenuSearchResult& result) {
        activeTab=result.tab;menuSearchQuery[0]=0;capturingAimKey=false;
        searchRevealTab=result.tab;searchRevealLabel=result.label;
        searchNeedsScroll=true;searchHighlightUntil=ImGui::GetTime()+3.0;
        if(result.tab!=2)return;
        auto& state=skin_changer::Get();
        auto& catalogue=cs2_catalogue::Get();
        state.weaponSearch[0]=state.skinSearch[0]=0;
        state.categoryFilter.clear();state.rarityFilter.clear();
        int weaponIndex=result.weapon;
        if(result.skin>=0) {
            const auto& skin=catalogue.skins[result.skin];
            for(int i=0;i<int(catalogue.weapons.size());++i)
                if(catalogue.weapons[i].id==skin.weaponId){weaponIndex=i;break;}
        }
        if(weaponIndex>=0) {
            const auto& weapon=catalogue.weapons[weaponIndex];
            state.group=skin_changer::GroupFor(weapon);state.weaponId=weapon.id;
            state.scrollWeapon=true;
            if(result.skin>=0) {
                const auto& skin=catalogue.skins[result.skin];
                auto& chosen=state.perWeapon[weapon.id];
                chosen.skinId=skin.id;chosen.wear=skin.hasWearRange?skin.minFloat:.07f;
                chosen.seed=321;chosen.statTrak=false;state.scrollSkin=true;profileSaved=false;
            }
        } else if(result.section=="Catalogue") {
            const char* groups[]={"Weapons","Knives","Gloves","Other"};
            for(int i=0;i<4;++i)if(result.label==groups[i]){state.group=i;state.weaponId.clear();break;}
        }
    }

    // Color palette for ESP and Chams.
    struct EspPalette {
        ImVec4 box = ImVec4(1.f, .19f, .39f, 1.f);
        ImVec4 name = ImVec4(.95f, .97f, 1.f, 1.f);
        ImVec4 health = ImVec4(.25f, .96f, .53f, 1.f);
        ImVec4 box3d = ImVec4(.65f, .42f, 1.f, 1.f);
        ImVec4 skeleton = ImVec4(.4f, .8f, 1.f, 1.f);
        ImVec4 distance = ImVec4(.65f, .85f, 1.f, 1.f);
        ImVec4 team = ImVec4(.1f, .7f, 1.f, 1.f);
        ImVec4 snap = ImVec4(1.f, .8f, .25f, 1.f);
        ImVec4 weapon = ImVec4(.3f, 1.f, .55f, 1.f);
        ImVec4 world[4] = { ImVec4(.3f,1.f,.55f,1.f),ImVec4(.8f,.3f,1.f,1.f),ImVec4(.95f,.45f,.85f,1.f),ImVec4(1.f,.85f,.25f,1.f) };
        ImVec4 details[5] = { ImVec4(1.f,.25f,.45f,1.f),ImVec4(.4f,.75f,1.f,1.f),ImVec4(.3f,1.f,.65f,1.f),ImVec4(1.f,.7f,.2f,1.f),ImVec4(.65f,.7f,1.f,1.f) };
    };

    EspPalette espPalette;

    using ConfigJson = nlohmann::json;
    std::string configStatus, selectedConfig;
    char configName[49]="My config";
    std::vector<std::string> configNames;
    bool configsInitialized=false;

    template<class Visitor> void VisitConfig(Visitor visit) {
        visit("espEnabled",espEnabled);
        visit("espRange",espRange);
        visit("chamsMode",chamsMode);
        visit("weaponLabelMode",weaponLabelMode);
        visit("chamsInView",chamsInView);
        visit("chamsBehindWalls",chamsBehindWalls);
        visit("chams.hands",handsChams);visit("chams.heldWeapon",heldWeaponChams);
        visit("aim.enabled",aimSettings.enabled);
        visit("aim.key",aimSettings.key);
        visit("aim.mode",aimSettings.mode);
        visit("aim.bone",aimSettings.bone);
        visit("aim.smoothness",aimSettings.smoothness);
        visit("aim.fov",aimSettings.fov);
        visit("aim.reactionDelay",aimSettings.reactionDelay);
        visit("aim.players",aimSettings.players);
        visit("aim.enemiesOnly",aimSettings.enemiesOnly);
        visit("aim.team",aimSettings.team);
        visit("aim.visibilityCheck",aimSettings.visibilityCheck);
        visit("aim.smokeCheck",aimSettings.smokeCheck);
        visit("aim.flashCheck",aimSettings.flashCheck);
        visit("aim.recoilControl",aimSettings.recoilControl);
        visit("aim.silentAim",aimSettings.silentAim);
        visit("aim.autoStop",aimSettings.autoStop);
        for(int i=0;i<4;++i)visit(std::string("espLeft.")+std::to_string(i),espLeft[i]);
        for(int i=0;i<4;++i)visit(std::string("espRight.")+std::to_string(i),espRight[i]);
        for(int i=0;i<5;++i)visit(std::string("espExtras.")+std::to_string(i),espExtras[i]);
        for(int i=0;i<5;++i)visit(std::string("espDetails.")+std::to_string(i),espDetails[i]);
        for(int i=0;i<9;++i)visit(std::string("miscMovement.")+std::to_string(i),miscMovement[i]);
        for(int i=0;i<8;++i)visit(std::string("miscFeatures.")+std::to_string(i),miscFeatures[i]);
        for(int i=0;i<5;++i)visit(std::string("miscLogEvents.")+std::to_string(i),miscLogEvents[i]);
        for(int i=0;i<4;++i)visit(std::string("settingsLeft.")+std::to_string(i),settingsLeft[i]);
        for(int i=0;i<4;++i)visit(std::string("settingsRight.")+std::to_string(i),settingsRight[i]);
        auto colour=[&](const std::string& name,ImVec4& c) {
            visit(name+".r",c.x);visit(name+".g",c.y);visit(name+".b",c.z);visit(name+".a",c.w);
        };
        colour("colour.box",espPalette.box);
        colour("colour.name",espPalette.name);
        colour("colour.health",espPalette.health);
        colour("colour.box3d",espPalette.box3d);
        colour("colour.skeleton",espPalette.skeleton);
        colour("colour.distance",espPalette.distance);
        colour("colour.team",espPalette.team);
        colour("colour.snap",espPalette.snap);
        colour("colour.weapon",espPalette.weapon);
        for(int i=0;i<4;++i)colour("colour.world."+std::to_string(i),espPalette.world[i]);
        for(int i=0;i<5;++i)colour("colour.details."+std::to_string(i),espPalette.details[i]);
        colour("colour.chamsHands",handsChamsColour);colour("colour.chamsHeldWeapon",heldWeaponChamsColour);
        colour("colour.chamsVisibleGlow",chamsVisibleGlow);colour("colour.chamsHiddenGlow",chamsHiddenGlow);
        colour("colour.chamsVisible",chamsVisible);colour("colour.chamsOccluded",chamsOccluded);
    }
    ConfigJson CaptureConfig() {
        ConfigJson j={{"format","arctic-menu"},{"version",1},{"settings",ConfigJson::object()}};
        VisitConfig([&](const std::string& key,const auto& value){j["settings"][key]=value;});
        const auto& skin=skin_changer::Get();
        j["skins"]={{"weapon",skin.weaponId},{"group",skin.group},{"selections",ConfigJson::object()}};
        for(const auto& entry:skin.perWeapon) {
            const auto& v=entry.second;
            j["skins"]["selections"][entry.first]={{"finish",v.skinId},{"wear",v.wear},{"seed",v.seed},{"statTrak",v.statTrak},{"nameTag",v.nameTag}};
        }
        return j;
    }
    bool ApplyConfig(const ConfigJson& j) {
        try {
            if(j.at("format")!="arctic-menu" || j.at("version")!=1 || !j.at("settings").is_object())throw std::runtime_error("Unsupported config format");
            const auto& values=j.at("settings");
            // Validate the entire document before committing any live values.
            VisitConfig([&](const std::string& key,const auto& current) {
                using T=std::decay_t<decltype(current)>;
                const auto& v=values.at(key);
                if constexpr(std::is_same_v<T,bool>) {if(!v.is_boolean())throw std::runtime_error("Expected toggle");}
                else {
                    if(!v.is_number() || !std::isfinite(v.get<double>()))throw std::runtime_error("Expected finite number");
                    double low=0,high=1;
                    if(key=="espRange"){low=1;high=100;}
                    else if(key=="chamsMode")high=3;
                    else if(key=="weaponLabelMode")high=2;
                    else if(key=="aim.key"){low=ImGuiKey_NamedKey_BEGIN;high=ImGuiKey_MouseX2;}
                    else if(key=="aim.bone")high=4;
                    else if(key=="chams.hands" || key=="chams.heldWeapon")high=3;
                    else if(key=="aim.smoothness"){low=1;high=10;}
                    else if(key=="aim.fov"){low=1;high=180;}
                    else if(key=="aim.reactionDelay")high=500;
                    const double number=v.get<double>();
                    if(number<low || number>high || (!std::is_floating_point_v<T> && number!=std::floor(number)))throw std::runtime_error("Value outside supported range");
                }
            });
            auto skin=skin_changer::Get();skin.perWeapon.clear();
            const auto& skins=j.at("skins");
            skin.weaponId=skins.at("weapon").get<std::string>();skin.group=skins.at("group").get<int>();
            const auto& entries=skins.at("selections");
            if(skin.weaponId.size()>256 || skin.group<0 || skin.group>3 || !entries.is_object() || entries.size()>500)throw std::runtime_error("Invalid skin settings");
            for(auto it=entries.begin();it!=entries.end();++it) {
                skin_changer::Selection selection;const auto& v=it.value();
                selection.skinId=v.at("finish").get<std::string>();selection.wear=v.at("wear").get<float>();
                selection.seed=v.at("seed").get<int>();selection.statTrak=v.at("statTrak").get<bool>();
                const auto tag=v.at("nameTag").get<std::string>();
                if(it.key().size()>256 || selection.skinId.size()>256 || tag.size()>31 || !std::isfinite(selection.wear) || selection.wear<0 || selection.wear>1 || selection.seed<0 || selection.seed>1000)throw std::runtime_error("Invalid finish settings");
                std::snprintf(selection.nameTag,sizeof(selection.nameTag),"%s",tag.c_str());skin.perWeapon[it.key()]=selection;
            }
            VisitConfig([&](const std::string& key,auto& value){using T=std::decay_t<decltype(value)>;value=values.at(key).get<T>();});
            skin_changer::Get()=std::move(skin);capturingAimKey=false;profileSaved=true;return true;
        } catch(const std::exception& e) {configStatus=std::string("Config not loaded: ")+e.what();return false;}
    }
    std::filesystem::path ConfigDirectory() {
        if(const char* overridePath=std::getenv("ARCTIC_CONFIG_DIR"))return overridePath;
#ifdef _WIN32
        wchar_t documents[MAX_PATH]{};
        if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,documents)))
            return std::filesystem::path(documents)/"Arctic";
        if(const char* path=std::getenv("USERPROFILE"))return std::filesystem::path(path)/"Documents"/"Arctic";
#else
        if(const char* path=std::getenv("HOME"))return std::filesystem::path(path)/"Documents"/"Arctic";
#endif
        return std::filesystem::temp_directory_path()/"Arctic";
    }
    void MigrateConfigs() {
        if(std::getenv("ARCTIC_CONFIG_DIR"))return;
        try {
            const auto destination=ConfigDirectory();
            std::filesystem::create_directories(destination);
            const auto marker=destination/".legacy-migrated";
            if(std::filesystem::exists(marker))return;
            std::filesystem::path previous;
#ifdef _WIN32
            if(const char* path=std::getenv("APPDATA"))previous=std::filesystem::path(path)/"Arctic"/"configs";
#else
            if(const char* path=std::getenv("HOME"))previous=std::filesystem::path(path)/"Library"/"Application Support"/"Arctic"/"configs";
#endif
            if(!previous.empty() && std::filesystem::exists(previous))
                for(const auto& entry:std::filesystem::directory_iterator(previous))
                    if(entry.is_regular_file() && (entry.path().extension()==".json" || entry.path().filename()=="default.txt"))
                        std::filesystem::copy_file(entry.path(),destination/entry.path().filename(),std::filesystem::copy_options::skip_existing);
            std::ofstream done(marker);done<<"1";
        }catch(const std::exception&){configStatus="Existing configs could not be copied to Documents/Arctic.";}
    }
    std::string SafeConfigName(std::string name) {
        if(name.empty() || name.size()>48)return {};
        for(unsigned char c:name)if(!(std::isalnum(c) || c==' ' || c=='-' || c=='_'))return {};
        if(name.find_first_not_of(' ')==std::string::npos)return {};
        return name;
    }
    bool WriteConfigFile(const std::filesystem::path& path,const ConfigJson& j) {
        try {
            std::filesystem::create_directories(path.parent_path());
            auto temporary=path;temporary+=".tmp";
            {std::ofstream out(temporary,std::ios::binary|std::ios::trunc);out<<j.dump(2);out.close();if(!out)throw std::runtime_error("Cannot write config");}
            std::error_code error;std::filesystem::rename(temporary,path,error);
            if(error){std::filesystem::copy_file(temporary,path,std::filesystem::copy_options::overwrite_existing);std::filesystem::remove(temporary);}
            return true;
        }catch(const std::exception&){configStatus="Could not save config.";return false;}
    }
    bool ReadConfigFile(const std::filesystem::path& path) {
        try {if(std::filesystem::file_size(path)>1024*1024)throw std::runtime_error("Config is too large");
            std::ifstream input(path);return ApplyConfig(ConfigJson::parse(input));
        }catch(const std::exception&){configStatus="Could not read config JSON.";return false;}
    }
    void RefreshConfigs() {
        configNames.clear();std::error_code error;
        const auto directory=ConfigDirectory();
        for(std::filesystem::directory_iterator it(directory,error),end;!error && it!=end;it.increment(error))
            if(it->is_regular_file() && it->path().extension()==".json" && SafeConfigName(it->path().stem().string()).size())configNames.push_back(it->path().stem().string());
        std::sort(configNames.begin(),configNames.end());
    }
    bool DeleteConfig(const std::string& name) {
        if(SafeConfigName(name).empty())return false;
        try {
            const auto directory=ConfigDirectory();
            std::ifstream in(directory/"default.txt");std::string defaultName;std::getline(in,defaultName);in.close();
            if(!std::filesystem::remove(directory/(name+".json"))) {
                configStatus="Config file no longer exists.";RefreshConfigs();return false;
            }
            if(defaultName==name)std::filesystem::remove(directory/"default.txt");
            if(selectedConfig==name)selectedConfig.clear();
            RefreshConfigs();configStatus="Config deleted.";return true;
        }catch(const std::exception&){configStatus="Could not delete config.";return false;}
    }
    void InitializeConfigs() {
        if(configsInitialized)return;configsInitialized=true;MigrateConfigs();RefreshConfigs();
        try {std::ifstream in(ConfigDirectory()/"default.txt");std::string name;std::getline(in,name);
            if(!SafeConfigName(name).empty() && ReadConfigFile(ConfigDirectory()/(name+".json"))){selectedConfig=name;configStatus="Default config loaded.";}
        }catch(const std::exception&){configStatus="Default config could not be loaded.";}
    }

    ImVec4* editedColour = nullptr;

    bool* editedColourEnabled = nullptr;

    std::string editedColourTitle;

    ImVec2 editedColourPopupPos;

    constexpr ImU32 WHITE = IM_COL32(242, 246, 255, 255);
    constexpr ImU32 MUTED = IM_COL32(150, 179, 204, 255);
    constexpr ImU32 BLUE = IM_COL32(68, 109, 255, 255);
    constexpr ImU32 BORDER = IM_COL32(65, 86, 137, 150);
    constexpr ImU32 PANEL = IM_COL32(4, 15, 32, 255);
    constexpr ImU32 INNER = IM_COL32(16, 30, 53, 255);
    constexpr ImU32 LINE = IM_COL32(45, 74, 127, 160);


    ImVec4 Color(int r, int g, int b, float a = 1.f) {
        return ImVec4(r / 255.f, g / 255.f, b / 255.f, a);
    }

    void ResetValues() {
        editedColour = nullptr;editedColourEnabled = nullptr;
        espPalette = EspPalette();
        chamsMode = 0;weaponLabelMode = 0;chamsInView = false;chamsBehindWalls = false;
        handsChams=heldWeaponChams=0;
        chamsVisibleGlow=chamsHiddenGlow=ImVec4(.25f,.85f,1.f,1.f);
        chamsVisible = ImVec4(.22f, .65f, 1.f, 1.f);chamsOccluded = ImVec4(.75f, .32f, 1.f, 1.f);
        espEnabled = false;
        aimSettings = AimSettings(); capturingAimKey = false;
        const bool leftDefault[4] = { false, false, false, false };
        const bool rightDefault[4] = { false, false, false, false };
        for (int i = 0; i < 4; ++i) {
            espLeft[i] = leftDefault[i];
            espRight[i] = rightDefault[i];
            settingsLeft[i] = false;
            settingsRight[i] = false;
        }
        const bool extraDefaults[5] = { false, false, false, false, false };
        const bool detailDefaults[5] = { false, false, false, false, false };
        for (int i = 0;i < 5;++i) { espExtras[i] = extraDefaults[i]; espDetails[i] = detailDefaults[i]; }
        for(bool& enabled:miscMovement)enabled=false;
        for(bool& enabled:miscFeatures)enabled=false;
        for(bool& enabled:miscLogEvents)enabled=false;
        espRange = 50.f;
        skin_changer::Reset();
        profileSaved = false;
    }

    // Draw a graident pill with rounded corners
    void GradientPill(ImDrawList* d, ImVec2 a, ImVec2 b,
        float rounding, ImU32 left, ImU32 right) {
        const int first = d->VtxBuffer.Size;
        d->AddRectFilled(a, b, IM_COL32(255, 255, 255, 255), rounding);
        const float span = std::max(1.f, b.x - a.x);
        const int lr = (left >> IM_COL32_R_SHIFT) & 255;
        const int lg = (left >> IM_COL32_G_SHIFT) & 255;
        const int lb = (left >> IM_COL32_B_SHIFT) & 255;
        const int rr = (right >> IM_COL32_R_SHIFT) & 255;
        const int rg = (right >> IM_COL32_G_SHIFT) & 255;
        const int rb = (right >> IM_COL32_B_SHIFT) & 255;
        for (int i = first; i < d->VtxBuffer.Size; ++i) {
            ImDrawVert& v = d->VtxBuffer[i];
            float t = std::max(0.f, std::min(1.f, (v.pos.x - a.x) / span));
            int alpha = (v.col >> IM_COL32_A_SHIFT) & 255;
            v.col = IM_COL32(
                static_cast<int>(lr + (rr - lr) * t),
                static_cast<int>(lg + (rg - lg) * t),
                static_cast<int>(lb + (rb - lb) * t), alpha);
        }
    }

    void DrawEspPreview(ImVec2 at, ImVec2 available) {
        ImDrawList* draw=ImGui::GetWindowDrawList();
        const float uiScale=ImGui::GetFontSize()/13.f;
        const ImVec2 end(at.x+available.x,at.y+available.y);
        draw->PushClipRect(at,end,true);
        GradientPill(draw,at,end,0,IM_COL32(6,17,34,255),IM_COL32(12,24,47,255));
        const float grid=24.f*uiScale;
        for(float x=at.x;x<end.x;x+=grid)draw->AddLine(ImVec2(x,at.y),ImVec2(x,end.y),IM_COL32(63,91,138,36));
        for(float y=at.y;y<end.y;y+=grid)draw->AddLine(ImVec2(at.x,y),ImVec2(end.x,y),IM_COL32(63,91,138,36));
        // Render a cropped view of the supplied canvas without changing the image file.
        constexpr float cropX=150,cropY=35,cropW=1550,cropH=850;
        const float fit=std::min(available.x/cropW,available.y/cropH);
        const ImVec2 start(at.x+(available.x-cropW*fit)*.5f,at.y+(available.y-cropH*fit)*.5f);
        const ImVec2 finish(start.x+cropW*fit,start.y+cropH*fit);
        auto point=[&](float x,float y){return ImVec2(start.x+(x-cropX)*fit,start.y+(y-cropY)*fit);};
        const ImVec2 uv0(cropX/1774.f,cropY/887.f),uv1((cropX+cropW)/1774.f,(cropY+cropH)/887.f);
        const ImTextureID scene=catalogue_images::GetESPPreview();
        const ImTextureID mask=catalogue_images::GetESPPreviewMask();
        if(scene)draw->AddImage(scene,start,finish,uv0,uv1);
        if(!espEnabled){draw->PopClipRect();return;}
        const ImVec2 a=point(754,163),b=point(1025,754);
        const float cx=(a.x+b.x)*.5f,height=b.y-a.y;
        auto ink=[](const ImVec4& c){return ImGui::ColorConvertFloat4ToU32(c);};
        if(chamsMode && mask) {
            draw->PushClipRect(ImVec2(a.x-8*uiScale,a.y-8*uiScale),ImVec2(b.x+8*uiScale,b.y+8*uiScale),true);
            if(chamsInView) {
                if(chamsMode==3)for(int ring=5;ring>0;--ring)for(int direction=0;direction<8;++direction) {
                    const float angle=direction*3.14159265f/4;
                    const ImVec2 shift(std::cos(angle)*ring*uiScale,std::sin(angle)*ring*uiScale);
                    ImVec4 glow=chamsVisibleGlow;glow.w*=.04f;
                    draw->AddImage(mask,ImVec2(start.x+shift.x,start.y+shift.y),ImVec2(finish.x+shift.x,finish.y+shift.y),uv0,uv1,ink(glow));
                }
                ImVec4 wash=chamsVisible;
                draw->AddImage(chamsMode==2?scene:mask,start,finish,uv0,uv1,ink(wash));
            }
            if(chamsBehindWalls) {
                const ImVec2 wallMin(cx,a.y+height*.28f),wallMax(b.x+6*uiScale,b.y);
                draw->AddRectFilled(wallMin,wallMax,IM_COL32(21,34,55,255),3*uiScale);
                draw->AddRect(wallMin,wallMax,IM_COL32(67,89,126,210),3*uiScale);
                draw->PushClipRect(wallMin,wallMax,true);
                draw->AddImage(chamsMode==2?scene:mask,start,finish,uv0,uv1,ink(chamsOccluded));
                draw->PopClipRect();
            }
            draw->PopClipRect();
        }
        ImFont* font=ImGui::GetFont();const float size=12.f*uiScale;
        auto measure=[&](const char* text){return font->CalcTextSizeA(size,FLT_MAX,0,text).x;};
        if(espRange>=12.f) {
            if(espLeft[0])esp_style::Box2D(draw,a,b,ink(espPalette.box),uiScale);
            if(espLeft[3]) {
                const ImVec2 shift(7*uiScale,-7*uiScale);
                const ImU32 colour=ink(espPalette.box3d);
                draw->AddRect(a,b,colour);draw->AddRect(ImVec2(a.x+shift.x,a.y+shift.y),ImVec2(b.x+shift.x,b.y+shift.y),colour);
                for(ImVec2 corner:{a,ImVec2(a.x,b.y),ImVec2(b.x,a.y),b})draw->AddLine(corner,ImVec2(corner.x+shift.x,corner.y+shift.y),colour);
            }
            if(espLeft[1])esp_style::NameTag(draw,font,size,"Enemy",cx,a.y,ink(espPalette.name),uiScale);
            if(espLeft[2])esp_style::HealthBar(draw,a,b,100,ink(espPalette.health),uiScale);
            if(espExtras[0])draw->AddLine(ImVec2((at.x+end.x)*.5f,end.y),ImVec2(cx,b.y),ink(espPalette.snap),uiScale);
            if(espExtras[1]) {
                const ImU32 colour=ink(espPalette.skeleton);
                auto bone=[&](float x1,float y1,float x2,float y2){draw->AddLine(ImVec2(cx+x1*(b.x-a.x),a.y+y1*height),ImVec2(cx+x2*(b.x-a.x),a.y+y2*height),colour,uiScale);};
                draw->AddCircle(ImVec2(cx,a.y+.085f*height),.035f*height,colour);
                bone(0,.13f,0,.58f);bone(0,.58f,-.30f,.96f);bone(0,.58f,.32f,.96f);
                bone(-.32f,.30f,.32f,.30f);bone(0,.13f,0,.30f);
            }
            const bool weapon=espExtras[2] && weaponLabelMode!=0,distance=espExtras[3],kit=espDetails[2];
            if(weapon || distance || kit) {
                const char glyph[]={csgo_icons::Glyph("ak47"),0};
                const bool icon=weaponLabelMode==2 && csgo_icons::font && csgo_icons::font->IsGlyphInFont(glyph[0]);
                const float iconSize=18*uiScale;
                const float weaponW=weapon?(icon?csgo_icons::font->CalcTextSizeA(iconSize,FLT_MAX,0,glyph).x:measure("AK-47")):0;
                const float distanceW=distance?measure("12 m"):0,kitW=kit?measure("KIT"):0;
                const int count=int(weapon)+int(distance)+int(kit);
                const float width=weaponW+distanceW+kitW+(count-1)*15*uiScale+18*uiScale,h=size+9*uiScale;
                const ImVec2 strip(std::floor(cx-width*.5f),std::floor(b.y+5*uiScale));
                draw->AddRectFilled(strip,ImVec2(strip.x+width,strip.y+h),IM_COL32(6,16,37,225),4*uiScale);
                draw->AddRect(strip,ImVec2(strip.x+width,strip.y+h),IM_COL32(66,101,194,185),4*uiScale);
                float x=strip.x+9*uiScale;bool previous=false;
                auto separator=[&](){x+=7*uiScale;draw->AddLine(ImVec2(x,strip.y+5*uiScale),ImVec2(x,strip.y+h-5*uiScale),IM_COL32(109,140,192,180),uiScale);x+=8*uiScale;};
                if(weapon) {
                    if(icon) {
                        const ImVec2 ts=csgo_icons::font->CalcTextSizeA(iconSize,FLT_MAX,0,glyph);
                        const ImVec2 pos(x,strip.y+(h-ts.y)*.5f);
                        draw->AddText(csgo_icons::font,iconSize,ImVec2(pos.x+uiScale,pos.y+uiScale),IM_COL32(0,0,0,255),glyph);
                        draw->AddText(csgo_icons::font,iconSize,pos,ink(espPalette.weapon),glyph);
                    } else esp_style::OutlinedLabel(draw,font,size,"AK-47",x+weaponW*.5f,strip.y+(h-size)*.5f,ink(espPalette.weapon),uiScale);
                    x+=weaponW;previous=true;
                }
                if(distance){if(previous)separator();esp_style::OutlinedLabel(draw,font,size,"12 m",x+distanceW*.5f,strip.y+(h-size)*.5f,ink(espPalette.distance),uiScale);x+=distanceW;previous=true;}
                if(kit){if(previous)separator();esp_style::OutlinedLabel(draw,font,size,"KIT",x+kitW*.5f,strip.y+(h-size)*.5f,ink(espPalette.details[2]),uiScale);}
            }
        }
        // The same precision box style is used for live world entities.
        auto world=[&](const char* label,float left,float top,float right,float bottom,ImU32 colour) {
            const ImVec2 min=point(left,top),max=point(right,bottom);
            esp_style::Box2D(draw,min,max,colour,uiScale);
            const ImVec2 text=ImGui::CalcTextSize(label);
            draw->AddText(ImVec2((min.x+max.x-text.x)*.5f,max.y+3*uiScale),colour,label);
        };
        if(espRight[0] && espRange>=8)world("ak47",205,508,514,590,ink(espPalette.world[0]));
        if(espRight[1] && espRange>=4)world("Chicken",1275,450,1379,557,ink(espPalette.world[1]));
        if(espDetails[3] && espRange>=6)world("Bomb",1505,584,1658,679,ink(espPalette.details[3]));
        if(espDetails[0]) {
            const ImVec2 centre(at.x+30*uiScale,at.y+30*uiScale);
            draw->AddCircleFilled(centre,23*uiScale,IM_COL32(6,17,33,210));
            draw->AddCircle(centre,23*uiScale,ink(espPalette.details[0]));
            draw->AddCircleFilled(ImVec2(centre.x+5*uiScale,centre.y-7*uiScale),2*uiScale,ink(espPalette.details[0]));
        }
        if(espDetails[1])draw->AddBezierCubic(point(1050,700),point(1140,350),point(1350,350),point(1430,680),ink(espPalette.details[1]),uiScale);
        if(espExtras[4])esp_style::OutlinedLabel(draw,font,size,"TEAM FILTER",at.x+70*uiScale,at.y+7*uiScale,ink(espPalette.team),uiScale);
        if(espDetails[4])esp_style::OutlinedLabel(draw,font,size,"SPECTATORS  2",end.x-65*uiScale,at.y+7*uiScale,ink(espPalette.details[4]),uiScale);
        draw->PopClipRect();
    }

}

    // Menu API
    namespace base_ui {

    void Reset() { activeTab = 0; ResetValues(); }

    // Title
    void SetTitle(const char* title, const char* subtitle) {
        menuTitle = title ? title : "CS2";
        menuSubtitle = subtitle ? subtitle : "EXTERNAL";
    }

    void SetTitleFont(ImFont* font) { gTitleFont = font; }

    // Base menu
    void Configure() {
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 15.f;
        style.ChildRounding = 9.f;
        style.FrameRounding = 8.f;
        style.WindowBorderSize = 0.f;
        style.FrameBorderSize = 0.f;
        style.WindowPadding = ImVec2(0.f, 0.f);
        style.Colors[ImGuiCol_Text] = Color(242, 246, 255);
        style.Colors[ImGuiCol_TextDisabled] = Color(150, 179, 204);
        style.Colors[ImGuiCol_WindowBg] = Color(8, 15, 29);
        style.Colors[ImGuiCol_Button] = Color(25, 44, 84);
        style.Colors[ImGuiCol_ButtonHovered] = Color(38, 67, 130);
        style.Colors[ImGuiCol_ButtonActive] = Color(55, 92, 176);
        style.Colors[ImGuiCol_FrameBg] = Color(14, 25, 46);
        style.Colors[ImGuiCol_FrameBgHovered] = Color(30, 50, 81);
        style.Colors[ImGuiCol_FrameBgActive] = Color(40, 67, 104);
        style.Colors[ImGuiCol_PopupBg] = Color(8, 15, 29);
        style.Colors[ImGuiCol_Separator] = Color(38, 62, 98);
        style.Colors[ImGuiCol_CheckMark] = Color(255, 255, 255);
        style.Colors[ImGuiCol_SliderGrab] = Color(94, 125, 255);
    }

    int GetWeaponLabelMode() { return weaponLabelMode; }

    LiveEspSettings GetLiveEspSettings() {
        return { espEnabled, espLeft[0], espLeft[1], espLeft[2], espExtras[4], espLeft[3],
            ImGui::ColorConvertFloat4ToU32(espLeft[3] ? espPalette.box3d : espPalette.box),
            ImGui::ColorConvertFloat4ToU32(espPalette.name),
            ImGui::ColorConvertFloat4ToU32(espPalette.health), espExtras[0], espExtras[3], espRange,
            ImGui::ColorConvertFloat4ToU32(espPalette.snap),
            ImGui::ColorConvertFloat4ToU32(espPalette.distance), espRight[0],
            ImGui::ColorConvertFloat4ToU32(espPalette.world[0]),
            espExtras[2], espDetails[2], espRight[1], espRight[2], espDetails[3],
            ImGui::ColorConvertFloat4ToU32(espPalette.weapon), ImGui::ColorConvertFloat4ToU32(espPalette.details[2]),
            ImGui::ColorConvertFloat4ToU32(espPalette.world[1]), ImGui::ColorConvertFloat4ToU32(espPalette.world[2]),
            ImGui::ColorConvertFloat4ToU32(espPalette.details[3]), espDetails[0],
            ImGui::ColorConvertFloat4ToU32(espPalette.details[0]),
            false,
            ImGui::ColorConvertFloat4ToU32(chamsVisible),espExtras[1],ImGui::ColorConvertFloat4ToU32(espPalette.skeleton) };
    }

    FirstPersonChamsSettings GetFirstPersonChamsSettings() {return {handsChams,heldWeaponChams,ImGui::ColorConvertFloat4ToU32(handsChamsColour),ImGui::ColorConvertFloat4ToU32(heldWeaponChamsColour)};}
    LiveChamsSettings GetLiveChamsSettings() {
        return { espEnabled ? chamsMode : 0,chamsInView,chamsBehindWalls,
            ImGui::ColorConvertFloat4ToU32(chamsVisible),ImGui::ColorConvertFloat4ToU32(chamsOccluded),
            ImGui::ColorConvertFloat4ToU32(chamsVisibleGlow),ImGui::ColorConvertFloat4ToU32(chamsHiddenGlow) };
    }

    void Render(bool* visible, bool* stopRequested) {
        if (!visible || !*visible || !stopRequested) return;
        InitializeConfigs();
        arctic_ui::animationsEnabled=settingsLeft[0];
        static bool selectedInitialPage = false;
        if (!selectedInitialPage) {
            const char* page = std::getenv("ARCTIC_PAGE");
            if (page) {
                const char* pages[] = { "aimbot", "esp", "skins", "misc", "settings" };
                for (int i = 0; i < 5; ++i) if (std::string(page) == pages[i]) activeTab = i;
            }
            if (std::getenv("ARCTIC_CAPTURE")) {
                if(std::getenv("ARCTIC_ESP_SAMPLE")) {
                    espEnabled=true;espLeft[0]=espLeft[1]=espLeft[2]=true;
                    espRight[0]=espRight[1]=true;espDetails[3]=true;
                    espExtras[2]=espExtras[3]=true;weaponLabelMode=2;
                }
                const char* effect = std::getenv("ARCTIC_CHAMS");
                if (effect) chamsMode = std::string(effect) == "flat" ? 1 : (std::string(effect) == "off" ? 0 : (std::string(effect) == "shaded" ? 2 : 3));
                chamsBehindWalls = std::getenv("ARCTIC_OCCLUDED") != nullptr;
            }
            if(const char* initialSearch=std::getenv("ARCTIC_SEARCH"))
                std::snprintf(menuSearchQuery,sizeof(menuSearchQuery),"%s",initialSearch);
            selectedInitialPage = true;
        }

        if (std::getenv("ARCTIC_CAPTURE") && std::getenv("ARCTIC_PAGE"))
            activeTab = std::string(std::getenv("ARCTIC_PAGE")) == "skins" ? 2 : 1;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        if (display.x <= 0 || display.y <= 0) return;
        const float scale = std::max(.1f, std::min({1.f, (display.x-20.f)/860.f, (display.y-20.f)/640.f}));
        const ImVec2 menuSize(860.f*scale,640.f*scale);
        ImGui::SetNextWindowSize(menuSize,ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImVec2(display.x*.5f,display.y*.5f),ImGuiCond_FirstUseEver,ImVec2(.5f,.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        const ImGuiWindowFlags flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|
            ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::Begin("##ArcticPreview",nullptr,flags)) {
            const ImVec2 position=ImGui::GetWindowPos();
            ImGui::SetWindowPos(ImVec2(std::clamp(position.x,0.f,std::max(0.f,display.x-menuSize.x)),
                std::clamp(position.y,0.f,std::max(0.f,display.y-menuSize.y))));
            const ImVec2 origin=ImGui::GetWindowPos();
            ImDrawList* draw=ImGui::GetWindowDrawList();
            auto p=[&](float x,float y) {return ImVec2(origin.x+x*scale,origin.y+y*scale);};
            auto box=[&](float x,float y,float w,float h,ImU32 colour,float radius=0.f) {
                draw->AddRectFilled(p(x,y),p(x+w,y+h),colour,radius*scale);
            };
            auto text=[&](float x,float y,const char* value,float size,ImU32 colour) {
                draw->AddText(ImGui::GetFont(),size*scale,p(x,y),colour,value);
            };
            auto button=[&](const char* id,float x,float y,float w,float h) {
                ImGui::SetCursorScreenPos(p(x,y));return ImGui::InvisibleButton(id,ImVec2(w*scale,h*scale));
            };
            box(0,0,860,640,IM_COL32(6,14,26,255),12);
            // Subtle hexagonal tiles add depth beneath the content cards.
            draw->PushClipRect(p(69,61),p(848,628),true);
            const ImU32 tileColour=IM_COL32(117,151,194,7);
            const float tileRadius=22.f,tileHalfHeight=19.05256f;
            for(int column=0;column<26;++column) {
                const float cx=68.f+column*tileRadius*1.5f;
                for(float cy=60.f+(column%2)*tileHalfHeight;cy<660;cy+=tileHalfHeight*2.f) {
                    // Three shared edges per tile avoid doubling the line opacity.
                    const ImVec2 corners[]={p(cx,cy-tileHalfHeight),p(cx+tileRadius*.5f,cy-tileHalfHeight),
                        p(cx+tileRadius,cy),p(cx+tileRadius*.5f,cy+tileHalfHeight)};
                    draw->AddLine(p(cx-tileRadius*.5f,cy-tileHalfHeight),corners[1],tileColour,scale);
                    draw->AddLine(corners[1],corners[2],tileColour,scale);
                    draw->AddLine(corners[2],corners[3],tileColour,scale);
                }
            }
            draw->PopClipRect();
            box(1,1,858,58,IM_COL32(9,19,34,255),11);
            box(1,60,67,579,IM_COL32(8,17,31,255),11);
            draw->AddRect(p(0,0),p(860,640),IM_COL32(52,75,106,210),12*scale);
            draw->AddLine(p(0,60),p(860,60),IM_COL32(31,48,72,255));
            draw->AddLine(p(68,60),p(68,640),IM_COL32(31,48,72,255));
            ImFont* titleFont=gTitleFont?gTitleFont:ImGui::GetFont();
            draw->AddText(titleFont,20*scale,p(24,18),WHITE,"ARCTIC");
            const float brandWidth=titleFont->CalcTextSizeA(20*scale,10000,0,"ARCTIC").x/scale;
            text(24+brandWidth+12,25,"INTERNAL",10,MUTED);
            button("##dragHeader",238,4,192,48);
            if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const ImVec2 delta=ImGui::GetIO().MouseDelta;
                ImGui::SetWindowPos(ImVec2(origin.x+delta.x,origin.y+delta.y));
            }
            ImGui::PushFont(ImGui::GetFont(),13.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,5.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(8*scale,6*scale));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8*scale,7*scale));
            auto& settingsSearch=menuSearchQuery;
            ImGui::PushFont(ImGui::GetFont(),14.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,18.f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(40*scale,11*scale));
            ImGui::SetCursorScreenPos(p(446,12));ImGui::SetNextItemWidth(390*scale);
            const bool submitSearch=ImGui::InputTextWithHint("##settingsSearch","Search entire menu...",settingsSearch,sizeof(settingsSearch),ImGuiInputTextFlags_EnterReturnsTrue);
            if(settingsSearch[0] && ImGui::IsKeyPressed(ImGuiKey_Escape,false))settingsSearch[0]=0;
            draw->AddCircle(p(466,28),6.f*scale,MUTED,32,1.6f*scale);
            draw->AddLine(p(470.5f,32.5f),p(475,37),MUTED,1.6f*scale);
            ImGui::PopStyleVar(2);ImGui::PopFont();
            auto matches=[&](const char* value) {
                std::string label=value, query=settingsSearch;
                std::transform(label.begin(),label.end(),label.begin(),[](unsigned char c){return char(std::tolower(c));});
                std::transform(query.begin(),query.end(),query.begin(),[](unsigned char c){return char(std::tolower(c));});
                return query.empty() || label.find(query)!=std::string::npos;
            };
            static std::string cachedSearch;
            static MenuSearchResponse searchResponse;
            if(cachedSearch!=settingsSearch) {cachedSearch=settingsSearch;searchResponse=SearchEntireMenu(cachedSearch);}
            if(submitSearch && !searchResponse.results.empty())NavigateSearchResult(searchResponse.results.front());
            auto reveal=[&](const char* title) {
                if(activeTab!=searchRevealTab || searchRevealLabel!=title || ImGui::GetTime()>searchHighlightUntil)return;
                if(searchNeedsScroll) {ImGui::SetScrollHereY(.35f);searchNeedsScroll=false;}
                const ImVec2 min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddRect(ImVec2(min.x-3*scale,min.y-2*scale),ImVec2(max.x+3*scale,max.y+2*scale),IM_COL32(92,155,238,200),4*scale,0,scale);
            };
            auto icon=[&](int index,ImVec2 centre,ImU32 colour) {
                auto q=[&](float x,float y){return ImVec2(centre.x+x*scale,centre.y+y*scale);};
                auto line=[&](float ax,float ay,float bx,float by){draw->AddLine(q(ax,ay),q(bx,by),colour,1.7f*scale);};
                if(index==0) {
                    draw->AddCircle(centre,8*scale,colour,32,1.7f*scale);
                    draw->AddCircleFilled(centre,1.5f*scale,colour);
                    line(-12,0,-5,0);line(5,0,12,0);line(0,-12,0,-5);line(0,5,0,12);
                } else if(index==1) {
                    draw->AddBezierCubic(q(-12,0),q(-5,-10),q(5,-10),q(12,0),colour,1.7f*scale);
                    draw->AddBezierCubic(q(-12,0),q(-5,10),q(5,10),q(12,0),colour,1.7f*scale);
                    draw->AddCircle(centre,4*scale,colour,24,1.7f*scale);
                } else if(index==2) {
                    draw->AddCircle(centre,10*scale,colour,32,1.7f*scale);
                    for(ImVec2 dot:{ImVec2(-4,-4),ImVec2(2,-5),ImVec2(-5,2)})draw->AddCircleFilled(q(dot.x,dot.y),1.5f*scale,colour);
                    draw->AddCircle(q(4,4),3*scale,colour,24,1.7f*scale);
                } else if(index==3) {
                    for(int n=0;n<4;++n)draw->AddRect(q((n%2)*11-9,(n/2)*11-9),q((n%2)*11-2,(n/2)*11-2),colour,1.5f*scale,0,1.7f*scale);
                } else {
                    line(-10,-7,10,-7);line(-10,0,10,0);line(-10,7,10,7);
                    draw->AddCircleFilled(q(-3,-7),2.6f*scale,colour);
                    draw->AddCircleFilled(q(4,0),2.6f*scale,colour);
                    draw->AddCircleFilled(q(-4,7),2.6f*scale,colour);
                }
            };
            for(int i=0;i<5;++i) {
                ImGui::PushID(i);const float y=82.f+i*52.f;
                const bool selected=i==activeTab;
                if(selected) {
                    box(10,y,48,42,IM_COL32(15,29,48,255),8);
                    draw->AddRect(p(10,y),p(58,y+42),IM_COL32(77,119,179,120),8*scale,0,scale);
                }
                icon(i,p(34,y+21),selected?IM_COL32(223,233,246,255):IM_COL32(137,158,188,255));
                if(button("##tab",10,y,48,42)) {activeTab=i;settingsSearch[0]=0;capturingAimKey=false;}
                ImGui::PopID();
            }
            text(94,80,settingsSearch[0]?"Search results":tabs[activeTab],24,WHITE);
            const char* descriptions[]={"Configure aim behaviour and targeting options.","Configure player and world overlay previews.",
                "Choose finishes and adjust local presets.","Movement, utility and event preferences.","Appearance, interface and session settings."};
            if(settingsSearch[0])text(94,114,"Find settings, weapons and finishes across every tab.",12,MUTED);
            else if(activeTab==searchRevealTab && ImGui::GetTime()<searchHighlightUntil)
                text(94,114,searchRevealLabel.c_str(),12,IM_COL32(122,174,239,255));
            else text(94,114,descriptions[activeTab],12,MUTED);
            bool openColourPicker=false;
            static bool pickerPreviewShown=false;
            if(std::getenv("ARCTIC_CAPTURE") && std::getenv("ARCTIC_COLOUR_PREVIEW") && !pickerPreviewShown) {
                editedColour=&espPalette.name;editedColourTitle="Player name";editedColourPopupPos=p(320,150);
                openColourPicker=true;pickerPreviewShown=true;
            }
            auto beginCard=[&](const char* id,const char* title,float x,float y,float w,float h) {
                ImGui::SetCursorScreenPos(p(x,y));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(14*scale,14*scale));
                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,9*scale);
                ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(.041f,.073f,.123f,1));
                ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(.15f,.23f,.35f,.7f));
                ImGui::BeginChild(id,ImVec2(w*scale,h*scale),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
                ImGui::PushFont(titleFont,14*scale);ImGui::TextUnformatted(title);ImGui::PopFont();
                ImGui::Separator();ImGui::Spacing();
            };
            auto endCard=[&]() {ImGui::EndChild();ImGui::PopStyleColor(2);ImGui::PopStyleVar(2);};
            auto section=[&](const char* title){ImGui::Spacing();ImGui::TextDisabled("%s",title);ImGui::Separator();};
            auto check=[&](const char* id,const char* title,bool& value,ImVec4* colour=nullptr,bool always=false) {
                if(!always && !matches(title))return;
                ImGui::PushID(id);ImGui::BeginGroup();
                const ImVec2 at=ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(),13*scale,ImVec2(at.x,at.y+2*scale),ImGui::GetColorU32(ImGuiCol_Text),title);
                if(colour) {
                    ImGui::SetCursorPosX(ImGui::GetWindowWidth()-76.f*scale);
                    const bool clicked=ImGui::InvisibleButton("##colour",ImVec2(18*scale,18*scale),ImGuiButtonFlags_EnableNav);
                    const ImVec2 dots=ImGui::GetItemRectMin();
                    const ImU32 dotColour=ImGui::GetColorU32(ImGui::IsItemHovered()?ImGuiCol_Text:ImGuiCol_TextDisabled);
                    for(int i=0;i<3;++i)ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(dots.x+(4+5*i)*scale,dots.y+9*scale),1.4f*scale,dotColour,12);
                    if(clicked){editedColour=colour;editedColourEnabled=nullptr;editedColourTitle=title;editedColourPopupPos=dots;openColourPicker=true;}
                }
                if(arctic_ui::Toggle("##toggle",ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-50*scale,at.y),&value,scale))profileSaved=false;
                ImGui::EndGroup();reveal(title);ImGui::PopID();
            };
            auto select=[&](const char* id,const char* title,const char* const* options,int count,int& value,ImVec4* colour=nullptr,bool showMore=true) {
                if(!matches(title))return;
                ImGui::PushID(id);
                ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(title);
                ImGui::SameLine(ImGui::GetWindowWidth()*.49f);
                const ImVec2 rowAt=ImGui::GetCursorScreenPos();
                    const float moreWidth=showMore?28*scale:0;
                const ImVec2 at(rowAt.x+moreWidth,rowAt.y);
                const float width=ImGui::GetContentRegionAvail().x-moreWidth,height=ImGui::GetFrameHeight();
                ImGui::SetCursorScreenPos(at);
                    if(arctic_ui::DropdownButton("##select",options[value],width,scale))ImGui::OpenPopup("##options");
                if(showMore)ImGui::SameLine();
                const ImVec2 more(at.x-28*scale,at.y+(height-18*scale)*.5f);
                if(showMore && arctic_ui::MoreButton("##more",more,scale)) {
                    if(colour){editedColour=colour;editedColourEnabled=nullptr;editedColourTitle=title;editedColourPopupPos=more;openColourPicker=true;}
                    else ImGui::OpenPopup("##options");
                }
                if(arctic_ui::BeginDropdownPopup("##options",at,width,height,scale)) {
                    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign,ImVec2(.5f,.5f));
                    for(int n=0;n<count;++n)if(ImGui::Selectable(options[n],n==value,0,ImVec2(0,24*scale))){value=n;profileSaved=false;}
                    ImGui::PopStyleVar();arctic_ui::EndDropdownPopup();
                }
                reveal(title);ImGui::PopID();
            };
            if(settingsSearch[0]) {
                beginCard("##menuSearchResults","Entire menu",94,152,744,468);
                if(searchResponse.results.empty())ImGui::TextDisabled("No matches. Try a feature, weapon or finish name.");
                else {
                    ImGui::TextDisabled("%d matches",searchResponse.total);
                    ImGui::Spacing();
                    for(int i=0;i<int(searchResponse.results.size());++i) {
                        const auto& result=searchResponse.results[i];
                        ImGui::PushID(i);
                        const ImVec2 at=ImGui::GetCursorScreenPos();
                        const bool selected=ImGui::Selectable("##result",false,0,ImVec2(0,44*scale));
                        ImDrawList* list=ImGui::GetWindowDrawList();
                        list->AddText(ImGui::GetFont(),13*scale,ImVec2(at.x+8*scale,at.y+5*scale),WHITE,result.label.c_str());
                        const std::string path=std::string(tabs[result.tab])+" / "+result.section;
                        list->AddText(ImGui::GetFont(),11*scale,ImVec2(at.x+8*scale,at.y+25*scale),MUTED,path.c_str());
                        ImGui::PopID();
                        if(selected){NavigateSearchResult(result);break;}
                    }
                    if(searchResponse.total>int(searchResponse.results.size()))ImGui::TextDisabled("Showing the first 100 matches. Refine your search for more.");
                }
                endCard();
            } else if(activeTab==0) {
                beginCard("##aimGeneral","Targeting",94,152,364,468);
                check("aimEnabled","Enable Aimbot",aimSettings.enabled,nullptr,true);
                if(!aimSettings.enabled)capturingAimKey=false;
                ImGui::BeginDisabled(!aimSettings.enabled);
                if(matches("Aim Key")) {
                    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Aim Key");
                    ImGui::SameLine(ImGui::GetWindowWidth()*.49f);
                    const char* keyText=capturingAimKey?"Press a key...":AimKeyName(aimSettings.key);
                    if(ImGui::Button(keyText,ImVec2(ImGui::GetContentRegionAvail().x,0))) {
                        capturingAimKey=true;aimCaptureFrame=ImGui::GetFrameCount();
                    }
                    reveal("Aim Key");
                }
                if(capturingAimKey && ImGui::GetFrameCount()>aimCaptureFrame+1) {
                    if(ImGui::IsKeyPressed(ImGuiKey_Escape,false))capturingAimKey=false;
                    else for(int key=ImGuiKey_NamedKey_BEGIN;key<=ImGuiKey_MouseX2;++key) {
                        if(key>=ImGuiKey_GamepadStart && key<ImGuiKey_MouseLeft)continue;
                        if(ImGui::IsKeyPressed(static_cast<ImGuiKey>(key),false)) {
                            aimSettings.key=static_cast<ImGuiKey>(key);capturingAimKey=false;profileSaved=false;break;
                        }
                    }
                }
                const char* aimModes[]={"On Hold","Toggle"};
                const char* bones[]={"Head","Neck","Chest","Stomach","Pelvis"};
                select("aimMode","Aim Mode",aimModes,2,aimSettings.mode);
                select("aimBone","Target Bone",bones,5,aimSettings.bone);
                auto aimSlider=[&](const char* id,const char* title,float& value,float min,float max,const char* format="%.0f") {
                    if(!matches(title))return;
                    ImGui::Spacing();ImGui::TextUnformatted(title);
                    const ImVec2 labelAt=ImGui::GetItemRectMin();
                    char number[24];std::snprintf(number,sizeof(number),format,value);
                    arctic_ui::SliderValue(number,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,labelAt.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);
                    if(arctic_ui::SliderFloat(id,&value,min,max,scale))profileSaved=false;
                    reveal(title);
                };
                aimSlider("##smoothness","Smoothness",aimSettings.smoothness,1,10,"%.1f");
                aimSlider("##fov","FOV",aimSettings.fov,1,180);
                if(matches("Reaction Delay")) {
                    ImGui::Spacing();ImGui::TextUnformatted("Reaction Delay");
                    const ImVec2 at=ImGui::GetItemRectMin();
                    char delay[24];std::snprintf(delay,sizeof(delay),"%d ms",aimSettings.reactionDelay);
                    arctic_ui::SliderValue(delay,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,at.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);
                    if(arctic_ui::SliderInt("##reactionDelay",&aimSettings.reactionDelay,0,500,scale))profileSaved=false;
                    reveal("Reaction Delay");
                }
                ImGui::EndDisabled();endCard();
                beginCard("##aimFilters","Filters & Tweaks",474,152,364,468);
                ImGui::BeginDisabled(!aimSettings.enabled);
                check("aimPlayers","Target Players",aimSettings.players);
                check("aimEnemiesOnly","Target Enemies Only",aimSettings.enemiesOnly);
                check("aimTeam","Target Team",aimSettings.team);
                check("aimVisibility","Visibility Check",aimSettings.visibilityCheck);
                check("aimSmoke","Smoke Check",aimSettings.smokeCheck);
                check("aimFlash","Flash Check",aimSettings.flashCheck);
                check("aimRecoil","Recoil Control",aimSettings.recoilControl);
                check("aimSilent","Silent Aim",aimSettings.silentAim);
                check("aimAutoStop","Auto Stop",aimSettings.autoStop);
                ImGui::EndDisabled();endCard();
            } else if(activeTab==2) {
                ImGui::SetCursorScreenPos(p(94,152));
                ImGui::BeginChild("##skinsBody",ImVec2(744*scale,468*scale),0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoBackground);
                const float skinScale=scale*744.f/827.f;
                const ImVec2 at=ImGui::GetCursorScreenPos();
                skin_changer::Render(ImGui::GetWindowDrawList(),ImVec2(at.x-253*skinScale,at.y-174*skinScale),skinScale,activeProfile,&profileSaved,1.f);
                ImGui::SetCursorScreenPos(ImVec2(at.x,at.y+506*skinScale));ImGui::Dummy(ImVec2(1,1));
                ImGui::EndChild();
            } else if(activeTab==1) {
                beginCard("##playerCard","Players & world",94,152,324,468);
                check("master","ESP enabled",espEnabled,nullptr,true);
                ImGui::BeginDisabled(!espEnabled);
                section("PLAYERS");check("team","Team check",espExtras[4]);
                int boxMode=espLeft[3]?2:(espLeft[0]?1:0);
                const char* boxes[]={"Off","2D","3D"};
                select("box","Box",boxes,3,boxMode,espLeft[3]?&espPalette.box3d:&espPalette.box);
                espLeft[0]=boxMode==1;espLeft[3]=boxMode==2;
                check("name","Player name",espLeft[1],&espPalette.name);
                check("health","Health bar",espLeft[2],&espPalette.health);
                check("skeleton","Skeleton",espExtras[1],&espPalette.skeleton);
                check("distance","Distance label",espExtras[3],&espPalette.distance);
                section("WORLD");
                const char* world[]={"Weapons","Chickens","Hostages","Other entities"};
                for(int i=0;i<4;++i){ImGui::PushID(i);check("world",world[i],espRight[i],&espPalette.world[i]);ImGui::PopID();}
                section("CHAMS");const char* chams[]={"Off","Flat","Shaded","Glow"};
                select("chams","Style",chams,4,chamsMode,nullptr,false);
                check("visible","Visible",chamsInView,&chamsVisible);
                check("occluded","Behind walls",chamsBehindWalls,&chamsOccluded);
                ImGui::EndDisabled();
                if(ImGui::Button("PLAYER CHAMS",ImVec2(-1,25*scale))) ImGui::OpenPopup("##firstPersonChams");
                if(ImGui::BeginPopup("##firstPersonChams")) {
                    ImGui::TextDisabled("Your first-person models");
                    const char* styles[]={"Off","Flat","Textured","Glow"};
                    select("handsChams","Hands & gloves",styles,4,handsChams,&handsChamsColour);
                    select("heldChams","Held weapon",styles,4,heldWeaponChams,&heldWeaponChamsColour);
                    ImGui::EndPopup();
                }
                endCard();
                beginCard("##previewCard","Preview",434,152,404,250);
                DrawEspPreview(ImGui::GetCursorScreenPos(),ImGui::GetContentRegionAvail());endCard();
                beginCard("##extraCard","Extra",434,418,404,202);
                ImGui::BeginDisabled(!espEnabled);
                check("snap","Snap lines",espExtras[0],&espPalette.snap);
                const char* weapons[]={"Off","Text","Icons"};
                select("weapon","Weapon",weapons,3,weaponLabelMode,&espPalette.weapon);espExtras[2]=weaponLabelMode!=0;
                const char* details[]={"Radar (2D)","Grenade prediction","Defuse kit","Dropped bomb","Spectator list"};
                for(int i=0;i<5;++i){ImGui::PushID(i);check("detail",details[i],espDetails[i],&espPalette.details[i]);ImGui::PopID();}
                if(matches("Max distance")) {
                    ImGui::TextUnformatted("Max distance");char distance[24];std::snprintf(distance,sizeof(distance),"%.0f m",espRange);
                    const ImVec2 labelAt=ImGui::GetItemRectMin();
                    arctic_ui::SliderValue(distance,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,labelAt.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);
                    if(arctic_ui::SliderFloat("##range",&espRange,1,100,scale))profileSaved=false;
                    reveal("Max distance");
                }
                ImGui::EndDisabled();endCard();
            } else if(activeTab==3) {
                beginCard("##miscMovement","Movement",94,152,364,468);
                for(int i=0;i<9;++i){ImGui::PushID(i);check("movement",miscMovementLabels[i],miscMovement[i]);ImGui::PopID();}
                endCard();
                beginCard("##miscFeatures","Features",474,152,364,468);
                for(int i=0;i<8;++i){ImGui::PushID(i);check("feature",miscFeatureLabels[i],miscFeatures[i]);ImGui::PopID();}
                if(matches("Log Events")) {
                    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Log Events");
                    ImGui::SameLine(ImGui::GetWindowWidth()*.49f);
                    const ImVec2 rowAt=ImGui::GetCursorScreenPos();
                    const ImVec2 at(rowAt.x+28*scale,rowAt.y);
                    const float width=ImGui::GetContentRegionAvail().x-28*scale,height=ImGui::GetFrameHeight();
                    int count=0;for(bool enabled:miscLogEvents)count+=int(enabled);
                    const std::string summary=count?std::to_string(count)+" selected":"Off";
                    ImGui::SetCursorScreenPos(at);
                    if(arctic_ui::DropdownButton("##logEvents",summary.c_str(),width,scale))ImGui::OpenPopup("##eventOptions");
                    ImGui::SameLine();
                    if(arctic_ui::MoreButton("##eventMore",ImVec2(at.x-28*scale,at.y+(height-18*scale)*.5f),scale))ImGui::OpenPopup("##eventOptions");
                    if(arctic_ui::BeginDropdownPopup("##eventOptions",at,std::max(width,210*scale),height,scale)) {
                        for(int i=0;i<5;++i){ImGui::PushID(i);check("event",miscLogLabels[i],miscLogEvents[i]);ImGui::PopID();}
                        arctic_ui::EndDropdownPopup();
                    }
                    reveal("Log Events");
                }
                endCard();
            } else {
                beginCard("##configCard","Configurations",94,152,364,468);
                ImGui::TextDisabled("Saved settings");
                if(ImGui::BeginChild("##configs",ImVec2(0,170*scale),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar)) {
                    if(configNames.empty())ImGui::TextDisabled("No saved configs yet.");
                    std::string deleteName;
                    for(const auto& name:configNames) {
                        ImGui::PushID(name.c_str());
                        const bool selected=selectedConfig==name;
                        const float rowWidth=ImGui::GetContentRegionAvail().x,rowHeight=28*scale;
                        const ImVec2 rowAt=ImGui::GetCursorScreenPos();
                        const bool hovered=ImGui::IsMouseHoveringRect(rowAt,ImVec2(rowAt.x+rowWidth,rowAt.y+rowHeight));
                        auto* rowDraw=ImGui::GetWindowDrawList();
                        if(selected || hovered)rowDraw->AddRectFilled(rowAt,ImVec2(rowAt.x+rowWidth,rowAt.y+rowHeight),
                            selected?IM_COL32(27,46,78,255):IM_COL32(17,31,51,255),7*scale);
                        if(ImGui::InvisibleButton("Select config",ImVec2(rowWidth-28*scale,rowHeight),ImGuiButtonFlags_EnableNav)) {
                            selectedConfig=name;std::snprintf(configName,sizeof(configName),"%s",name.c_str());
                        }
                        const ImVec2 textSize=ImGui::CalcTextSize(name.c_str());
                        rowDraw->PushClipRect(rowAt,ImVec2(rowAt.x+rowWidth-28*scale,rowAt.y+rowHeight),true);
                        rowDraw->AddText(ImVec2(rowAt.x+(rowWidth-textSize.x)*.5f,rowAt.y+(rowHeight-textSize.y)*.5f),ImGui::GetColorU32(ImGuiCol_Text),name.c_str());
                        rowDraw->PopClipRect();
                        if(ImGui::IsItemFocused())rowDraw->AddRect(rowAt,ImVec2(rowAt.x+rowWidth,rowAt.y+rowHeight),IM_COL32(96,140,200,180),7*scale);
                        if(selected) {
                            ImGui::SameLine(0,4*scale);
                            const ImVec2 at=ImGui::GetCursorScreenPos();
                            if(ImGui::InvisibleButton("Delete config",ImVec2(24*scale,rowHeight),ImGuiButtonFlags_EnableNav))deleteName=name;
                            const ImU32 ink=ImGui::GetColorU32(ImGui::IsItemHovered()?ImVec4(1,.4f,.45f,1):ImVec4(.59f,.70f,.82f,1));
                            auto point=[&](float x,float y){return ImVec2(at.x+x*scale,at.y+(y+2)*scale);};
                            auto* icon=ImGui::GetWindowDrawList();
                            if(ImGui::IsItemHovered() || ImGui::IsItemFocused())icon->AddRectFilled(at,point(24,24),IM_COL32(118,44,59,55),5*scale);
                            icon->AddLine(point(5,7),point(19,7),ink,1.4f*scale);
                            icon->AddRect(point(8,4),point(16,7),ink,1.5f*scale,0,1.4f*scale);
                            icon->AddRect(point(7,8),point(17,20),ink,2*scale,0,1.4f*scale);
                            icon->AddLine(point(10,11),point(10,17),ink,scale);
                            icon->AddLine(point(14,11),point(14,17),ink,scale);
                        }
                        ImGui::PopID();
                    }
                    if(!deleteName.empty())DeleteConfig(deleteName);
                }ImGui::EndChild();
                ImGui::SetNextItemWidth(-1);ImGui::InputTextWithHint("##configName","Config name",configName,sizeof(configName));
                if(ImGui::Button("Save",ImVec2(158*scale,28*scale))) {
                    const auto name=SafeConfigName(configName);
                    if(name.empty())configStatus="Use letters, numbers, spaces, - or _.";
                    else if(WriteConfigFile(ConfigDirectory()/(name+".json"),CaptureConfig())){selectedConfig=name;RefreshConfigs();configStatus="Config saved.";}
                }
                ImGui::SameLine();ImGui::BeginDisabled(selectedConfig.empty());
                if(ImGui::Button("Load",ImVec2(-1,28*scale)) && ReadConfigFile(ConfigDirectory()/(selectedConfig+".json")))configStatus="Config loaded.";
                ImGui::EndDisabled();
                ImGui::BeginDisabled(selectedConfig.empty());
                if(ImGui::Button("Set Default",ImVec2(-1,28*scale))) {
                    if(WriteConfigFile(ConfigDirectory()/(selectedConfig+".json"),CaptureConfig())) {
                        std::ofstream out(ConfigDirectory()/"default.txt",std::ios::trunc);out<<selectedConfig;out.close();
                        configStatus=out?"Current settings saved as startup default.":"Could not set default.";
                    }
                }ImGui::EndDisabled();
                if(ImGui::Button("Export to Clipboard",ImVec2(-1,28*scale))) {ImGui::SetClipboardText(CaptureConfig().dump(2).c_str());configStatus="Current settings copied as JSON.";}
                if(ImGui::Button("Import from Clipboard",ImVec2(-1,28*scale))) {
                    const char* clipboard=ImGui::GetClipboardText();
                    try {
                        if(!clipboard || std::strlen(clipboard)>1024*1024)throw std::runtime_error("Invalid clipboard size");
                        if(ApplyConfig(ConfigJson::parse(clipboard)))configStatus="Config imported. Save it to keep it.";
                    }catch(const std::exception&){configStatus="Clipboard does not contain valid config JSON.";}
                }
                if(activeTab==searchRevealTab && (searchRevealLabel=="Save" || searchRevealLabel=="Load" || searchRevealLabel=="Set Default" || searchRevealLabel=="Export to Clipboard" || searchRevealLabel=="Import from Clipboard"))reveal(searchRevealLabel.c_str());
                ImGui::TextWrapped("%s",configStatus.c_str());endCard();
                beginCard("##visualCard","Interface & session",474,152,364,468);
                const char* options[]={"Enable animations","Compact mode","Debug layout","Extra borders"};
                const char* appearance[]={"Blue accents","Preview grid","Show status","Extra markers"};
                for(int i=0;i<4;++i){ImGui::PushID(i);check("interface",options[i],settingsLeft[i]);ImGui::PopID();}
                for(int i=0;i<4;++i){ImGui::PushID(i+4);check("appearance",appearance[i],settingsRight[i]);ImGui::PopID();}
                section("SESSION");ImGui::TextDisabled("Close Arctic safely.");
                if(ImGui::Button("Unload",ImVec2(-1,28*scale)))*stopRequested=true;
                reveal("Unload");endCard();
            }
            if(openColourPicker) {
                ImGui::OpenPopup("##LiveColourPicker");
                ImGui::SetNextWindowPos(ImVec2(std::clamp(editedColourPopupPos.x,12.f,std::max(12.f,display.x-264*scale-12)),
                    std::clamp(editedColourPopupPos.y,12.f,std::max(12.f,display.y-480*scale-12))),ImGuiCond_Appearing);
            }
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(14*scale,14*scale));
            ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,12*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,6*scale);
            ImGui::PushStyleColor(ImGuiCol_PopupBg,ImVec4(.03f,.065f,.12f,1));
            ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(.18f,.30f,.47f,.85f));
            ImGui::SetNextWindowSize(ImVec2(264*scale,0),ImGuiCond_Always);
            ImGui::SetNextWindowSizeConstraints(ImVec2(264*scale,0),ImVec2(264*scale,display.y-24));
            if(ImGui::BeginPopup("##LiveColourPicker",ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoScrollbar)) {
                if(editedColour) {
                    ImGui::PushFont(titleFont,14*scale);ImGui::TextUnformatted("Colour");ImGui::PopFont();
                    ImGui::TextDisabled("%s",editedColourTitle.c_str());ImGui::Separator();
                    const bool visibleChams=editedColour==&chamsVisible || editedColour==&chamsVisibleGlow;
                    const bool hiddenChams=editedColour==&chamsOccluded || editedColour==&chamsHiddenGlow;
                    if(chamsMode==3 && (visibleChams || hiddenChams)) {
                        ImVec4* model=visibleChams?&chamsVisible:&chamsOccluded;
                        ImVec4* glow=visibleChams?&chamsVisibleGlow:&chamsHiddenGlow;
                        if(ImGui::RadioButton("Model",editedColour==model)) editedColour=model;
                        ImGui::SameLine();
                        if(ImGui::RadioButton("Glow",editedColour==glow)) editedColour=glow;
                        ImGui::Separator();
                    }
                    ImGui::SetNextItemWidth(236*scale);
                    const ImGuiColorEditFlags pickerFlags=ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_NoInputs|
                        ImGuiColorEditFlags_NoSidePreview|ImGuiColorEditFlags_NoOptions|ImGuiColorEditFlags_NoLabel|
                        ImGuiColorEditFlags_PickerHueBar|ImGuiColorEditFlags_InputRGB;
                    if(ImGui::ColorPicker4("##liveValue",&editedColour->x,pickerFlags))profileSaved=false;
                    ImGui::Spacing();ImGui::TextDisabled("Presets");
                    const ImVec4 presets[]={ImVec4(.96f,.98f,1,1),ImVec4(.25f,.55f,1,1),ImVec4(.25f,.85f,1,1),
                        ImVec4(1,.25f,.4f,1),ImVec4(.25f,1,.55f,1),ImVec4(1,.7f,.2f,1),ImVec4(.8f,.35f,1,1)};
                    for(int i=0;i<7;++i) {
                        ImGui::PushID(i);if(i)ImGui::SameLine(0,9*scale);
                        if(ImGui::ColorButton("##preset",presets[i],ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_NoDragDrop,ImVec2(26*scale,20*scale))) {
                            const float alpha=editedColour->w;*editedColour=presets[i];editedColour->w=alpha;profileSaved=false;
                        }
                        ImGui::PopID();
                    }
                    ImGui::Spacing();ImGui::TextDisabled("Hex colour");ImGui::SetNextItemWidth(-1);
                    if(ImGui::ColorEdit4("##hex",&editedColour->x,ImGuiColorEditFlags_DisplayHex|ImGuiColorEditFlags_InputRGB|
                        ImGuiColorEditFlags_NoPicker|ImGuiColorEditFlags_NoSmallPreview|ImGuiColorEditFlags_NoOptions|ImGuiColorEditFlags_NoTooltip))profileSaved=false;
                    ImGui::Spacing();ImGui::TextUnformatted((editedColour==&chamsVisible || editedColour==&chamsOccluded)?"Model opacity":(editedColour==&chamsVisibleGlow || editedColour==&chamsHiddenGlow)?"Glow opacity":"Opacity");
                    const ImVec2 labelAt=ImGui::GetItemRectMin();char alpha[16];std::snprintf(alpha,sizeof(alpha),"%.0f%%",editedColour->w*100);
                    arctic_ui::SliderValue(alpha,ImVec2(ImGui::GetWindowPos().x+ImGui::GetWindowWidth()-14*scale,labelAt.y),scale,WHITE);
                    ImGui::SetNextItemWidth(-1);if(arctic_ui::SliderFloat("##opacity",&editedColour->w,0,1,scale))profileSaved=false;
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleColor(2);ImGui::PopStyleVar(4);
            ImGui::PopStyleVar(3);ImGui::PopFont();
        }
        ImGui::End();ImGui::PopStyleVar();
    }
}
