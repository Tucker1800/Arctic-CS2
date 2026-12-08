#pragma once
#include "src/aim/AimProfiles.hpp"
#include "src/menu/PanelLayouts.hpp"
#include "src/menu/SectionTabs.hpp"
#include <string_view>

namespace legit_layout {
inline bool Tab(const char* label, ImVec2 min, ImVec2 max, bool selected, bool animate, float scale) {
    ImGui::SetCursorScreenPos(min);
    const bool clicked = ImGui::InvisibleButton(label, {max.x - min.x, max.y - min.y}, ImGuiButtonFlags_EnableNav);
    const float target = selected ? 1.f : ImGui::IsItemHovered() ? .16f : 0.f;
    const float blend = arctic_sidebar::Transition(ImGui::GetID("tabHighlight"), target, animate);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, ImGui::GetColorU32(arctic_theme::Header()), appearance::Round(9) * scale);
    draw->AddRect(min, max, ImGui::GetColorU32(arctic_theme::Border()), appearance::Round(9) * scale);
    if (appearance::options.tabStyle == 2) {
        if (blend > .001f)
            draw->AddLine({min.x, max.y}, {max.x, max.y},
                          ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Accent(), blend)), 3.f * scale);
    } else if (blend > .001f) {
        arctic_ui::SelectionGlow(draw, min, max, scale, 1.4f * blend);
        if (appearance::options.tabStyle == 0)
            arctic_ui::GlassRect(draw, min, max, appearance::Round(9) * scale,
                                 arctic_theme::Tone(arctic_theme::Accent(), .95f, blend),
                                 arctic_theme::Tone(arctic_theme::Accent(), .76f, blend));
        const int first = draw->VtxBuffer.Size;
        draw->AddRect(min, max, ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), 1.f, blend)),
                      appearance::Round(9) * scale);
        if (arctic_theme::rgbEnabled)
            arctic_theme::ShadeAccent(draw, first, 2.f);
    }
    const float fontSize = appearance::Font(14.f) * scale;
    const auto textSize = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, label);
    const float left = (min.x + max.x - textSize.x) * .5f;
    const float middle = (min.y + max.y) * .5f;
    const ImU32 ink = ImGui::GetColorU32(arctic_theme::Text());
    arctic_ui::Text(draw,ImGui::GetFont(), fontSize, {left, middle - textSize.y * .5f}, ink, label);
    if (selected && appearance::options.tabStyle == 0) {
        const float x = (min.x + max.x) * .5f;
        draw->AddTriangleFilled({x - 7 * scale, max.y}, {x + 7 * scale, max.y}, {x, max.y + 7 * scale},
                                ImGui::GetColorU32(arctic_theme::Accent()));
    }
    return clicked;
}

inline panel_layouts::Columns DefaultPanels() {
    return {{{"##aimGeneral", "##triggerbot"}, {"##legitSmoothing", "##legitRecoil"}}};
}
inline bool IsPanel(std::string_view id) {
    return id=="##aimGeneral" || id=="##legitSmoothing" || id=="##legitFov" ||
           id=="##legitRecoil" || id=="##triggerbot";
}
} // namespace legit_layout
