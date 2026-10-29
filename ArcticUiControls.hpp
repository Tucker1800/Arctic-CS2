#pragma once
#include "imgui.h"
#include <algorithm>

namespace arctic_ui {
inline void GradientRect(ImDrawList* draw, ImVec2 min, ImVec2 max, float rounding, ImU32 left, ImU32 right) {
    const int first = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, left, rounding);
    const float width = std::max(1.f, max.x - min.x);
    for (int i = first; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.x - min.x) / width, 0.f, 1.f);
        ImU32 colour = 0;
        for (int shift : { IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT, IM_COL32_A_SHIFT }) {
            const int a = (left >> shift) & 255, b = (right >> shift) & 255;
            colour |= ImU32(a + (b - a) * t) << shift;
        }
        vertex.col = colour;
    }
}

// Retain native checkbox input and navigation while drawing the shared navy gradient.
inline bool Checkbox(const char* id, ImVec2 position, bool* value, float scale) {
    ImGui::SetCursorScreenPos(position);
    ImGui::PushFont(ImGui::GetFont(), 18.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    for (ImGuiCol colour : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_CheckMark })
        ImGui::PushStyleColor(colour, ImVec4(0, 0, 0, 0));
    const bool changed = ImGui::Checkbox(id, value);
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec4 left = *value ? ImVec4(.14f, .24f, .40f, 1) : ImVec4(.10f, .17f, .28f, 1);
    ImVec4 right = *value ? ImVec4(.28f, .45f, .64f, 1) : ImVec4(.19f, .29f, .43f, 1);
    if (hovered || held) {
        left.x += .04f; left.y += .05f; left.z += .06f;
        right.x += .04f; right.y += .05f; right.z += .06f;
    }
    GradientRect(draw, min, max, 2.f * scale, ImGui::GetColorU32(left), ImGui::GetColorU32(right));
    draw->AddRect(min, max, ImGui::GetColorU32(ImVec4(.39f, .53f, .70f, .8f)), 2.f * scale, 0, scale);
    if (*value) {
        const ImU32 ink = ImGui::GetColorU32(ImGuiCol_CheckMark);
        const ImVec2 a(min.x + 4.f * scale, min.y + 9.f * scale);
        const ImVec2 b(min.x + 7.5f * scale, min.y + 12.5f * scale);
        const ImVec2 c(min.x + 14.f * scale, min.y + 5.5f * scale);
        draw->AddLine(a, b, ink, 2.f * scale);
        draw->AddLine(b, c, ink, 2.f * scale);
    }
    return changed;
}
inline void BeginSliderStyle(float scale) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 6.f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.f * scale);
    for (ImGuiCol colour : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered,
        ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive })
        ImGui::PushStyleColor(colour, ImVec4(0, 0, 0, 0));
}

inline void EndSliderStyle(float progress, float scale) {
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float left = min.x + 9.f * scale, right = max.x - 9.f * scale;
    const float y = (min.y + max.y) * .5f;
    progress = std::clamp(progress, 0.f, 1.f);
    const float x = left + (right - left) * progress;
    draw->AddRectFilled(ImVec2(left, y - 2.f * scale), ImVec2(right, y + 2.f * scale),
        ImGui::GetColorU32(IM_COL32(36, 55, 85, 255)), 2.f * scale);
    if (progress > 0.f)
        GradientRect(draw, ImVec2(left, y - 2.f * scale), ImVec2(x, y + 2.f * scale),
            2.f * scale, ImGui::GetColorU32(IM_COL32(52, 109, 255, 255)), ImGui::GetColorU32(IM_COL32(54, 187, 255, 255)));
    if (hovered || active)
        draw->AddCircleFilled(ImVec2(x, y), 10.f * scale, ImGui::GetColorU32(IM_COL32(67, 153, 255, 35)));
    draw->AddCircleFilled(ImVec2(x, y + scale), 6.f * scale, ImGui::GetColorU32(IM_COL32(0, 0, 0, 80)));
    draw->AddCircleFilled(ImVec2(x, y), 5.5f * scale, ImGui::GetColorU32(IM_COL32(242, 246, 255, 255)));
    draw->AddCircle(ImVec2(x, y), 5.5f * scale, ImGui::GetColorU32(IM_COL32(94, 166, 255, 255)), 0, scale);
}

inline bool SliderFloat(const char* id, float* value, float min, float max, float scale) {
    BeginSliderStyle(scale);
    const bool changed = ImGui::SliderFloat(id, value, min, max, "", ImGuiSliderFlags_NoInput);
    EndSliderStyle(max > min ? (*value - min) / (max - min) : 0.f, scale);
    return changed;
}

inline bool SliderInt(const char* id, int* value, int min, int max, float scale) {
    BeginSliderStyle(scale);
    const bool changed = ImGui::SliderInt(id, value, min, max, "", ImGuiSliderFlags_NoInput);
    EndSliderStyle(max > min ? float(*value - min) / float(max - min) : 0.f, scale);
    return changed;
}

inline void SliderValue(const char* text, ImVec2 right, float scale, ImU32 colour) {
    ImFont* font = ImGui::GetFont();
    const float size = 11.f * scale;
    const ImVec2 measured = font->CalcTextSizeA(size, 10000.f, 0.f, text);
    ImGui::GetWindowDrawList()->AddText(font, size, ImVec2(right.x - measured.x, right.y), ImGui::GetColorU32(colour), text);
}

}
