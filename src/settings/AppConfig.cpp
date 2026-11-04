#include "src/settings/AppConfig.hpp"
#include "third_party/json.hpp"
#include <windows.h>
#include <shlobj.h>
#include <fstream>
#include <algorithm>
#include <cmath>
using nlohmann::json;
namespace { AppConfig config; std::string status = "Settings not loaded"; }
AppConfig& Config() { return config; }
const std::string& ConfigStatus() { return status; }
std::filesystem::path ConfigDirectory() {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)))
        throw std::runtime_error("LocalAppData unavailable");
    std::filesystem::path result = std::filesystem::path(path) / L"ArcticCS2";
    CoTaskMemFree(path);
    return result;
}
static void Validate(AppConfig& c) {
    c.tab=std::clamp(c.tab,1,5); c.accentChoice=std::clamp(c.accentChoice,0,3);
    c.previewTeam=std::clamp(c.previewTeam,0,1);
    c.aimMode=std::clamp(c.aimMode,0,2); c.targetBone=std::clamp(c.targetBone,0,2);
    c.boxStyle=std::clamp(c.boxStyle,0,2); c.espTeam=std::clamp(c.espTeam,0,2);
    c.weapon=std::clamp(c.weapon,0,5); c.paint=std::clamp(c.paint,0,5);
    c.seed=std::clamp(c.seed,0,1000);
    auto finite=[](float v,float lo,float hi,float fallback) {
        return std::isfinite(v) ? std::clamp(v,lo,hi) : fallback;
    };
    c.opacity=finite(c.opacity,.35f,1.f,.97f); c.fov=finite(c.fov,10.f,180.f,78.f);
    c.smoothing=finite(c.smoothing,1.f,20.f,5.5f); c.wear=finite(c.wear,0.f,1.f,.08f);
    float* channels[]={&c.customAccent.x,&c.customAccent.y,&c.customAccent.z,&c.customAccent.w};
    for(auto channel:channels) *channel=finite(*channel,0.f,1.f,1.f);
    if(c.aimKeyLabel.size()>64) c.aimKeyLabel="Mouse 2 (Right)";
}
bool LoadConfig() {
    try {
        std::ifstream input(ConfigDirectory()/"settings.json");
        if(!input) { status="Using default settings"; return true; }
        if(std::filesystem::file_size(ConfigDirectory()/"settings.json")>65536)
            throw std::runtime_error("Settings file too large");
        json j; input>>j;
        if(j.value("version",0)!=1) throw std::runtime_error("Unsupported settings version");
        AppConfig c;
        if(j.contains("tab")) j.at("tab").get_to(c.tab);
        if(j.contains("previewTeam")) j.at("previewTeam").get_to(c.previewTeam);
        if(j.contains("animations")) j.at("animations").get_to(c.animations);
        if(j.contains("aimEnabled")) j.at("aimEnabled").get_to(c.aimEnabled);
        if(j.contains("visibilityCheck")) j.at("visibilityCheck").get_to(c.visibilityCheck);
        if(j.contains("targetTeam")) j.at("targetTeam").get_to(c.targetTeam);
        if(j.contains("ignoreFlash")) j.at("ignoreFlash").get_to(c.ignoreFlash);
        if(j.contains("drawFov")) j.at("drawFov").get_to(c.drawFov);
        if(j.contains("aimMode")) j.at("aimMode").get_to(c.aimMode);
        if(j.contains("targetBone")) j.at("targetBone").get_to(c.targetBone);
        if(j.contains("fov")) j.at("fov").get_to(c.fov);
        if(j.contains("smoothing")) j.at("smoothing").get_to(c.smoothing);
        if(j.contains("espEnabled")) j.at("espEnabled").get_to(c.espEnabled);
        if(j.contains("playerBoxes")) j.at("playerBoxes").get_to(c.playerBoxes);
        if(j.contains("skeleton")) j.at("skeleton").get_to(c.skeleton);
        if(j.contains("names")) j.at("names").get_to(c.names);
        if(j.contains("health")) j.at("health").get_to(c.health);
        if(j.contains("distance")) j.at("distance").get_to(c.distance);
        if(j.contains("glow")) j.at("glow").get_to(c.glow);
        if(j.contains("visibleOnly")) j.at("visibleOnly").get_to(c.visibleOnly);
        if(j.contains("boxStyle")) j.at("boxStyle").get_to(c.boxStyle);
        if(j.contains("espTeam")) j.at("espTeam").get_to(c.espTeam);
        if(j.contains("bunnyHop")) j.at("bunnyHop").get_to(c.bunnyHop);
        if(j.contains("autoStrafe")) j.at("autoStrafe").get_to(c.autoStrafe);
        if(j.contains("recoilCrosshair")) j.at("recoilCrosshair").get_to(c.recoilCrosshair);
        if(j.contains("hitMarker")) j.at("hitMarker").get_to(c.hitMarker);
        if(j.contains("spectatorList")) j.at("spectatorList").get_to(c.spectatorList);
        if(j.contains("watermark")) j.at("watermark").get_to(c.watermark);
        if(j.contains("noScope")) j.at("noScope").get_to(c.noScope);
        if(j.contains("soundIndicators")) j.at("soundIndicators").get_to(c.soundIndicators);
        if(j.contains("weapon")) j.at("weapon").get_to(c.weapon);
        if(j.contains("paint")) j.at("paint").get_to(c.paint);
        if(j.contains("wear")) j.at("wear").get_to(c.wear);
        if(j.contains("seed")) j.at("seed").get_to(c.seed);
        if(j.contains("statTrak")) j.at("statTrak").get_to(c.statTrak);
        if(j.contains("customName")) j.at("customName").get_to(c.customName);
        if(j.contains("accentChoice")) j.at("accentChoice").get_to(c.accentChoice);
        if(j.contains("opacity")) j.at("opacity").get_to(c.opacity);
        if(j.contains("subtleGlow")) j.at("subtleGlow").get_to(c.subtleGlow);
        if(j.contains("compactLabels")) j.at("compactLabels").get_to(c.compactLabels);

        c.aimKeyLabel=j.value("aimKeyLabel",c.aimKeyLabel);
        if(j.contains("customAccent")) {
            const auto& a=j.at("customAccent");
            c.customAccent=ImVec4(a.at(0).get<float>(),a.at(1).get<float>(),a.at(2).get<float>(),a.at(3).get<float>());
        }
        Validate(c); config=c; status="Settings loaded"; return true;
    } catch(const std::exception& e) { status=std::string("Load failed: ")+e.what(); return false; }
}
bool SaveConfig() {
    try {
        Validate(config); const auto& c=config; json j; j["version"]=1;
        j["tab"]=c.tab;
        j["previewTeam"]=c.previewTeam;
        j["animations"]=c.animations;
        j["aimEnabled"]=c.aimEnabled;
        j["visibilityCheck"]=c.visibilityCheck;
        j["targetTeam"]=c.targetTeam;
        j["ignoreFlash"]=c.ignoreFlash;
        j["drawFov"]=c.drawFov;
        j["aimMode"]=c.aimMode;
        j["targetBone"]=c.targetBone;
        j["fov"]=c.fov;
        j["smoothing"]=c.smoothing;
        j["espEnabled"]=c.espEnabled;
        j["playerBoxes"]=c.playerBoxes;
        j["skeleton"]=c.skeleton;
        j["names"]=c.names;
        j["health"]=c.health;
        j["distance"]=c.distance;
        j["glow"]=c.glow;
        j["visibleOnly"]=c.visibleOnly;
        j["boxStyle"]=c.boxStyle;
        j["espTeam"]=c.espTeam;
        j["bunnyHop"]=c.bunnyHop;
        j["autoStrafe"]=c.autoStrafe;
        j["recoilCrosshair"]=c.recoilCrosshair;
        j["hitMarker"]=c.hitMarker;
        j["spectatorList"]=c.spectatorList;
        j["watermark"]=c.watermark;
        j["noScope"]=c.noScope;
        j["soundIndicators"]=c.soundIndicators;
        j["weapon"]=c.weapon;
        j["paint"]=c.paint;
        j["wear"]=c.wear;
        j["seed"]=c.seed;
        j["statTrak"]=c.statTrak;
        j["customName"]=c.customName;
        j["accentChoice"]=c.accentChoice;
        j["opacity"]=c.opacity;
        j["subtleGlow"]=c.subtleGlow;
        j["compactLabels"]=c.compactLabels;

        j["aimKeyLabel"]=c.aimKeyLabel;
        j["customAccent"]={c.customAccent.x,c.customAccent.y,c.customAccent.z,c.customAccent.w};
        auto dir=ConfigDirectory(); std::filesystem::create_directories(dir);
        auto temp=dir/"settings.tmp"; auto destination=dir/"settings.json";
        { std::ofstream out(temp,std::ios::binary|std::ios::trunc);
          out<<j.dump(2); out.flush(); if(!out) throw std::runtime_error("Write failed"); }
        if(!MoveFileExW(temp.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Atomic settings replacement failed");
        status="Settings saved"; return true;
    } catch(const std::exception& e) { status=std::string("Save failed: ")+e.what(); return false; }
}
