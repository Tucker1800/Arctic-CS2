#include "grenade_imgui.h"
#include <algorithm>
#include <cmath>

namespace arctic::grenades {
namespace {
constexpr float kPi = 3.14159265358979323846f;
float Fade(float distance, float max_dist) {
    return std::clamp(2.0f*(1.0f-distance/max_dist), 0.0f, 1.0f);
}
ImU32 Accent(float alpha) { return IM_COL32(121, 183, 247, static_cast<int>(alpha*255.0f)); }
ImU32 Neutral(float alpha) { return IM_COL32(238, 244, 255, static_cast<int>(alpha*255.0f)); }
void DrawGroundRing(ImDrawList* dl, Vec3 center, float radius,
                    const WorldToScreenFn& project, ImU32 color) {
    constexpr int kSegments = 32;
    for (int i = 0; i < kSegments; ++i) {
        const float a = 2.0f*kPi*i/kSegments;
        const float b = 2.0f*kPi*(i+1)/kSegments;
        ImVec2 sa{}, sb{};
        const Vec3 va = center + Vec3{std::cos(a)*radius, std::sin(a)*radius, 0};
        const Vec3 vb = center + Vec3{std::cos(b)*radius, std::sin(b)*radius, 0};
        if (project(va, sa) && project(vb, sb)) dl->AddLine(sa, sb, color, 1.8f);
    }
}
}

void DrawGrenadePanel(LineupStore& store, PanelState& panel,
                      const PlayerFrame& player, const char* storage_path) {
    ImGui::TextUnformatted("GRENADE LINEUPS");
    ImGui::Separator();
    ImGui::InputText("Lineup name", panel.lineup_name, sizeof(panel.lineup_name));
    ImGui::Combo("Throw style", &panel.throw_type, "Normal\0Jump throw\0");
    ImGui::Checkbox("Show lineup markers", &panel.show_lineup_markers);
    ImGui::Checkbox("Show predicted arc", &panel.show_prediction);

    if (!player.in_game) ImGui::TextDisabled("Capture requires verified live position, map and view angles.");
    if (player.in_game && ImGui::Button("Capture current lineup")) {
        const bool ok = store.Capture(panel.lineup_name, player.map,
                                      player.position, player.eye_position,
                                      player.view_angles,
                                      panel.throw_type == 0 ? ThrowType::Normal : ThrowType::JumpThrow);
        panel.status = ok ? "Lineup captured. Save to persist it." : "Invalid lineup values.";
    }
    if (storage_path && ImGui::Button("Save lineups")) {
        std::string error;
        panel.status = store.Save(storage_path, &error) ? "Saved." : error;
    }
    ImGui::SameLine();
    if (storage_path && ImGui::Button("Load lineups")) {
        std::string error;
        panel.status = store.Load(storage_path, &error) ? "Loaded." : error;
    }
    if (!panel.status.empty()) ImGui::TextWrapped("%s", panel.status.c_str());

    ImGui::Separator();
    if (player.in_game) {
        if (const Lineup* near = store.Nearest(player.map, player.position)) {
            ImGui::Text("Nearest: %s (%.0f units)", near->name.c_str(),
                        (player.position-near->stand_position).length());
        }
    }
    ImGui::Text("Saved lineups: %d", static_cast<int>(store.All().size()));
    for (std::size_t i=0; i<store.All().size(); ++i) {
        const auto& l = store.All()[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("%s | %s | %s", l.name.c_str(), l.map.c_str(),
                    l.throw_type == ThrowType::JumpThrow ? "Jump" : "Normal");
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete")) {
            store.Remove(i);
            panel.status = "Lineup deleted. Save to persist the deletion.";
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }
}

void DrawGrenadeOverlay(const LineupStore& store, const PanelState& panel,
                        const PlayerFrame& player, const WorldToScreenFn& project,
                        const Trajectory* trajectory) {
    if (!player.in_game || !project) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (panel.show_lineup_markers) {
        for (const Lineup& l : store.All()) {
            if (l.map != player.map) continue;
            const float distance = (player.position-l.stand_position).length();
            if (distance < 300.0f) {
                const float alpha = Fade(distance, 300.0f);
                DrawGroundRing(dl, l.stand_position, 15.0f, project, Accent(alpha));
                ImVec2 screen{};
                if (project(l.stand_position, screen)) {
                    dl->AddText(ImVec2(screen.x+8, screen.y+12), Neutral(alpha), l.name.c_str());
                }
            }
            if (distance < 20.0f) {
                ImVec2 screen{};
                if (project(l.aim_target, screen)) {
                    const float alpha = Fade(distance, 20.0f);
                    dl->AddCircleFilled(screen, 5.0f, Accent(alpha));
                    dl->AddCircle(screen, 7.0f, Neutral(alpha), 0, 1.3f);
                }
            }
        }
    }
    if (panel.show_prediction && trajectory && trajectory->valid()) {
        const auto& pts = trajectory->points;
        for (std::size_t i=1; i<pts.size(); ++i) {
            ImVec2 a{}, b{};
            if (project(pts[i-1], a) && project(pts[i], b)) dl->AddLine(a,b,Accent(0.95f),2.0f);
        }
        for (const Vec3 p : trajectory->bounces) {
            ImVec2 a{};
            if (project(p,a)) dl->AddCircleFilled(a,3.5f,Neutral(0.95f));
        }
        ImVec2 end{};
        if (project(trajectory->end_pos,end)) {
            dl->AddCircle(end,8.0f,Accent(1.0f),0,2.0f);
        }
    }
}
} // namespace arctic::grenades
