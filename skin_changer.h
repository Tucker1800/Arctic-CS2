#pragma once
#include "ArcticUiControls.hpp"
// Arctic CS2 catalogue gallery: local browser only, no game modification.
// Uses existing catalogue_data.h and catalogue_images.h; does not change image hosts.

#include "imgui.h"
#include "catalogue_data.h"
#include "catalogue_images.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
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
    char weaponSearch[64] = {};
    char skinSearch[64] = {};
    std::string rarityFilter;
    std::string categoryFilter;
    std::string status = "Catalogue preview only";
    int group = 0;          // 0 Weapons, 1 Knives, 2 Gloves, 3 Other
    int keyboardTarget = 0; // 0 weapon list, 1 finish grid
    bool scrollWeapon = false;
    bool scrollSkin = false;
    bool showQuickSettings = false; // Opened by skin selection; preview changes are immediate.
};

inline State& Get() { static State state; return state; }
inline void Reset() { Get() = State(); }
inline const char* FileName(int profile) {
    return profile == 1 ? "catalogue-preview-alternate.cfg" : "catalogue-preview-default.cfg";
}

// Preset format remains compatible with the previous Skin Changer revision.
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

// Integrated three-column catalogue and finish-preview layout.
// All controls remain local previews; no game modification is performed.
inline void Render(ImDrawList* draw, ImVec2 origin, float scale,
                   int profile, bool* profileSaved, float verticalRatio = .8f) {
    ImGui::PushID("ArcticIntegratedGallery");
    cs2_catalogue::Data& db = cs2_catalogue::Get();
    State& st = Get();
    const ImU32 white = IM_COL32(241,246,255,255);
    const ImU32 muted = IM_COL32(153,174,216,255);
    const ImU32 accent = IM_COL32(87,125,255,255);
    const ImU32 panel = IM_COL32(12,24,46,255);
    const ImU32 inner = IM_COL32(17,32,59,255);
    auto P = [&](float x,float y)->ImVec2 { return ImVec2(origin.x+x*scale,origin.y+y*scale*verticalRatio); };
    auto Text = [&](float x,float y,const char* value,float size,ImU32 color) {
        draw->AddText(ImGui::GetFont(),std::clamp(size,12.f,13.f)*scale,P(x,y),color,value);
    };
    auto Panel = [&](float x,float y,float w,float h) {
        draw->AddRectFilled(P(x,y),P(x+w,y+h),panel,11.f*scale);
        draw->AddRect(P(x,y),P(x+w,y+h),IM_COL32(64,103,213,168),11.f*scale);
    };
    auto ControlAt = [&](float x,float y,float w) {
        ImGui::SetCursorScreenPos(P(x,y));
        ImGui::SetNextItemWidth(w*scale);
    };
    auto Changed = [&]() { if (profileSaved) *profileSaved=false; };

    Panel(253,174,827,47);                 // Category selector
    Panel(253,232,190,448);                // Weapon list
    Panel(453,232,390,448);                // Large preview and gallery
    Panel(853,232,227,448);                // Integrated controls
    Text(266,246,"WEAPONS",13,muted);
    Text(467,246,"SELECTED FINISH",13,muted);
    Text(865,246,"FINISH SETTINGS",13,muted);

    if(db.weapons.empty() || db.skins.empty()) {
        Text(470,320,"Catalogue is not installed",16,white);
        Text(470,349,"Run tools/update_catalogue.py",12,muted);
        ImGui::PopID();
        return;
    }

    const char* groups[4]={"WEAPONS","KNIVES","GLOVES","OTHER"};
    for(int i=0;i<4;++i) {
        const float x=265.f+118.f*i, y=182.f;
        ImGui::PushID(i);
        ImGui::SetCursorScreenPos(P(x,y));
        const bool clicked=ImGui::InvisibleButton("##group",ImVec2(109.f*scale,30.f*scale));
        const bool selected=(st.group==i);
        const bool hovered=ImGui::IsItemHovered();
        if(clicked && !selected) {
            st.group=i; st.weaponId.clear(); st.weaponSearch[0]=0;
            st.skinSearch[0]=0; st.rarityFilter.clear(); st.categoryFilter.clear();
            Changed();
        }
        draw->AddRectFilled(P(x,y),P(x+109,y+30),selected?IM_COL32(43,78,163,255):
            hovered?IM_COL32(31,52,94,255):inner,7.f*scale);
        if(selected) draw->AddRect(P(x,y),P(x+109,y+30),accent,7.f*scale);
        Text(x+12,y+9,groups[i],12,selected?white:muted);
        ImGui::PopID();
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,5.f*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(6.f*scale,std::max(0.f,(22.f*scale-ImGui::GetFontSize())*.5f)));
    ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(.07f,.13f,.25f,1.f));
    ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(.20f,.34f,.65f,1.f));

    ControlAt(265,270,166);
    ImGui::InputTextWithHint("##weaponSearch","Search weapons...",st.weaponSearch,sizeof(st.weaponSearch));
    auto weapons=WeaponChoices(db,st.group,"",st.weaponSearch);
    if(!st.weaponId.empty()) {
        bool present=false;
        for(int idx:weapons) if(db.weapons[idx].id==st.weaponId) {present=true;break;}
        if(!present && !weapons.empty()) st.weaponId= db.weapons[weapons[0]].id;
    } else if(!weapons.empty()) {
        st.weaponId=db.weapons[weapons[0]].id;
        for(int idx:weapons) if(db.weapons[idx].name=="AK-47") {st.weaponId=db.weapons[idx].id;break;}
    }

    ImGui::SetCursorScreenPos(P(265,307));
    if(ImGui::BeginChild("##weapons",ImVec2(166.f*scale,348.f*scale),false,
                         ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar)) {
        for(int idx:weapons) {
            const auto& w=db.weapons[idx];
            ImGui::PushID(w.id.c_str());
            const bool chosen=(st.weaponId==w.id);
            const ImVec2 itemOrigin=ImGui::GetCursorScreenPos();
            if(ImGui::Selectable("##weapon",chosen,0,ImVec2(160.f*scale,21.6f*scale))) {
                st.weaponId=w.id;
                st.rarityFilter.clear(); st.skinSearch[0]=0;
                Changed();
            }
            if(chosen && (ImGui::IsWindowAppearing() || st.scrollWeapon)) {
                ImGui::SetScrollHereY(.3f);st.scrollWeapon=false;
            }
            if(ImGui::IsItemVisible()) {
                ImDrawList* listDraw=ImGui::GetWindowDrawList();
                const auto matches=db.byWeapon.find(w.id);
                if(matches!=db.byWeapon.end() && !matches->second.empty()) {
                    const auto& entry=db.skins[matches->second.front()];
                    const ImTextureID texture=catalogue_images::Get(entry.image.c_str());
                    if(texture) {
                        float iw=1,ih=1;catalogue_images::GetSize(entry.image.c_str(),&iw,&ih);
                        const float fit=std::min(34.f*scale/std::max(iw,1.f),18.f*scale/std::max(ih,1.f));
                        listDraw->AddImage(texture,ImVec2(itemOrigin.x+2*scale,itemOrigin.y+scale),ImVec2(itemOrigin.x+2*scale+iw*fit,itemOrigin.y+scale+ih*fit));
                    }
                }
                listDraw->PushClipRect(itemOrigin,ImVec2(itemOrigin.x+157*scale,itemOrigin.y+22*scale),true);
                listDraw->AddText(ImGui::GetFont(),11.5f*scale,ImVec2(itemOrigin.x+41*scale,itemOrigin.y+3*scale),white,w.name.c_str());
                listDraw->PopClipRect();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    char info[80];
    std::snprintf(info,sizeof(info),"%zu models",weapons.size());
    Text(267,663,info,12,muted);

    const cs2_catalogue::Weapon* weapon=nullptr;
    for(const auto& w:db.weapons) if(w.id==st.weaponId) {weapon=&w;break;}
    Selection* chosen=weapon?&st.perWeapon[weapon->id]:nullptr;
    std::vector<int> finishes;
    if(weapon) {
        const auto it=db.byWeapon.find(weapon->id);
        if(it!=db.byWeapon.end()) for(int idx:it->second) {
            const auto& s=db.skins[idx];
            if(cs2_catalogue::ContainsInsensitive(s.name,st.skinSearch) ||
               cs2_catalogue::ContainsInsensitive(s.phase,st.skinSearch) ||
               cs2_catalogue::ContainsInsensitive(s.paintIndex,st.skinSearch)) finishes.push_back(idx);
        }
    }
    auto chooseFinish=[&](int idx) {
        if(!chosen) return;
        const auto& s=db.skins[idx];
        if(chosen->skinId!=s.id) {
            chosen->skinId=s.id; chosen->wear=s.hasWearRange?s.minFloat:0.07f;
            chosen->seed=321; chosen->statTrak=false; Changed();
        }
    };
    bool found=false;
    if(chosen) for(int idx:finishes) if(db.skins[idx].id==chosen->skinId) found=true;
    if(!found && !finishes.empty()) {
        int defaultFinish=finishes.front();
        if(weapon && weapon->name=="AK-47") for(int idx:finishes) if(ShortName(db.skins[idx].name)=="Redline") {defaultFinish=idx;break;}
        chooseFinish(defaultFinish);
    }
    const cs2_catalogue::Skin* skin=nullptr;
    if(chosen && weapon) {
        const auto it=db.byWeapon.find(weapon->id);
        if(it!=db.byWeapon.end()) for(int idx:it->second) if(db.skins[idx].id==chosen->skinId) {
            skin=&db.skins[idx]; break;
        }
    }
    draw->AddRectFilled(P(464,270),P(832,487),IM_COL32(10,20,39,255),8.f*scale);
    draw->AddRect(P(464,270),P(832,487),IM_COL32(52,82,155,165),8.f*scale);
    const ImTextureID studioScene=catalogue_images::GetLocalPreview();
    if(studioScene) draw->AddImageRounded(studioScene,P(465,271),P(831,486),ImVec2(0,0),ImVec2(1,1),IM_COL32(55,69,96,55),8*scale);
    for(int ring=10;ring>0;--ring) draw->AddEllipseFilled(P(648,411),ImVec2((65+ring*8)*scale,(12+ring*3)*scale),IM_COL32(50,57,160,6));
    if(weapon) Text(476,281,weapon->name.c_str(),16,white);
    if(skin) {
        std::string title=ShortName(skin->name);
        Text(476,306,title.c_str(),15,RarityColor(skin->rarityColor));
    }
    if(weapon) {
        const char* imageUrl=skin ? skin->image.c_str() : weapon->image.c_str();
        ImTextureID thumb=catalogue_images::Get(imageUrl);
        // Show the cached base weapon while its selected finish is downloading.
        if(thumb==ImTextureID() && skin) {
            imageUrl=weapon->image.c_str();
            thumb=catalogue_images::Get(imageUrl);
        }
        if(thumb!=ImTextureID()) {
            float iw=1.f,ih=1.f;
            catalogue_images::GetSize(imageUrl,&iw,&ih);
            iw=std::max(iw,1.f); ih=std::max(ih,1.f);
            const float fit=std::min(355.f*scale/iw,124.f*scale/ih);
            const float w=iw*fit,h=ih*fit;
            const ImVec2 a(P(648,399).x-w*.5f,P(648,399).y-h*.5f);
            draw->AddImage(thumb,a,ImVec2(a.x+w,a.y+h));
        } else Text(548,376,"Loading weapon image...",12,muted);
    } else Text(487,369,"Select a weapon",14,muted);
    Text(467,499,"FINISH COLLECTION",11,muted);
    ControlAt(632,495,199);
    ImGui::InputTextWithHint("##finishSearch","Search finishes...",st.skinSearch,sizeof(st.skinSearch));
    ImGui::SetCursorScreenPos(P(464,531));
    if(ImGui::BeginChild("##finishGallery",ImVec2(369.f*scale,144.f*scale),false,
                         ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar)) {
        const float cw=102.f*scale,ch=62.f*scale,gap=10.f*scale;
        for(int n=0;n<(int)finishes.size();++n) {
            const auto& s=db.skins[finishes[n]];
            const int col=n%3,row=n/3;
            ImGui::PushID(s.id.c_str());
            ImGui::PushID(n);
            ImGui::SetCursorPos(ImVec2(3.f*scale+col*(cw+gap),3.f*scale+row*(ch+gap)));
            const bool clicked=ImGui::InvisibleButton("##finish",ImVec2(cw,ch));
            const bool active=chosen && chosen->skinId==s.id;
            if(active && (ImGui::IsWindowAppearing() || st.scrollSkin)) {
                ImGui::SetScrollY(row*(ch+gap));st.scrollSkin=false;
            }
            const ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            ImDrawList* cd=ImGui::GetWindowDrawList();
            AddPreviewGlow(cd,a,b,6.f*scale,scale,active,ImGui::IsItemHovered());
            cd->AddRectFilled(a,b,active?IM_COL32(34,54,101,255):inner,6.f*scale);
            cd->AddRect(a,b,active?accent:IM_COL32(54,84,145,150),6.f*scale);
            const ImTextureID image=ImGui::IsItemVisible()
                ? catalogue_images::Get(s.image.c_str()) : ImTextureID();
            if(image!=ImTextureID()) {
                float iw=1.f,ih=1.f; catalogue_images::GetSize(s.image.c_str(),&iw,&ih);
                const float fit=std::min(88.f*scale/std::max(1.f,iw),40.f*scale/std::max(1.f,ih));
                float w=iw*fit,h=ih*fit;
                cd->AddImage(image,ImVec2(a.x+(cw-w)*.5f,a.y+3.f*scale),
                             ImVec2(a.x+(cw+w)*.5f,a.y+3.f*scale+h));
            }
            cd->PushClipRect(ImVec2(a.x+4.f*scale,a.y+42.f*scale),b,true);
            cd->AddText(ImGui::GetFont(),10.2f*scale,ImVec2(a.x+5.f*scale,a.y+44.f*scale),
                        white,ShortName(s.name).c_str());
            cd->PopClipRect();
            cd->AddRectFilled(ImVec2(a.x+5.f*scale,b.y-5.f*scale),
                              ImVec2(b.x-5.f*scale,b.y-3.f*scale),RarityColor(s.rarityColor));
            if(clicked) chooseFinish(finishes[n]);
            ImGui::PopID(); ImGui::PopID();
        }
        int rows=((int)finishes.size()+2)/3;
        ImGui::SetCursorPos(ImVec2(0.f,(rows*72.f+4.f)*scale));
        ImGui::Dummy(ImVec2(1,1));
    }
    ImGui::EndChild();

    // Native widgets are placed inside the menu, not in a floating sidecar.
    if(skin && chosen) {
        ImGui::PushID(weapon->id.c_str());
        Text(865,271,"CONDITION",11,muted);
        if(skin->hasWearRange) {
            const float levels[]={.035f,.11f,.265f,.415f,.725f};
            const char* names[]={"Factory New","Minimal Wear","Field-Tested","Well-Worn","Battle-Scarred"};
            int nearest=0;
            for(int i=1;i<5;++i) if(std::abs(chosen->wear-levels[i])<std::abs(chosen->wear-levels[nearest])) nearest=i;
            ControlAt(865,288,202);
            const ImVec2 conditionAt = ImGui::GetCursorScreenPos();
            const ImVec2 conditionSize(202.f * scale, ImGui::GetFrameHeight());
            const ImVec2 conditionText = ImGui::CalcTextSize(names[nearest]);
            ImDrawList* conditionDraw = ImGui::GetWindowDrawList();
            // Draw the preview label ourselves so it is centered across the full box.
            if(ImGui::BeginCombo("##condition","",ImGuiComboFlags_NoArrowButton)) {
                ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.5f, .5f));
                for(int i=0;i<5;++i) {
                    const bool supported=(levels[i]>=skin->minFloat && levels[i]<=skin->maxFloat);
                    if(!supported) ImGui::BeginDisabled();
                    if(ImGui::Selectable(names[i],i==nearest)) {chosen->wear=levels[i];Changed();}
                    if(!supported) ImGui::EndDisabled();
                }
                ImGui::PopStyleVar();
                ImGui::EndCombo();
            }
            conditionDraw->AddText(ImVec2(conditionAt.x + (conditionSize.x - conditionText.x) * .5f,
                conditionAt.y + (conditionSize.y - conditionText.y) * .5f),
                ImGui::GetColorU32(ImGuiCol_Text), names[nearest]);
            Text(865,329,"FLOAT / WEAR",11,muted);
            chosen->wear=std::max(skin->minFloat,std::min(skin->maxFloat,chosen->wear));
            ControlAt(865,347,202);
            if(arctic_ui::SliderFloat("##wear",&chosen->wear,skin->minFloat,skin->maxFloat,scale)) Changed();
            char wearText[24];std::snprintf(wearText,sizeof(wearText),"%.4f",chosen->wear);
            arctic_ui::SliderValue(wearText,P(1067,329),scale,white);
        } else {
            Text(865,295,"Wear not supported",12,muted);
        }
        Text(865,385,"PATTERN SEED",11,muted);
        ControlAt(865,402,202);
        if(arctic_ui::SliderInt("##seed",&chosen->seed,0,1000,scale)) Changed();
        char seedText[24];std::snprintf(seedText,sizeof(seedText),"%d",chosen->seed);
        arctic_ui::SliderValue(seedText,P(1067,385),scale,white);
        Text(893,446,"StatTrak preview",12,white);
        if(!skin->statTrak) {chosen->statTrak=false;ImGui::BeginDisabled();}
        if(arctic_ui::Checkbox("##statTrak",P(865,443),&chosen->statTrak,scale)) Changed();
        if(!skin->statTrak) ImGui::EndDisabled();
        Text(865,478,"NAME TAG",11,muted);
        ControlAt(865,497,202);
        if(ImGui::InputTextWithHint("##nameTag","Local name tag",chosen->nameTag,sizeof(chosen->nameTag))) Changed();
        ImGui::SetCursorScreenPos(P(865,540));
        if(ImGui::Button("Save preset",ImVec2(97.f*scale,23.f*scale)))
            st.status=Save(profile)?"Preset saved":"Save failed";
        ImGui::SameLine(0.f,7.f*scale);
        if(ImGui::Button("Load preset",ImVec2(97.f*scale,23.f*scale))) {
            const bool ok=Load(profile);
            Get().status=ok?"Preset loaded":"Preset not found";
            if(ok) Changed();
        }
        ImGui::PopID();
    }
    Text(866,580,Get().status.c_str(),11,muted);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

} // namespace skin_changer
