#include "src/menu/PanelLayouts.hpp"
#include "src/menu/ArcticUiControls.hpp"
#include "imgui_internal.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.DisplaySize = {1240, 800}; io.DeltaTime = 1.f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    for (int left = 1; left <= 3; ++left) for (int right = 1; right <= 3; ++right) {
        panel_layouts::Columns columns;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < (c ? right : left); ++i)
            columns[c].push_back("##column" + std::to_string(c) + "panel" + std::to_string(i));
        for (int frame = 0; frame < 5; ++frame) {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize({1200, 780});
            ImGui::Begin("Stack check", nullptr, ImGuiWindowFlags_NoDecoration);
            for (int c = 0; c < 2; ++c) {
                const auto frames = panel_layouts::StackFrames(columns[c], 40, 650, ui::CARD_GUTTER, 96,
                                                               [](const auto&) { return 1000.f; });
                for (std::size_t row = 0; row < frames.size(); ++row) {
                    const auto& rect = frames[row];
                    ImGui::SetCursorScreenPos({20.f + c * (550 + ui::CARD_GUTTER), rect.top});
                    ImGui::BeginChild(columns[c][row].c_str(), {550, rect.height}, ImGuiChildFlags_Borders,
                                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                    const float heading = ImGui::GetCursorScreenPos().y;
                    ImGui::TextUnformatted("Panel heading"); ImGui::Separator();
                    arctic_ui::BeginPanelBody(1);
                    if (frame == 2) ImGui::SetScrollY(10000);
                    for (int item = 0; item < 60; ++item) { ImGui::PushID(item); ImGui::Button("Control"); ImGui::PopID(); }
                    if (frame >= 3) assert(ImGui::GetScrollY() > 0 && ImGui::GetScrollMaxY() > 0);
                    arctic_ui::EndPanelBody(1);
                    assert(ImGui::GetScrollY() == 0);
                    assert(std::abs(heading - (ImGui::GetWindowPos().y + ImGui::GetStyle().WindowPadding.y)) < 1);
                    ImGui::EndChild();
                }
            }
            ImGui::End(); ImGui::Render();
        }
    }
    ImGui::DestroyContext();
    std::cout << "PASS: all nine ImGui stacks, fixed headings and scrolling bodies\n";
}
