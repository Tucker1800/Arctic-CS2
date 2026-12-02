#pragma once
#include "src/menu/Typography.hpp"
#include "ArcticUiControls.hpp"
#include <array>

namespace arctic_sidebar {
enum VisualPage { Players, World, View, Effects };
struct Child {
    const char* label;
    int tab;
    int icon;
};
struct Category {
    const char* label;
    int tab;
    const Child* children;
    int count;
};
inline constexpr Child visuals[] = {{"Players", 1, 6}, {"World", 5, 5}, {"View", 1, 9}, {"Effects", 1, 8}};
inline constexpr Child profiles[] = {{"Player List", 6, 6}};
inline constexpr Category categories[] = {
<<<<<<< Updated upstream
    {"Legit", 0, nullptr, 0},   {"Visuals", 1, visuals, IM_ARRAYSIZE(visuals)},
=======
    {"Rage", 7, nullptr, 0},
    {"Aimbot", 0, nullptr, 0},   {"Visuals", 1, visuals, IM_ARRAYSIZE(visuals)},
>>>>>>> Stashed changes
    {"Misc", 3, nullptr, 0},     {"Skins", 2, nullptr, 0},
    {"Settings", 4, nullptr, 0}, {"Profile", 6, profiles, IM_ARRAYSIZE(profiles)}};
struct Navigation {
    std::array<int, 8> selected{};
    int parent(int tab) const {
        return tab == 5 ? 1 : tab;
    }
    const Category& category(int tab) const {
        for (const auto& item : categories)
            if (item.tab == parent(tab))
                return item;
        return categories[0];
    }
    int child(int tab) const {
        return tab == 4 ? 0 : tab == 5 ? int(World) : selected[parent(tab)];
    }
    void adopt(int tab) {
        if (tab == 5)
            selected[1] = World;
        else if (tab == 1 && selected[1] == World)
            selected[1] = Players;
    }
    int activate(const Category& item, int childIndex) {
        selected[item.tab] = childIndex;
        return item.count ? item.children[childIndex].tab : item.tab;
    }
};

inline float Transition(ImGuiID key, float target, bool enabled) {
    auto* storage = ImGui::GetStateStorage();
    const float last = storage->GetFloat(key, target);
    const float next =
        enabled
            ? target + (last - target) * std::exp(-18.f * appearance::options.animationSpeed * ImGui::GetIO().DeltaTime)
            : target;
    storage->SetFloat(key, next);
    return next;
}

template <class Icon>
bool Draw(Navigation& nav, int& tab, ImVec2 at, float width, float scale, bool animate, Icon icon) {
    nav.adopt(tab);
    ImGui::PushID("NestedSidebar");
    auto* draw = ImGui::GetWindowDrawList();
    float y = at.y;
    bool changed = false;
    auto row = [&](const char* label, int glyph, bool child, bool selected, bool interactive) {
        const float h = (child ? 31.f : 41.f) * scale;
        const ImVec2 a{at.x + (child ? 32.f : 0.f) * scale, y};
        const ImVec2 b{at.x + width, y + h};
        ImGui::SetCursorScreenPos(a);
        ImGui::BeginDisabled(!interactive);
        const bool clicked = ImGui::InvisibleButton(label, {b.x - a.x, h}, ImGuiButtonFlags_EnableNav);
        const bool hovered = interactive && ImGui::IsItemHovered();
        ImGui::EndDisabled();
        const float mix = Transition(ImGui::GetID(label), selected ? 1.f : hovered ? .25f : 0.f, animate);
        if (mix > .002f) {
            arctic_ui::SelectionGlow(draw, a, b, scale, .65f * mix);
            arctic_ui::GlassRect(draw, a, b, appearance::Round(7.f) * scale, arctic_theme::Tone(arctic_theme::Accent(), .37f, mix),
                                 arctic_theme::Tone(arctic_theme::Accent(), .12f, mix));
            draw->AddRect(a, b, ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), 1.f, .88f * mix)),
                          appearance::Round(7.f) * scale);
        }
        const ImU32 ink = ImGui::GetColorU32(selected || hovered ? arctic_theme::Text() : arctic_theme::Muted());
        icon(glyph, {a.x + (child ? 20.f : 26.f) * scale, y + h * .5f}, ink, child ? .72f : 1.f);
        const float font = (child ? 13.f : 15.f) * scale;
        arctic_ui::Text(draw,ImGui::GetFont(), font, {a.x + (child ? 41.f : 59.f) * scale, y + (h - font) * .5f}, ink, label);
        return clicked && interactive;
    };
    for (const auto& item : categories) {
        ImGui::PushID(item.tab);
        const bool open = nav.parent(tab) == item.tab;
        if (row(item.label, item.tab, false, open, true)) {
            tab = nav.activate(item, nav.selected[item.tab]);
            changed = true;
        }
        y += 47.f * scale;
        if (item.count) {
            const float expand = Transition(ImGui::GetID("expand"), nav.parent(tab) == item.tab ? 1.f : 0.f, animate);
            const float height = item.count * 36.f * scale;
            if (expand > .001f) {
                const float start = y, limit = y + height * expand;
                ImGui::PushClipRect({at.x, y}, {at.x + width, limit}, true);
                for (int i = 0; i < item.count && y < limit; ++i) {
                    ImGui::PushID(i);
                    const auto& sub = item.children[i];
                    if (row(sub.label, sub.icon, true, open && nav.selected[item.tab] == i,
                            open && y + 31.f * scale <= limit + .1f)) {
                        tab = nav.activate(item, i);
                        changed = true;
                    }
                    ImGui::PopID();
                    y += 36.f * scale;
                }
                ImGui::PopClipRect();
                y = start + height * expand;
            }
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}
} // namespace arctic_sidebar
