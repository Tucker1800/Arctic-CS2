param([switch]$DryRun)

. (Join-Path $PSScriptRoot '00_common.ps1')

$headerRel = 'src\visuals\esp\Spectator_esp.h'
$cppRel    = 'src\visuals\esp\Spectator_esp.cpp'

# mirror the include block of a known-good TU so Read()/offsets resolve
$bunny = Read-Source 'src\movement\BunnyHop.cpp'
$incs = [regex]::Matches($bunny, '(?m)^[ \t]*#include[ \t]+[<"][^>"\r\n]+[>"]') |
        ForEach-Object { $_.Value.Trim() } | Select-Object -Unique
$pch  = $incs | Where-Object { $_ -match 'pch|stdafx|framework' }
$rest = $incs | Where-Object { $_ -notmatch 'pch|stdafx|framework' } | Where-Object { $_ -notmatch 'Spectator_esp' }
$includeBlock = (($pch + $rest) -join "`r`n")

$espDir   = Split-Path -Parent (Get-Path $cppRel)
$steamInc = ((Get-RelPath $espDir (Get-Path 'src\steam\SteamWeb.h')) -replace '\\', '/')

$header = @'
#pragma once
// ARCTIC-SPECTATOR: spectator list module (header)
#include <cstdint>
#include <string>
#include <vector>
#include <d3d11.h>
#include "imgui.h"

namespace spectator_esp {

struct row {
    std::uint64_t steam_id{};
    std::string   name;
    bool          watching_me{};
};

bool&        enabled();                        // menu + config binding
void         set_device(ID3D11Device* dev);    // call once at overlay init
void         tick();                           // once per frame, before draw
const std::vector<row>& rows();
ImTextureID  avatar_for(std::uint64_t steam_id);
void         draw(ImDrawList* dl, ImVec2 anchor, float scale);
const char*  status();                         // why rows() is empty, if it is
void         release();                        // device reset / unload

} // namespace spectator_esp
'@

$cpp = @"
#include "Spectator_esp.h"
$includeBlock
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
#include "$steamInc"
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
    if (!offsets) { g_status = "no offsets"; return; }

    const auto pawnF    = offsets->OptionalField("CBasePlayerController::m_hPlayerPawn");
    const auto teamF    = offsets->OptionalField("C_BaseEntity::m_iTeamNum");
    const auto steamF   = offsets->OptionalField("CBasePlayerController::m_steamID");
    const auto nameF    = offsets->OptionalField("CBasePlayerController::m_iszPlayerName");
    const auto obsF     = offsets->OptionalField("C_BasePlayerPawn::m_pObserverServices");
    const auto obsTgtF  = offsets->OptionalField("CPlayer_ObserverServices::m_hObserverTarget");
    const auto obsModeF = offsets->OptionalField("CPlayer_ObserverServices::m_iObserverMode");

    if (!offsets->client || !pawnF || !teamF || !steamF || !nameF ||
        !obsF || !obsTgtF || !obsModeF) { g_status = "missing schema fields"; return; }

    std::uintptr_t list = 0;
    if (!Read(offsets->client + offsets->Global("dwEntityList"), list) || !list) {
        g_status = "no entity list"; return;
    }
    std::uintptr_t localPawn = 0;
    Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), localPawn);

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

void draw(ImDrawList* dl, ImVec2 anchor, float scale) {
    if (!dl || g_rows.empty()) return;

    const float s    = scale > 0.f ? scale : 1.f;
    const float pad  = 6.f * s;
    const float av   = 18.f * s;
    const float rowH = 22.f * s;
    const float head = 15.f * s;
    const float round = 7.f * s;

    float nameW = 0.f;
    for (const auto& r : g_rows)
        nameW = std::max(nameW, ImGui::CalcTextSize(r.name.c_str()).x);
    nameW = std::min(std::max(nameW, 48.f * s), 120.f * s);

    const float w = pad * 2.f + av + 5.f * s + nameW;
    const float h = head + rowH * (float)g_rows.size() + pad;

    ImVec2 a = anchor;
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (a.x + w > disp.x - 4.f * s) a.x = disp.x - w - 4.f * s;
    if (a.y + h > disp.y - 4.f * s) a.y = disp.y - h - 4.f * s;
    if (a.x < 4.f * s) a.x = 4.f * s;
    if (a.y < 4.f * s) a.y = 4.f * s;
    const ImVec2 b(a.x + w, a.y + h);

    dl->AddRectFilled(ImVec2(a.x + 1.f, a.y + 2.f), ImVec2(b.x + 1.f, b.y + 2.f),
                      IM_COL32(0, 0, 0, 55), round);
    dl->AddRectFilled(a, b, IM_COL32(22, 22, 26, 228), round);
    dl->AddRect(a, b, IM_COL32(108, 110, 117, 185), round);

    char hdr[48];
    std::snprintf(hdr, sizeof hdr, "SPECTATORS %d", (int)g_rows.size());
    dl->AddText(ImVec2(a.x + pad, a.y + 2.f * s), IM_COL32(245, 245, 245, 255), hdr);

    float y = a.y + head;
    for (const auto& r : g_rows) {
        const ImVec2 avMin(a.x + pad, y + (rowH - av) * 0.5f);
        const ImVec2 avMax(avMin.x + av, avMin.y + av);
        const ImVec2 ctr((avMin.x + avMax.x) * 0.5f, (avMin.y + avMax.y) * 0.5f);

        const ImTextureID tex = avatar_for(r.steam_id);
        if (tex != ImTextureID{}) {
            dl->AddImageRounded(tex, avMin, avMax, ImVec2(0, 0), ImVec2(1, 1),
                                IM_COL32_WHITE, av * 0.5f);
        } else {
            dl->AddCircleFilled(ctr, av * 0.5f, IM_COL32(52, 52, 60, 255), 24);
            if (!r.name.empty()) {
                char init[2] = { (char)std::toupper((unsigned char)r.name[0]), 0 };
                const ImVec2 t = ImGui::CalcTextSize(init);
                dl->AddText(ImVec2(ctr.x - t.x * 0.5f, ctr.y - t.y * 0.5f),
                            IM_COL32(180, 180, 190, 255), init);
            }
        }
        dl->AddCircle(ctr, av * 0.5f, IM_COL32(108, 110, 117, 120), 24);

        dl->AddText(ImVec2(avMax.x + 5.f * s, y + 2.f * s),
                    r.watching_me ? IM_COL32(210, 200, 255, 255)
                                  : IM_COL32(235, 235, 240, 255),
                    r.name.c_str());
        y += rowH;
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
"@

Set-Backup $headerRel
Set-Backup $cppRel
Write-Source $headerRel (Normalize-Newlines $header) -DryRun:$DryRun
Write-Source $cppRel    (Normalize-Newlines $cpp)    -DryRun:$DryRun

Write-Host ("[i] mirrored {0} include lines from BunnyHop.cpp" -f ($incs.Count)) -ForegroundColor Cyan
Write-Host ("[i] steam header include -> {0} (used only when ARCTIC_SPECTATOR_STEAM_AVATAR=1)" -f $steamInc) -ForegroundColor Cyan
