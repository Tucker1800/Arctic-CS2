#pragma once
// Scoreboard weapon icons, drawn by the game's own scoreboard (Panorama) instead
// of the overlay. The panel layout is discovered once per level and cached.

#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"

namespace base_ui { bool WeaponScoreboardEnabled(); }

namespace scoreboard_weapons {

inline const char* kSetupScript = R"JS(
(function () {
if (typeof SClient !== "undefined") SClient = undefined;
SClient = (function () {
var h = {};
return { register_handler: function (t, c) { h[t] = c; }, receive: function (m) { if (m && h[m.type]) h[m.type](m); } };
})();
SWeaponManager = (function () {
function getScoreboard() {
var root = $.GetContextPanel();
if (!root) return null;
return root.FindChildTraverse("Scoreboard") || (root.id === "Scoreboard" ? root : null);
}
function getRow(sb, xuid) { return sb.FindChildTraverse("player-" + xuid) || sb.FindChildTraverse("id-" + xuid); }
function getSize(w) {
var t = w.type, p = w.path;
if (t === 1) {
if (p.indexOf("usp_silencer") !== -1) return "42px";
if (p.indexOf("deagle") !== -1) return "36px";
if (p.indexOf("revolver") !== -1) return "32px";
if (p.indexOf("tec9") !== -1) return "36px";
if (p.indexOf("elite") !== -1) return "32px";
return "30px";
}
if (t === 2 || t === 3 || t === 4 || t === 5 || t === 6) return p.indexOf("mac10") !== -1 ? "30px" : "52px";
if (t === 9) {
if (p.indexOf("incgrenade") !== -1 || p.indexOf("smokegrenade") !== -1) return "14px";
if (p.indexOf("molotov") !== -1 || p.indexOf("flashbang") !== -1) return "16px";
return "14px";
}
if (t === 7) return "16px";
if (t === 8) return "22px";
if (t === 11) return p.indexOf("healthshot") !== -1 ? "18px" : "14px";
if (t === 0) return "0px";
return "16px";
}
function createWeaponIcon(parent, w, active_path) {
var slot = $.CreatePanel("Panel", parent, "wep_" + w.path.replace(/[^a-zA-Z0-9]/g, "_"));
slot.style.height = "fit-children";
slot.style.width = "fit-children";
slot.style.verticalAlign = "center";
slot.style.margin = "0px 1px";
var img = $.CreatePanel("Image", slot, "img");
img.style.verticalAlign = "center";
img.scaling = "stretch-aspect-preserve";
var finalPath = w.path;
if (finalPath.indexOf("file://") !== 0) {
if (finalPath.indexOf("icons/equipment") === -1) finalPath = "icons/equipment/" + finalPath;
if (finalPath.indexOf(".svg") === -1 && finalPath.indexOf(".vsvg") === -1) finalPath += ".svg";
finalPath = "file://{images}/" + finalPath;
}
img.SetImage(finalPath);
var sz = getSize(w);
img.style.height = "16px";
img.style.width = sz;
slot.style.width = sz;
slot.style.opacity = (w.path === active_path) ? "1.0" : "0.35";
}
return {
update: function (xuid, weapons, active_path) {
var sb = getScoreboard();
if (!sb) return;
var row = getRow(sb, xuid);
if (!row) return;
var nameIcons = row.FindChildTraverse("id-sb-name__nameicons");
if (!nameIcons) return;
var cid = "custom-weapons-container-" + xuid;
var container = nameIcons.FindChildTraverse(cid);
if (!weapons || weapons.length === 0) { if (container) container.style.visibility = "collapse"; return; }
if (!container) {
container = $.CreatePanel("Panel", nameIcons, cid);
container.AddClass("custom-weapons-container");
container.style.flowChildren = "none";
container.style.height = "20px";
container.style.width = "fit-children";
container.style.verticalAlign = "center";
container.style.marginLeft = "3px";
}
container.style.visibility = "visible";
container.RemoveAndDeleteChildren();
var bg = $.CreatePanel("Panel", container, "box-bg-" + xuid);
bg.style.width = "100%";
bg.style.height = "100%";
bg.style.backgroundColor = "rgba(0,0,0,0.35)";
bg.style.borderRadius = "3px";
var border = $.CreatePanel("Panel", container, "box-border-" + xuid);
border.style.width = "100%";
border.style.height = "100%";
border.style.backgroundColor = "rgba(0,0,0,0)";
border.style.borderRadius = "3px";
border.style.border = "1px solid rgba(255,255,255,0.18)";
var content = $.CreatePanel("Panel", container, "box-content-" + xuid);
content.style.flowChildren = "right";
content.style.height = "100%";
content.style.width = "fit-children";
content.style.padding = "0px 4px";
content.style.verticalAlign = "center";
content.style.horizontalAlign = "center";
var primary = [], pistols = [], equip = [];
weapons.forEach(function (w) {
if (w.type === 0) return;
if (w.type >= 2 && w.type <= 6) primary.push(w);
else if (w.type === 1) pistols.push(w);
else equip.push(w);
});
primary.concat(pistols).concat(equip).forEach(function (w) { createWeaponIcon(content, w, active_path); });
},
clear: function () {
var sb = getScoreboard();
if (!sb) return;
var cs = sb.FindChildrenWithClassTraverse("custom-weapons-container");
for (var i = 0; i < cs.length; i++) cs[i].DeleteAsync(0);
}
};
})();
SClient.register_handler("updateWeapons", function (m) { if (m && m.content) SWeaponManager.update(m.content.xuid, m.content.weapons, m.content.active_path); });
SClient.register_handler("clearWeapons", function (m) { if (m && m.content) SWeaponManager.update(m.content.xuid, [], ""); });
})();
)JS";

inline void LogLine(const char* fmt, ...) {
    char path[MAX_PATH]{};
    GetTempPathA(MAX_PATH, path);
    lstrcatA(path, "arctic_sb.log");
    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") != 0 || !f) return;
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fclose(f);
}

inline std::uintptr_t g_engine = 0;
inline std::uintptr_t g_panel = 0;
inline bool g_injected = false;
inline unsigned g_tick = 0, g_init = 0;
inline std::uintptr_t g_local_ctrl = 0;

struct WeaponEntry { std::string name; int type = 0; };
inline bool operator==(const WeaponEntry& a, const WeaponEntry& b) { return a.type == b.type && a.name == b.name; }
struct State { std::string active; std::vector<WeaponEntry> weapons; };
inline bool operator==(const State& a, const State& b) { return a.active == b.active && a.weapons == b.weapons; }
inline std::map<std::uint64_t, State> g_cache;

inline std::uintptr_t ReadPtr(std::uintptr_t a) {
    std::uintptr_t v = 0;
    try { local_memory::Read(a, &v, sizeof v); } catch (...) { return 0; }
    return v;
}

inline bool Printable(const char* s) {
    if (!s || !s[0]) return false;
    for (int i = 0; i < 63 && s[i]; ++i)
        if (s[i] < 32 || s[i] > 126) return false;
    return true;
}

inline void RunScript(const char* js) {
    if (!g_engine || !g_panel || !js) return;
    const auto vt = ReadPtr(g_engine);
    if (!vt) return;
    using Fn = void(__fastcall*)(void*, void*, const char*, const char*, std::uint64_t);
    const auto fn = reinterpret_cast<Fn>(ReadPtr(vt + 77 * 8));
    if (fn) fn(reinterpret_cast<void*>(g_engine), reinterpret_cast<void*>(g_panel), js, nullptr, 0);
}

inline std::uintptr_t ResolvePanorama(const runtime_offsets::Snapshot& s) {
    static const char* kNames[]{ "dwPanorama", "dwPanoramaUIEngine", "dwUIEngine", "dwPanoramaEngine" };
    for (auto n : kNames) { const auto r = s.Global(n); if (r) return s.client + r; }
    for (const auto& kv : s.globals)
        if (kv.first.find("anorama") != std::string::npos || kv.first.find("UIEngine") != std::string::npos)
            return s.client + kv.second;
    return 0;
}

inline std::uintptr_t GetEngine(std::uintptr_t panorama) {
    const auto vt = ReadPtr(panorama);
    if (!vt) return 0;
    using Fn = std::uintptr_t(__fastcall*)(void*);
    const auto fn = reinterpret_cast<Fn>(ReadPtr(vt + 13 * 8));
    return fn ? fn(reinterpret_cast<void*>(panorama)) : 0;
}

struct layout_t { std::uintptr_t ptr_off, cnt_off, stride, slot_off, name_off; };
inline layout_t g_layout{};

inline std::uintptr_t FindScoreboard(std::uintptr_t engine) {
    constexpr std::uintptr_t vec[]{ 0x0, 0x8, 0x10, 0x18, 0x20, 0x28 };
    constexpr std::uintptr_t cnt[]{ 0x8, 0x10, 0x18 };
    constexpr std::uintptr_t str[]{ 0x8, 0x10 };
    constexpr std::uintptr_t slot[]{ 0x0, 0x8 };
    constexpr std::uintptr_t name[]{ 0x2F0, 0x2E8, 0x300, 0x310, 0x2D8, 0x2B0 };

    for (auto v : vec) {
        const auto arr = ReadPtr(engine + v);
        if (arr < 0x10000) continue;

        for (auto c : cnt) {
            int n = 0;
            if (!local_memory::Read(engine + c, &n, sizeof n)) continue;
            if (n < 1 || n > 8192) continue;

            for (auto s : str) {
                for (auto so : slot) {
                    for (auto no : name) {
                        for (int i = 0; i < n && i < 512; ++i) {
                            const auto sa = arr + static_cast<std::uintptr_t>(i) * s;
                            const auto data = (s == 0x8) ? ReadPtr(sa) : sa;
                            if (data < 0x10000) continue;
                            const auto panel = ReadPtr(data + so);
                            if (panel < 0x10000) continue;
                            const auto np = ReadPtr(panel + no);
                            if (np < 0x10000) continue;
                            char nm[64]{};
                            if (!local_memory::Read(np, nm, sizeof nm - 1)) continue;
                            if (!Printable(nm) || std::strcmp(nm, "Scoreboard") != 0) continue;
                            g_layout = { v, c, s, so, no };
                            return panel;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

inline bool Init() {
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->client) return false;

    const auto pano = ResolvePanorama(*snap);
    if (!pano) { LogLine("init: no panorama global\n"); return false; }

    const auto eng = GetEngine(pano);
    if (!eng) { LogLine("init: get_ui_engine null (panorama=%llx)\n", pano); return false; }

    const auto panel = FindScoreboard(eng);
    if (!panel) { LogLine("init: Scoreboard panel not found (engine=%llx)\n", eng); return false; }

    LogLine("init: engine=%llx panel=%llx vec=%llx cnt=%llx stride=%llx slot=%llx name=%llx\n",
        eng, panel, g_layout.ptr_off, g_layout.cnt_off, g_layout.stride, g_layout.slot_off, g_layout.name_off);

    g_engine = eng;
    g_panel = panel;
    RunScript(kSetupScript);
    g_injected = true;
    LogLine("init: script injected\n");
    return true;
}

inline std::uintptr_t Lookup(std::uintptr_t list, std::uint32_t h) {
    const auto chunk = ReadPtr(list + 8 * ((h >> 9) + 1));
    if (chunk < 0x10000) return 0;
    return ReadPtr(chunk + 0x78 * (h & 0x1FF));
}

inline bool ReadName(std::uintptr_t field, char* out, std::size_t cap) {
    const auto p = ReadPtr(field);
    if (p < 0x10000) return false;
    if (!local_memory::Read(p, out, cap - 1)) return false;
    out[cap - 1] = 0;
    return out[0] != 0;
}

struct fields_t {
    std::uintptr_t steam, pawn, hp, ws, act, myw, sub, name, type, list;
};

inline fields_t ResolveFields(const runtime_offsets::Snapshot& s) {
    auto pick = [&](std::initializer_list<const char*> n) {
        for (auto x : n) { const auto r = s.OptionalField(x); if (r) return static_cast<std::uintptr_t>(r); }
        return std::uintptr_t{ 0 };
    };
    fields_t f{};
    f.steam = pick({ "CCSPlayerController::m_steamID", "CBasePlayerController::m_steamID" });
    f.pawn  = pick({ "CCSPlayerController::m_hPlayerPawn", "CBasePlayerController::m_hPlayerPawn" });
    f.hp    = pick({ "C_BaseEntity::m_iHealth" });
    f.ws    = pick({ "C_BasePlayerPawn::m_pWeaponServices" });
    f.act   = pick({ "CPlayer_WeaponServices::m_hActiveWeapon" });
    f.myw   = pick({ "CPlayer_WeaponServices::m_hMyWeapons" });
    f.sub   = pick({ "C_BaseEntity::m_nSubclassID" });
    f.name  = pick({ "CCSWeaponBaseVData::m_szName" });
    f.type  = pick({ "CCSWeaponBaseVData::m_WeaponType" });
    const auto lg = s.Global("dwEntityList");
    if (lg) f.list = s.client + lg;
    return f;
}

inline void SendClear(std::uint64_t id) {
    const auto js = "if(typeof(SClient)!=='undefined'){SClient.receive({type:\"clearWeapons\",content:{xuid:\"" +
        std::to_string(id) + "\"}});}";
    RunScript(js.c_str());
}

inline void SendPlayer(std::uintptr_t controller, const fields_t& f) {
    if (!f.steam || !f.pawn || !f.hp || !f.ws || !f.act || !f.myw || !f.sub || !f.name || !f.type || !f.list)
        return;

    std::uint64_t steamid = 0;
    if (!local_memory::Read(controller + f.steam, &steamid, sizeof steamid) || !steamid) return;

    std::uint32_t handle = 0;
    if (!local_memory::Read(controller + f.pawn, &handle, sizeof handle) || !handle) return;

    const auto pawn = Lookup(f.list, handle);

    State state{};
    if (pawn) {
        int hp = 0;
        local_memory::Read(pawn + f.hp, &hp, sizeof hp);
        if (hp > 0) {
            std::uintptr_t ws = 0;
            if (local_memory::Read(pawn + f.ws, &ws, sizeof ws) && ws > 0x10000) {
                std::uint32_t ah = 0;
                if (local_memory::Read(ws + f.act, &ah, sizeof ah) && ah) {
                    const auto aw = Lookup(f.list, ah);
                    if (aw) {
                        const auto vd = ReadPtr(aw + f.sub + 8);
                        if (vd > 0x10000) {
                            char nm[64]{};
                            if (ReadName(vd + f.name, nm, sizeof nm) && std::strncmp(nm, "weapon_", 7) == 0)
                                state.active = nm + 7;
                        }
                    }
                }
                const auto base = ws + f.myw;
                int n = 0;
                std::uintptr_t arr = 0;
                local_memory::Read(base, &n, sizeof n);
                local_memory::Read(base + 8, &arr, sizeof arr);
                if (arr > 0x10000 && n > 0) {
                    for (int i = 0; i < n && i < 16; ++i) {
                        std::uint32_t wh = 0;
                        if (!local_memory::Read(arr + i * 4, &wh, sizeof wh) || !wh) continue;
                        const auto w = Lookup(f.list, wh);
                        if (w < 0x10000) continue;
                        const auto vd = ReadPtr(w + f.sub + 8);
                        if (vd < 0x10000) continue;
                        char nm[64]{};
                        if (!ReadName(vd + f.name, nm, sizeof nm)) continue;
                        if (std::strncmp(nm, "weapon_", 7) != 0) continue;
                        std::uint32_t ty = 0;
                        if (!local_memory::Read(vd + f.type, &ty, sizeof ty) || ty == 0) continue;
                        state.weapons.push_back({ std::string(nm + 7), static_cast<int>(ty) });
                    }
                }
            }
        }
    }

    const auto it = g_cache.find(steamid);
    if (it != g_cache.end() && it->second == state) return;
    g_cache[steamid] = state;

    if (state.weapons.empty()) { SendClear(steamid); return; }

    auto key = [](int t) { return (t >= 2 && t <= 6) ? 0 : (t == 1 ? 1 : 2); };
    std::stable_sort(state.weapons.begin(), state.weapons.end(),
        [&](const WeaponEntry& a, const WeaponEntry& b) { return key(a.type) < key(b.type); });

    std::string json = "[";
    for (std::size_t i = 0; i < state.weapons.size(); ++i) {
        json += "{path:\"" + state.weapons[i].name + "\",type:" + std::to_string(state.weapons[i].type) + "}";
        if (i + 1 < state.weapons.size()) json += ",";
    }
    json += "]";

    const auto js = "if(typeof(SClient)!=='undefined'){SClient.receive({type:\"updateWeapons\",content:{xuid:\"" +
        std::to_string(steamid) + "\",weapons:" + json + ",active_path:\"" + state.active + "\"}});}";
    RunScript(js.c_str());
}

inline void ClearAll() {
    if (!g_injected) return;
    for (const auto& kv : g_cache) SendClear(kv.first);
    g_cache.clear();
}

inline void TickInner() {
    const bool on = base_ui::WeaponScoreboardEnabled();
    { static unsigned dbg = 0; if (++dbg % 600 == 0) LogLine("tick v5: on=%d inj=%d ginit=%u panel=%llx\n", (int)on, (int)g_injected, g_init, g_panel); }
    if (!on) {
        if (g_injected) { ClearAll(); g_injected = false; }
        return;
    }

    { static int p1 = 0; if (p1++ == 0) LogLine("step: before Current\n"); }

    { static int p2 = 0; if (p2++ == 0) LogLine("step: after Current\n"); }
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->client) { static int a = 0; if (a++ == 0) LogLine("halt: no snapshot\n"); return; }

    const auto lg = snap->Global("dwLocalPlayerController");
    if (!lg) { static int b = 0; if (b++ == 0) LogLine("halt: no dwLocalPlayerController\n"); return; }
    const auto lc = ReadPtr(snap->client + lg);
    if (!lc) { static int c = 0; if (c++ == 0) LogLine("halt: local controller null\n"); return; }

    if (lc != g_local_ctrl) {
        g_local_ctrl = lc;
        g_cache.clear();
        g_injected = false;
        g_panel = 0;
    }

    if (!g_injected) {
        if (++g_init % 300 == 0) Init();
        if (!g_injected) return;
    if (!g_panel) { static int d = 0; if (d++ == 0) LogLine("halt: injected without a panel\n"); return; }
    }

    if (++g_tick % 5 != 0) return;

    const auto f = ResolveFields(*snap);
    if (!f.list) return;

    int hi = 128;
    if (const auto hg = snap->Global("dwGameEntitySystem_highestEntityIndex")) {
        int v = 0;
        if (local_memory::Read(snap->client + hg, &v, sizeof v) && v > 0 && v < 128) hi = v;
    }

    for (int i = 1; i <= hi; ++i) {
        const auto ent = Lookup(f.list, static_cast<std::uint32_t>(i));
        if (ent > 0x10000) SendPlayer(ent, f);
    }
}

inline void Tick() {
    try { TickInner(); }
    catch (...) { static int e = 0; if (e++ < 5) LogLine("tick: exception thrown\n"); }
}

} // namespace scoreboard_weapons
