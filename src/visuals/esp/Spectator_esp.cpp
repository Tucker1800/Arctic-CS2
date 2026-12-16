#include "Spectator_esp.h"
#include "HudLayout.hpp"
#include "SpeedHud.hpp"
#include "src/menu/Watermark.h"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <atomic>
#include <cmath>
#include <mutex>
#include <intrin.h>
#include <windows.h>
#include "src/runtime/ModuleNames.h"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/movement/BunnyHop.hpp"
#include "src/movement/BunnyHopTick.hpp"
#include "src/movement/StrafeSolver.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <mutex>
#include <thread>
#include <chrono>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cctype>

// AVATARS: set to 1 once steam::avatar::load's 4th parameter matches fetch_avatar().
// With 0 the panel still renders and falls back to initial-letter circles.
#ifndef ARCTIC_SPECTATOR_STEAM_AVATAR
#define ARCTIC_SPECTATOR_STEAM_AVATAR 0
#endif

#if ARCTIC_SPECTATOR_STEAM_AVATAR
#include "../../steam/SteamWeb.h"
#endif

namespace spectator_esp {
namespace {

bool                              g_enabled = false;
ID3D11Device*                     g_device  = nullptr;
const char*                       g_status  = "idle";
std::mutex                        g_mu;
std::unordered_set<std::uint64_t> g_pending;
std::unordered_map<std::uint64_t, ImTextureID> g_tex;
std::unordered_set<std::uint64_t> g_dead;
std::vector<row>                  g_rows;

struct ready { std::uint64_t id; int w, h; std::vector<std::uint8_t> rgba; };
std::vector<ready> g_ready;

constexpr std::uint8_t   kTeamSpectator = 1;
constexpr std::uintptr_t kEntityStride  = 0x78;
constexpr std::uint32_t  kInvalidHandle = 0xffffffffu;

// local_memory::Read takes pointer+size; the call sites use a reference.
template <class T>
inline bool Read(std::uintptr_t address, T& out) {
    return local_memory::Read(address, &out, sizeof(T));
}

// Snapshot::Global throws on a missing key; this returns 0 instead.
std::uintptr_t global(const runtime_offsets::Snapshot& snap, const char* name) {
    const auto it = snap.globals.find(name);
    return it == snap.globals.end() ? 0 : it->second;
}

bool fetch_avatar(std::uint64_t id, std::uint32_t& w, std::uint32_t& h,
                  std::vector<std::uint8_t>& px) {
#if ARCTIC_SPECTATOR_STEAM_AVATAR
    // Adjust ONLY this call to match SteamWeb.h. Common shapes:
    //   steam::avatar::load(id, w, h, px);                      // vector out
    //   steam::avatar::load(id, w, h, px.data(), px.size());    // raw out
    return steam::avatar::load(id, w, h, px);
#else
    (void)id; (void)w; (void)h; (void)px; return false;
#endif
}

std::uintptr_t entity_from_list(std::uintptr_t list, std::uint32_t handle) {
    std::uintptr_t chunk = 0, ent = 0;
    if (!Read(list + 8 * ((handle >> 9) + 1), chunk) || !chunk) return 0;
    if (!Read(chunk + kEntityStride * (handle & 0x1FF), ent) || !ent) return 0;
    return ent;
}

bool make_srv(ID3D11Device* dev, const std::uint8_t* rgba, int w, int h,
              ID3D11ShaderResourceView** out) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = (UINT)w; d.Height = (UINT)h;
    d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA sd{};
    sd.pSysMem = rgba;
    sd.SysMemPitch = (UINT)(w * 4);

    ID3D11Texture2D* tex = nullptr;
    if (FAILED(dev->CreateTexture2D(&d, &sd, &tex))) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = d.Format;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;

    const HRESULT hr = dev->CreateShaderResourceView(tex, &sv, out);
    tex->Release();
    return SUCCEEDED(hr);
}

void pump() {
    std::vector<ready> done;
    { std::lock_guard<std::mutex> lk(g_mu); done.swap(g_ready); }
    if (!g_device) return;
    for (auto& r : done) {
        ID3D11ShaderResourceView* srv = nullptr;
        if (make_srv(g_device, r.rgba.data(), r.w, r.h, &srv) && srv)
            g_tex[r.id] = (ImTextureID)(intptr_t)srv;
        else
            g_dead.insert(r.id);
    }
}

void request(std::uint64_t id) {
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_pending.count(id) || g_pending.size() > 6) return;
        g_pending.insert(id);
    }
    std::thread([id] {
        std::uint32_t w = 0, h = 0;
        std::vector<std::uint8_t> px;
        const bool ok = fetch_avatar(id, w, h, px);
        std::lock_guard<std::mutex> lk(g_mu);
        g_pending.erase(id);
        if (ok && w && h && px.size() >= (std::size_t)w * h * 4)
            g_ready.push_back({ id, (int)w, (int)h, std::move(px) });
        else
            g_dead.insert(id);
    }).detach();
}

std::string read_name(std::uintptr_t ctrl, std::uint32_t field) {
    char raw[64]{};
    if (!Read(ctrl + field, raw)) return {};
    bool printable = true;
    for (int i = 0; i < 8; ++i) {
        const unsigned char c = (unsigned char)raw[i];
        if (!c) { printable = i > 0; break; }
        if (c < 32 || c > 126) { printable = false; break; }
    }
    if (printable) { raw[63] = 0; return std::string(raw); }

    std::uintptr_t ptr = 0;
    std::memcpy(&ptr, raw, sizeof(ptr));
    if (!ptr) return {};
    char deref[64]{};
    if (!Read(ptr, deref)) return {};
    deref[63] = 0;
    return std::string(deref);
}

void collect() {
    g_rows.clear();
    const auto snap = runtime_offsets::Current();
    if (!snap) { g_status = "no offsets"; return; }

    const auto pawnF    = snap->OptionalField("CBasePlayerController::m_hPlayerPawn");
    const auto teamF    = snap->OptionalField("C_BaseEntity::m_iTeamNum");
    const auto steamF   = snap->OptionalField("CBasePlayerController::m_steamID");
    const auto nameF    = snap->OptionalField("CBasePlayerController::m_iszPlayerName");
    const auto obsF     = snap->OptionalField("C_BasePlayerPawn::m_pObserverServices");
    const auto obsTgtF  = snap->OptionalField("CPlayer_ObserverServices::m_hObserverTarget");
    const auto obsModeF = snap->OptionalField("CPlayer_ObserverServices::m_iObserverMode");

    if (!snap->client || !pawnF || !teamF || !steamF || !nameF ||
        !obsF || !obsTgtF || !obsModeF) { g_status = "missing schema fields"; return; }

    const std::uintptr_t listAt  = global(*snap, "dwEntityList");
    const std::uintptr_t localAt = global(*snap, "dwLocalPlayerPawn");
    if (!snap->client || !listAt || !localAt) { g_status = "no globals"; return; }
    std::uintptr_t list = 0;
    if (!Read(snap->client + listAt, list) || !list) {
        g_status = "no entity list"; return;
    }
    std::uintptr_t localPawn = 0;
    Read(snap->client + localAt, localPawn);

    std::vector<std::uint32_t> targets;
    std::uint32_t localHandle = kInvalidHandle;

    for (std::uint32_t i = 1; i < 64; ++i) {
        const std::uintptr_t ctrl = entity_from_list(list, i);
        if (!ctrl) continue;

        std::uint8_t team = 0;
        if (!Read(ctrl + teamF, team) || team != kTeamSpectator) continue;

        std::uint64_t steamId = 0;
        if (!Read(ctrl + steamF, steamId) || !steamId) continue;

        std::uint32_t pawnHandle = 0;
        if (!Read(ctrl + pawnF, pawnHandle) || !pawnHandle || pawnHandle == kInvalidHandle) continue;
        const std::uintptr_t pawn = entity_from_list(list, pawnHandle);
        if (!pawn) continue;

        if (localPawn && pawn == localPawn) { localHandle = pawnHandle; continue; }

        std::uintptr_t services = 0;
        if (!Read(pawn + obsF, services) || !services) continue;

        std::uint8_t mode = 0;
        if (!Read(services + obsModeF, mode) || mode == 0) continue;

        std::uint32_t target = kInvalidHandle;
        Read(services + obsTgtF, target);

        row r;
        r.steam_id = steamId;
        r.name     = read_name(ctrl, nameF);
        if (r.name.empty()) r.name = "#" + std::to_string(steamId);
        g_rows.push_back(std::move(r));
        targets.push_back(target);
    }

    for (std::size_t i = 0; i < g_rows.size(); ++i)
        g_rows[i].watching_me = localHandle != kInvalidHandle && targets[i] == localHandle;

    std::stable_sort(g_rows.begin(), g_rows.end(),
        [](const row& a, const row& b) { return a.watching_me > b.watching_me; });

    g_status = g_rows.empty() ? "no spectators" : "ok";
}

} // namespace

bool& enabled() { return g_enabled; }
void  set_device(ID3D11Device* d) { g_device = d; }
const std::vector<row>& rows() { return g_rows; }
const char* status() { return g_status; }

void tick() {
    if (!g_enabled) return;
    pump();

    static auto last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::milliseconds(250)) return;
    last = now;

    collect();
}

ImTextureID avatar_for(std::uint64_t id) {
    auto it = g_tex.find(id);
    if (it != g_tex.end()) return it->second;
    if (!g_dead.count(id)) request(id);
    return ImTextureID{};
}

ImVec2 Size() {
    const auto& faces = menu_fonts::faces;
    auto* label = menu_fonts::Or(faces.label, ImGui::GetFont());
    auto* brand = menu_fonts::Or(faces.brand, menu_fonts::Or(faces.heading, label));
    const float size = ImGui::GetFontSize();
    constexpr char hdr[] = "SPECTATORS";
    const char* emptyLine = "NO SPECTATORS";
    float bodyW = 0.f;
    for (const auto& r : g_rows)
        bodyW = std::max(bodyW, label->CalcTextSizeA(size, 10000.f, 0.f, r.name.c_str()).x);
    const float hdrW = brand->CalcTextSizeA(size, 10000.f, 0.f, hdr).x;
    const float emptyW = g_rows.empty() ? label->CalcTextSizeA(size, 10000.f, 0.f, emptyLine).x : 0.f;
    const float line = size + 6.f;
    return ImVec2(std::max(std::max(hdrW, bodyW), emptyW) + 38.f,
                  22.f + size + (g_rows.empty() ? line : line * (float)g_rows.size()));
}

void draw(ImDrawList* dl, bool speedOn) {
    if (!dl) return;
    const auto& faces = menu_fonts::faces;
    auto* label = menu_fonts::Or(faces.label, ImGui::GetFont());
    auto* brand = menu_fonts::Or(faces.brand, menu_fonts::Or(faces.heading, label));
    const float size = ImGui::GetFontSize();
    const bool empty = g_rows.empty();
    constexpr char hdr[] = "SPECTATORS";
    const char* emptyLine = "NO SPECTATORS";

    const ImVec2 sz = Size();
    const ImVec2 topLeft = hud_layout::Place(hud_layout::Spectator, sz, speed_hud::Size(), speedOn);
    const ImVec2 bottomRight(topLeft.x + sz.x, topLeft.y + sz.y);
    hud_layout::Drag(hud_layout::Spectator, topLeft, bottomRight);

    const float pad = 23.f;
    const float line = size + 6.f;

    dl->AddRectFilled(ImVec2(topLeft.x + 2.f, topLeft.y + 4.f), ImVec2(bottomRight.x + 2.f, bottomRight.y + 4.f),
                      IM_COL32(0, 0, 0, 65), appearance::Round(8.f));
    dl->AddRectFilled(topLeft, bottomRight,
                      ImGui::ColorConvertFloat4ToU32(arctic_theme::Translucent(arctic_theme::Surface(), .97f)),
                      appearance::Round(8.f));
    dl->AddRect(topLeft, bottomRight, ImGui::ColorConvertFloat4ToU32(arctic_theme::Border()), appearance::Round(8.f));
    dl->AddRectFilled(ImVec2(topLeft.x + 9.f, topLeft.y + 10.f), ImVec2(topLeft.x + 12.f, topLeft.y + 11.f + size),
                      ImGui::ColorConvertFloat4ToU32(arctic_theme::Accent()), appearance::Round(1.5f));

    const ImU32 white = ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
    const ImU32 muted = ImGui::ColorConvertFloat4ToU32(arctic_theme::Translucent(arctic_theme::Text(), .62f));

    dl->AddText(brand, size, ImVec2(topLeft.x + pad, topLeft.y + 11.f), white, hdr);
    float y = topLeft.y + 11.f + line;
    if (empty) {
        dl->AddText(label, size, ImVec2(topLeft.x + pad, y), muted, emptyLine);
        return;
    }
    for (const auto& r : g_rows) {
        dl->AddText(label, size, ImVec2(topLeft.x + pad, y),
                    r.watching_me ? ImGui::ColorConvertFloat4ToU32(arctic_theme::Accent()) : white, r.name.c_str());
        y += line;
    }
}

void release() {
    for (auto& kv : g_tex)
        if (kv.second) reinterpret_cast<ID3D11ShaderResourceView*>(kv.second)->Release();
    g_tex.clear();
    g_dead.clear();
    g_rows.clear();
    g_device = nullptr;
    std::lock_guard<std::mutex> lk(g_mu);
    g_ready.clear();
    g_pending.clear();
}

} // namespace spectator_esp
