#pragma once
// Optional ImGui adapter. Compile only if the project already includes Dear ImGui.
#include "grenade_lineups.h"
#include "imgui.h"
#include <functional>
#include <string>

namespace arctic::grenades {
struct PlayerFrame {
    bool in_game = false;
    std::string map;
    Vec3 position{};
    Vec3 eye_position{};
    Angles view_angles{};
};
struct PanelState {
    char lineup_name[96] = "New lineup";
    int throw_type = 0;
    bool show_lineup_markers = true;
    bool show_prediction = true;
    std::string status;
};
using WorldToScreenFn = std::function<bool(Vec3, ImVec2&)>;

// Invoke INSIDE an existing Arctic ImGui content panel/tab.
void DrawGrenadePanel(LineupStore& store, PanelState& panel,
                      const PlayerFrame& player, const char* storage_path);
// Invoke after ImGui::NewFrame(), within the existing overlay render pass.
// `trajectory` should only be a prediction with an available collision source.
void DrawGrenadeOverlay(const LineupStore& store, const PanelState& panel,
                        const PlayerFrame& player, const WorldToScreenFn& project,
                        const Trajectory* trajectory = nullptr);
} // namespace arctic::grenades
