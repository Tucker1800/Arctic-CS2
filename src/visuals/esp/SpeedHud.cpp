#include "SpeedHud.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/menu/Watermark.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
extern "C" void WINAPI ArcticDiagStr(const char* text);

namespace speed_hud {
namespace {
float g_speed = 0.f, g_peak = 0.f;
float g_hist[96]{};
int   g_head = 0;

std::uintptr_t Global(const runtime_offsets::Snapshot& s, const char* n) {
    const auto it = s.globals.find(n);
    return it == s.globals.end() ? 0 : it->second;
}
} // namespace

ImVec2 Size() { return ImVec2(168.f, 104.f); }

void tick() {
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->client) return;
    const auto pawnAt = Global(*snap, "dwLocalPlayerPawn");
    if (!pawnAt) { static unsigned a = 0; if ((++a % 300) == 0) ArcticDiagStr("speed: no dwLocalPlayerPawn"); return; }
    const auto velF = snap->OptionalField("C_BaseEntity::m_vecAbsVelocity");
    if (!velF) { static unsigned b = 0; if ((++b % 300) == 0) ArcticDiagStr("speed: no velocity field"); return; }

    std::uintptr_t pawn = 0;
    if (!local_memory::Read(snap->client + pawnAt, &pawn, sizeof(pawn)) || !pawn) return;
    float v[3]{};
    if (!local_memory::Read(pawn + velF, v, sizeof(v))) return;

    // Velocity is live, so this needs no differentiation and no history of positions.
    const float speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(speed >= 0.f) || speed > 12000.f) return;
    g_speed += (speed - g_speed) * 0.35f;
    g_peak = std::max(g_peak, g_speed);
    g_hist[g_head] = speed;
    g_head = (g_head + 1) % 96;
}

void draw(ImDrawList* dl, ImVec2 topLeft) {
    if (!dl) return;
    const auto& faces = menu_fonts::faces;
    auto* label = menu_fonts::Or(faces.label, ImGui::GetFont());
    auto* brand = menu_fonts::Or(faces.brand, menu_fonts::Or(faces.heading, label));
    const float size = ImGui::GetFontSize();
    const ImVec2 sz = Size();
    const ImVec2 br(topLeft.x + sz.x, topLeft.y + sz.y);
    const float pad = 23.f;

    dl->AddRectFilled(ImVec2(topLeft.x + 2.f, topLeft.y + 4.f), ImVec2(br.x + 2.f, br.y + 4.f),
                      IM_COL32(0, 0, 0, 65), appearance::Round(8.f));
    dl->AddRectFilled(topLeft, br,
                      ImGui::ColorConvertFloat4ToU32(arctic_theme::Translucent(arctic_theme::Surface(), .97f)),
                      appearance::Round(8.f));
    dl->AddRect(topLeft, br, ImGui::ColorConvertFloat4ToU32(arctic_theme::Border()), appearance::Round(8.f));
    dl->AddRectFilled(ImVec2(topLeft.x + 9.f, topLeft.y + 10.f), ImVec2(topLeft.x + 12.f, topLeft.y + 11.f + size),
                      ImGui::ColorConvertFloat4ToU32(arctic_theme::Accent()), appearance::Round(1.5f));

    const ImU32 white  = ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
    const ImU32 accent = ImGui::ColorConvertFloat4ToU32(arctic_theme::Accent());
    const ImU32 dim    = ImGui::ColorConvertFloat4ToU32(arctic_theme::Translucent(arctic_theme::Text(), .55f));

    dl->AddText(brand, size, ImVec2(topLeft.x + pad, topLeft.y + 11.f), white, "SPEED");

    char value[24];
    std::snprintf(value, sizeof value, "%.0f", g_speed);
    const float big = size * 1.15f;
    const float vw = label->CalcTextSizeA(big, 10000.f, 0.f, value).x;
    dl->AddText(label, big, ImVec2(br.x - pad - vw, topLeft.y + 9.f), accent, value);

    const ImVec2 g0(topLeft.x + pad, topLeft.y + 11.f + size + 8.f), g1(br.x - pad, br.y - 12.f);
    dl->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), dim);
    float top = 1.f;
    for (int i = 0; i < 96; ++i) top = std::max(top, g_hist[i]);
    ImVec2 prev{};
    for (int i = 0; i < 96; ++i) {
        const float v = std::clamp(g_hist[(g_head + i) % 96] / top, 0.f, 1.f);
        const ImVec2 p(g0.x + (g1.x - g0.x) * (float)i / 95.f, g1.y - (g1.y - g0.y) * v);
        if (i) dl->AddLine(prev, p, accent, 1.5f);
        prev = p;
    }
}
} // namespace speed_hud
