#pragma once
#include "src/menu/ArcticUiControls.hpp"
#include "src/skins/SkinRuntime.hpp"
#include "src/skins/MusicKits.hpp"
// Arctic CS2 catalogue gallery with queued local inventory/loadout actions.
// Uses existing src/catalogue/Catalogue_Data.h and src/catalogue/Catalogue_Images.h; does not change image hosts.

#include "imgui.h"
#include "src/catalogue/Catalogue_Data.h"
#include "src/catalogue/Catalogue_Images.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace skin_changer {

// Soft border glow using stable ImDrawList primitives. Experimental
// AddShadowRect / ShadowRectUvs internals are deliberately not required.
inline void AddPreviewGlow(ImDrawList* draw, const ImVec2& min,
                           const ImVec2& max, float rounding,
                           float scale, bool selected, bool hovered) {
    const int r = selected ? 98 : 72;
    const int g = selected ? 124 : 103;
    const int b = selected ? 255 : 191;
    const int base = selected ? 45 : (hovered ? 28 : 10);
    for (int layer = 7; layer >= 1; --layer) {
        const float spread = layer * 0.9f * scale;
        const int alpha = base * (8 - layer) / 7;
        draw->AddRect(
            ImVec2(min.x - spread, min.y - spread),
            ImVec2(max.x + spread, max.y + spread),
            IM_COL32(r, g, b, alpha), rounding + spread
        );
    }
}


struct Selection {
    std::string skinId;
    float wear = 0.07f;
    int seed = 321;
    bool statTrak = false;
    char nameTag[32] = {};
};

struct State {
    std::string weaponId;
    std::map<std::string, Selection> perWeapon;
    std::set<std::string> observedOnly;
    std::uint16_t lastObservedDefinition=0;
    char weaponSearch[64] = {};
    char skinSearch[64] = {};
    std::string rarityFilter;
    std::string categoryFilter;
    std::string status = "Choose a finish and open Inventory...";
    int group = 0;          // 0 Weapons, 1 Knives, 2 Gloves, 3 Other, 4 Music Kits
    int keyboardTarget = 0; // 0 weapon list, 1 finish grid
    bool scrollWeapon = false;
    bool scrollSkin = false;
    bool showQuickSettings = false; // Opened by skin selection; preview changes are immediate.
    int selectedMusicKit = 0;
    bool musicStatTrak = false;
    char musicSearch[80] = {};
};

inline State& Get() { static State state; return state; }
inline void Reset() { Get() = State(); }
inline const char* FileName(int profile) {
    return profile == 1 ? "catalogue-preview-alternate.cfg" : "catalogue-preview-default.cfg";
}

// Preset format remains compatible with the previous Skin Changer revision.
// Publish the complete saved profile even while the skin page is closed.
inline void SyncLiveSelections() {
    if(!skin_runtime::submit)return;
    static std::map<std::string,std::string> published;
    const auto& selections=Get().perWeapon;
    // Get() synchronously loads/parses the catalogue on its first call. An
    // empty profile has nothing to publish or clear; keep that I/O off Present.
    if(selections.empty() && published.empty())return;
    const auto& db=cs2_catalogue::Get();
    if(db.weapons.empty())return;
    for(auto it=published.begin();it!=published.end();) {
        if(selections.find(it->first)==selections.end()) {
            skin_runtime::ItemRequest request;request.action=skin_runtime::Action::Clear;request.weaponId=it->first;request.team=0;
            skin_runtime::submit(std::move(request));it=published.erase(it);
        } else ++it;
    }
    for(const auto& entry:selections) {
        if(Get().observedOnly.count(entry.first))continue;
        const auto& selected=entry.second;
        std::ostringstream key;key<<selected.skinId<<'|'<<std::setprecision(9)<<selected.wear<<'|'<<selected.seed<<'|'<<selected.statTrak<<'|'<<selected.nameTag;
        const auto prior=published.find(entry.first);
        if(prior!=published.end() && prior->second==key.str())continue;
        if(selected.skinId.empty() && prior==published.end())continue;
        skin_runtime::ItemRequest request;request.action=selected.skinId.empty()?skin_runtime::Action::Clear:skin_runtime::Action::Select;request.weaponId=entry.first;request.team=0;
        request.skinId=selected.skinId;request.seed=selected.seed;request.wear=selected.wear;
        request.statTrak=selected.statTrak;request.name=selected.nameTag;
        bool found=selected.skinId.empty();
        const auto choices=db.byWeapon.find(entry.first);
        if(choices!=db.byWeapon.end())for(const int index:choices->second)if(db.skins[index].id==selected.skinId) {
            const auto& finish=db.skins[index];
            request.paintKit=std::atoi(finish.paintIndex.c_str());
            if(finish.hasWearRange && finish.minFloat<=finish.maxFloat)
                request.wear=std::clamp(request.wear,finish.minFloat,finish.maxFloat);
            found=true;break;
        }
        if(!found)continue;
        if(request.action==skin_runtime::Action::Select && request.paintKit<=0)continue;
        skin_runtime::submit(std::move(request));published[entry.first]=key.str();
    }
}

inline bool Save(int profile) {
    const State& state = Get();
    std::ofstream out(FileName(profile), std::ios::out | std::ios::trunc);
    if (!out) return false;
    out << "ARCTIC_REAL_CATALOG_V1\n" << state.weaponId << '\n';
    out << state.perWeapon.size() << '\n';
    for (const auto& entry : state.perWeapon) {
        const Selection& s = entry.second;
        out << entry.first << '\n' << s.skinId << '\n'
            << s.wear << ' ' << s.seed << ' ' << (s.statTrak ? 1 : 0) << '\n'
            << s.nameTag << '\n';
    }
    return out.good();
}
inline bool Load(int profile) {
    std::ifstream in(FileName(profile));
    if (!in) return false;
    std::string magic;
    if (!std::getline(in, magic) || magic != "ARCTIC_REAL_CATALOG_V1") return false;
    State candidate;
    if (!std::getline(in, candidate.weaponId)) return false;
    size_t count = 0;
    if (!(in >> count) || count > 500) return false;
    in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    for (size_t i = 0; i < count; ++i) {
        std::string weaponId, skinId, tag;
        Selection s;
        int stat = 0;
        if (!std::getline(in, weaponId) || !std::getline(in, skinId)) return false;
        if (!(in >> s.wear >> s.seed >> stat)) return false;
        in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        if (!std::getline(in, tag)) return false;
        if (weaponId.size() > 256 || skinId.size() > 256) return false;
        std::strncpy(s.nameTag, tag.c_str(), sizeof(s.nameTag) - 1);
        s.nameTag[sizeof(s.nameTag) - 1] = 0;
        s.skinId = skinId;
        s.wear = std::max(0.f, std::min(1.f, s.wear));
        s.seed = std::max(0, std::min(1000, s.seed));
        s.statTrak = stat != 0;
        candidate.perWeapon[weaponId] = s;
    }
    candidate.status = "Local preset loaded";
    Get() = candidate;
    return true;
}

inline ImU32 RarityColor(const std::string& hex) {
    if (hex.size() != 7 || hex[0] != '#') return IM_COL32(101,141,235,255);
    char* end = nullptr;
    const unsigned long v = std::strtoul(hex.c_str()+1, &end, 16);
    if (!end || *end != 0) return IM_COL32(101,141,235,255);
    return IM_COL32((v>>16)&255, (v>>8)&255, v&255, 255);
}

inline bool IsGrenade(const cs2_catalogue::Weapon& w) {
    // Exclude throwable/equipment grenades from every displayed category.
    const char* terms[] = {"grenade", "flashbang", "molotov", "incendiary", "decoy", "throwable"};
    for (const char* term : terms) {
        if (cs2_catalogue::ContainsInsensitive(w.category, term) ||
            cs2_catalogue::ContainsInsensitive(w.name, term)) return true;
    }
    return false;
}

inline int GroupFor(const cs2_catalogue::Weapon& w) {
    if (IsGrenade(w)) return -1;
    if (cs2_catalogue::ContainsInsensitive(w.category,"glove") ||
        cs2_catalogue::ContainsInsensitive(w.name,"glove")) return 2;
    // The catalogue uses both Knife and Knives; Shadow Daggers has no
    // "knife" in its display name, so category and stable ID must identify it.
    if (cs2_catalogue::ContainsInsensitive(w.category,"knife") ||
        cs2_catalogue::ContainsInsensitive(w.category,"knives") ||
        cs2_catalogue::ContainsInsensitive(w.id,"knife") ||
        cs2_catalogue::ContainsInsensitive(w.name,"knife") ||
        cs2_catalogue::ContainsInsensitive(w.name,"bayonet") ||
        cs2_catalogue::ContainsInsensitive(w.name,"karambit")) return 1;
    if (cs2_catalogue::ContainsInsensitive(w.category,"equipment") ||
        cs2_catalogue::ContainsInsensitive(w.category,"gear") ||
        cs2_catalogue::ContainsInsensitive(w.category,"agent")) return 3;
    return 0;
}

inline std::string ShortName(const std::string& source) {
    const auto bar = source.find(" | ");
    return bar == std::string::npos ? source : source.substr(bar + 3);
}

// Knife base items may appear twice in the catalogue (e.g. "★ Karambit"
// and "Karambit"). Only collapse alternate names for the SAME model.
// Distinct paint kits and Doppler phases must remain separate in the gallery.
inline std::string KnifeModelKey(const std::string& label) {
    std::string name=label;
    const std::string star="\xE2\x98\x85"; // UTF-8 black star
    const std::string trademark="\xE2\x84\xA2"; // UTF-8 TM symbol
    // Ignore purely cosmetic display prefixes.
    while (true) {
        const auto begin=name.find_first_not_of(" \t");
        if (begin!=std::string::npos && begin>0) name.erase(0,begin);
        if (name.compare(0,star.size(),star)==0) { name.erase(0,star.size()); continue; }
        if (name.compare(0,8,"StatTrak")==0) {
            size_t pos=8;
            if (name.compare(pos,trademark.size(),trademark)==0) pos+=trademark.size();
            if(pos<name.size() && name[pos]==' ') { name.erase(0,pos+1); continue; }
        }
        break;
    }
    std::string key;
    for (unsigned char ch:name) {
        if (ch==' ' || ch=='\t') continue;
        if (ch>='A' && ch<='Z') ch=static_cast<unsigned char>(ch-'A'+'a');
        key.push_back(static_cast<char>(ch));
    }
    return key;
}

inline size_t FinishCount(const cs2_catalogue::Data& db, const std::string& id) {
    const auto it=db.byWeapon.find(id);
    return it==db.byWeapon.end()?0:it->second.size();
}

inline std::vector<int> WeaponChoices(const cs2_catalogue::Data& db,
                                      int group, const std::string& category,
                                      const std::string& search) {
    std::vector<int> choices;
    std::map<std::string,size_t> knifePositions;
    for(int i=0;i<(int)db.weapons.size();++i) {
        const auto& w=db.weapons[i];
        // SFUI records are art-only aliases (20 unpainted duplicates).
        // Using them as an item model produces a definition lookup failure.
        if(w.id.rfind("sfui_wpnhud_",0)==0) continue;
        if(w.id.rfind("base_weapon-",0)==0 && FinishCount(db,w.id)==0) continue;
        if(GroupFor(w)!=group) continue;
        if(!category.empty() && w.category!=category) continue;
        if(!cs2_catalogue::ContainsInsensitive(w.name,search)) continue;
        if(group!=1) { choices.push_back(i); continue; }
        const std::string key=KnifeModelKey(w.name);
        const auto existing=knifePositions.find(key);
        if(existing==knifePositions.end()) {
            knifePositions[key]=choices.size();
            choices.push_back(i);
        } else if(FinishCount(db,w.id)>FinishCount(db,db.weapons[choices[existing->second]].id)) {
            // Prefer the catalogue entry containing more real finishes.
            choices[existing->second]=i;
        }
    }
    return choices;
}

struct BaseArtwork {
    std::string image;
    bool paintedReference=false;
};
inline BaseArtwork FindBaseArtwork(const cs2_catalogue::Data& db,const cs2_catalogue::Weapon& weapon) {
    if(!weapon.image.empty())return {weapon.image,false};
    // Finish-bearing knife records can have no base image; use the same model's base record.
    if(GroupFor(weapon)==1)for(const auto& candidate:db.weapons)
        if(!candidate.image.empty() && GroupFor(candidate)==1 && KnifeModelKey(candidate.name)==KnifeModelKey(weapon.name))return {candidate.image,false};
    // Premium glove families have no unpainted economy artwork in the source schema.
    // A labelled painted reference shows the correct model without claiming it is Vanilla.
    if(GroupFor(weapon)==2) {
        const auto found=db.byWeapon.find(weapon.id);
        if(found!=db.byWeapon.end())for(int idx:found->second)
            if(!db.skins[idx].image.empty())return {db.skins[idx].image,true};
    }
    return {};
}

// Weapon studio above a full-width, scrollable finish collection.
inline void Render(ImDrawList* draw, ImVec2 origin, float scale,
                   int profile, bool* profileSaved, float verticalRatio = 1.f) {
    (void)profile;
    ImGui::PushID("ArcticIntegratedGallery");
    auto& db=cs2_catalogue::Get();auto& st=Get();
    const auto held=skin_runtime::Current();
    if(st.group!=4 && held.valid && held.definition!=st.lastObservedDefinition && !db.weapons.empty()) {
        // Prefer the catalogue model with the full set of finishes, rather
        // than the SFUI duplicate that often has only one vanilla entry.
        const cs2_catalogue::Weapon* match=nullptr;
        size_t mostFinishes=0;
        for(const auto& w:db.weapons) {
            if(skin_runtime::DefinitionIndex(w.id)!=held.definition)continue;
            const int group=GroupFor(w);
            if(group!=0 && group!=1)continue;
            const auto count=FinishCount(db,w.id);
            if(!match || count>mostFinishes) {match=&w;mostFinishes=count;}
        }
        if(match) {
            st.lastObservedDefinition=held.definition;
            st.weaponId=match->id;st.group=GroupFor(*match);
            if(!st.perWeapon.count(match->id) || st.observedOnly.count(match->id)) {
                Selection selected;selected.wear=held.wear;selected.seed=held.seed;selected.statTrak=held.statTrak;
                std::snprintf(selected.nameTag, sizeof(selected.nameTag), "%s", held.name.c_str());
                const auto finishes=db.byWeapon.find(match->id);
                if(finishes!=db.byWeapon.end())for(int index:finishes->second)
                    if(std::atoi(db.skins[index].paintIndex.c_str())==held.paintKit) {
                        selected.skinId=db.skins[index].id;break;
                    }
                st.perWeapon[match->id]=selected;
                st.observedOnly.insert(match->id);
            }
            st.scrollSkin=true;
        }
    }
    const ImU32 white=IM_COL32(241,246,255,255),muted=IM_COL32(150,179,204,255);
    const ImU32 panel=IM_COL32(9,19,32,255),border=IM_COL32(37,57,82,255);
    auto P=[&](float x,float y){return ImVec2(origin.x+(253+x)*scale,origin.y+(174+y)*scale*verticalRatio);};
    auto at=[&](float x,float y,float width){ImGui::SetCursorScreenPos(P(x,y));ImGui::SetNextItemWidth(width*scale);};
    bool liveChanged=false;
    auto changed=[&](){liveChanged=true;st.observedOnly.erase(st.weaponId);if(profileSaved)*profileSaved=false;};
    auto text=[&](float x,float y,const std::string& value,ImU32 colour){draw->AddText(P(x,y),colour,value.c_str());};
    auto image=[&](const std::string& url,ImVec2 center,float width,float height,ImDrawList* target){
        const auto texture=catalogue_images::Get(url.c_str());if(!texture)return false;
        float iw=1,ih=1;catalogue_images::GetSize(url.c_str(),&iw,&ih);
        const float fit=std::min(width/std::max(1.f,iw),height/std::max(1.f,ih));
        target->AddImage(texture,ImVec2(center.x-iw*fit*.5f,center.y-ih*fit*.5f),ImVec2(center.x+iw*fit*.5f,center.y+ih*fit*.5f));return true;
    };
    if(db.weapons.empty()){text(16,20,"Catalogue is not installed",muted);ImGui::PopID();return;}
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,7*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(9*scale,7*scale));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding,5*scale);
    const char* groups[]={"Weapons","Knives","Gloves","Other","Music Kits"};
    at(0,0,126);
    const ImVec2 categoryAt=ImGui::GetCursorScreenPos();const float fieldHeight=ImGui::GetFrameHeight();
    if(arctic_ui::DropdownButton("##category",groups[std::clamp(st.group,0,4)],126*scale,scale))ImGui::OpenPopup("##groups");
    if(arctic_ui::BeginDropdownPopup("##groups",categoryAt,126*scale,fieldHeight,scale)) {
        for(int i=0;i<5;++i)if(ImGui::Selectable(groups[i],st.group==i)){
            st.group=i;st.weaponId.clear();st.skinSearch[0]=0;st.weaponSearch[0]=0;
            if(i!=4)st.lastObservedDefinition=0; // Resync when leaving Music Kits.
            // Browsing categories must not publish or erase any live finish.
            if(profileSaved)*profileSaved=false;
        }
        arctic_ui::EndDropdownPopup();
    }
    if(st.group==4) {
        // Music kits are inventory items, not weapon models or paint finishes.
        // No audio is played by this menu; the game uses the equipped kit.
        if(!st.selectedMusicKit)st.selectedMusicKit=music_kits::Catalogue[0].id;
        at(138,0,689);
        ImGui::InputTextWithHint("##musicSearch","Search music kits by artist or title...",st.musicSearch,sizeof(st.musicSearch));
        draw->AddRectFilled(P(0,48),P(827,510),panel,10*scale);
        draw->AddRect(P(0,48),P(827,510),border,10*scale);
        text(18,64,"Music Kits",white);
        text(18,88,"Choose a kit to add to the local inventory",muted);
        ImGui::SetCursorScreenPos(P(16,122));
        if(ImGui::BeginChild("##musicKitList",ImVec2(457*scale,368*scale),true,ImGuiWindowFlags_NoBackground)) {
            for(const auto& kit:music_kits::Catalogue) {
                if(!cs2_catalogue::ContainsInsensitive(kit.name,st.musicSearch))continue;
                ImGui::PushID(kit.id);
                if(ImGui::Selectable(kit.name,st.selectedMusicKit==kit.id))
                    st.selectedMusicKit=kit.id;
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        const music_kits::Kit* selectedKit=nullptr;
        for(const auto& kit:music_kits::Catalogue)
            if(kit.id==st.selectedMusicKit) {selectedKit=&kit;break;}
        text(496,126,"Selected kit",muted);
        if(selectedKit) {
            ImGui::SetCursorScreenPos(P(496,151));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+300*scale);
            ImGui::TextUnformatted(selectedKit->name);
            ImGui::PopTextWrapPos();
        }
        text(496,226,"Music kit index: "+std::to_string(st.selectedMusicKit),muted);
        ImGui::SetCursorScreenPos(P(496,261));
        ImGui::Checkbox("StatTrak (MVPs)",&st.musicStatTrak);
        auto submitMusic=[&](skin_runtime::Action action,bool equip) {
            if(!skin_runtime::submit || !selectedKit)return;
            skin_runtime::ItemRequest request;
            request.action=action;request.musicKit=selectedKit->id;
            request.statTrak=st.musicStatTrak;request.equip=equip;request.team=0;
            skin_runtime::submit(std::move(request));
        };
        ImGui::BeginDisabled(!skin_runtime::submit || !selectedKit);
        at(496,308,316);
        if(ImGui::Button("Add and equip",ImVec2(316*scale,33*scale)))
            submitMusic(skin_runtime::Action::MusicAdd,true);
        at(496,349,316);
        if(ImGui::Button("Add to inventory only",ImVec2(316*scale,30*scale)))
            submitMusic(skin_runtime::Action::MusicAdd,false);
        at(496,387,316);
        if(ImGui::Button("Remove local copies",ImVec2(316*scale,30*scale)))
            submitMusic(skin_runtime::Action::MusicRemove,false);
        ImGui::EndDisabled();
        if(skin_runtime::statusProvider) {
            const auto status=skin_runtime::statusProvider();
            ImGui::SetCursorScreenPos(P(496,435));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+300*scale);
            ImGui::TextDisabled("%s",status.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::PopStyleVar(3);ImGui::PopID();return;
    }
    auto weapons=WeaponChoices(db,st.group,"","");
    const cs2_catalogue::Weapon* weapon=nullptr;
    for(int idx:weapons)if(db.weapons[idx].id==st.weaponId)weapon=&db.weapons[idx];
    if(!weapon && !weapons.empty()) {
        weapon=&db.weapons[weapons.front()];
        for(int idx:weapons)if(db.weapons[idx].name=="AK-47")weapon=&db.weapons[idx];
        st.weaponId=weapon->id;
    }
    at(138,0,230);const ImVec2 weaponAt=ImGui::GetCursorScreenPos();
    if(arctic_ui::DropdownButton("##weapon",weapon?weapon->name.c_str():"Select weapon",230*scale,scale))ImGui::OpenPopup("##weapons");
    if(arctic_ui::BeginDropdownPopup("##weapons",weaponAt,230*scale,fieldHeight,scale)) {
        ImGui::SetNextItemWidth(-1);ImGui::InputTextWithHint("##weaponSearch","Search weapons...",st.weaponSearch,sizeof(st.weaponSearch));
        if(ImGui::BeginChild("##weaponChoices",ImVec2(0,230*scale),ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar))
            for(int idx:weapons){const auto& w=db.weapons[idx];if(!cs2_catalogue::ContainsInsensitive(w.name,st.weaponSearch))continue;
                if(ImGui::Selectable(w.name.c_str(),st.weaponId==w.id)){
                    st.weaponId=w.id;weapon=&w;st.skinSearch[0]=0;st.scrollSkin=true;
                    if(profileSaved)*profileSaved=false;
                    ImGui::CloseCurrentPopup();
                }}
        ImGui::EndChild();arctic_ui::EndDropdownPopup();
    }
    at(380,0,447);ImGui::InputTextWithHint("##finishSearch","Search finishes...",st.skinSearch,sizeof(st.skinSearch));
    Selection* chosen=weapon?&st.perWeapon[weapon->id]:nullptr;
    const cs2_catalogue::Skin* skin=nullptr;std::vector<int> finishes;
    if(weapon){auto found=db.byWeapon.find(weapon->id);if(found!=db.byWeapon.end())for(int idx:found->second){const auto& finish=db.skins[idx];
        // Only real numeric paint kits can be applied. Art-only "vanilla"
        // records are represented by the dedicated Vanilla tile instead.
        if(finish.paintIndex.empty() || !std::all_of(finish.paintIndex.begin(),
           finish.paintIndex.end(),[](unsigned char c){return c>='0'&&c<='9';}))continue;
        if(chosen->skinId==finish.id)skin=&finish;
        if(cs2_catalogue::ContainsInsensitive(finish.name,st.skinSearch) || cs2_catalogue::ContainsInsensitive(finish.phase,st.skinSearch) || cs2_catalogue::ContainsInsensitive(finish.paintIndex,st.skinSearch))finishes.push_back(idx);}}
    draw->AddRectFilled(P(0,48),P(827,292),panel,10*scale);draw->AddRect(P(0,48),P(827,292),border,10*scale);
    const BaseArtwork base=weapon?FindBaseArtwork(db,*weapon):BaseArtwork{};
    const std::string title=skin?ShortName(skin->name):(base.paintedReference?"Select a glove finish":"Vanilla");
    const ImVec2 titleSize=ImGui::CalcTextSize(title.c_str());text(260-titleSize.x/(2*scale),64,title,white);
    draw->AddLine(P(225,86),P(295,86),skin?RarityColor(skin->rarityColor):border,2*scale);
    const char* conditions[]={"Factory New","Minimal Wear","Field-Tested","Well-Worn","Battle-Scarred"};
    int condition=chosen?(chosen->wear<.07f?0:chosen->wear<.15f?1:chosen->wear<.38f?2:chosen->wear<.45f?3:4):0;
    const std::string subtitle=skin && skin->hasWearRange?conditions[condition]:base.paintedReference?"Model preview (painted reference)":weapon?weapon->name:"";
    const auto subSize=ImGui::CalcTextSize(subtitle.c_str());text(260-subSize.x/(2*scale),96,subtitle,muted);
    if(weapon){bool loaded=skin && image(skin->image,P(260,195),465*scale,156*scale,draw);
        if(!loaded)loaded=image(base.image,P(260,195),465*scale,156*scale,draw);
        if(!loaded)text(180,190,base.image.empty()?"No artwork available":"Loading weapon image...",muted);}
    if(held.valid) {
        std::string heldName="Definition "+std::to_string(held.definition);
        for(const auto& w:db.weapons)if(skin_runtime::DefinitionIndex(w.id)==held.definition && GroupFor(w)<=1) {
            heldName=w.name;break;
        }
        text(16,274,"Equipped: "+heldName,muted);
    }
    if(chosen){
        text(540,64,"Float / Wear",muted);char number[32];std::snprintf(number,sizeof(number),"%.4f",chosen->wear);
        const float low=skin?skin->minFloat:0,high=skin?skin->maxFloat:1;
        ImGui::BeginDisabled(!skin || !skin->hasWearRange);
        if(arctic_ui::SliderValue("wearValue",number,P(810,64),scale,white,&chosen->wear,low,high))changed();
        at(540,83,270);
        if(arctic_ui::SliderFloat("##wear",&chosen->wear,low,high,scale))changed();ImGui::EndDisabled();
        text(540,120,"Pattern Seed",muted);std::snprintf(number,sizeof(number),"%d",chosen->seed);if(arctic_ui::SliderValue("seedValue",number,P(810,120),scale,white,&chosen->seed,0,1000))changed();
        at(540,139,270);if(arctic_ui::SliderInt("##seed",&chosen->seed,0,1000,scale))changed();
        text(540,178,"StatTrak",white);ImGui::BeginDisabled(!skin || !skin->statTrak);
        if(arctic_ui::Toggle("##statTrak",P(774,174),&chosen->statTrak,scale))changed();ImGui::EndDisabled();
        text(540,210,"Name Tag",muted);at(626,203,184);
        if(ImGui::InputTextWithHint("##nameTag","Name this weapon",chosen->nameTag,sizeof(chosen->nameTag)))changed();
        at(540,247,270);ImGui::BeginDisabled(!weapon);
        if(ImGui::Button("Inventory...",ImVec2(270*scale,28*scale)))ImGui::OpenPopup("##inventoryActions");
        ImGui::EndDisabled();
        if(ImGui::BeginPopup("##inventoryActions")) {
            static int equipTeam=2;
            ImGui::RadioButton("T",&equipTeam,2);ImGui::SameLine();ImGui::RadioButton("CT",&equipTeam,3);
            auto inventoryAction=[&](skin_runtime::Action action,bool equip=false) {
                skin_runtime::ItemRequest request;
                request.action=action;request.weaponId=weapon->id;request.skinId=chosen->skinId;request.paintKit=skin?std::atoi(skin->paintIndex.c_str()):0;
                request.seed=chosen->seed;request.wear=chosen->wear;request.statTrak=chosen->statTrak;
                request.name=chosen->nameTag;request.equip=equip;request.team=equipTeam;
                const std::string rarity=skin?skin->rarity:"";
                request.rarity=rarity=="Covert" || rarity=="Extraordinary"?6:rarity=="Classified"?5:rarity=="Restricted"?4:rarity=="Mil-Spec Grade"?3:rarity=="Industrial Grade"?2:1;
                skin_runtime::submit(std::move(request));
            };
            ImGui::BeginDisabled(!skin_runtime::submit);
            if(ImGui::Selectable("Add to inventory",false,ImGuiSelectableFlags_NoAutoClosePopups))inventoryAction(skin_runtime::Action::Add);
            if(ImGui::Selectable("Add and equip (loadout)",false,ImGuiSelectableFlags_NoAutoClosePopups))inventoryAction(skin_runtime::Action::Add,true);
            if(ImGui::Selectable("Remove from inventory",false,ImGuiSelectableFlags_NoAutoClosePopups))inventoryAction(skin_runtime::Action::Remove);
            ImGui::EndDisabled();
            if(ImGui::Selectable("Clear selection")){*chosen=Selection();changed();}
            if(skin_runtime::statusProvider){ImGui::Separator();ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+280*scale);ImGui::TextUnformatted(skin_runtime::statusProvider().c_str());ImGui::PopTextWrapPos();}
            ImGui::EndPopup();
        }
    }
    ImGui::SetCursorScreenPos(P(0,306));
    if(ImGui::BeginChild("##finishGallery",ImVec2(827*scale,200*scale),0,ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar)) {
        const float gap=10*scale,cw=(ImGui::GetContentRegionAvail().x-4*gap)/5,ch=94*scale;
        int tile=0;
        auto card=[&](const std::string& id,const std::string& label,const std::string& url,ImU32 rarity,bool active){
            const int col=tile%5,row=tile/5;++tile;ImGui::PushID(id.c_str());
            ImGui::SetCursorPos(ImVec2(col*(cw+gap),row*(ch+gap)));
            const bool clicked=ImGui::InvisibleButton("##finish",ImVec2(cw,ch));
            const ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();auto* d=ImGui::GetWindowDrawList();
            d->AddRectFilled(a,b,active?IM_COL32(24,42,69,255):panel,7*scale);
            d->AddRect(a,b,active?IM_COL32(86,126,189,255):border,7*scale);
            if(ImGui::IsItemVisible())image(url,ImVec2((a.x+b.x)*.5f,a.y+35*scale),cw-12*scale,60*scale,d);
            d->PushClipRect(a,b,true);d->AddText(ImVec2(a.x+8*scale,a.y+72*scale),white,label.c_str());d->PopClipRect();
            d->AddLine(ImVec2(a.x+5*scale,b.y-2*scale),ImVec2(b.x-5*scale,b.y-2*scale),rarity,2*scale);
            if(active && st.scrollSkin){ImGui::SetScrollHereY(.5f);st.scrollSkin=false;}
            ImGui::PopID();return clicked;
        };
        if(weapon && !st.skinSearch[0] && card("vanilla",base.paintedReference?"Model preview":"Vanilla",base.image,border,chosen->skinId.empty())){*chosen=Selection();changed();}
        for(int idx:finishes){const auto& finish=db.skins[idx];if(card(finish.id,ShortName(finish.name),finish.image,RarityColor(finish.rarityColor),chosen && chosen->skinId==finish.id)){
            chosen->skinId=finish.id;chosen->wear=finish.hasWearRange?finish.minFloat:.07f;chosen->statTrak=false;changed();}}
        if(tile==0)ImGui::TextDisabled("No matching finishes.");
        ImGui::SetCursorPos(ImVec2(0,((tile+4)/5)*(ch+gap)));ImGui::Dummy(ImVec2(1,1));
    }ImGui::EndChild();
    if(liveChanged && weapon && chosen && skin_runtime::submit) {
        skin_runtime::ItemRequest request;request.action=chosen->skinId.empty()?skin_runtime::Action::Clear:skin_runtime::Action::Select;request.team=0;
        request.weaponId=weapon->id;request.skinId=chosen->skinId;request.seed=chosen->seed;
        request.wear=chosen->wear;request.statTrak=chosen->statTrak;request.name=chosen->nameTag;
        if(!chosen->skinId.empty())for(const auto& finish:db.skins)if(finish.id==chosen->skinId){request.paintKit=std::atoi(finish.paintIndex.c_str());break;}
        skin_runtime::submit(std::move(request));
    }
    ImGui::PopStyleVar(3);ImGui::PopID();
}

} // namespace skin_changer
