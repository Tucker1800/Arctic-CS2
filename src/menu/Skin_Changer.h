#include "src/runtime/Lazy_Static.h"
#pragma once
#include "src/menu/ArcticUiControls.hpp"
#include "src/menu/PanelDrag.hpp"
#include "src/settings/Settings.hpp"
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
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#ifdef _WIN32
extern "C" void WINAPI ArcticLogText(const char*);
#endif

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
    int finishSort = 0;
    std::set<std::string> favourites;
    int selectedMusicKit = 0;
    bool musicStatTrak = false;
    char musicSearch[80] = {};
};

inline State* g_skinState = nullptr;
inline State& Get() { if (!g_skinState) g_skinState = new State(); return *g_skinState; }
inline void Reset() { Get() = State(); }
inline const char* FileName(int profile) {
    return profile == 1 ? "catalogue-preview-alternate.cfg" : "catalogue-preview-default.cfg";
}

inline int GroupFor(const cs2_catalogue::Weapon& weapon);

// Named studio loadouts are separate from the legacy two-slot profile format.
inline std::filesystem::path StudioDirectory() {
    return arctic_settings::ConfigDirectory()/"skin-studio";
}
inline bool RenameStudio(const std::string& oldName,const std::string& newName) {
    if(oldName.empty() || newName.empty() ||
       arctic_settings::SafeConfigName(oldName)!=oldName ||
       arctic_settings::SafeConfigName(newName)!=newName ||
       oldName==newName)return false;
    std::error_code ec;
    const auto source=StudioDirectory()/(oldName+".json");
    const auto destination=StudioDirectory()/(newName+".json");
    if(!std::filesystem::is_regular_file(source,ec) || ec)return false;
    if(std::filesystem::exists(destination,ec) || ec)return false;
    std::filesystem::rename(source,destination,ec);
    return !ec;
}
inline bool DeleteStudio(const std::string& name) {
    if(name.empty() || arctic_settings::SafeConfigName(name)!=name)return false;
    std::error_code ec;
    const auto path=StudioDirectory()/(name+".json");
    return std::filesystem::remove(path,ec) && !ec;
}
inline bool SaveStudio(const std::string& name) {
    if(name.empty() || arctic_settings::SafeConfigName(name)!=name)return false;
    const auto& state=Get();
    arctic_settings::ConfigJson j={{"format","arctic-skin-studio"},{"version",1},
        {"weaponId",state.weaponId},{"group",state.group},{"musicKit",state.selectedMusicKit},
        {"musicStatTrak",state.musicStatTrak},{"selections",arctic_settings::ConfigJson::object()}};
    for(const auto& item:state.perWeapon) {
        if(state.observedOnly.count(item.first))continue;
        const auto& v=item.second;
        j["selections"][item.first]={{"skinId",v.skinId},{"wear",v.wear},
            {"seed",v.seed},{"statTrak",v.statTrak},{"nameTag",std::string(v.nameTag)}};
    }
    return arctic_settings::WriteConfigFile(StudioDirectory()/(name+".json"),j);
}
inline bool LoadStudio(const std::string& name) {
    if(name.empty() || arctic_settings::SafeConfigName(name)!=name)return false;
    try {
        const auto path=StudioDirectory()/(name+".json");
        if(std::filesystem::file_size(path)>1024*1024)return false;
        std::ifstream input(path);
        const auto j=arctic_settings::ConfigJson::parse(input);
        if(j.at("format")!="arctic-skin-studio" || j.at("version")!=1)return false;
        const auto& entries=j.at("selections");
        if(!entries.is_object() || entries.size()>500)return false;
        State candidate=Get();
        candidate.perWeapon.clear();
        candidate.observedOnly.clear();
        for(auto it=entries.begin();it!=entries.end();++it) {
            if(it.key().size()>128)return false;
            const auto& v=it.value();
            Selection selection;
            selection.skinId=v.at("skinId").get<std::string>();
            selection.wear=v.at("wear").get<float>();
            selection.seed=v.at("seed").get<int>();
            selection.statTrak=v.at("statTrak").get<bool>();
            const auto tag=v.at("nameTag").get<std::string>();
            if(selection.skinId.size()>256 || tag.size()>=sizeof(selection.nameTag) ||
               !std::isfinite(selection.wear) || selection.wear<0.f ||
               selection.wear>1.f || selection.seed<0 || selection.seed>100000)return false;
            std::snprintf(selection.nameTag,sizeof(selection.nameTag),"%s",tag.c_str());
            candidate.perWeapon.emplace(it.key(),selection);
        }
        candidate.weaponId=j.at("weaponId").get<std::string>();
        candidate.selectedMusicKit=j.at("musicKit").get<int>();
        candidate.musicStatTrak=j.at("musicStatTrak").get<bool>();
        if(candidate.weaponId.size()>128 || candidate.selectedMusicKit<0)return false;
        candidate.group = j.value("group", 0);
        if (candidate.group < 0 || candidate.group > 4) return false;
        if (!candidate.weaponId.empty()) {
            const auto& weapons = cs2_catalogue::Get().weapons;
            const auto weapon = std::find_if(weapons.begin(), weapons.end(), [&](const auto& item) {
                return item.id == candidate.weaponId;
            });
            if (weapon != weapons.end()) candidate.group = GroupFor(*weapon);
        }
        candidate.weaponSearch[0] = candidate.skinSearch[0] = candidate.musicSearch[0] = 0;
        candidate.categoryFilter.clear();
        candidate.rarityFilter.clear();
        candidate.scrollWeapon = candidate.scrollSkin = true;
        Get()=std::move(candidate);
        return true;
    }catch(const std::exception&){return false;}
}
// Preset format remains compatible with the previous Skin Changer revision.
// Publish the complete saved profile even while the skin page is closed.
inline void SyncLiveSelections() {
    if(!skin_runtime::submit)return;
    static std::map<std::string,std::string>* publishedPtr = nullptr;
if (!publishedPtr) publishedPtr = new std::map<std::string,std::string>();
auto& published = *publishedPtr;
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
        std::snprintf(s.nameTag, sizeof(s.nameTag), "%s", tag.c_str());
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

inline void RenderLoadouts(float scale, bool* profileSaved) {
    static char studioName[49] = {};
    static char studioFilter[64] = {};
    auto& studioSelected = arctic::lazyStatic<std::string>();
    auto& studioStatus = arctic::lazyStatic<std::string>();
    auto& pendingOverwrite = arctic::lazyStatic<std::string>();
    const auto saveLoadout = [&](const std::string& name) {
        if (SaveStudio(name)) {
            studioSelected = name;
            studioFilter[0] = 0;
            studioStatus = "Loadout saved.";
        } else {
            studioStatus = "Could not save loadout.";
        }
    };
    ImGui::SetNextWindowSize(ImVec2(370 * scale, 420 * scale), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("##studioLoadouts")) {
        ImGui::TextUnformatted("Skin Studio loadouts");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##studioFilter", "Filter saved loadouts...", studioFilter, sizeof(studioFilter));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##studioName", "New name / rename to...", studioName, sizeof(studioName));
        const std::string enteredName = studioName;
        const bool validName = !enteredName.empty() && arctic_settings::SafeConfigName(enteredName) == enteredName;
        ImGui::BeginDisabled(!validName);
        if (ImGui::Button("Save current", ImVec2(-1, 0))) {
            std::error_code error;
            const bool exists = std::filesystem::exists(StudioDirectory() / (enteredName + ".json"), error);
            if (error) {
                studioStatus = "Could not check saved loadouts.";
            } else if (exists) {
                pendingOverwrite = enteredName;
                ImGui::OpenPopup("Replace loadout?");
            } else {
                saveLoadout(enteredName);
            }
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopupModal("Replace loadout?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Replace '%s' with the current selections?", pendingOverwrite.c_str());
            if (ImGui::Button("Replace")) {
                saveLoadout(pendingOverwrite);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::Separator();
        ImGui::TextDisabled("Saved loadouts");
        std::vector<std::string> names;
        std::error_code ec;
        const auto directory = StudioDirectory();
        std::filesystem::directory_iterator it(directory, ec), endIt;
        for (; !ec && it != endIt; it.increment(ec)) {
            std::error_code entryError;
            if (!it->is_regular_file(entryError) || it->path().extension() != ".json")
                continue;
            const std::string name = it->path().stem().string();
            if (arctic_settings::SafeConfigName(name) == name && cs2_catalogue::ContainsInsensitive(name, studioFilter))
                names.push_back(name);
        }
        std::sort(names.begin(), names.end());
        if (ImGui::BeginChild("##studioSavedList", ImVec2(0, 170 * scale), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            arctic_ui::SmoothChildScroll(scale);
            if (names.empty())
                ImGui::TextDisabled("No matching loadouts.");
            for (const auto& name : names)
                if (ImGui::Selectable(name.c_str(), studioSelected == name)) {
                    studioSelected = name;
                    std::snprintf(studioName, sizeof(studioName), "%s", name.c_str());
                    studioStatus.clear();
                }
        }
        arctic_ui::ScrollEndShadow(scale);
        ImGui::EndChild();
        ImGui::BeginDisabled(studioSelected.empty());
        if (ImGui::Button("Load", ImVec2(90 * scale, 0))) {
            if (LoadStudio(studioSelected)) {
                if (profileSaved)
                    *profileSaved = false;
                studioStatus = "Loadout loaded.";
            } else
                studioStatus = "Could not load preset.";
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!validName || enteredName == studioSelected);
        if (ImGui::Button("Rename", ImVec2(90 * scale, 0))) {
            if (RenameStudio(studioSelected, studioName)) {
                studioSelected = studioName;
                studioFilter[0] = 0;
                studioStatus = "Loadout renamed.";
            } else
                studioStatus = "Rename failed (name may exist).";
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Delete", ImVec2(90 * scale, 0)))
            ImGui::OpenPopup("##confirmDeleteStudio");
        if (ImGui::BeginPopupModal("##confirmDeleteStudio", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Delete '%s'?", studioSelected.c_str());
            ImGui::TextDisabled("This cannot be undone.");
            if (ImGui::Button("Delete loadout")) {
                studioStatus = DeleteStudio(studioSelected) ? "Loadout deleted." : "Delete failed.";
                if (studioStatus == "Loadout deleted.")
                    studioSelected.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        if (!studioStatus.empty())
            ImGui::TextWrapped("%s", studioStatus.c_str());
        ImGui::EndPopup();
    }
}

// Catalogue and preview share a fixed content area; only the catalogue scrolls.
inline void Render(ImDrawList* draw, ImVec2 origin, ImVec2 available, float scale, bool* profileSaved) {
    ImGui::PushID("ArcticIntegratedGallery");
    auto& db = cs2_catalogue::Get();
    auto& st = Get();
    const auto held = skin_runtime::Current();
    if (st.group != 4 && held.valid && held.definition != st.lastObservedDefinition && !db.weapons.empty()) {
        // Prefer the catalogue model with the full set of finishes, rather
        // than the SFUI duplicate that often has only one vanilla entry.
        const cs2_catalogue::Weapon* match = nullptr;
        size_t mostFinishes = 0;
        for (const auto& w : db.weapons) {
            if (skin_runtime::DefinitionIndex(w.id) != held.definition)
                continue;
            const int group = GroupFor(w);
            if (group != 0 && group != 1)
                continue;
            const auto count = FinishCount(db, w.id);
            if (!match || count > mostFinishes) {
                match = &w;
                mostFinishes = count;
            }
        }
        if (match) {
            st.lastObservedDefinition = held.definition;
            st.weaponId = match->id;
            st.group = GroupFor(*match);
            if (!st.perWeapon.count(match->id) || st.observedOnly.count(match->id)) {
                Selection selected;
                selected.wear = held.wear;
                selected.seed = held.seed;
                selected.statTrak = held.statTrak;
                std::snprintf(selected.nameTag, sizeof(selected.nameTag), "%s", held.name.c_str());
                const auto finishes = db.byWeapon.find(match->id);
                if (finishes != db.byWeapon.end())
                    for (int index : finishes->second)
                        if (std::atoi(db.skins[index].paintIndex.c_str()) == held.paintKit) {
                            selected.skinId = db.skins[index].id;
                            break;
                        }
                st.perWeapon[match->id] = selected;
                st.observedOnly.insert(match->id);
            }
            st.scrollSkin = true;
        }
    }
    const float width = available.x / scale, height = available.y / scale;
    const float gap = arctic_presentation::ColumnGap, pad = arctic_presentation::Padding;
    const float fieldHeight = arctic_ui::DropdownHeight();
    const float frame = fieldHeight / scale;
    const float row = arctic_controls::Grid(ui::ROW_H) / scale;
    const float inset = arctic_controls::Grid(ui::ROW_GAP) / scale;
    const float toolbarHeight = frame + 2 * inset;
    const float filterTop = toolbarHeight + gap;
    const float panelTop = filterTop + toolbarHeight + gap;
    const float filterY = filterTop + inset;
    const float labelInset = (frame - arctic_controls::LabelSize) * .5f;
    static arctic_panels::Pair* panelsPtr;
    if (!panelsPtr) panelsPtr = new arctic_panels::Pair();
    auto& panels = *panelsPtr;
    static int lastFrame = -1;
    if (lastFrame != ImGui::GetFrameCount() - 1 || ImGui::IsKeyPressed(ImGuiKey_Escape)) panels.Cancel();
    lastFrame = ImGui::GetFrameCount();
    const auto galleryBounds = panels.Bounds(0, {0, panelTop}, {width, height - panelTop}, gap, .62f);
    const auto detailBounds = panels.Bounds(1, {0, panelTop}, {width, height - panelTop}, gap, .62f);
    const float galleryLeft = galleryBounds.position.x, galleryWidth = galleryBounds.size.x;
    const float detailLeft = detailBounds.position.x, detailWidth = detailBounds.size.x;
    const float controlLeft = detailLeft + pad, controlRight = detailLeft + detailWidth - pad;
    const float controlWidth = controlRight - controlLeft;
    const float radius = appearance::Round(arctic_presentation::PanelRadius) * scale;
    const ImU32 white = ImGui::GetColorU32(arctic_theme::Text());
    const ImU32 muted = ImGui::GetColorU32(arctic_theme::Muted());
    const ImU32 panel = ImGui::GetColorU32(arctic_theme::Panel());
    const ImU32 border = ImGui::GetColorU32(arctic_theme::Border());
    const ImU32 accent = ImGui::GetColorU32(arctic_theme::Accent());
    auto P = [&](float x, float y) { return ImVec2(origin.x + x * scale, origin.y + y * scale); };
    auto at = [&](float x, float y, float w) {
        ImGui::SetCursorScreenPos(P(x, y));
        ImGui::SetNextItemWidth(w * scale);
    };
    auto text = [&](float x, float y, const std::string& label, ImU32 colour) {
        draw->AddText(ImGui::GetFont(), arctic_controls::LabelSize * scale, P(x, y), colour, label.c_str());
    };
    auto image = [&](const std::string& url, ImVec2 center, float w, float h, ImDrawList* target) {
        if (url.empty())
            return false;
        const auto texture = catalogue_images::Get(url.c_str());
        if (!texture)
            return false;
        float iw = 1, ih = 1;
        catalogue_images::GetSize(url.c_str(), &iw, &ih);
        const float fit = std::min(w / std::max(1.f, iw), h / std::max(1.f, ih));
        target->AddImage(texture, {center.x - iw * fit * .5f, center.y - ih * fit * .5f},
                         {center.x + iw * fit * .5f, center.y + ih * fit * .5f});
        return true;
    };
    bool liveChanged = false;
    auto changed = [&] {
        liveChanged = true;
        st.observedOnly.erase(st.weaponId);
        if (profileSaved)
            *profileSaved = false;
    };
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(arctic_presentation::ControlRadius) * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8 * scale, arctic_ui::ControlFramePaddingY()));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(5) * scale);
    const char* groups[] = {"Weapons", "Knives", "Gloves", "Other", "Music Kits"};
    for (const auto& bounds : {ImVec2(0, toolbarHeight), ImVec2(filterTop, filterTop + toolbarHeight)}) {
        draw->AddRectFilled(P(0, bounds.x), P(width, bounds.y), panel, radius);
        draw->AddRect(P(0, bounds.x), P(width, bounds.y), border, radius, 0, scale);
    }
    const float categoryWidth = width * .3f - 92, weaponWidth = width * .3f - 78;
    const float categoryLeft = pad + 78, weaponLabelLeft = width * .3f + gap;
    const float weaponLeft = weaponLabelLeft + 66, searchLeft = width * .6f + 2 * gap;
    text(pad + 4, inset + labelInset, "Category", white);
    at(categoryLeft, inset, categoryWidth);
    auto field = ImGui::GetCursorScreenPos();
    if (arctic_ui::DropdownButton("##category", groups[std::clamp(st.group, 0, 4)], categoryWidth * scale, scale))
        ImGui::OpenPopup("##groups");
    if (arctic_ui::BeginDropdownPopup("##groups", field, categoryWidth * scale, fieldHeight, scale)) {
        for (int i = 0; i < 5; ++i) {
            if (!ImGui::Selectable(groups[i], st.group == i))
                continue;
            st.group = i;
            st.weaponId.clear();
            st.skinSearch[0] = st.weaponSearch[0] = 0;
            if (i != 4)
                st.lastObservedDefinition = 0;
            if (profileSaved)
                *profileSaved = false;
        }
        arctic_ui::EndDropdownPopup();
    }
    const bool music = st.group == 4;
    if (music && !music_kits::Valid(st.selectedMusicKit))
        st.selectedMusicKit = music_kits::Catalogue[0].id;
    auto weapons = WeaponChoices(db, st.group, "", "");
    const cs2_catalogue::Weapon* weapon = nullptr;
    for (int idx : weapons)
        if (db.weapons[idx].id == st.weaponId)
            weapon = &db.weapons[idx];
    if (!weapon && !weapons.empty()) {
        weapon = &db.weapons[weapons.front()];
        for (int idx : weapons)
            if (db.weapons[idx].name == "AK-47")
                weapon = &db.weapons[idx];
        st.weaponId = weapon->id;
    }
    text(weaponLabelLeft, inset + labelInset, "Weapon", white);
    at(weaponLeft, inset, weaponWidth);
    field = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(music || weapons.empty());
    if (arctic_ui::DropdownButton("##weapon",
                                  music    ? "Music kits"
                                  : weapon ? weapon->name.c_str()
                                           : "Select weapon",
                                  weaponWidth * scale, scale))
        ImGui::OpenPopup("##weapons");
    if (arctic_ui::BeginDropdownPopup("##weapons", field, weaponWidth * scale, fieldHeight, scale)) {
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##weaponSearch", "Search weapons...", st.weaponSearch, sizeof(st.weaponSearch));
        if (ImGui::BeginChild("##weaponChoices", {0, 230 * scale}, ImGuiChildFlags_AlwaysUseWindowPadding,
                             ImGuiWindowFlags_NoScrollWithMouse)) {
            arctic_ui::SmoothChildScroll(scale);
            for (int idx : weapons) {
                const auto& w = db.weapons[idx];
                if (!cs2_catalogue::ContainsInsensitive(w.name, st.weaponSearch))
                    continue;
                if (ImGui::Selectable(w.name.c_str(), st.weaponId == w.id)) {
                    st.weaponId = w.id;
                    weapon = &w;
                    st.skinSearch[0] = 0;
                    st.scrollSkin = true;
                    if (profileSaved)
                        *profileSaved = false;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndChild();
        arctic_ui::EndDropdownPopup();
    }
    ImGui::EndDisabled();
    at(searchLeft, inset, width - searchLeft - pad);
    if (music)
        ImGui::InputTextWithHint("##musicSearch", "Search music kits...", st.musicSearch, sizeof(st.musicSearch));
    else
        ImGui::InputTextWithHint("##finishSearch", "Search finishes...", st.skinSearch, sizeof(st.skinSearch));

    for (const auto& bounds : {ImVec2(galleryLeft, galleryLeft + galleryWidth), ImVec2(detailLeft, detailLeft + detailWidth)}) {
        draw->AddRectFilled(P(bounds.x, panelTop), P(bounds.y, height), panel, radius);
        draw->AddRect(P(bounds.x, panelTop), P(bounds.y, height), border, radius, 0, scale);
    }
    // No popularity, workshop provenance or ownership fields exist in this catalogue.
    at(pad, filterY, 60);
    arctic_ui::SelectionGlow(draw, P(pad, filterY), P(pad + 60, filterY + frame), scale, .35f);
    ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Tone(arctic_theme::Accent(), .25f));
    arctic_ui::Button("All", {60 * scale, fieldHeight});
    ImGui::PopStyleColor();
    ImGui::BeginDisabled();
    at(pad + 68, filterY, 78);
    arctic_ui::Button("Popular", {78 * scale, fieldHeight});
    at(pad + 154, filterY, 88);
    arctic_ui::Button("Workshop", {88 * scale, fieldHeight});
    bool owned = false;
    at(pad + 272, filterY, 75);
    ImGui::Checkbox("Owned", &owned);
    ImGui::EndDisabled();
    const float sortWidth = 150.f;
    const float sortLeft = width - pad - sortWidth;
    text(sortLeft - 41, filterY + labelInset, "Sort:", muted);
    at(sortLeft, filterY, sortWidth);
    const char* sorts[] = {"Name (A-Z)", "Name (Z-A)", "Rarity"};
    st.finishSort = std::clamp(st.finishSort, 0, 2);
    field = ImGui::GetCursorScreenPos();
    if (music && st.finishSort == 2)
        st.finishSort = 0;
    if (arctic_ui::DropdownButton("##sort", sorts[st.finishSort], sortWidth * scale, scale))
        ImGui::OpenPopup("##sortChoices");
    if (arctic_ui::BeginDropdownPopup("##sortChoices", field, sortWidth * scale, fieldHeight, scale)) {
        for (int i = 0; i < 3; ++i) {
            ImGui::BeginDisabled(music && i == 2);
            if (ImGui::Selectable(sorts[i], st.finishSort == i))
                st.finishSort = i;
            ImGui::EndDisabled();
        }
        arctic_ui::EndDropdownPopup();
    }

    Selection* chosen = weapon ? &st.perWeapon[weapon->id] : nullptr;
    const cs2_catalogue::Skin* skin = nullptr;
    std::vector<int> finishes;
    if (weapon) {
        auto found = db.byWeapon.find(weapon->id);
        if (found != db.byWeapon.end())
            for (int idx : found->second) {
                const auto& finish = db.skins[idx];
                if (finish.paintIndex.empty() || !std::all_of(finish.paintIndex.begin(), finish.paintIndex.end(),
                                                              [](unsigned char c) { return c >= '0' && c <= '9'; }))
                    continue;
                if (chosen->skinId == finish.id)
                    skin = &finish;
                if (cs2_catalogue::ContainsInsensitive(finish.name, st.skinSearch) ||
                    cs2_catalogue::ContainsInsensitive(finish.phase, st.skinSearch) ||
                    cs2_catalogue::ContainsInsensitive(finish.paintIndex, st.skinSearch))
                    finishes.push_back(idx);
            }
    }
    const auto rarityRank = [](const std::string& rarity) {
        const char* names[] = {"Consumer Grade", "Industrial Grade", "Mil-Spec Grade", "Restricted",
                               "Classified",     "Covert",           "Extraordinary"};
        for (int i = 0; i < 7; ++i)
            if (rarity == names[i])
                return i;
        return -1;
    };
    const auto nameKey = [](std::string name) {
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return name;
    };
    std::map<int, std::string> sortNames;
    for (int index : finishes)
        sortNames.emplace(index, nameKey(ShortName(db.skins[index].name)));
    std::stable_sort(finishes.begin(), finishes.end(), [&](int a, int b) {
        const auto& first = db.skins[a];
        const auto& second = db.skins[b];
        if (st.finishSort == 2 && rarityRank(first.rarity) != rarityRank(second.rarity))
            return rarityRank(first.rarity) > rarityRank(second.rarity);
        return st.finishSort == 1 ? sortNames.at(a) > sortNames.at(b) : sortNames.at(a) < sortNames.at(b);
    });
    std::vector<const music_kits::Kit*> kits;
    if (music) {
        for (const auto& kit : music_kits::Catalogue)
            if (cs2_catalogue::ContainsInsensitive(kit.name, st.musicSearch))
                kits.push_back(&kit);
        std::stable_sort(kits.begin(), kits.end(), [&](const auto* a, const auto* b) {
            return st.finishSort == 1 ? nameKey(a->name) > nameKey(b->name) : nameKey(a->name) < nameKey(b->name);
        });
    }
    const BaseArtwork base = weapon ? FindBaseArtwork(db, *weapon) : BaseArtwork{};
    const bool vanilla = weapon && !st.skinSearch[0];
    panels.Handle(0, P(galleryLeft + pad, panelTop + 8), {(galleryWidth - 2 * pad) * scale, 22 * scale});
    arctic_ui::PanelHeading(draw,P(galleryLeft+pad,panelTop+10),(galleryWidth-2*pad)*scale,
                            music ? "Music kits" : "Finishes",scale);
    const float gridTop = panelTop + 38, gridHeight = height - gridTop - pad;
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 4 * scale);
    ImGui::SetCursorScreenPos(P(galleryLeft + pad, gridTop));
    if (ImGui::BeginChild("##finishGallery", {(galleryWidth - 2 * pad) * scale, gridHeight * scale}, 0,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse)) {
        arctic_ui::SmoothChildScroll(scale);
        constexpr int columns = 3;
        const float spacing = 10 * scale;
        const float cardWidth = (ImGui::GetContentRegionAvail().x - (columns - 1) * spacing) / columns;
        const float cardHeight = std::clamp(std::min(cardWidth * .64f, (gridHeight * scale - 2 * spacing) / 3), 100 * scale, 145 * scale);
        const int count = music ? int(kits.size()) : int(finishes.size()) + (vanilla ? 1 : 0);
        const ImVec2 gridOrigin = ImGui::GetCursorPos();
        if (st.scrollSkin && chosen) {
            int selected = vanilla && chosen->skinId.empty() ? 0 : -1;
            for (int i = 0; i < int(finishes.size()); ++i)
                if (db.skins[finishes[i]].id == chosen->skinId)
                    selected = i + (vanilla ? 1 : 0);
            if (selected >= 0)
                ImGui::SetScrollY(
                    std::max(0.f, (selected / columns) * (cardHeight + spacing) - gridHeight * scale * .3f));
            st.scrollSkin = false;
        }
        ImGuiListClipper clipper;
        clipper.Begin((count + columns - 1) / columns, cardHeight + spacing);
        while (clipper.Step())
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                for (int column = 0; column < columns; ++column) {
                    const int index = row * columns + column;
                    if (index >= count)
                        break;
                    const auto* finish =
                        !music && !(vanilla && index == 0) ? &db.skins[finishes[index - (vanilla ? 1 : 0)]] : nullptr;
                    const auto* kit = music ? kits[index] : nullptr;
                    const std::string id = kit ? "music-" + std::to_string(kit->id) : finish ? finish->id : "vanilla";
                    const std::string label = kit                     ? kit->name
                                              : finish                ? ShortName(finish->name)
                                              : base.paintedReference ? "Model preview"
                                                                      : "Vanilla";
                    const bool active =
                        kit ? st.selectedMusicKit == kit->id : chosen && chosen->skinId == (finish ? finish->id : "");
                    ImGui::PushID(id.c_str());
                    ImGui::SetCursorPos(
                        {gridOrigin.x + column * (cardWidth + spacing), gridOrigin.y + row * (cardHeight + spacing)});
                    const bool clicked =
                        ImGui::InvisibleButton("##finish", {cardWidth, cardHeight}, ImGuiButtonFlags_EnableNav);
                    const auto top = ImGui::GetItemRectMin(), bottom = ImGui::GetItemRectMax();
                    auto* gallery = ImGui::GetWindowDrawList();
                    const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
                    auto* storage = ImGui::GetStateStorage();
                    const auto hoverId = ImGui::GetID("hover");
                    const float target = hovered ? 1.f : 0.f;
                    const float previous = storage->GetFloat(hoverId, target);
                    const float hover =
                        arctic_ui::animationsEnabled
                            ? previous + (target - previous) * std::min(1.f, ImGui::GetIO().DeltaTime * 18.f)
                            : target;
                    storage->SetFloat(hoverId, hover);
                    gallery->AddRectFilled(top, bottom, ImGui::GetColorU32(arctic_theme::Button()),
                                           appearance::Round(7) * scale);
                    if (active || hover > .001f)
                        gallery->AddRectFilled(top, bottom,
                                               ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), 1.f,
                                                                                     active ? .07f : .04f * hover)),
                                               appearance::Round(7) * scale);
                    gallery->AddRect(top, bottom, active ? accent : border, appearance::Round(7) * scale, 0,
                                     (active ? 1.5f : 1.f) * scale);
                    if (kit) {
                        const ImVec2 c{(top.x + bottom.x) * .5f, top.y + cardHeight * .38f};
                        if (!image(kit->image, c, cardWidth - 16 * scale, cardHeight * .63f, gallery)) {
                            gallery->AddCircle(c, 20 * scale, muted, 32, 2 * scale);
                            gallery->AddCircleFilled(c, 5 * scale, active ? accent : muted);
                        }
                    } else
                        image(finish ? finish->image : base.image, {(top.x + bottom.x) * .5f, top.y + cardHeight * .4f},
                              cardWidth - 16 * scale, cardHeight * .63f, gallery);
                    gallery->PushClipRect({top.x + 8 * scale, bottom.y - 36 * scale},
                                          {bottom.x - 8 * scale, bottom.y - 6 * scale}, true);
                    gallery->AddText(ImGui::GetFont(), 12 * scale, {top.x + 8 * scale, bottom.y - 34 * scale}, white,
                                     label.c_str(), nullptr, cardWidth - 16 * scale);
                    gallery->PopClipRect();
                    gallery->AddLine({top.x + 6 * scale, bottom.y - 3 * scale},
                                     {bottom.x - 6 * scale, bottom.y - 3 * scale},
                                     finish ? RarityColor(finish->rarityColor)
                                     : kit  ? RarityColor(music_kits::RarityColour)
                                            : border,
                                     2 * scale);
                    if (active) {
                        const ImVec2 c{bottom.x - 14 * scale, top.y + 14 * scale};
                        gallery->AddCircleFilled(c, 7 * scale, accent);
                        gallery->AddLine({c.x - 3 * scale, c.y}, {c.x - scale, c.y + 2 * scale}, IM_COL32_WHITE,
                                         1.4f * scale);
                        gallery->AddLine({c.x - scale, c.y + 2 * scale}, {c.x + 3 * scale, c.y - 2 * scale},
                                         IM_COL32_WHITE, 1.4f * scale);
                    }
                    if (clicked) {
                        if (kit) {
                            st.selectedMusicKit = kit->id;
                            if (profileSaved)
                                *profileSaved = false;
                        } else if (chosen) {
                            if (!finish)
                                *chosen = Selection();
                            else {
                                chosen->skinId = finish->id;
                                chosen->wear = finish->hasWearRange ? finish->minFloat : .07f;
                                chosen->statTrak = false;
                            }
                            skin = finish;
                            changed();
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::SetCursorPos({gridOrigin.x, gridOrigin.y + (row + 1) * (cardHeight + spacing)});
                ImGui::Dummy({0, 0});
            }
        if (!count)
            ImGui::TextDisabled(db.weapons.empty() ? "Catalogue is not installed." : "No matching finishes.");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    const music_kits::Kit* selectedKit = nullptr;
    for (const auto& kit : music_kits::Catalogue)
        if (kit.id == st.selectedMusicKit)
            selectedKit = &kit;
    const std::string title = music                   ? selectedKit ? selectedKit->name : "Choose a music kit"
                              : skin                  ? ShortName(skin->name)
                              : base.paintedReference ? "Select a glove finish"
                                                      : "Vanilla";
    panels.Handle(1, P(controlLeft, panelTop + 10), {(controlWidth - 26) * scale, 42 * scale});
    draw->PushClipRect(P(controlLeft, panelTop + 13), P(controlRight - 26, panelTop + 62), true);
    arctic_ui::PanelHeading(draw,P(controlLeft,panelTop+14),(controlWidth-26)*scale,title.c_str(),scale);
    text(controlLeft, panelTop + 43, music ? "Music kit" : weapon ? weapon->name : "Select a weapon", muted);
    draw->PopClipRect();
    const std::string favouriteId = music  ? "music-" + std::to_string(st.selectedMusicKit)
                                    : skin ? skin->id
                                           : st.weaponId;
    at(controlRight - 23, panelTop + 10, 23);
    ImGui::BeginDisabled(favouriteId.empty() || (music && !selectedKit));
    if (ImGui::InvisibleButton("##favourite", {23 * scale, 26 * scale})) {
        if (!st.favourites.erase(favouriteId))
            st.favourites.insert(favouriteId);
    }
    ImGui::EndDisabled();
    ImVec2 star[10];
    const auto starCenter = P(controlRight - 11.5f, panelTop + 23);
    for (int i = 0; i < 10; ++i) {
        const float angle = -1.5707963f + i * 3.14159265f / 5;
        const float r = (i % 2 ? 4.3f : 9.f) * scale;
        star[i] = {starCenter.x + std::cos(angle) * r, starCenter.y + std::sin(angle) * r};
    }
    draw->AddPolyline(star, 10, st.favourites.count(favouriteId) ? accent : muted, ImDrawFlags_Closed, 1.3f * scale);

    const float buttonY = height - pad - frame;
    const float nameY = buttonY - row, statY = nameY - row;
    const float seedY = statY - row, wearY = seedY - row;
    const float switchWidth = arctic_controls::Grid(ui::TOGGLE_W) / scale;
    const float switchOffset = (frame - arctic_controls::Grid(ui::TOGGLE_H) / scale) * .5f;
    const float previewTop = panelTop + 64, previewBottom = music ? statY - 14 : wearY - 14;
    const ImVec2 previewCenter = P((controlLeft + controlRight) * .5f, (previewTop + previewBottom) * .5f);
    const float previewHeight = previewBottom - previewTop;
    const auto tint = arctic_theme::Accent();
    for (int i = 20; i > 0; --i) {
        const float t = i / 20.f;
        draw->AddEllipseFilled(previewCenter, {controlWidth * .47f * t * scale, previewHeight * .45f * t * scale},
                               ImGui::GetColorU32({tint.x, tint.y, tint.z, .012f * (1.f - t)}), 0, 48);
    }
    if (music) {
        if (!selectedKit ||
            !image(selectedKit->image, previewCenter, controlWidth * scale, previewHeight * scale, draw)) {
            draw->AddCircle(previewCenter, 33 * scale, selectedKit ? accent : muted, 48, 2 * scale);
            draw->AddCircleFilled(previewCenter, 8 * scale, selectedKit ? accent : muted);
        }
    } else if (weapon) {
        bool loaded = skin && image(skin->image, previewCenter, controlWidth * scale, previewHeight * scale, draw);
        if (!loaded)
            loaded = image(base.image, previewCenter, controlWidth * scale, previewHeight * scale, draw);
        if (!loaded)
            text(controlLeft, (previewTop + previewBottom) * .5f,
                 base.image.empty() ? "No artwork available" : "Loading artwork...", muted);
    }
    if (music) {
        text(controlLeft, statY + labelInset, "StatTrak (MVPs)", white);
        ImGui::BeginDisabled(!selectedKit);
        if (arctic_ui::Toggle("##musicStatTrak", P(controlRight - switchWidth, statY + switchOffset), &st.musicStatTrak, scale) && profileSaved)
            *profileSaved = false;
        ImGui::EndDisabled();
    } else if (chosen) {
        char number[32];
        const float low = skin ? skin->minFloat : 0, high = skin ? skin->maxFloat : 1;
        std::snprintf(number, sizeof(number), "%.4f", chosen->wear);
        ImGui::BeginDisabled(!skin || !skin->hasWearRange);
        ImGui::SetCursorScreenPos(P(controlLeft, wearY));
        if (arctic_ui::ScalarRow("##wear", "wearValue", "Wear", number, chosen->wear, low, high,
                                scale, white, 1.f, controlWidth * scale))
            changed();
        ImGui::EndDisabled();
        std::snprintf(number, sizeof(number), "%d", chosen->seed);
        ImGui::SetCursorScreenPos(P(controlLeft, seedY));
        if (arctic_ui::ScalarRow("##seed", "seedValue", "Pattern seed", number, chosen->seed, 0, 1000,
                                scale, white, 1.f, controlWidth * scale))
            changed();
        text(controlLeft, statY + labelInset, "StatTrak", white);
        ImGui::BeginDisabled(!skin || !skin->statTrak);
        if (arctic_ui::Toggle("##statTrak", P(controlRight - switchWidth, statY + switchOffset), &chosen->statTrak, scale))
            changed();
        ImGui::EndDisabled();
        text(controlLeft, nameY + labelInset, "Name tag", muted);
        at(controlLeft + 80, nameY, controlWidth - 80);
        if (ImGui::InputTextWithHint("##nameTag", "Name this weapon", chosen->nameTag, sizeof(chosen->nameTag)))
            changed();
    }
    const float buttonWidth = (controlWidth - 10) * .5f;
    const auto actionButton = [&](const char* id, const char* label, float x, bool primary) {
        at(x, buttonY, buttonWidth);
        if (primary) {
            arctic_ui::SelectionGlow(draw, P(x, buttonY), P(x + buttonWidth, buttonY + frame), scale, .4f);
            ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Accent());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::HoverAccent());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Tone(arctic_theme::Accent(), .8f));
        }
        const bool pressed = arctic_ui::Button(id, {buttonWidth * scale, fieldHeight});
        if (primary)
            ImGui::PopStyleColor(3);
        const float labelWidth = ImGui::CalcTextSize(label).x / scale;
        const float labelX = x + (buttonWidth - labelWidth - 20) * .5f;
        const auto c = P(labelX + 5, buttonY + frame * .5f);
        const ImU32 ink = primary ? IM_COL32_WHITE : white;
        if (primary) {
            draw->AddLine({c.x - 4 * scale, c.y}, {c.x - scale, c.y + 3 * scale}, ink, 1.6f * scale);
            draw->AddLine({c.x - scale, c.y + 3 * scale}, {c.x + 5 * scale, c.y - 4 * scale}, ink, 1.6f * scale);
        } else {
            draw->AddRect({c.x - 5 * scale, c.y - 4 * scale}, {c.x + 5 * scale, c.y + 4 * scale}, ink, scale);
            draw->AddLine({c.x - 5 * scale, c.y - scale}, {c.x + 5 * scale, c.y - scale}, ink, scale);
        }
        text(labelX + 20, buttonY + (frame - 13.f) * .5f, label, ink);
        return pressed;
    };
    ImGui::BeginDisabled(music ? !selectedKit : !chosen);
    if (actionButton("##inventory", "Inventory", controlLeft, false))
        ImGui::OpenPopup("##inventoryActions");
    if (ImGui::BeginPopup("##inventoryActions")) {
        if (music) {
            auto submitMusic = [&](skin_runtime::Action action, bool equip) {
                if (!skin_runtime::submit || !selectedKit)
                    return;
                skin_runtime::ItemRequest request;
                request.action = action;
                request.musicKit = selectedKit->id;
                request.statTrak = st.musicStatTrak;
                request.equip = equip;
                request.team = 0;
                skin_runtime::submit(std::move(request));
            };
            ImGui::BeginDisabled(!skin_runtime::submit);
            if (ImGui::Selectable("Add and equip"))
                submitMusic(skin_runtime::Action::MusicAdd, true);
            if (ImGui::Selectable("Add to inventory only"))
                submitMusic(skin_runtime::Action::MusicAdd, false);
            if (ImGui::Selectable("Remove local copies"))
                submitMusic(skin_runtime::Action::MusicRemove, false);
            ImGui::EndDisabled();
        } else if (chosen && weapon) {
            static int equipTeam = 2;
            ImGui::RadioButton("T", &equipTeam, 2);
            ImGui::SameLine();
            ImGui::RadioButton("CT", &equipTeam, 3);
            auto inventoryAction = [&](skin_runtime::Action action, bool equip = false) {
                skin_runtime::ItemRequest request;
                request.action = action;
                request.weaponId = weapon->id;
                request.skinId = chosen->skinId;
                request.paintKit = skin ? std::atoi(skin->paintIndex.c_str()) : 0;
                request.seed = chosen->seed;
                request.wear = chosen->wear;
                request.statTrak = chosen->statTrak;
                request.name = chosen->nameTag;
                request.equip = equip;
                request.team = equipTeam;
                const std::string rarity = skin ? skin->rarity : "";
                request.rarity = rarity == "Covert" || rarity == "Extraordinary" ? 6
                                 : rarity == "Classified"                        ? 5
                                 : rarity == "Restricted"                        ? 4
                                 : rarity == "Mil-Spec Grade"                    ? 3
                                 : rarity == "Industrial Grade"                  ? 2
                                                                                 : 1;
                skin_runtime::submit(std::move(request));
            };
            ImGui::BeginDisabled(!skin_runtime::submit);
            if (ImGui::Selectable("Add to inventory", false, ImGuiSelectableFlags_NoAutoClosePopups))
                inventoryAction(skin_runtime::Action::Add);
            if (ImGui::Selectable("Add and equip (loadout)", false, ImGuiSelectableFlags_NoAutoClosePopups))
                inventoryAction(skin_runtime::Action::Add, true);
            if (ImGui::Selectable("Remove from inventory", false, ImGuiSelectableFlags_NoAutoClosePopups))
                inventoryAction(skin_runtime::Action::Remove);
            ImGui::EndDisabled();
            if (ImGui::Selectable("Clear selection")) {
                *chosen = Selection();
                changed();
            }
            if (skin_runtime::statusProvider) {
                ImGui::Separator();
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 280 * scale);
                ImGui::TextUnformatted(skin_runtime::statusProvider().c_str());
                ImGui::PopTextWrapPos();
            }
        }
        ImGui::Separator();
        if (arctic_ui::Button("Loadouts", {-1, 0}))
            ImGui::OpenPopup("##studioLoadouts");
        RenderLoadouts(scale, profileSaved);
        ImGui::EndPopup();
    }
    // Apply keeps the existing local preset/config interface; no new runtime action.
    const auto config = arctic_settings::SafeConfigName(arctic_settings::selectedConfig);
    ImGui::BeginDisabled(config.empty());
    if (actionButton("##apply", "Apply", controlRight - buttonWidth, true)) {
        const bool saved = arctic_settings::WriteConfigFile(arctic_settings::ConfigDirectory() / (config + ".json"),
                                                            arctic_settings::CaptureConfig());
        if (profileSaved)
            *profileSaved = saved;
        arctic_settings::configStatus = saved ? "Selection applied to config." : "Could not save selection.";
        ImGui::OpenPopup("##skinConfigStatus");
    }
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("##skinConfigStatus")) {
        ImGui::TextUnformatted(arctic_settings::configStatus.c_str());
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    if (liveChanged && weapon && chosen && skin_runtime::submit) {
        skin_runtime::ItemRequest request;
        request.action = chosen->skinId.empty() ? skin_runtime::Action::Clear : skin_runtime::Action::Select;
        request.team = 0;
        request.weaponId = weapon->id;
        request.skinId = chosen->skinId;
        request.seed = chosen->seed;
        request.wear = chosen->wear;
        request.statTrak = chosen->statTrak;
        request.name = chosen->nameTag;
        if (!chosen->skinId.empty())
            for (const auto& finish : db.skins)
                if (finish.id == chosen->skinId) {
                    request.paintKit = std::atoi(finish.paintIndex.c_str());
                    break;
                }
        skin_runtime::submit(std::move(request));
    }
    ImGui::PopStyleVar(3);
    panels.Finish(P(0, panelTop), {width * scale, (height - panelTop) * scale}, gap * scale, accent, false);
    ImGui::PopID();
}

} // namespace skin_changer
